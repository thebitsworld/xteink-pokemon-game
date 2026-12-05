#include "AudiobookPlayerActivity.h"

#if CROSSINK_AUDIOBOOK

#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <I18n.h>
#include <InkUi.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/audiobook/AudiobookLibrary.h"
#include "activities/audiobook/AudiobookPower.h"
#include "components/InkTheme.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "platform/PlusAudio.h"
#include "platform/PlusHeadset.h"

namespace {
// The one player on screen, for the main loop's questions (AudiobookPower.h).
AudiobookPlayerActivity* s_player = nullptr;

constexpr unsigned long SAVE_EVERY_MS = 30 * 1000;
// The time on screen moves at most this often (a partial refresh each time).
constexpr unsigned long REDRAW_EVERY_MS = 5 * 1000;
constexpr int SKIP_SECONDS = 30;
// "Previous chapter" this far into a chapter goes back to its start first.
constexpr uint32_t RESTART_CHAPTER_MS = 5 * 1000;

bool contains(const Rect& r, const int x, const int y) {
  return r.width > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}
}  // namespace

namespace audiobook {
bool keepsAwake() { return s_player && s_player->keepsAwake(); }
bool screenLocked() { return s_player && s_player->isLocked(); }
bool claimPowerPress(const CrossPointSettings::SHORT_PWRBTN action) {
  return s_player && s_player->claimPower(action);
}
}  // namespace audiobook

AudiobookPlayerActivity::AudiobookPlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                 std::string folder, std::string folderPath)
    : Activity("AudiobookPlayer", renderer, mappedInput),
      folder(std::move(folder)),
      folderPath(std::move(folderPath)) {}

AudiobookPlayerActivity::~AudiobookPlayerActivity() {
  if (s_player == this) s_player = nullptr;
}

void AudiobookPlayerActivity::onEnter() {
  Activity::onEnter();
  chapterNames = audiobook::chapterFiles(folderPath);
  std::vector<std::string> paths;
  paths.reserve(chapterNames.size());
  for (const auto& name : chapterNames) paths.push_back(folderPath + "/" + name);

  uint16_t chapter = 0;
  uint32_t positionMs = 0;
  uint64_t positionByte = 0;
  const auto progress = audiobook::loadAllProgress();
  if (const auto* saved = audiobook::findProgress(progress, folder)) {
    speedIndex = saved->speedIndex < audiobook::SPEED_COUNT ? saved->speedIndex : audiobook::NORMAL_SPEED_INDEX;
    if (!saved->finished && saved->chapter < chapterNames.size()) {
      chapter = saved->chapter;
      positionMs = saved->positionMs;
      // The saved frame is only valid for the same file: a changed chapter count may have shifted the names.
      positionByte = saved->chapterCount == chapterNames.size() ? saved->positionByte : 0;
    }
  }
  engine.setSpeed(audiobook::speedAt(speedIndex));
  engine.begin(std::move(paths), chapter, positionMs, positionByte);
  credit.begin();
  savedChapter = chapter;
  s_player = this;
  lastSaveMs = millis();
  LOG_INF("ABK", "Open \"%s\": %u chapters, at %u %lu ms", folder.c_str(),
          static_cast<unsigned>(chapterNames.size()), static_cast<unsigned>(chapter),
          static_cast<unsigned long>(positionMs));
  requestUpdate();
}

void AudiobookPlayerActivity::onExit() {
  if (locked) setLocked(false);
  engine.pause();
  credit.end(bookPercent());
  saveProgress();
  engine.end();
  if (s_player == this) s_player = nullptr;
  Activity::onExit();
}

bool AudiobookPlayerActivity::keepsAwake() const {
  const auto state = engine.state();
  return state == audiobook::EngineState::Playing || state == audiobook::EngineState::Starting;
}

bool AudiobookPlayerActivity::claimPower(const CrossPointSettings::SHORT_PWRBTN action) {
  if (locked) {
    powerPending = true;  // any Power press leaves the lock screen
    return true;
  }
  const bool sleepAction =
      action == CrossPointSettings::SHORT_PWRBTN::SLEEP || action == CrossPointSettings::SHORT_PWRBTN::SLEEP_ONLY;
  if (sleepAction && keepsAwake()) {
    powerPending = true;
    return true;
  }
  return false;  // paused: Power sleeps as usual (the place was saved on pause)
}

uint8_t AudiobookPlayerActivity::bookPercent() const {
  audiobook::BookProgress p;
  p.chapter = engine.chapter();
  p.chapterCount = static_cast<uint16_t>(chapterNames.size());
  p.positionMs = engine.positionMs();
  p.chapterMs = engine.chapterLengthMs();
  p.finished = engine.state() == audiobook::EngineState::Finished;
  return static_cast<uint8_t>(audiobook::bookPercent(p));
}

void AudiobookPlayerActivity::saveProgress() {
  if (chapterNames.empty()) return;
  auto all = audiobook::loadAllProgress();
  audiobook::BookProgress p;
  p.folder = folder;
  p.chapter = engine.chapter();
  p.chapterCount = static_cast<uint16_t>(chapterNames.size());
  p.positionMs = engine.positionMs();
  p.positionByte = engine.positionByte();
  p.chapterMs = engine.chapterLengthMs();
  p.speedIndex = speedIndex;
  p.finished = engine.state() == audiobook::EngineState::Finished;
  audiobook::upsertProgress(all, p);
  audiobook::saveAllProgress(all);
  lastSaveMs = millis();
}

std::string AudiobookPlayerActivity::chapterName(const uint16_t index) const {
  return index < chapterNames.size() ? audiobook::chapterTitle(chapterNames[index]) : std::string();
}

void AudiobookPlayerActivity::togglePlay() {
  timerStopped = false;
  if (keepsAwake()) {
    engine.pause();
  } else {
    engine.play();
    if (sleepTimer != audiobook::SleepTimer::Off && sleepTimer != audiobook::SleepTimer::EndOfChapter) {
      sleepDeadlineMs = millis() + audiobook::sleepTimerMinutes(sleepTimer) * 60UL * 1000UL;
    }
  }
}

void AudiobookPlayerActivity::skip(const int seconds) {
  const int64_t target = static_cast<int64_t>(engine.positionMs()) + static_cast<int64_t>(seconds) * 1000;
  if (target < 0) {
    // Back past the start of a chapter: into the end of the one before.
    if (engine.chapter() > 0) {
      const uint16_t prev = static_cast<uint16_t>(engine.chapter() - 1);
      std::string path = folderPath + "/" + chapterNames[prev];
      const uint32_t length = audiobook::probeMp3LengthMs(path);
      const int64_t into = static_cast<int64_t>(length) + target;
      engine.seekTo(prev, into > 0 ? static_cast<uint32_t>(into) : 0);
    } else {
      engine.seekTo(0, 0);
    }
  } else if (engine.chapterLengthMs() > 0 && target >= engine.chapterLengthMs()) {
    if (static_cast<size_t>(engine.chapter()) + 1 < chapterNames.size()) {
      engine.seekTo(static_cast<uint16_t>(engine.chapter() + 1),
                    static_cast<uint32_t>(target - engine.chapterLengthMs()));
    } else {
      engine.seekTo(engine.chapter(), engine.chapterLengthMs());  // clamped to a second before the end
    }
  } else {
    engine.seekTo(engine.chapter(), static_cast<uint32_t>(target));
  }
  requestUpdate();
}

void AudiobookPlayerActivity::changeChapter(const int delta) {
  const int count = static_cast<int>(chapterNames.size());
  if (count == 0) return;
  int target = static_cast<int>(engine.chapter()) + delta;
  if (delta < 0 && engine.positionMs() > RESTART_CHAPTER_MS) target = engine.chapter();
  target = std::max(0, std::min(count - 1, target));
  engine.seekTo(static_cast<uint16_t>(target), 0);
  saveProgress();
  requestUpdate();
}

void AudiobookPlayerActivity::cycleSpeed() {
  speedIndex = static_cast<uint8_t>((speedIndex + 1) % audiobook::SPEED_COUNT);
  engine.setSpeed(audiobook::speedAt(speedIndex));
  requestUpdate();
}

void AudiobookPlayerActivity::cycleSleepTimer() {
  sleepTimer = static_cast<audiobook::SleepTimer>((static_cast<uint8_t>(sleepTimer) + 1) % audiobook::SLEEP_TIMER_COUNT);
  engine.setStopAtChapterEnd(sleepTimer == audiobook::SleepTimer::EndOfChapter);
  sleepDeadlineMs = millis() + audiobook::sleepTimerMinutes(sleepTimer) * 60UL * 1000UL;
  timerStopped = false;
  requestUpdate();
}

void AudiobookPlayerActivity::stepVolume(const int steps) {
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  plusaudio::stepVolume(steps);
#else
  // No speaker here: the setting alone, so the screen can be tried.
  SETTINGS.plusSpeakerVolume = static_cast<uint8_t>(std::max(0, std::min(100, SETTINGS.plusSpeakerVolume + steps * 10)));
#endif
  requestUpdate();
}

void AudiobookPlayerActivity::activate(const int control) {
  switch (control) {
    case PrevChapter:
      changeChapter(-1);
      break;
    case Back30:
      skip(-SKIP_SECONDS);
      break;
    case PlayPause:
      togglePlay();
      requestUpdate();
      break;
    case Forward30:
      skip(SKIP_SECONDS);
      break;
    case NextChapter:
      changeChapter(1);
      break;
    case Speed:
      cycleSpeed();
      break;
    case Sleep:
      cycleSleepTimer();
      break;
    default:
      break;
  }
}

void AudiobookPlayerActivity::setLocked(const bool lock) {
  if (lock == locked) return;
  locked = lock;
  if (lock) {
    // The light goes off with the screen "off"; it comes back with the player.
    lockLightWasOn = Frontlight.isOn();
    if (lockLightWasOn) Frontlight.setOn(false);
  } else if (lockLightWasOn) {
    Frontlight.setOn(true);
    lockLightWasOn = false;
  }
  drawnSecond = UINT32_MAX;
  requestUpdate();
}

void AudiobookPlayerActivity::loop() {
  engine.tick();
  const auto state = engine.state();
  const bool playing = state == audiobook::EngineState::Playing;
  const uint8_t percent = bookPercent();

  // Reading credit follows the sound, not the screen.
  if (playing && !credit.running()) credit.start();
  if (!playing && credit.running()) credit.stop(percent);
  credit.tick(percent);

  if (engine.takeChapterStop()) {
    // The sleep timer's "end of chapter".
    sleepTimer = audiobook::SleepTimer::Off;
    engine.setStopAtChapterEnd(false);
    timerStopped = true;
  }
  if (playing && sleepDeadlineMs != 0 && sleepTimer != audiobook::SleepTimer::Off &&
      sleepTimer != audiobook::SleepTimer::EndOfChapter && static_cast<long>(millis() - sleepDeadlineMs) >= 0) {
    engine.pause();
    sleepTimer = audiobook::SleepTimer::Off;
    timerStopped = true;
  }

  // Saves: a pause or an end, a new chapter, and every 30 s while playing.
  const bool chapterChanged = engine.chapter() != savedChapter;
  if ((wasPlaying && !playing) || chapterChanged || (playing && millis() - lastSaveMs >= SAVE_EVERY_MS)) {
    saveProgress();
    savedChapter = engine.chapter();
  }
  wasPlaying = playing;

  // Power set to Sleep reaches claimPower() from the main loop; with no short action set (Power as Confirm), the
  // release arrives here.
  if (!powerPending && (locked || keepsAwake()) && mappedInput.wasReleased(MappedInputManager::Button::Power)) {
    powerPending = true;
  }
  if (powerPending) {
    powerPending = false;
    setLocked(!locked);
    return;
  }

  if (locked) {
    // Only Power acts (claimPower). The lock screen stays until Power, even after the sound stops: the usual idle
    // sleep follows from here.
    return;
  }

  // Redraw: state or chapter changes at once, the time every few seconds.
  const uint32_t second = engine.positionMs() / 1000;
  if (state != drawnState || engine.chapter() != drawnChapter ||
      (second != drawnSecond && millis() - lastDrawMs >= REDRAW_EVERY_MS)) {
    requestUpdate();
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }

  int x = 0, y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    for (int i = 0; i < CONTROL_COUNT; ++i) {
      if (contains(controls[i], x, y)) {
        focus = i;
        activate(i);
        return;
      }
    }
    if (contains(volumeDown, x, y)) stepVolume(-1);
    if (contains(volumeUp, x, y)) stepVolume(1);
    return;
  }

  // Buttons: the side keys are the volume keys; Left/Right (and the page keys) walk the controls.
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) stepVolume(1);
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) stepVolume(-1);
  if (mappedInput.wasPressed(MappedInputManager::Button::Right) ||
      mappedInput.wasPressed(MappedInputManager::Button::PageForward)) {
    focus = (focus + 1) % CONTROL_COUNT;
    requestUpdate();
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Left) ||
      mappedInput.wasPressed(MappedInputManager::Button::PageBack)) {
    focus = (focus + CONTROL_COUNT - 1) % CONTROL_COUNT;
    requestUpdate();
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activate(focus);
}

void AudiobookPlayerActivity::render(RenderLock&&) {
  if (locked) {
    renderLockScreen();
  } else {
    renderPlayer();
  }
}

void AudiobookPlayerActivity::renderLockScreen() {
  const ink::Theme& t = inkTheme(renderer);
  renderer.clearScreen();
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int x = t.margin;
  int y = renderer.getScreenHeight() / 4;
  ink::brandMark(renderer, renderer.getScreenWidth() / 2, y, ink::mm(t, 14.0f));
  y += ink::mm(t, 12.0f);
  y = ink::overline(renderer, t, x, y, tr(STR_ABK_NOW_PLAYING));
  y += t.gap;
  for (const auto& line : renderer.wrappedText(t.title.id, folder.c_str(), w, 3, t.title.style)) {
    ink::text(renderer, t.title, x, y, line.c_str());
    y += renderer.getLineHeight(t.title.id);
  }
  y += t.gap;
  for (const auto& line : renderer.wrappedText(t.body.id, chapterName(engine.chapter()).c_str(), w, 2)) {
    ink::text(renderer, t.body, x, y, line.c_str());
    y += renderer.getLineHeight(t.body.id);
  }
  char text[64];
  std::snprintf(text, sizeof(text), tr(STR_ABK_CHAPTER_OF), static_cast<unsigned>(engine.chapter() + 1),
                static_cast<unsigned>(chapterNames.size()));
  ink::text(renderer, t.secondary, x, y, text);
  y += renderer.getLineHeight(t.secondary.id) + 3 * t.gap;
  for (const auto& line : renderer.wrappedText(t.secondary.id, tr(STR_ABK_LOCK_HINT), w, 3)) {
    ink::text(renderer, t.secondary, x, y, line.c_str());
    y += renderer.getLineHeight(t.secondary.id);
  }
  // Drawn once; a clean refresh, since nothing replaces it until Power.
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  drawnState = engine.state();
  drawnChapter = engine.chapter();
}

void AudiobookPlayerActivity::renderPlayer() {
  const ink::Theme& t = inkTheme(renderer);
  renderer.clearScreen();
  header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, folder.c_str(), false);
  } else {
    GUI.drawHeader(renderer, header, folder.c_str());
  }
  const bool buttons = !mappedInput.hasTouch();
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  int y = header.y + header.height + t.gap;
  const auto state = engine.state();
  const bool playing = state == audiobook::EngineState::Playing || state == audiobook::EngineState::Starting;
  const uint16_t chapter = engine.chapter();
  char text[96];

  // --- chapter
  std::snprintf(text, sizeof(text), tr(STR_ABK_CHAPTER_OF), static_cast<unsigned>(chapter + 1),
                static_cast<unsigned>(chapterNames.size()));
  y = ink::overline(renderer, t, x, y, text);
  const int titleH = renderer.getLineHeight(t.cardTitle.id);
  int lines = 0;
  for (const auto& line : renderer.wrappedText(t.cardTitle.id, chapterName(chapter).c_str(), w, 2, t.cardTitle.style)) {
    ink::text(renderer, t.cardTitle, x, y, line.c_str());
    y += titleH;
    ++lines;
  }
  y += (2 - lines) * titleH + t.gap;  // the controls stay put whatever the title's length

  // --- where in the chapter
  const uint32_t position = engine.positionMs();
  const uint32_t length = engine.chapterLengthMs();
  const int barH = std::max(4, ink::mm(t, 1.5f));
  const int permille = length > 0 ? static_cast<int>(std::min<uint64_t>(1000, uint64_t(position) * 1000 / length)) : 0;
  ink::progressBar(renderer, t, x, y, w, barH, permille);
  y += barH + t.pad;
  audiobook::formatClock(position, text, sizeof(text));
  ink::text(renderer, t.secondary, x, y, text);
  if (length > 0) {
    audiobook::formatClock(length, text, sizeof(text));
    ink::text(renderer, t.secondary, x + w - ink::textWidth(renderer, t.secondary, text), y, text);
  }
  y += renderer.getLineHeight(t.secondary.id) + 2 * t.gap;

  // --- transport: |◀  -30  ▶/❚❚  +30  ▶|
  const int gap = t.gap / 2;
  const int btnW = (w - 4 * gap) / 5;
  const int btnH = ink::mm(t, 12.0f);
  const int icon = std::min(btnW, btnH) * 2 / 5;
  for (int i = PrevChapter; i <= NextChapter; ++i) {
    const Rect r{x + i * (btnW + gap), y, btnW, btnH};
    controls[i] = r;
    const bool focused = buttons && focus == i;
    const bool filled = i == PlayPause || focused;
    if (filled) {
      renderer.fillRoundedRect(r.x, r.y, r.width, r.height, t.radius, Color::Black);
      if (i == PlayPause && focused) {
        // The main button keeps its look; a ring shows the focus.
        renderer.drawRoundedRect(r.x - t.focusGap - t.focus, r.y - t.focusGap - t.focus,
                                 r.width + 2 * (t.focusGap + t.focus), r.height + 2 * (t.focusGap + t.focus), t.focus,
                                 t.radius + t.focusGap, true);
      }
    } else {
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, t.border, t.radius, true);
    }
    const bool fg = !filled;
    const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
    const int bar = std::max(3, icon / 5);
    switch (i) {
      case PrevChapter:
        renderer.fillRect(cx - icon / 2, cy - icon / 2, bar, icon, fg);
        ink::triangle(renderer, cx + bar / 2, cy, icon, false, fg);
        break;
      case NextChapter:
        ink::triangle(renderer, cx - bar / 2, cy, icon, true, fg);
        renderer.fillRect(cx + icon / 2 - bar, cy - icon / 2, bar, icon, fg);
        break;
      case PlayPause:
        if (playing) {
          renderer.fillRect(cx - icon / 2, cy - icon / 2, icon / 3, icon, fg);
          renderer.fillRect(cx + icon / 2 - icon / 3, cy - icon / 2, icon / 3, icon, fg);
        } else {
          ink::triangle(renderer, cx + icon / 8, cy, icon * 5 / 4, true, fg);
        }
        break;
      default:
        ink::textCentred(renderer, t.body, r.x, r.width, cy, i == Back30 ? "-30s" : "+30s", fg);
        break;
    }
  }
  y += btnH + 2 * t.gap;

  // --- speed, sleep timer, volume, output
  audiobook::formatSpeed(speedIndex, text, sizeof(text));
  ink::RowStyle style;
  style.selected = buttons && focus == Speed;
  ink::row(renderer, t, x, y, w, tr(STR_ABK_SPEED), text, style);
  controls[Speed] = Rect{x, y, w, t.rowH};
  y += t.rowH;

  switch (sleepTimer) {
    case audiobook::SleepTimer::Off:
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_OFF));
      break;
    case audiobook::SleepTimer::EndOfChapter:
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_END_OF_CHAPTER));
      break;
    default:
      if (playing && sleepDeadlineMs != 0) {
        const long left = static_cast<long>(sleepDeadlineMs - millis());
        const unsigned minutes = left > 0 ? static_cast<unsigned>((left + 59999) / 60000) : 0;
        std::snprintf(text, sizeof(text), tr(STR_ABK_MINUTES_LEFT), minutes);
      } else {
        std::snprintf(text, sizeof(text), tr(STR_ABK_MINUTES),
                      static_cast<unsigned>(audiobook::sleepTimerMinutes(sleepTimer)));
      }
      break;
  }
  style.selected = buttons && focus == Sleep;
  ink::row(renderer, t, x, y, w, tr(STR_ABK_SLEEP_TIMER), text, style);
  controls[Sleep] = Rect{x, y, w, t.rowH};
  y += t.rowH;

  // Volume: [−] [+] at the right (touch); the side keys too.
  const int box = t.rowH * 3 / 4;
  std::snprintf(text, sizeof(text), "%d%%", static_cast<int>(SETTINGS.plusSpeakerVolume));
  style = ink::RowStyle{};
  style.reserve = 2 * box + t.gap;
  ink::row(renderer, t, x, y, w, tr(STR_VOLUME), text, style);
  volumeUp = Rect{x + w - box, y + (t.rowH - box) / 2, box, box};
  volumeDown = Rect{volumeUp.x - t.gap - box, volumeUp.y, box, box};
  for (const Rect* r : {&volumeDown, &volumeUp}) {
    renderer.drawRoundedRect(r->x, r->y, r->width, r->height, t.border, t.radius, true);
    const int cx = r->x + r->width / 2, cy = r->y + r->height / 2, half = box / 4;
    renderer.fillRect(cx - half, cy - t.border / 2, 2 * half, std::max(2, t.border), true);
    if (r == &volumeUp) renderer.fillRect(cx - t.border / 2, cy - half, std::max(2, t.border), 2 * half, true);
  }
  y += t.rowH;

  if (plus_headset::connected()) {
    const plus_headset::Device device = plus_headset::current();
    std::snprintf(text, sizeof(text), "%s", device.name[0] ? device.name : device.address);
  } else {
    std::snprintf(text, sizeof(text), "%s", tr(STR_HS_SPEAKER));
  }
  style = ink::RowStyle{};
  ink::row(renderer, t, x, y, w, tr(STR_HS_OUTPUT), text, style);
  y += t.rowH + t.gap;

  // --- what is happening
  const char* status = nullptr;
  if (state == audiobook::EngineState::Error) {
    switch (engine.error()) {
      case audiobook::EngineError::Busy:
        status = tr(STR_ABK_ERR_BUSY);
        break;
      case audiobook::EngineError::File:
        status = tr(STR_ABK_ERR_FILE);
        break;
      case audiobook::EngineError::Memory:
        status = tr(STR_ABK_ERR_MEMORY);
        break;
      default:
        status = tr(STR_ABK_ERR_OUTPUT);
        break;
    }
  } else if (state == audiobook::EngineState::Starting) {
    status = tr(STR_ABK_STARTING);
  } else if (state == audiobook::EngineState::Finished) {
    status = tr(STR_ABK_FINISHED);
  } else if (timerStopped) {
    status = tr(STR_ABK_TIMER_STOPPED);
  } else {
    status = playing ? tr(STR_ABK_PLAYING) : tr(STR_ABK_PAUSED);
  }
  for (const auto& line : renderer.wrappedText(t.secondary.id, status, w, 3)) {
    ink::text(renderer, t.secondary, x, y, line.c_str());
    y += renderer.getLineHeight(t.secondary.id);
  }

  const char* confirm = focus == PlayPause ? (playing ? tr(STR_ABK_PAUSE) : tr(STR_ABK_PLAY)) : tr(STR_SELECT);
  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), confirm, tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();

  lastDrawMs = millis();
  drawnSecond = position / 1000;
  drawnState = state;
  drawnChapter = chapter;
}

#endif  // CROSSINK_AUDIOBOOK
