#include "PlusHeadsetActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#ifndef SIMULATOR
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "platform/PlusAudio.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId ACTION_ROW = 1;

const char* deviceName(const plus_headset::Device& d) { return d.name[0] ? d.name : tr(STR_HS_UNNAMED); }

const char* usbErrorText(plus_usb_audio::Error e) {
  using E = plus_usb_audio::Error;
  switch (e) {
    case E::ExternalPower: return tr(STR_USBA_ERR_POWER);
    case E::ChargerRefused: return tr(STR_USBA_ERR_CHARGER);
    case E::UsbDriveBusy: return tr(STR_USBA_ERR_DRIVE);
    case E::HostFailed: return tr(STR_USBA_ERR_HOST);
    case E::NoDevice: return tr(STR_USBA_ERR_NODEVICE);
    case E::NotAudio: return tr(STR_USBA_ERR_NOTAUDIO);
    case E::Unsupported: return tr(STR_USBA_ERR_FORMAT);
    case E::DeviceError: return tr(STR_USBA_ERR_DEVICE);
    case E::Unplugged: return tr(STR_USBA_ERR_UNPLUGGED);
    case E::PowerLost: return tr(STR_USBA_ERR_POWERLOST);
    default: return tr(STR_USBA_NOTE);
  }
}
// The test tone: two seconds, 440 Hz then 660 Hz, through whatever plusaudio drives now (speaker, Bluetooth headphones
// or USB-C earbuds). Its own task, so the list keeps answering; one at a time.
std::atomic<bool> s_tonePlaying{false};

#ifndef SIMULATOR
void toneTask(void*) {
  if (plusaudio::open()) {
    int16_t block[256];
    const uint32_t total = plusaudio::kRate * 2;
    float phase = 0;
    for (uint32_t n = 0; n < total;) {
      const size_t count = std::min<uint32_t>(256, total - n);
      for (size_t i = 0; i < count; ++i) {
        const float hz = n + i < total / 2 ? 440.0f : 660.0f;
        phase += 2.0f * 3.14159265f * hz / plusaudio::kRate;
        if (phase > 2.0f * 3.14159265f) phase -= 2.0f * 3.14159265f;
        block[i] = static_cast<int16_t>(8000.0f * std::sin(phase));
      }
      const size_t put = plusaudio::write(block, count, 500);
      n += count;
      if (put < count) break;
    }
    plusaudio::playFinish(3000);
    plusaudio::close();
  }
  s_tonePlaying.store(false);
  vTaskDelete(nullptr);
}
#endif

void playTestTone() {
  if (s_tonePlaying.exchange(true)) return;
#ifndef SIMULATOR
  if (xTaskCreate(toneTask, "test_tone", 4096, nullptr, 4, nullptr) == pdPASS) return;
#endif
  s_tonePlaying.store(false);
}
}  // namespace

PlusHeadsetActivity::PlusHeadsetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PlusHeadset", renderer, mappedInput), uiTarget(makeUiTarget(renderer)), app(uiTarget, uiTarget.deviceContext()) {}

void PlusHeadsetActivity::onEnter() {
  Activity::onEnter();
  rebuildRows();
  selectedIndex = 0;
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &PlusHeadsetActivity::onRowEvent, this);
  app.setScreen(&PlusHeadsetActivity::listScreen, this);
  requestUpdate();
}

void PlusHeadsetActivity::onExit() {
  plus_headset::leaveScreen();
  Activity::onExit();
}

// The USB-C row's value and subtitle; `active` when the USB session is up or on its way (sound not on Bluetooth).
void PlusHeadsetActivity::describeUsb(bool& active) {
  using S = plus_usb_audio::State;
  seenUsbGeneration = plus_usb_audio::generation();
  const S st = plus_usb_audio::state();
  active = st == S::Starting || st == S::Waiting || st == S::Playing || st == S::Stopping;
  usbValue[0] = 0;
  switch (st) {
    case S::Starting:
      std::snprintf(usbSubtitle, sizeof(usbSubtitle), "%s", tr(STR_USBA_STARTING));
      break;
    case S::Waiting:
      std::snprintf(usbSubtitle, sizeof(usbSubtitle), "%s", tr(STR_USBA_WAITING));
      break;
    case S::Stopping:
      std::snprintf(usbSubtitle, sizeof(usbSubtitle), "%s", tr(STR_USBA_STOPPING));
      break;
    case S::Playing: {
      const plus_usb_audio::Info i = plus_usb_audio::info();
      std::snprintf(usbValue, sizeof(usbValue), "%s", tr(STR_USBA_PLAYING));
      std::snprintf(usbSubtitle, sizeof(usbSubtitle), tr(STR_USBA_FORMAT), static_cast<unsigned>(i.rate),
                    static_cast<unsigned>(i.bits), static_cast<unsigned>(i.channels));
      break;
    }
    case S::Failed:
      std::snprintf(usbValue, sizeof(usbValue), "%s", tr(STR_USBA_TAP));
      std::snprintf(usbSubtitle, sizeof(usbSubtitle), "%s", usbErrorText(plus_usb_audio::error()));
      break;
    default:
      std::snprintf(usbValue, sizeof(usbValue), "%s", tr(STR_USBA_TAP));
      std::snprintf(usbSubtitle, sizeof(usbSubtitle), "%s", tr(STR_USBA_NOTE));
      break;
  }
}

void PlusHeadsetActivity::rebuildRows() {
  bool usbActive = false;
  if (plus_usb_audio::available()) describeUsb(usbActive);
  seenGeneration = plus_headset::generation();
  const plus_headset::Link link = plus_headset::link();
  hasSaved = plus_headset::saved(savedDevice);
  foundCount = plus_headset::devices(found, plus_headset::kMaxDevices);
  const plus_headset::Device cur = plus_headset::current();

  // Where the sound goes, and what is happening.
  const char* status = nullptr;
  switch (link) {
    case plus_headset::Link::Connected:
      std::snprintf(outputValue, sizeof(outputValue), "%s", deviceName(cur));
      status = tr(STR_HS_CONNECTED);
      break;
    case plus_headset::Link::Connecting:
      std::snprintf(outputValue, sizeof(outputValue), "%s", deviceName(cur));
      status = tr(STR_HS_CONNECTING);
      break;
    case plus_headset::Link::Switching:
      std::snprintf(outputValue, sizeof(outputValue), "%s", tr(STR_HS_SPEAKER));
      status = tr(STR_HS_SWITCHING);
      break;
    case plus_headset::Link::Failed:
      std::snprintf(outputValue, sizeof(outputValue), "%s", tr(STR_HS_SPEAKER));
      status = tr(STR_HS_FAILED);
      break;
    default:
      std::snprintf(outputValue, sizeof(outputValue), "%s", tr(STR_HS_SPEAKER));
      status = tr(STR_HS_NOTE);
      break;
  }
  // Retry rounds (PlusHeadset): the headset still wanted while the chip is reset and the link made again.
  const int round = plus_headset::retryRound();
  if (round > 0) {
    std::snprintf(outputValue, sizeof(outputValue), "%s", deviceName(cur));
    std::snprintf(retryText, sizeof(retryText), tr(STR_HS_RETRYING), round, plus_headset::maxRetryRounds());
    status = retryText;
  } else if (link == plus_headset::Link::Speaker && plus_headset::gaveUp()) {
    status = tr(STR_HS_GAVE_UP);
  }
  if (usbActive) {
    const plus_usb_audio::Info i = plus_usb_audio::info();
    std::snprintf(outputValue, sizeof(outputValue), "%s",
                  plus_usb_audio::state() == plus_usb_audio::State::Playing && i.name[0] ? i.name : tr(STR_USBA_ROW));
    status = usbSubtitle;
  }
  std::snprintf(outputSubtitle, sizeof(outputSubtitle), "%s", status);

  rowCount = 0;
  auto add = [&](RowKind kind, const char* label, const char* value, const char* subtitle) {
    fui::ListItem& r = rows[rowCount];
    r = fui::ListItem{};
    r.label = label;
    r.value = value;
    r.subtitle = subtitle;
    r.actionValue = static_cast<int16_t>(rowCount);
    kinds[rowCount] = kind;
    ++rowCount;
  };
  add(RowKind::Output, tr(STR_HS_OUTPUT), outputValue, outputSubtitle);
  if (usbActive || round > 0 || link == plus_headset::Link::Connected || link == plus_headset::Link::Connecting ||
      link == plus_headset::Link::Ready || link == plus_headset::Link::Scanning) {
    add(RowKind::Speaker, tr(STR_HS_USE_SPEAKER), nullptr, nullptr);
  }
  if (plus_usb_audio::available()) add(RowKind::UsbC, tr(STR_USBA_ROW), usbValue, usbSubtitle);
  toneShown = s_tonePlaying.load();
  add(RowKind::TestTone, tr(STR_HS_TEST_TONE), nullptr, toneShown ? tr(STR_HS_TEST_TONE_PLAYING) : nullptr);
  const bool scanning = link == plus_headset::Link::Scanning;
  const char* searchSubtitle = scanning ? tr(STR_HS_SEARCHING)
                               : (searched && foundCount == 0 && link == plus_headset::Link::Ready)
                                   ? tr(STR_HS_NONE_FOUND)
                                   : tr(STR_HS_SEARCH_HINT);
  add(RowKind::Search, tr(STR_HS_SEARCH), nullptr, searchSubtitle);
  for (int i = 0; i < foundCount && rowCount < kMaxRows - 1; ++i) {
    std::snprintf(deviceLabels[i], sizeof(deviceLabels[i]), "%s", deviceName(found[i]));
    const bool isCurrent = std::strcmp(found[i].address, cur.address) == 0 &&
                           (link == plus_headset::Link::Connected || link == plus_headset::Link::Connecting);
    add(RowKind::Device, deviceLabels[i], isCurrent ? (link == plus_headset::Link::Connected ? tr(STR_HS_CONNECTED)
                                                                                          : tr(STR_HS_CONNECTING))
                                                    : nullptr,
        found[i].address);
  }
  if (hasSaved && rowCount < kMaxRows) {
    std::snprintf(forgetLabel, sizeof(forgetLabel), tr(STR_HS_FORGET), deviceName(savedDevice));
    add(RowKind::Forget, forgetLabel, nullptr, nullptr);
  }
  if (selectedIndex >= rowCount) selectedIndex = rowCount - 1;
}

void PlusHeadsetActivity::activate(const int row) {
  if (row < 0 || row >= rowCount) return;
  selectedIndex = row;
  switch (kinds[row]) {
    case RowKind::Speaker:
      plus_usb_audio::stop();
      plus_headset::useSpeaker();
      break;
    case RowKind::UsbC: {
      using S = plus_usb_audio::State;
      const S st = plus_usb_audio::state();
      if (st == S::Off || st == S::Failed) {
        plus_usb_audio::start();  // Bluetooth headphones go back to the speaker first
      } else {
        plus_usb_audio::stop();
      }
      break;
    }
    case RowKind::TestTone:
      playTestTone();
      break;
    case RowKind::Search:
      searched = true;
      plus_usb_audio::stop();  // another output chosen: USB-C earbuds off
      plus_headset::startScan();
      break;
    case RowKind::Device: {
      plus_usb_audio::stop();
      int deviceIndex = 0;
      for (int i = 0; i < row; ++i) deviceIndex += kinds[i] == RowKind::Device ? 1 : 0;
      if (deviceIndex < foundCount) plus_headset::connect(found[deviceIndex]);
      break;
    }
    case RowKind::Forget:
      plus_headset::forget();
      hasSaved = false;
      break;
    default:
      break;  // the output row only shows where the sound goes
  }
  app.clearTapFlash();
  rebuildRows();
  requestUpdate();
}

void PlusHeadsetActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  static_cast<PlusHeadsetActivity*>(user)->activate(event.value);
}

void PlusHeadsetActivity::loop() {
  if (plus_headset::generation() != seenGeneration || plus_usb_audio::generation() != seenUsbGeneration ||
      s_tonePlaying.load() != toneShown) {
    rebuildRows();
    requestUpdate();
  }
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (uiReady) {
    const auto snapshot = touchSnapshotFrom(mappedInput);
    if (snapshot.touchPressed || snapshot.touchReleased) {
      const auto event = app.route(snapshot);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate(selectedIndex);
    return;
  }
  buttonNavigator.onNextRelease([this] {
    selectedIndex = ButtonNavigator::nextIndex(selectedIndex, rowCount);
    requestUpdate();
  });
  buttonNavigator.onPreviousRelease([this] {
    selectedIndex = ButtonNavigator::previousIndex(selectedIndex, rowCount);
    requestUpdate();
  });
}

void PlusHeadsetActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  auto& self = *static_cast<PlusHeadsetActivity*>(user);
  const auto& metrics = UITheme::getInstance().getMetrics();
  setUiContentMargin(screen, self.renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(self.renderer, self.mappedInput)),
                                 0, static_cast<int16_t>(UITheme::getButtonHintsReserve(self.renderer)), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = self.rows;
  props.count = static_cast<int16_t>(self.rowCount);
  props.selectedIndex = static_cast<int16_t>(self.selectedIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  props.labelText = screen.theme().bodyText;
  configureUiList(props, screen.theme(), screen.body());
  props.topIndex = 0;
  screen.list(props);
}

void PlusHeadsetActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_PLUS_HEADPHONES), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_PLUS_HEADPHONES));
  }
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
