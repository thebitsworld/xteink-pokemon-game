#include "AudiobookSession.h"

#if CROSSINK_AUDIOBOOK

#include <Arduino.h>
#include <Logging.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "activities/audiobook/AudiobookLibrary.h"
#include "audio/AudiobookFileSource.h"
#include "platform/PlusAudio.h"

namespace audiobook {
namespace {
constexpr unsigned long SAVE_EVERY_MS = 30 * 1000;
// A book paused this long gives back the speaker and its decode task.
constexpr unsigned long RELEASE_AFTER_PAUSE_MS = 60 * 1000;
// "Previous chapter" this far into a chapter goes back to its start first.
constexpr uint32_t RESTART_CHAPTER_MS = 5 * 1000;

bool timed(const SleepTimer timer) { return timer != SleepTimer::Off && timer != SleepTimer::EndOfChapter; }
}  // namespace

Session& Session::instance() {
  static Session session;
  return session;
}

void Session::open(const std::string& folder, const std::string& folderPath) {
  if (open_ && folderPath == folderPath_) return;
  close();
  files_ = chapterFiles(folderPath);
  if (files_.empty()) return;
  folder_ = folder;
  folderPath_ = folderPath;
  firstChapterPath_ = folderPath + "/" + files_.front();
  BookMeta meta;
  if (!cachedMeta(folderPath, meta)) meta = readMeta(folderPath, folder, firstChapterPath_);
  title_ = meta.title.empty() ? folder : meta.title;
  author_ = meta.author;
  titles_.assign(files_.size(), std::string());
  titleRead_.assign(files_.size(), false);

  chapter_ = 0;
  positionMs_ = 0;
  positionByte_ = 0;
  finished_ = false;
  speedIndex_ = NORMAL_SPEED_INDEX;
  const auto progress = loadAllProgress();
  if (const auto* saved = findProgress(progress, folder)) {
    speedIndex_ = saved->speedIndex < SPEED_COUNT ? saved->speedIndex : NORMAL_SPEED_INDEX;
    // A finished book opens at its start; it shows as finished until it is played again.
    if (!saved->finished && saved->chapter < files_.size()) {
      chapter_ = saved->chapter;
      positionMs_ = saved->positionMs;
      // The saved frame only holds for the same file: a changed chapter count may have shifted the names.
      positionByte_ = saved->chapterCount == files_.size() ? saved->positionByte : 0;
    }
  }
  chapterMs_ = probeMp3LengthMs(folderPath_ + "/" + files_[chapter_]);
  sleepTimer_ = SleepTimer::Off;
  timerStopped_ = false;
  savedChapter_ = chapter_;
  lastSaveMs_ = millis();
  pausedSinceMs_ = 0;
  wasPlaying_ = false;
  open_ = true;
  bump();
  LOG_INF("ABK", "Open \"%s\": %u chapters, at %u %lu ms", folder_.c_str(), static_cast<unsigned>(files_.size()),
          static_cast<unsigned>(chapter_), static_cast<unsigned long>(positionMs_));
}

void Session::close() {
  if (!open_) return;
  releaseEngine();
  open_ = false;
  files_.clear();
  titles_.clear();
  titleRead_.clear();
  marks_.clear();
  marksFor_ = UINT16_MAX;
  bump();
}

const std::string& Session::chapterTitle(const uint16_t index) {
  static const std::string empty;
  if (index >= files_.size()) return empty;
  if (!titleRead_[index]) {
    titles_[index] = chapterTitleFromFile(folderPath_ + "/" + files_[index], files_[index]);
    titleRead_[index] = true;
  }
  return titles_[index];
}

const std::vector<Id3Chapter>& Session::marks(const uint16_t index) {
  if (index != marksFor_) {
    marks_.clear();
    marksFor_ = index;
    FileSource source;
    if (index < files_.size() && source.open(folderPath_ + "/" + files_[index])) {
      readId3Chapters(source, marks_);
      if (!marks_.empty()) LOG_DBG("ABK", "File %u has %u ID3 chapters", static_cast<unsigned>(index),
                                  static_cast<unsigned>(marks_.size()));
    }
  }
  return marks_;
}

int Session::markAt(const uint16_t index, const uint32_t ms) {
  if (index >= files_.size()) return -1;
  return id3ChapterAt(marks(index), ms);
}

const std::string& Session::chapterTitleAt(const uint16_t index, const uint32_t ms) {
  const int at = markAt(index, ms);
  if (at >= 0 && !marks_[static_cast<size_t>(at)].title.empty()) return marks_[static_cast<size_t>(at)].title;
  return chapterTitle(index);
}

void Session::ensureEngine() {
  if (engineReady_ || !open_) return;
  std::vector<std::string> paths;
  paths.reserve(files_.size());
  for (const auto& name : files_) paths.push_back(folderPath_ + "/" + name);
  engine_.setSpeed(speedAt(speedIndex_));
  engine_.setStopAtChapterEnd(sleepTimer_ == SleepTimer::EndOfChapter);
  engine_.begin(std::move(paths), chapter_, positionMs_, positionByte_);
  engineReady_ = true;
  pausedSinceMs_ = 0;
}

void Session::releaseEngine() {
  if (!engineReady_) return;
  engine_.pause();
  if (credit_.running()) credit_.stop();
  chapter_ = engine_.chapter();
  positionMs_ = engine_.positionMs();
  positionByte_ = engine_.positionByte();
  if (engine_.chapterLengthMs() > 0) chapterMs_ = engine_.chapterLengthMs();
  finished_ = engine_.state() == EngineState::Finished;
  saveProgress();
  engine_.end();
  engineReady_ = false;
  wasPlaying_ = false;
  bump();
}

EngineState Session::state() const {
  if (engineReady_) return engine_.state();
  return finished_ ? EngineState::Finished : EngineState::Paused;
}

bool Session::playing() const { return engineReady_ && engine_.state() == EngineState::Playing; }

bool Session::keepsAwake() const {
  if (!engineReady_) return false;
  const EngineState s = engine_.state();
  return s == EngineState::Playing || s == EngineState::Starting;
}

uint16_t Session::chapter() const { return engineReady_ ? engine_.chapter() : chapter_; }
uint32_t Session::positionMs() const { return engineReady_ ? engine_.positionMs() : positionMs_; }
uint32_t Session::chapterLengthMs() const {
  if (engineReady_ && engine_.chapterLengthMs() > 0) return engine_.chapterLengthMs();
  return engineReady_ && engine_.chapter() != chapter_ ? 0 : chapterMs_;
}

uint32_t Session::sleepMinutesLeft() const {
  if (!timed(sleepTimer_)) return 0;
  if (!keepsAwake() || sleepDeadlineMs_ == 0) return sleepTimerMinutes(sleepTimer_);
  const long left = static_cast<long>(sleepDeadlineMs_ - millis());
  return left > 0 ? static_cast<uint32_t>((left + 59999) / 60000) : 0;
}

uint8_t Session::bookPercent() const {
  BookProgress p;
  p.chapter = chapter();
  p.chapterCount = chapterCount();
  p.positionMs = positionMs();
  p.chapterMs = chapterLengthMs();
  p.finished = state() == EngineState::Finished;
  return static_cast<uint8_t>(audiobook::bookPercent(p));
}

void Session::saveProgress() {
  if (!open_ || files_.empty()) return;
  auto all = loadAllProgress();
  BookProgress p;
  p.folder = folder_;
  p.chapter = chapter();
  p.chapterCount = chapterCount();
  p.positionMs = positionMs();
  p.positionByte = engineReady_ ? engine_.positionByte() : positionByte_;
  p.chapterMs = chapterLengthMs();
  p.speedIndex = speedIndex_;
  p.finished = state() == EngineState::Finished;
  upsertProgress(all, p);
  saveAllProgress(all);
  lastSaveMs_ = millis();
}

void Session::play() {
  if (!open_) return;
  ensureEngine();
  timerStopped_ = false;
  finished_ = false;
  engine_.play();
  if (timed(sleepTimer_)) sleepDeadlineMs_ = millis() + sleepTimerMinutes(sleepTimer_) * 60UL * 1000UL;
  bump();
}

void Session::pause() {
  if (engineReady_) engine_.pause();
  bump();
}

void Session::togglePlay() {
  if (keepsAwake()) {
    pause();
  } else {
    play();
  }
}

void Session::skip(const int seconds) {
  if (!open_) return;
  ensureEngine();
  const int64_t target = static_cast<int64_t>(engine_.positionMs()) + static_cast<int64_t>(seconds) * 1000;
  const uint16_t current = engine_.chapter();
  const uint32_t length = engine_.chapterLengthMs();
  if (target < 0) {
    // Back past the start of a chapter: into the end of the one before.
    if (current > 0) {
      const uint16_t prev = static_cast<uint16_t>(current - 1);
      const int64_t into = static_cast<int64_t>(probeMp3LengthMs(folderPath_ + "/" + files_[prev])) + target;
      engine_.seekTo(prev, into > 0 ? static_cast<uint32_t>(into) : 0);
    } else {
      engine_.seekTo(0, 0);
    }
  } else if (length > 0 && target >= length) {
    if (static_cast<size_t>(current) + 1 < files_.size()) {
      engine_.seekTo(static_cast<uint16_t>(current + 1), static_cast<uint32_t>(target - length));
    } else {
      engine_.seekTo(current, length);  // clamped to a second before the end
    }
  } else {
    engine_.seekTo(current, static_cast<uint32_t>(target));
  }
  bump();
}

void Session::changeChapter(const int delta) {
  if (!open_) return;
  ensureEngine();
  // Chapters inside the file (ID3 CHAP) first; past its first or last one, the file before or after.
  const int mark = id3ChapterStep(marks(engine_.chapter()), engine_.positionMs(), delta, RESTART_CHAPTER_MS);
  if (mark >= 0) {
    engine_.seekTo(engine_.chapter(), marks_[static_cast<size_t>(mark)].startMs);
    bump();
    return;
  }
  const int count = static_cast<int>(files_.size());
  int target = static_cast<int>(engine_.chapter()) + delta;
  if (delta < 0 && engine_.positionMs() > RESTART_CHAPTER_MS) target = engine_.chapter();
  target = std::max(0, std::min(count - 1, target));
  engine_.seekTo(static_cast<uint16_t>(target), 0);
  bump();
}

void Session::cycleSpeed() {
  speedIndex_ = static_cast<uint8_t>((speedIndex_ + 1) % SPEED_COUNT);
  if (engineReady_) engine_.setSpeed(speedAt(speedIndex_));
  bump();
}

void Session::cycleSleepTimer() {
  sleepTimer_ = static_cast<SleepTimer>((static_cast<uint8_t>(sleepTimer_) + 1) % SLEEP_TIMER_COUNT);
  if (engineReady_) engine_.setStopAtChapterEnd(sleepTimer_ == SleepTimer::EndOfChapter);
  sleepDeadlineMs_ = millis() + sleepTimerMinutes(sleepTimer_) * 60UL * 1000UL;
  timerStopped_ = false;
  bump();
}

void Session::stepVolume(const int steps) {
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  plusaudio::stepVolume(steps);
#else
  // No speaker here: the setting alone, so the screen can be tried.
  SETTINGS.plusSpeakerVolume =
      static_cast<uint8_t>(std::max(0, std::min(100, static_cast<int>(SETTINGS.plusSpeakerVolume) + steps * 10)));
#endif
  bump();
}

void Session::tick() {
  if (!open_ || !engineReady_) return;
  engine_.tick();
  const bool isPlaying = playing();

  // Reading stats follow the sound, not the screen.
  if (isPlaying && !credit_.running()) credit_.start();
  if (!isPlaying && credit_.running()) credit_.stop();
  credit_.tick();

  if (engine_.takeChapterStop()) {
    // The sleep timer's "end of chapter".
    sleepTimer_ = SleepTimer::Off;
    engine_.setStopAtChapterEnd(false);
    timerStopped_ = true;
    bump();
  }
  if (isPlaying && timed(sleepTimer_) && static_cast<long>(millis() - sleepDeadlineMs_) >= 0) {
    engine_.pause();
    sleepTimer_ = SleepTimer::Off;
    timerStopped_ = true;
    bump();
  }

  // Saves: a pause or an end, a new chapter, and every 30 s while playing.
  const uint16_t current = engine_.chapter();
  if ((wasPlaying_ && !isPlaying) || current != savedChapter_ ||
      (isPlaying && millis() - lastSaveMs_ >= SAVE_EVERY_MS)) {
    saveProgress();
    if (current != savedChapter_) bump();
    savedChapter_ = current;
  }
  wasPlaying_ = isPlaying;
  if (engine_.state() != seenState_) {
    seenState_ = engine_.state();
    bump();
  }

  // Paused for a while: give the speaker and the task back (play() starts them again).
  if (keepsAwake()) {
    pausedSinceMs_ = 0;
  } else if (pausedSinceMs_ == 0) {
    pausedSinceMs_ = millis();
  } else if (millis() - pausedSinceMs_ >= RELEASE_AFTER_PAUSE_MS) {
    releaseEngine();
  }
}

void Session::releaseSpeaker() {
  if (engineReady_) LOG_INF("ABK", "Speaker wanted elsewhere: pausing the audiobook");
  releaseEngine();
}

void Session::stopForSleep() { releaseEngine(); }

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
