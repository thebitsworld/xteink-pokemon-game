#include "AudiobookPlayerActivity.h"

#if CROSSINK_AUDIOBOOK

#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <I18n.h>
#include <InkUi.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/audiobook/AudiobookLibrary.h"
#include "activities/audiobook/AudiobookPower.h"
#include "activities/audiobook/AudiobookSession.h"
#include "components/InkTheme.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "activities/settings/PlusHeadsetActivity.h"
#include "platform/PlusHeadset.h"
#include "platform/PlusUsbAudio.h"

extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;

namespace {
// The time on screen moves at most this often (a partial refresh each time).
constexpr unsigned long REDRAW_EVERY_MS = 5 * 1000;
constexpr int SKIP_SECONDS = 30;
constexpr const char* LOCK_NAME = "AudiobookLock";

std::atomic<bool> s_closeLock{false};

bool contains(const Rect& r, const int x, const int y) {
  return r.width > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

// The cover's side on the player and the lock screen.
int coverSide(const ink::Theme& t) { return ink::mm(t, 19.0f); }

// A placeholder where a book has no cover: a frame with the firmware's mark.
void drawNoCover(const GfxRenderer& r, const ink::Theme& t, const int x, const int y, const int side) {
  r.drawRoundedRect(x, y, side, side, t.border, t.radius, true);
  ink::brandMark(r, x + side / 2, y + side / 2, side / 2);
}
}  // namespace

// ============================================================================ AudiobookPower.h
namespace audiobook {
bool keepsAwake() { return session().keepsAwake(); }

bool screenLocked() { return activityManager.isCurrentActivityNamed(LOCK_NAME); }

bool claimPowerPress(const CrossPointSettings::SHORT_PWRBTN action) {
  if (screenLocked()) {
    AudiobookLockActivity::requestClose();  // any Power press leaves the lock screen
    return true;
  }
  const bool sleepAction = action == CrossPointSettings::SHORT_PWRBTN::SLEEP ||
                           action == CrossPointSettings::SHORT_PWRBTN::SLEEP_ONLY ||
                           action == CrossPointSettings::SHORT_PWRBTN::IGNORE;
  if (!sleepAction || !keepsAwake()) return false;  // paused: Power sleeps as usual (the place is saved)
  auto lock = makeUniqueNoThrow<AudiobookLockActivity>(renderer, mappedInputManager);
  if (!lock) return false;
  activityManager.pushActivity(std::move(lock));
  return true;
}

void tickSession() { session().tick(); }
void releaseSpeaker() { session().releaseSpeaker(); }
void stopForSleep() { session().stopForSleep(); }
}  // namespace audiobook

// ============================================================================ the player
AudiobookPlayerActivity::AudiobookPlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("AudiobookPlayer", renderer, mappedInput) {}

void AudiobookPlayerActivity::onEnter() {
  Activity::onEnter();
  coverTried = false;
  refreshChapterName();
  requestUpdate();
}

void AudiobookPlayerActivity::refreshChapterName() {
  auto& book = audiobook::session();
  const uint16_t chapter = book.chapter();
  const uint32_t ms = book.positionMs();
  const int mark = book.markAt(chapter, ms);
  if (chapter == chapterNameFor && mark == chapterMarkFor) return;
  chapterName = book.chapterTitleAt(chapter, ms);
  chapterNameFor = chapter;
  chapterMarkFor = mark;
  requestUpdate();
}

void AudiobookPlayerActivity::activate(const int control) {
  auto& book = audiobook::session();
  switch (control) {
    case PrevChapter:
      book.changeChapter(-1);
      break;
    case Back30:
      book.skip(-SKIP_SECONDS);
      break;
    case PlayPause:
      book.togglePlay();
      break;
    case Forward30:
      book.skip(SKIP_SECONDS);
      break;
    case NextChapter:
      book.changeChapter(1);
      break;
    case Speed:
      book.cycleSpeed();
      break;
    case Sleep:
      book.cycleSleepTimer();
      break;
    case Output:
      // Settings > System > Device > Sound output, over the player: the same screen and switching code. The engine
      // follows plusaudio's route, so the book keeps playing while the output changes.
      startActivityForResult(std::make_unique<PlusHeadsetActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) { requestUpdate(); });
      return;
    default:
      break;
  }
  requestUpdate();
}

void AudiobookPlayerActivity::loop() {
  auto& book = audiobook::session();
  if (!book.isOpen()) {
    finish();
    return;
  }
  refreshChapterName();

  // The cover is made once per book and size, after the first draw (about a second for a JPEG).
  if (!coverTried && lastDrawMs != 0) {
    coverTried = true;
    const ink::Theme& t = inkTheme(renderer);
    std::string path;
    if (audiobook::coverThumb(book.folderPath(), book.firstChapterPath(), coverSide(t), coverSide(t), true, path)) {
      coverPath = path;
      requestUpdate();
    }
  }

  // Redraw: state, chapter or settings at once, the time every few seconds.
  const uint32_t second = book.positionMs() / 1000;
  if (book.revision() != drawnRevision || plus_headset::generation() != drawnHeadsetGeneration ||
      plus_usb_audio::generation() != drawnUsbGeneration ||
      (second != drawnSecond && millis() - lastDrawMs >= REDRAW_EVERY_MS)) {
    requestUpdate();
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();  // the book plays on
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
    if (contains(volumeDown, x, y)) book.stepVolume(-1);
    if (contains(volumeUp, x, y)) book.stepVolume(1);
    return;
  }

  // Buttons: the side keys are the volume keys; Left/Right (and the page keys) walk the controls.
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) book.stepVolume(1);
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) book.stepVolume(-1);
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
  auto& book = audiobook::session();
  const ink::Theme& t = inkTheme(renderer);
  const uint32_t revision = book.revision();
  renderer.clearScreen();
  header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, tr(STR_AUDIOBOOKS), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_AUDIOBOOKS));
  }
  const bool buttons = !mappedInput.hasTouch();
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  int y = header.y + header.height + t.gap;
  const auto state = book.state();
  const bool playing = state == audiobook::EngineState::Playing || state == audiobook::EngineState::Starting;
  const uint16_t chapter = book.chapter();
  char text[96];

  // --- the cover, and beside it the book and the chapter
  const int side = coverSide(t);
  if (coverPath.empty() || !audiobook::drawCoverThumb(renderer, coverPath, x, y, side, side)) {
    drawNoCover(renderer, t, x, y, side);
  }
  const int tx = x + side + t.gap;
  const int tw = w - side - t.gap;
  int ty = y;
  for (const auto& line : renderer.wrappedText(t.cardTitle.id, book.title().c_str(), tw, 2, t.cardTitle.style)) {
    ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
    ty += renderer.getLineHeight(t.cardTitle.id);
  }
  if (!book.author().empty()) {
    ink::textFit(renderer, t.secondary, tx, ty, book.author().c_str(), tw);
    ty += renderer.getLineHeight(t.secondary.id);
  }
  ty += t.pad;
  std::snprintf(text, sizeof(text), tr(STR_ABK_CHAPTER_OF), static_cast<unsigned>(chapter + 1),
                static_cast<unsigned>(book.chapterCount()));
  ty = ink::overline(renderer, t, tx, ty, text);
  const std::string name = chapterNameFor == chapter ? chapterName : std::string();
  for (const auto& line : renderer.wrappedText(t.body.id, name.c_str(), tw, 1)) {
    ink::text(renderer, t.body, tx, ty, line.c_str());
    ty += renderer.getLineHeight(t.body.id);
  }
  y = std::max(y + side, ty) + t.gap;

  // --- where in the chapter
  const uint32_t position = book.positionMs();
  const uint32_t length = book.chapterLengthMs();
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
  y += renderer.getLineHeight(t.secondary.id) + t.gap;

  // --- transport: |<  -30  play/pause  +30  >|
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
  y += btnH + t.gap;

  // --- speed, sleep timer, volume, output
  audiobook::formatSpeed(book.speedIndex(), text, sizeof(text));
  ink::RowStyle style;
  style.selected = buttons && focus == Speed;
  ink::row(renderer, t, x, y, w, tr(STR_ABK_SPEED), text, style);
  controls[Speed] = Rect{x, y, w, t.rowH};
  y += t.rowH;

  switch (book.sleepTimer()) {
    case audiobook::SleepTimer::Off:
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_OFF));
      break;
    case audiobook::SleepTimer::EndOfChapter:
      std::snprintf(text, sizeof(text), "%s", tr(STR_ABK_END_OF_CHAPTER));
      break;
    default:
      std::snprintf(text, sizeof(text), playing ? tr(STR_ABK_MINUTES_LEFT) : tr(STR_ABK_MINUTES),
                    static_cast<unsigned>(book.sleepMinutesLeft()));
      break;
  }
  style.selected = buttons && focus == Sleep;
  ink::row(renderer, t, x, y, w, tr(STR_ABK_SLEEP_TIMER), text, style);
  controls[Sleep] = Rect{x, y, w, t.rowH};
  y += t.rowH;

  // Volume: [-] [+] at the right (touch); the side keys too.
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

  using UsbState = plus_usb_audio::State;
  const UsbState usbState = plus_usb_audio::available() ? plus_usb_audio::state() : UsbState::Off;
  if (usbState == UsbState::Playing) {
    const plus_usb_audio::Info info = plus_usb_audio::info();
    std::snprintf(text, sizeof(text), "%s", info.name[0] ? info.name : tr(STR_USBA_ROW));
  } else if (usbState == UsbState::Starting || usbState == UsbState::Waiting) {
    std::snprintf(text, sizeof(text), "%s", tr(STR_USBA_ROW));
  } else if (plus_headset::retryRound() > 0) {
    std::snprintf(text, sizeof(text), tr(STR_HS_RETRYING), plus_headset::retryRound(), plus_headset::maxRetryRounds());
  } else if (plus_headset::connected()) {
    const plus_headset::Device device = plus_headset::current();
    std::snprintf(text, sizeof(text), "%s", device.name[0] ? device.name : device.address);
  } else {
    std::snprintf(text, sizeof(text), "%s", tr(STR_HS_SPEAKER));
  }
  style = ink::RowStyle{};
  style.selected = buttons && focus == Output;
  style.chevron = true;
  ink::row(renderer, t, x, y, w, tr(STR_HS_OUTPUT), text, style);
  controls[Output] = Rect{x, y, w, t.rowH};
  y += t.rowH + t.gap;

  // --- what is happening
  const char* status = nullptr;
  if (state == audiobook::EngineState::Error) {
    switch (book.error()) {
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
  } else if (book.timerStopped()) {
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
  drawnRevision = revision;
  drawnHeadsetGeneration = plus_headset::generation();
  drawnUsbGeneration = plus_usb_audio::generation();
}

// ============================================================================ the lock screen
AudiobookLockActivity::AudiobookLockActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity(LOCK_NAME, renderer, mappedInput) {}

void AudiobookLockActivity::requestClose() { s_closeLock = true; }

void AudiobookLockActivity::onEnter() {
  Activity::onEnter();
  s_closeLock = false;
  auto& book = audiobook::session();
  chapterName = book.chapterTitleAt(book.chapter(), book.positionMs());
  const ink::Theme& t = inkTheme(renderer);
  std::string path;
  // Only a cover already made: the lock screen must come up at once.
  if (audiobook::coverThumb(book.folderPath(), book.firstChapterPath(), coverSide(t), coverSide(t), false, path)) {
    coverPath = path;
  }
  // The light goes off with the screen "off"; it comes back when the lock screen closes.
  lightWasOn = Frontlight.isOn();
  if (lightWasOn) Frontlight.setOn(false);
  requestUpdate();
}

void AudiobookLockActivity::onExit() {
  if (lightWasOn) Frontlight.setOn(true);
  lightWasOn = false;
  Activity::onExit();
}

void AudiobookLockActivity::loop() {
  // Only Power acts (audiobook::claimPowerPress). The lock screen stays after the sound stops: the usual idle sleep
  // follows from here.
  if (s_closeLock.exchange(false)) finish();
}

void AudiobookLockActivity::render(RenderLock&&) {
  auto& book = audiobook::session();
  const ink::Theme& t = inkTheme(renderer);
  renderer.clearScreen();
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int x = t.margin;
  const int side = coverSide(t);
  int y = renderer.getScreenHeight() / 6;
  const int cx = (renderer.getScreenWidth() - side) / 2;
  if (coverPath.empty() || !audiobook::drawCoverThumb(renderer, coverPath, cx, y, side, side)) {
    drawNoCover(renderer, t, cx, y, side);
  }
  y += side + 2 * t.gap;
  y = ink::overline(renderer, t, x, y, tr(STR_ABK_NOW_PLAYING));
  y += t.gap / 2;
  for (const auto& line : renderer.wrappedText(t.title.id, book.title().c_str(), w, 3, t.title.style)) {
    ink::text(renderer, t.title, x, y, line.c_str());
    y += renderer.getLineHeight(t.title.id);
  }
  if (!book.author().empty()) {
    ink::textFit(renderer, t.secondary, x, y, book.author().c_str(), w);
    y += renderer.getLineHeight(t.secondary.id);
  }
  y += t.gap;
  for (const auto& line : renderer.wrappedText(t.body.id, chapterName.c_str(), w, 2)) {
    ink::text(renderer, t.body, x, y, line.c_str());
    y += renderer.getLineHeight(t.body.id);
  }
  char text[64];
  std::snprintf(text, sizeof(text), tr(STR_ABK_CHAPTER_OF), static_cast<unsigned>(book.chapter() + 1),
                static_cast<unsigned>(book.chapterCount()));
  ink::text(renderer, t.secondary, x, y, text);
  y += renderer.getLineHeight(t.secondary.id) + 2 * t.gap;
  for (const auto& line : renderer.wrappedText(t.secondary.id, tr(STR_ABK_LOCK_HINT), w, 3)) {
    ink::text(renderer, t.secondary, x, y, line.c_str());
    y += renderer.getLineHeight(t.secondary.id);
  }
  // Drawn once; a clean refresh, since nothing replaces it until Power.
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}

#endif  // CROSSINK_AUDIOBOOK
