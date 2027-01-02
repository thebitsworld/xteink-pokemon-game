#include "RecordingPlayer.h"

#if CROSSINK_VOICE_RECORDER

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "audio/RecorderAudio.h"
#include "audio/SpeakerFeed.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"

namespace voicerec {
namespace {
constexpr size_t CHUNK_SAMPLES = 2048;
constexpr size_t QUEUE_TARGET = plusaudio::kRate * 2;  // rides over a card stall
constexpr unsigned long PAUSE_RELEASE_MS = 60 * 1000;
constexpr unsigned long END_WAIT_MS = 8000;  // choosing gives up within 3 s, opening within 4

uint32_t toBytes(const uint32_t ms) { return static_cast<uint32_t>(uint64_t(ms) * WAV_BYTES_PER_SECOND / 1000) & ~1u; }
uint32_t toMs(const uint32_t bytes) { return static_cast<uint32_t>(uint64_t(bytes) * 1000 / WAV_BYTES_PER_SECOND); }
}  // namespace

RecordingPlayer& RecordingPlayer::instance() {
  static RecordingPlayer player;
  return player;
}

uint32_t RecordingPlayer::positionMs() const { return toMs(heardBytes_.load()); }
uint32_t RecordingPlayer::lengthMs() const { return toMs(dataBytes_); }

void RecordingPlayer::fail(const PlayError error) {
  error_ = error;
  wantPlaying_ = false;
  state_ = PlayState::Error;
}

bool RecordingPlayer::load(const std::string& path) {
  stop();
  const WavInfo info = openRecording(path);
  path_ = path;
  dataOffset_ = info.dataOffset;
  dataBytes_ = info.playable ? info.dataBytes : 0;
  if (dataBytes_ > 0) return true;
  fail(PlayError::File);
  return false;
}

void RecordingPlayer::endTask() {
  quit_ = true;
  const unsigned long since = millis();
  while (alive_.load() && millis() - since < END_WAIT_MS) {
    plusaudio::cancelOpen();  // it may be waiting for the headphones, or be about to
    delay(10);
  }
  if (alive_.load()) LOG_ERR("REC", "The playback task did not stop");
}

void RecordingPlayer::stop() {
  wantPlaying_ = false;
  endTask();
  heardBytes_ = 0;
  seekBytes_ = UINT32_MAX;
  keepOutput_ = false;
  error_ = PlayError::None;
  state_ = PlayState::Stopped;
}

void RecordingPlayer::release() {
  pause();
  if (alive_.load()) endTask();  // a paused task still holds the speaker
}

void RecordingPlayer::play() {
  if (dataBytes_ == 0 || keepsAwake()) return;
  {
    std::lock_guard<std::mutex> lock(resume_);
    if (alive_.load() && !quit_.load()) {  // paused, the speaker still open (or opening)
      wantPlaying_ = true;
      state_ = PlayState::Starting;  // the task says Playing
      return;
    }
  }
  endTask();  // one that is just ending
  if (alive_.load() || !takeSpeaker()) {
    fail(PlayError::Busy);
    return;
  }
  error_ = PlayError::None;
  seekBytes_ = UINT32_MAX;  // the task starts at heardBytes_
  quit_ = false;
  alive_ = true;
  wantPlaying_ = true;
  state_ = PlayState::Starting;
  if (startAudioTask(taskEntry, "voice_play", this)) return;
  alive_ = false;
  fail(PlayError::Memory);
}

void RecordingPlayer::pause() {
  if (!keepsAwake()) return;
  wantPlaying_ = false;
  pausedSince_ = millis();
  state_ = PlayState::Paused;
}

void RecordingPlayer::seekTo(const uint32_t ms) {
  const uint32_t target = std::min(toBytes(ms), dataBytes_);
  heardBytes_ = target;
  if (alive_.load()) seekBytes_ = target;
}

void RecordingPlayer::tick() {
  // A paused recording gives the speaker back after a while; play() goes on from the same place.
  if (state_.load() == PlayState::Paused && alive_.load() && millis() - pausedSince_ >= PAUSE_RELEASE_MS) endTask();
}

// The state is told only once the speaker is closed and quit_ set, so a play() that sees it starts a new task.
void RecordingPlayer::taskEntry(void* self) {
  auto* player = static_cast<RecordingPlayer*>(self);
  PlayError error = PlayError::None;
  const End end = player->run(error);
  {
    std::lock_guard<std::mutex> lock(player->resume_);
    player->quit_ = true;
  }
  if (end == End::Failed) {
    player->fail(error);
  } else if (end == End::Finished) {
    player->wantPlaying_ = false;
    player->heardBytes_ = 0;  // the next play() starts over
    player->state_ = PlayState::Stopped;
  }
  player->alive_ = false;
  endAudioTask();
}

bool RecordingPlayer::leavePaused() {
  std::lock_guard<std::mutex> lock(resume_);
  if (wantPlaying_.load()) return false;
  quit_ = true;
  return true;
}

RecordingPlayer::End RecordingPlayer::run(PlayError& error) {
  auto chunk = makeUniqueNoThrow<int16_t[]>(CHUNK_SAMPLES);
  HalFile file;
  if (!chunk) {
    error = PlayError::Memory;
    return End::Failed;
  }
  if (!Storage.openFileForRead("REC", path_, file)) {
    error = PlayError::File;
    return End::Failed;
  }
  if (!plus_auto_output::openFromTask(!keepOutput_, quit_)) {
    if (quit_.load()) return End::Asked;
    error = PlayError::Output;
    return End::Failed;
  }
  const End end = feed(file, chunk.get());
  if (end != End::Paused) {  // else it is closed already, and may be somebody else's now
    plusaudio::playFlush();
    plusaudio::playFinish(100);
    plusaudio::close();
  }
  if (end == End::Failed) error = PlayError::File;
  LOG_INF("REC", "Playback closed at %lu ms", static_cast<unsigned long>(positionMs()));
  return end;
}

RecordingPlayer::End RecordingPlayer::feed(HalFile& file, int16_t* chunk) {
  uint32_t sent = heardBytes_.load();  // read from the file and queued so far
  bool queued = false;
  // Empties the queue; the next samples must not go in before the speaker's task has seen it.
  const auto flush = [&] {
    plusaudio::playFlush();
    for (int i = 0; i < 20 && plusaudio::playPending() > 0; ++i) delay(5);
    queued = false;
  };
  speaker::StallWatch stall;
  bool ok = file.seek(dataOffset_ + sent);
  while (ok && !quit_.load()) {
    const uint32_t pending = static_cast<uint32_t>(plusaudio::playPending()) * 2;
    if (!plusaudio::isOpen()) {
      // The output was changed or lost (PlusAudio's releaseForModeSwitch): paused at what was heard last.
      LOG_INF("REC", "The output closed under the recording: paused");
      keepOutput_ = true;
      pause();
      if (leavePaused()) return End::Paused;
      delay(20);
      continue;
    }
    if (stall.stalled(pending, millis())) {
      LOG_ERR("REC", "The output plays nothing any more");
      plusaudio::close();
      continue;
    }
    const uint32_t target = seekBytes_.exchange(UINT32_MAX);
    if (target != UINT32_MAX) {
      flush();
      sent = target;
      ok = file.seek(dataOffset_ + sent);
      continue;
    }
    if (!wantPlaying_.load()) {
      if (queued) {
        sent -= std::min(sent, pending);  // goes on with what was not heard
        flush();
        plusaudio::playFinish(50);  // the amplifier off
        ok = file.seek(dataOffset_ + sent);
        if (seekBytes_.load() == UINT32_MAX) heardBytes_ = sent;
      }
      delay(20);
      continue;
    }
    // Only from Starting: a pause meanwhile stays one.
    PlayState starting = PlayState::Starting;
    state_.compare_exchange_strong(starting, PlayState::Playing);
    if (seekBytes_.load() == UINT32_MAX) heardBytes_ = sent - std::min(sent, pending);
    if (sent >= dataBytes_ && pending == 0) {
      plusaudio::playFinish(200);
      return End::Finished;
    }
    if (sent >= dataBytes_ || pending >= QUEUE_TARGET * 2) {
      delay(20);
      continue;
    }
    const int bytes = file.read(chunk, std::min<uint32_t>(CHUNK_SAMPLES * 2, dataBytes_ - sent));
    ok = bytes >= 2;
    if (!ok) break;
    const size_t samples = static_cast<size_t>(bytes) / 2;
    const size_t done = speaker::writeAll(
        chunk, samples, [](const int16_t* pcm, const size_t n) { return plusaudio::write(pcm, n, 50); },
        plusaudio::isOpen,
        [this] { return !quit_.load() && wantPlaying_.load() && seekBytes_.load() == UINT32_MAX; });
    sent += static_cast<uint32_t>(done) * 2;
    queued = queued || done > 0;
    if (done < samples) ok = file.seek(dataOffset_ + sent);
  }
  return ok ? End::Asked : End::Failed;
}

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
