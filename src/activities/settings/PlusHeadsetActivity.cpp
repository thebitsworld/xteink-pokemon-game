#include "PlusHeadsetActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId ACTION_ROW = 1;

const char* deviceName(const plus_headset::Device& d) { return d.name[0] ? d.name : tr(STR_HS_UNNAMED); }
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

void PlusHeadsetActivity::rebuildRows() {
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
  if (link == plus_headset::Link::Connected || link == plus_headset::Link::Connecting ||
      link == plus_headset::Link::Ready || link == plus_headset::Link::Scanning) {
    add(RowKind::Speaker, tr(STR_HS_USE_SPEAKER), nullptr, nullptr);
  }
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
      plus_headset::useSpeaker();
      break;
    case RowKind::Search:
      searched = true;
      plus_headset::startScan();
      break;
    case RowKind::Device: {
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
  if (plus_headset::generation() != seenGeneration) {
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
