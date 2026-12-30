#include "VoiceRecorderActivity.h"

#if CROSSINK_VOICE_RECORDER

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <InkUi.h>
#include <Logging.h>
#include <Memory.h>
#include <WavFile.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/audiobook/AudiobookSession.h"
#include "activities/desk/DeskFonts.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "activities/recorder/RecorderPower.h"
#include "activities/settings/PlusHeadsetActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "audio/RecorderAudio.h"
#include "components/InkTheme.h"
#include "components/SoundOutputLabel.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "platform/PlusAudio.h"
#include "util/StringUtils.h"

using voicerec::Ended;
using voicerec::PlayError;
using voicerec::PlayState;
using voicerec::RecorderState;

namespace {
// The time on screen: each step is a partial refresh, so it moves every 5 s in the first minute (to see that it
// runs), then every 30 s; a tap on it draws it at once.
constexpr unsigned long REDRAW_FIRST_MS = 5 * 1000;
constexpr unsigned long REDRAW_LATER_MS = 30 * 1000;
constexpr unsigned long PLAY_REDRAW_MS = 5 * 1000;
constexpr unsigned long DOUBLE_TAP_MS = 800;
constexpr uint32_t SKIP_MS = 10 * 1000;
constexpr size_t MAX_ROWS = 1000;  // the newest
constexpr size_t MAX_NAME = 120;

constexpr uint16_t LOW_BATTERY_START = 5;  // percent: no recording starts below it
constexpr uint16_t LOW_BATTERY_STOP = 2;   // and a running one is saved
constexpr unsigned long BATTERY_EVERY_MS = 30 * 1000;

voicerec::VoiceRecorder& recorder() { return voicerec::VoiceRecorder::instance(); }
voicerec::RecordingPlayer& player() { return voicerec::RecordingPlayer::instance(); }

bool contains(const Rect& r, const int x, const int y) {
  return r.width > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

bool charging() {
#ifdef SIMULATOR
  return gpio.isUsbConnected();
#else
  return gpio.isUsbConnectedCached();
#endif
}

void disc(const GfxRenderer& r, const int cx, const int cy, const int size, const Color color) {
  r.fillRoundedRect(cx - size / 2, cy - size / 2, size, size, size / 2, color);
}
}  // namespace

// ============================================================================ RecorderPower.h
namespace voicerec {
bool recording() { return recorder().active(); }
bool keepsAwake() { return recorder().active() || player().keepsAwake(); }

bool stopByPower() {
  if (!recorder().active()) return false;
  recorder().stop();
  return true;
}

void tick() {
  player().tick();
  static unsigned long lastCheckMs = 0;
  if (recorder().state() != RecorderState::Recording || millis() - lastCheckMs < BATTERY_EVERY_MS) return;
  lastCheckMs = millis();
  if (powerManager.getBatteryPercentage() <= LOW_BATTERY_STOP && !charging()) recorder().stop(Ended::Battery);
}

void releaseSpeaker() { player().release(); }

void stopForSleep() {
  recorder().stopAndWait();
  player().stop();
}
}  // namespace voicerec

// ============================================================================ the screen
VoiceRecorderActivity::VoiceRecorderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("VoiceRecorder", renderer, mappedInput) {}

void VoiceRecorderActivity::onEnter() {
  Activity::onEnter();
  reload();
  readPage();
  requestUpdate();
}

void VoiceRecorderActivity::onExit() {
  recorder().stopAndWait();
  player().stop();
  Activity::onExit();
}

std::string VoiceRecorderActivity::pathOf(const Row& row) {
  return std::string(voicerec::RECORDINGS_DIR) + "/" + row.entry.name;
}

std::string VoiceRecorderActivity::titleOf(const Row& row) const {
  uint32_t number = 0;
  std::string title = voicerec::displayName(row.entry.name, number);
  if (number == 0) return title;
  char text[48];
  std::snprintf(text, sizeof(text), tr(STR_REC_NUMBER), static_cast<unsigned>(number));
  return text;
}

int VoiceRecorderActivity::perPage() const {
  const ink::Theme& t = inkTheme(renderer);
  const Rect head = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const int noticeH = 2 * renderer.getLineHeight(t.secondary.id) + t.gap / 2;
  const int room = renderer.getScreenHeight() - UITheme::getButtonHintsReserve(renderer) - head.y - head.height -
                   ink::mm(t, 12.0f) - 3 * t.gap - noticeH;
  return std::max(1, room / t.rowH);
}

int VoiceRecorderActivity::pageCount() const {
  return std::max(1, (static_cast<int>(rows.size()) + perPage() - 1) / perPage());
}

void VoiceRecorderActivity::setNotice(std::string text) {
  if (text.empty() && notice.empty()) return;  // only this task writes it: no wait for a page being drawn
  RenderLock lock(*this);
  notice = std::move(text);
}

void VoiceRecorderActivity::reload() {
  std::vector<Row> found;
  const auto keepNewest = [&found] {
    std::sort(found.begin(), found.end(),
              [](const Row& a, const Row& b) { return voicerec::recordingBefore(a.entry, b.entry); });
    if (found.size() > MAX_ROWS) found.erase(found.begin() + MAX_ROWS, found.end());
  };
  uint32_t highest = 0;
  HalFile dir = Storage.open(voicerec::RECORDINGS_DIR);
  if (dir && dir.isDirectory()) {
    char name[256];
    for (HalFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
      if (file.isDirectory()) continue;
      file.getName(name, sizeof(name));
      if (!voicerec::isWavName(name)) continue;
      uint32_t number = 0;
      voicerec::displayName(name, number);
      if (number > highest) {
        highest = number;
        highestNumbered = name;
      }
      Row row;
      row.entry.name = name;
      row.entry.modified = file.modificationTime();
      found.push_back(std::move(row));
      if (found.size() >= 2 * MAX_ROWS) keepNewest();
    }
  }
  keepNewest();
  RenderLock lock(*this);
  rows = std::move(found);
  page = std::min(page, pageCount() - 1);
}

void VoiceRecorderActivity::readPage() {
  if (recorder().active()) return;
  const size_t first = static_cast<size_t>(page * perPage());
  const size_t last = std::min(rows.size(), first + static_cast<size_t>(perPage()));
  for (size_t i = first; i < last; ++i) {
    if (rows[i].read) continue;
    const voicerec::WavInfo info = voicerec::openRecording(pathOf(rows[i]));
    RenderLock lock(*this);
    rows[i].read = true;
    rows[i].playable = info.playable;
    rows[i].ms = info.lengthMs();
  }
}

void VoiceRecorderActivity::showPage(const int next) {
  if (next < 0 || next >= pageCount() || next == page) return;
  {
    RenderLock lock(*this);
    page = next;
  }
  readPage();
  requestUpdate();
}

// ---------------------------------------------------------------------------- recording
void VoiceRecorderActivity::startRecording() {
  if (recordingEndedMs != 0 && millis() - recordingEndedMs < DOUBLE_TAP_MS) return;
  setNotice("");
  if (powerManager.getBatteryPercentage() < LOW_BATTERY_START && !charging()) {
    setNotice(tr(STR_REC_ERR_LOW));
    requestUpdate();
    return;
  }
  if (!voicerec::takeSpeaker()) {
    setNotice(tr(STR_REC_ERR_MIC));
    requestUpdate();
    return;
  }
  voicerec::LocalTime now;
  bool clock = false;
  ReadingStatsDateTime local;
  if (SETTINGS.clockDateHasBeenSynced && getCurrentLocalReadingStatsDateTime(local)) {
    now = {local.date.year, local.date.month, local.date.day, local.hour, local.minute};
    clock = true;
  }
  std::vector<std::string> names;
  names.reserve(rows.size() + 1);
  for (const Row& row : rows) names.push_back(row.entry.name);
  names.push_back(highestNumbered);
  std::string path;
  for (int tries = 0; tries < 20; ++tries) {  // one that is not listed may have the name
    names.push_back(voicerec::newRecordingName(clock ? &now : nullptr, names));
    path = std::string(voicerec::RECORDINGS_DIR) + "/" + names.back();
    if (!Storage.exists(path.c_str())) break;
  }
  recordingSinceMs = millis();
  if (!recorder().start(path)) setNotice(tr(STR_REC_ERR_MEMORY));
  requestUpdate();
}

// The task has ended: what became of the recording, and the list with it.
void VoiceRecorderActivity::finishRecording() {
  voicerec::Outcome outcome;
  if (!recorder().takeOutcome(outcome)) return;
  recordingEndedMs = millis();
  std::string text;
  switch (outcome.why) {
    case Ended::User:
      if (outcome.kept) text = tr(STR_REC_SAVED);
      break;
    case Ended::Limit:
      text = tr(STR_REC_ERR_LIMIT);
      break;
    case Ended::CardFull:
      text = tr(STR_REC_ERR_FULL);
      break;
    case Ended::Card:
      text = tr(STR_REC_ERR_CARD);
      break;
    case Ended::MicStart:
      text = tr(STR_REC_ERR_MIC);
      break;
    case Ended::MicLost:
      text = tr(STR_REC_ERR_MIC_LOST);
      break;
    case Ended::Memory:
      text = tr(STR_REC_ERR_MEMORY);
      break;
    case Ended::Battery:
      text = tr(STR_REC_ERR_BATTERY);
      break;
  }
  if (outcome.lostMs > 0) {
    char lost[96];
    std::snprintf(lost, sizeof(lost), tr(STR_REC_LOST), static_cast<unsigned>((outcome.lostMs + 999) / 1000));
    text += text.empty() ? "" : " ";
    text += lost;
  }
  page = 0;
  reload();
  readPage();
  setNotice(text);
  recordingEndedMs = millis();  // again: reading a large folder takes longer than the second tap of a double tap
  requestUpdate();
}

void VoiceRecorderActivity::loopRecording() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    recorder().stop();
    return;
  }
  int x = 0, y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (contains(mainButton, x, y)) {
      if (millis() - recordingSinceMs >= DOUBLE_TAP_MS) recorder().stop();
    } else if (contains(timeRect, x, y)) {
      requestUpdate();
    }
    return;
  }
  const uint32_t ms = recorder().elapsedMs();
  const unsigned long every = ms < 60 * 1000 ? REDRAW_FIRST_MS : REDRAW_LATER_MS;
  if (recorder().state() != drawnRecorder || (ms / 1000 != drawnSecond && millis() - lastDrawMs >= every)) {
    requestUpdate();
    lastDrawMs = millis();  // one request until it is drawn
    drawnRecorder = recorder().state();
  }
}

// ---------------------------------------------------------------------------- the list
void VoiceRecorderActivity::openRow(const int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  {
    RenderLock lock(*this);
    open = index;
    notice.clear();
  }
  player().load(pathOf(rows[index]));
  requestUpdate();
}

void VoiceRecorderActivity::closeRow() {
  player().stop();
  {
    RenderLock lock(*this);
    open = -1;
    notice.clear();
  }
  readPage();
  requestUpdate();
}

void VoiceRecorderActivity::loopList() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }
  int x = 0, y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (contains(mainButton, x, y)) {
      startRecording();
      return;
    }
    const int rowH = inkTheme(renderer).rowH;
    const int top = header.y + header.height;
    if (y < top || y >= mainButton.y) return;
    const int slot = (y - top) / rowH;
    if (slot < perPage()) openRow(page * perPage() + slot);
    return;
  }
  using Swipe = MappedInputManager::SwipeDir;
  using Button = MappedInputManager::Button;
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == Swipe::Up || mappedInput.wasPressed(Button::Down) || mappedInput.wasPressed(Button::PageForward)) {
    showPage(page + 1);
  } else if (swipe == Swipe::Down || mappedInput.wasPressed(Button::Up) || mappedInput.wasPressed(Button::PageBack)) {
    showPage(page - 1);
  }
}

// ---------------------------------------------------------------------------- one recording
void VoiceRecorderActivity::activate(const int control) {
  setNotice("");
  switch (control) {
    case Back10:
      player().seekTo(player().positionMs() - std::min(player().positionMs(), SKIP_MS));
      break;
    case PlayPause:
      if (player().keepsAwake()) {
        player().pause();
      } else {
        player().play();
      }
      break;
    case Stop:
      player().stop();
      break;
    case Forward10:
      player().seekTo(std::min(player().positionMs() + SKIP_MS, player().lengthMs()));
      break;
    case VolumeDown:
      audiobook::session().stepVolume(-1);  // the speaker's volume setting, one for all players
      break;
    case VolumeUp:
      audiobook::session().stepVolume(1);
      break;
    case Output:
      startActivityForResult(std::make_unique<PlusHeadsetActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) { requestUpdate(); });
      return;
    case Rename:
      renameOpen();
      return;
    case Delete:
      deleteOpen();
      return;
    default:
      break;
  }
  requestUpdate();
}

bool VoiceRecorderActivity::renameFile(const std::string& from, const std::string& to) {
  if (!Storage.exists(to.c_str())) return Storage.rename(from.c_str(), to.c_str());
  // The card tells no small letters from capitals: `to` may be this very file. Moved aside, only another one is left.
  const std::string aside = to + ".tmp.wav";
  if (Storage.exists(aside.c_str()) || !Storage.rename(from.c_str(), aside.c_str())) return false;
  if (!Storage.exists(to.c_str()) && Storage.rename(aside.c_str(), to.c_str())) return true;
  Storage.rename(aside.c_str(), from.c_str());
  return false;
}

void VoiceRecorderActivity::renameOpen() {
  player().stop();
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, tr(STR_RENAME), voicerec::stemOf(rows[open].entry.name), MAX_NAME, InputType::Text, 1);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    const auto* typed = std::get_if<KeyboardResult>(&result.data);
    if (result.isCancelled || !typed || open < 0) return;
    const std::string name = StringUtils::sanitizeFilename(typed->text, MAX_NAME) + ".wav";
    Row& row = rows[open];
    if (name == row.entry.name) return;
    const std::string from = pathOf(row);
    const std::string to = std::string(voicerec::RECORDINGS_DIR) + "/" + name;
    std::string problem;
    if (!renameFile(from, to)) {
      LOG_ERR("REC", "Could not rename %s to %s", from.c_str(), to.c_str());
      problem = tr(STR_REC_ERR_RENAME);
    }
    {
      RenderLock lock(*this);
      notice = problem;
      if (problem.empty()) row.entry.name = name;
    }
    player().load(pathOf(row));
    requestUpdate();
  });
}

void VoiceRecorderActivity::deleteOpen() {
  player().stop();
  auto question = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE_ITEM_CONFIRM),
                                                          titleOf(rows[open]));
  if (!question) return;
  question->setOptionLabels(StrId::STR_CANCEL, StrId::STR_DELETE);
  startActivityForResult(std::move(question), [this](const ActivityResult& result) {
    if (result.isCancelled || open < 0) return;
    const bool gone = Storage.remove(pathOf(rows[open]).c_str());
    {
      RenderLock lock(*this);
      if (gone) {
        rows.erase(rows.begin() + open);
        page = std::min(page, pageCount() - 1);
        open = -1;
      }
      notice = gone ? "" : tr(STR_REC_ERR_DELETE);
    }
    readPage();
    requestUpdate();
  });
}

void VoiceRecorderActivity::loopPlayer() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    closeRow();
    return;
  }
  int x = 0, y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    for (int i = 0; i < CONTROL_COUNT; ++i) {
      if (contains(controls[i], x, y)) {
        activate(i);
        return;
      }
    }
    if (contains(bar, x, y)) {
      setNotice("");
      player().seekTo(static_cast<uint32_t>(uint64_t(player().lengthMs()) * (x - bar.x) / bar.width));
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) activate(VolumeUp);
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) activate(VolumeDown);
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activate(PlayPause);

  if (player().state() != drawnPlayer ||
      (player().positionMs() / 1000 != drawnSecond && millis() - lastDrawMs >= PLAY_REDRAW_MS)) {
    requestUpdate();
    lastDrawMs = millis();
    drawnPlayer = player().state();
  }
}

void VoiceRecorderActivity::loop() {
  finishRecording();
  if (recorder().active()) {
    loopRecording();
  } else if (open >= 0) {
    loopPlayer();
  } else {
    loopList();
  }
}

// ============================================================================ drawing
void VoiceRecorderActivity::render(RenderLock&&) {
  const ink::Theme& t = inkTheme(renderer);
  renderer.clearScreen();
  header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, tr(STR_REC_TITLE), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_REC_TITLE));
  }
  mainButton = timeRect = bar = Rect{};
  for (Rect& r : controls) r = Rect{};
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int y = header.y + header.height;
  if (recorder().active()) {
    renderRecording(x, y, w);
  } else if (open >= 0 && open < static_cast<int>(rows.size())) {
    renderPlayer(x, y, w);
  } else {
    renderList(x, y, w);
  }
  renderer.displayBuffer();
  lastDrawMs = millis();
}

void VoiceRecorderActivity::drawMainButton(const char* label, const bool stop) {
  const ink::Theme& t = inkTheme(renderer);
  const int h = ink::mm(t, 12.0f);
  mainButton = Rect{t.margin, renderer.getScreenHeight() - UITheme::getButtonHintsReserve(renderer) - t.gap - h,
                    renderer.getScreenWidth() - 2 * t.margin, h};
  renderer.fillRoundedRect(mainButton.x, mainButton.y, mainButton.width, h, t.radius, Color::Black);
  const ink::Font bold{t.body.id, EpdFontFamily::BOLD};
  const int mark = h / 3;
  const int total = mark + t.gap + ink::textWidth(renderer, bold, label);
  const int left = mainButton.x + (mainButton.width - total) / 2;
  const int cy = mainButton.y + h / 2;
  if (stop) {
    renderer.fillRect(left, cy - mark / 2, mark, mark, false);
  } else {
    disc(renderer, left + mark / 2, cy, mark, Color::White);
  }
  ink::text(renderer, bold, left + mark + t.gap, ink::textTopForCentre(renderer, bold, cy), label, false);
}

void VoiceRecorderActivity::renderList(const int x, int y, const int w) {
  const ink::Theme& t = inkTheme(renderer);
  drawMainButton(tr(STR_REC_RECORD), false);
  const int lineH = renderer.getLineHeight(t.secondary.id);

  if (rows.empty()) {
    int ty = y + t.gap;
    for (const auto& line : renderer.wrappedText(t.body.id, tr(STR_REC_EMPTY), w, 6)) {
      ink::text(renderer, t.body, x, ty, line.c_str());
      ty += renderer.getLineHeight(t.body.id);
    }
  }
  const int first = page * perPage();
  const int last = std::min(static_cast<int>(rows.size()), first + perPage());
  for (int i = first; i < last; ++i) {
    char length[16] = "";
    if (rows[i].playable) voicerec::formatLength(rows[i].ms, length, sizeof(length));
    ink::RowStyle style;
    style.chevron = true;
    style.divider = i + 1 < last;
    ink::row(renderer, t, x, y, w, titleOf(rows[i]).c_str(), length, style);
    y += t.rowH;
  }

  // Between the list and the button: what happened last, and the page.
  int ty = mainButton.y - t.gap / 2 - 2 * lineH;
  int room = w;
  if (pageCount() > 1) {
    char text[16];
    std::snprintf(text, sizeof(text), "%d / %d", page + 1, pageCount());
    const int tw = ink::textWidth(renderer, t.secondary, text);
    ink::text(renderer, t.secondary, x + w - tw, ty + lineH, text);
    room -= tw + t.gap;
  }
  const auto lines = renderer.wrappedText(t.secondary.id, notice.c_str(), room, 2);
  if (lines.size() == 1) ty += lineH;
  for (const auto& line : lines) {
    ink::text(renderer, t.secondary, x, ty, line.c_str());
    ty += lineH;
  }
}

void VoiceRecorderActivity::renderRecording(const int x, int y, const int w) {
  const ink::Theme& t = inkTheme(renderer);
  const RecorderState state = recorder().state();
  const uint32_t ms = recorder().elapsedMs();
  const char* status = state == RecorderState::Starting ? tr(STR_REC_STARTING)
                       : state == RecorderState::Saving ? tr(STR_REC_SAVING)
                                                        : tr(STR_REC_RECORDING);
  if (state != RecorderState::Saving) drawMainButton(tr(STR_REC_STOP), true);

  // The dot and "Recording", then the time, large.
  y += (renderer.getScreenHeight() - y) / 6;
  const int dot = ink::mm(t, 5.0f);
  const int statusW = ink::textWidth(renderer, t.title, status);
  const int left = x + (w - statusW - dot - t.gap) / 2;
  const int titleH = renderer.getLineHeight(t.title.id);
  if (state == RecorderState::Recording) {
    disc(renderer, left + dot / 2, y + titleH / 2, dot, Color::Black);
  } else {
    renderer.drawRoundedRect(left, y + (titleH - dot) / 2, dot, dot, t.border, dot / 2, true);
  }
  ink::text(renderer, t.title, left + dot + t.gap, y, status);
  y += titleH + 2 * t.gap;

  char text[96];
  voicerec::formatLength(ms, text, sizeof(text));
  const ink::Font clock{DESK_CLOCK_FONT_ID, EpdFontFamily::REGULAR};
  const int clockH = renderer.getLineHeight(clock.id);
  ink::text(renderer, clock, x + (w - ink::textWidth(renderer, clock, text)) / 2, y, text);
  timeRect = Rect{x, y, w, clockH};
  y += clockH + 2 * t.gap;

  // How loud it was since the last time drawn: an empty bar means that the microphone hears nothing.
  if (state == RecorderState::Recording) {
    const int barH = std::max(4, ink::mm(t, 2.0f));
    y = ink::overline(renderer, t, x, y, tr(STR_REC_LEVEL)) + t.gap / 2;
    ink::progressBar(renderer, t, x, y, w, barH, plusaudio::level() * 10);
    y += barH + 2 * t.gap;
  }
  if (recorder().lostMs() > 0) {
    std::snprintf(text, sizeof(text), tr(STR_REC_LOST), static_cast<unsigned>((recorder().lostMs() + 999) / 1000));
    ink::textFit(renderer, t.secondary, x, y, text, w);
    y += renderer.getLineHeight(t.secondary.id) + t.gap;
  }
  for (const auto& line : renderer.wrappedText(t.secondary.id, tr(STR_REC_HINT), w, 5)) {
    ink::text(renderer, t.secondary, x, y, line.c_str());
    y += renderer.getLineHeight(t.secondary.id);
  }
  drawnRecorder = state;
  drawnSecond = ms / 1000;
}

void VoiceRecorderActivity::renderPlayer(const int x, int y, const int w) {
  const ink::Theme& t = inkTheme(renderer);
  const PlayState state = player().state();
  const uint32_t position = player().positionMs();
  const uint32_t length = player().lengthMs();
  const bool playing = state == PlayState::Playing || state == PlayState::Starting;
  char text[96];

  y += t.gap;
  for (const auto& line : renderer.wrappedText(t.title.id, titleOf(rows[open]).c_str(), w, 2, t.title.style)) {
    ink::text(renderer, t.title, x, y, line.c_str());
    y += renderer.getLineHeight(t.title.id);
  }
  y += t.gap;

  const int barH = std::max(4, ink::mm(t, 2.0f));
  ink::progressBar(renderer, t, x, y, w, barH,
                   length > 0 ? static_cast<int>(std::min<uint64_t>(1000, uint64_t(position) * 1000 / length)) : 0);
  bar = Rect{x, y - t.gap, w, barH + 2 * t.gap};
  y += barH + t.pad;
  voicerec::formatLength(position, text, sizeof(text));
  ink::text(renderer, t.secondary, x, y, text);
  voicerec::formatLength(length, text, sizeof(text));
  ink::text(renderer, t.secondary, x + w - ink::textWidth(renderer, t.secondary, text), y, text);
  y += renderer.getLineHeight(t.secondary.id) + t.gap;

  // -10s  play/pause  stop  +10s
  const int gap = t.gap / 2;
  const int btnW = (w - 3 * gap) / 4;
  const int btnH = ink::mm(t, 12.0f);
  const int icon = std::min(btnW, btnH) * 2 / 5;
  for (int i = Back10; i <= Forward10; ++i) {
    const Rect r{x + i * (btnW + gap), y, btnW, btnH};
    controls[i] = r;
    const bool fg = i != PlayPause;
    if (fg) {
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, t.border, t.radius, true);
    } else {
      renderer.fillRoundedRect(r.x, r.y, r.width, r.height, t.radius, Color::Black);
    }
    const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
    if (i == Stop) {
      renderer.fillRect(cx - icon / 2, cy - icon / 2, icon, icon, true);
    } else if (i != PlayPause) {
      ink::textCentred(renderer, t.body, r.x, r.width, cy, i == Back10 ? "-10s" : "+10s", true);
    } else if (playing) {
      renderer.fillRect(cx - icon / 2, cy - icon / 2, icon / 3, icon, fg);
      renderer.fillRect(cx + icon / 2 - icon / 3, cy - icon / 2, icon / 3, icon, fg);
    } else {
      ink::triangle(renderer, cx + icon / 8, cy, icon * 5 / 4, true, fg);
    }
  }
  y += btnH + t.gap;

  // Volume: [-] [+] at the right; the side keys too.
  const int box = ink::stepButtonSize(t);
  std::snprintf(text, sizeof(text), "%d%%", static_cast<int>(SETTINGS.plusSpeakerVolume));
  ink::RowStyle style;
  style.reserve = 2 * box + t.gap;
  ink::row(renderer, t, x, y, w, tr(STR_VOLUME), text, style);
  const int boxY = y + (t.rowH - box) / 2;
  ink::stepButton(renderer, t, x + w - box, boxY, box, true);
  ink::stepButton(renderer, t, x + w - 2 * box - t.gap, boxY, box, false);
  controls[VolumeUp] = Rect{x + w - box - t.gap / 2, y, box + t.gap / 2, t.rowH};
  controls[VolumeDown] = Rect{x + w - 2 * box - t.gap, y, box + t.gap / 2, t.rowH};
  y += t.rowH;

  formatSoundOutput(text, sizeof(text));
  style = ink::RowStyle{};
  style.chevron = true;
  ink::row(renderer, t, x, y, w, tr(STR_HS_OUTPUT), text, style);
  controls[Output] = Rect{x, y, w, t.rowH};
  y += t.rowH;
  ink::row(renderer, t, x, y, w, tr(STR_RENAME), "", style);
  controls[Rename] = Rect{x, y, w, t.rowH};
  y += t.rowH;
  ink::row(renderer, t, x, y, w, tr(STR_DELETE), "", style);
  controls[Delete] = Rect{x, y, w, t.rowH};
  y += t.rowH + t.gap;

  const char* status = "";
  if (!notice.empty()) {
    status = notice.c_str();
  } else if (state == PlayState::Error) {
    switch (player().error()) {
      case PlayError::Busy:
        status = tr(STR_ABK_ERR_BUSY);
        break;
      case PlayError::File:
        status = tr(STR_REC_ERR_FILE);
        break;
      case PlayError::Memory:
        status = tr(STR_ABK_ERR_MEMORY);
        break;
      default:
        status = tr(STR_ABK_ERR_OUTPUT);
        break;
    }
  } else if (state == PlayState::Starting) {
    status = tr(STR_ABK_STARTING);
  } else if (state == PlayState::Playing) {
    status = tr(STR_ABK_PLAYING);
  } else if (state == PlayState::Paused) {
    status = tr(STR_ABK_PAUSED);
  }
  for (const auto& line : renderer.wrappedText(t.secondary.id, status, w, 3)) {
    ink::text(renderer, t.secondary, x, y, line.c_str());
    y += renderer.getLineHeight(t.secondary.id);
  }
  drawnPlayer = state;
  drawnSecond = position / 1000;
}

#endif  // CROSSINK_VOICE_RECORDER
