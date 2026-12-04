#include "PlusVcomActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "MappedInputManager.h"
#include "activities/ActivityResult.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "platform/PlusVcom.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId ACTION_ROW = 1;

// "measured, 28 °C" / "entered" / "factory" ...
void describeSource(char* out, const size_t size) {
  const auto use = plus_vcom::inUse();
  const auto cal = plus_vcom::calibration();
  switch (use.source) {
    case plus_vcom::InUse::Source::Factory:
      std::snprintf(out, size, "%s", tr(STR_VCOM_SRC_FACTORY));
      break;
    case plus_vcom::InUse::Source::Test:
      std::snprintf(out, size, "%s", tr(STR_VCOM_SRC_TEST));
      break;
    case plus_vcom::InUse::Source::Calibrated:
      if (cal.kind == plus_vcom::CalibrationKind::Measured && cal.tempKnown) {
        std::snprintf(out, size, "%s, %d \xC2\xB0" "C", tr(STR_VCOM_SRC_MEASURED), cal.tempC);
      } else {
        std::snprintf(out, size, "%s",
                      cal.kind == plus_vcom::CalibrationKind::Measured ? tr(STR_VCOM_SRC_MEASURED)
                                                                       : tr(STR_VCOM_SRC_ENTERED));
      }
      break;
    default:
      std::snprintf(out, size, "%s", tr(STR_VCOM_SRC_DEFAULT));
      break;
  }
}
}  // namespace

PlusVcomActivity::PlusVcomActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PlusVcom", renderer, mappedInput), uiTarget(makeUiTarget(renderer)), app(uiTarget, uiTarget.deviceContext()) {}

void PlusVcomActivity::onEnter() {
  Activity::onEnter();
  rows[ROW_IN_USE].label = tr(STR_VCOM_IN_USE);
  rows[ROW_MEASURE].label = tr(STR_VCOM_MEASURE);
  rows[ROW_ENTER].label = tr(STR_VCOM_ENTER);
  rows[ROW_RESET].label = tr(STR_VCOM_RESET);
  for (int i = 0; i < ROW_COUNT; ++i) rows[i].actionValue = static_cast<int16_t>(i);
  refreshTexts();
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &PlusVcomActivity::onRowEvent, this);
  app.setScreen(&PlusVcomActivity::listScreen, this);
  requestUpdate();
}

void PlusVcomActivity::refreshTexts() {
  const auto use = plus_vcom::inUse();
  std::snprintf(inUseValue, sizeof(inUseValue), "%u mV", static_cast<unsigned>(use.mv));
  describeSource(inUseSubtitle, sizeof(inUseSubtitle));
  rows[ROW_IN_USE].value = inUseValue;
  rows[ROW_IN_USE].subtitle = inUseSubtitle;
  rows[ROW_MEASURE].subtitle = measureSubtitle[0] ? measureSubtitle : nullptr;
  const auto cal = plus_vcom::calibration();
  if (cal.kind == plus_vcom::CalibrationKind::Entered) {
    std::snprintf(enterValue, sizeof(enterValue), "%u mV", static_cast<unsigned>(cal.mv));
  } else {
    enterValue[0] = '\0';
  }
  rows[ROW_ENTER].value = enterValue[0] ? enterValue : nullptr;
  // A factory record outranks a calibration: say so where the calibration would show.
  rows[ROW_RESET].subtitle =
      use.source == plus_vcom::InUse::Source::Factory && cal.kind != plus_vcom::CalibrationKind::None
          ? tr(STR_VCOM_FACTORY_NOTE)
          : nullptr;
}

void PlusVcomActivity::runMeasurement() {
  measurePending = false;
  plus_vcom::Measurement m;
  {
    RenderLock lock(*this);  // no page push while the rails are up and null frames scan
    m = plus_vcom::measure(5);
  }
  char reason[64];
  if (m.usable()) {
    plus_vcom::Calibration cal;
    cal.mv = m.mv;
    cal.kind = plus_vcom::CalibrationKind::Measured;
    cal.tempKnown = m.tempKnown;
    cal.tempC = m.tempC;
    if (plus_vcom::saveCalibration(cal)) {
      if (m.tempKnown) {
        std::snprintf(measureSubtitle, sizeof(measureSubtitle), "%u mV, %d \xC2\xB0" "C", static_cast<unsigned>(m.mv),
                      m.tempC);
      } else {
        std::snprintf(measureSubtitle, sizeof(measureSubtitle), "%u mV", static_cast<unsigned>(m.mv));
      }
    } else {
      std::snprintf(measureSubtitle, sizeof(measureSubtitle), "%s", tr(STR_VCOM_SAVE_FAILED));
    }
  } else {
    if (m.okRuns * 5 < m.runs * 4 || m.okRuns == 0) {
      std::snprintf(reason, sizeof(reason), tr(STR_VCOM_FEW_READINGS), m.okRuns, m.runs);
      if (m.error) {
        const size_t used = std::strlen(reason);
        std::snprintf(reason + used, sizeof(reason) - used, " (%s)", m.error);
      }
    } else if (m.spread > 30) {
      std::snprintf(reason, sizeof(reason), tr(STR_VCOM_UNSTABLE), static_cast<unsigned>(m.spread));
    } else {
      std::snprintf(reason, sizeof(reason), tr(STR_VCOM_OUT_OF_RANGE), static_cast<unsigned>(m.mv));
    }
    std::snprintf(measureSubtitle, sizeof(measureSubtitle), tr(STR_VCOM_NOT_SAVED), reason);
  }
  refreshTexts();
  requestUpdate();
}

void PlusVcomActivity::enterValueFromLabel() {
  const auto use = plus_vcom::inUse();
  char initial[8];
  std::snprintf(initial, sizeof(initial), "%u", static_cast<unsigned>(use.mv));
  auto keyboard =
      makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_VCOM_ENTER_TITLE), initial, 4);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      const std::string& text = std::get<KeyboardResult>(result.data).text;
      char* end = nullptr;
      const long mv = std::strtol(text.c_str(), &end, 10);
      plus_vcom::Calibration cal;
      cal.mv = static_cast<uint16_t>(mv >= 0 && mv <= 9999 ? mv : 0);
      cal.kind = plus_vcom::CalibrationKind::Entered;
      if (end == text.c_str() || *end != '\0' || mv < 1200 || mv > 3000 || mv % 10 != 0) {
        char reason[48];
        std::snprintf(reason, sizeof(reason), tr(STR_VCOM_OUT_OF_RANGE), static_cast<unsigned>(cal.mv));
        std::snprintf(measureSubtitle, sizeof(measureSubtitle), tr(STR_VCOM_NOT_SAVED), reason);
      } else if (!plus_vcom::saveCalibration(cal)) {
        std::snprintf(measureSubtitle, sizeof(measureSubtitle), "%s", tr(STR_VCOM_SAVE_FAILED));
      } else {
        measureSubtitle[0] = '\0';
      }
    }
    selectedIndex = ROW_ENTER;
    refreshTexts();
    requestUpdate();
  });
}

void PlusVcomActivity::activate(const int row) {
  selectedIndex = row;
  switch (row) {
    case ROW_MEASURE:
      std::snprintf(measureSubtitle, sizeof(measureSubtitle), "%s", tr(STR_VCOM_MEASURING));
      refreshTexts();
      measurePending = true;
      measuringShown = false;
      break;
    case ROW_ENTER:
      enterValueFromLabel();
      return;
    case ROW_RESET:
      if (!plus_vcom::clearCalibration()) {
        std::snprintf(measureSubtitle, sizeof(measureSubtitle), "%s", tr(STR_VCOM_SAVE_FAILED));
      } else {
        measureSubtitle[0] = '\0';
      }
      refreshTexts();
      break;
    default:
      break;  // "In use" only shows the value
  }
  app.clearTapFlash();
  requestUpdate();
}

void PlusVcomActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PlusVcomActivity*>(user);
  if (event.value < 0 || event.value >= ROW_COUNT || self->measurePending) return;
  self->activate(event.value);
}

void PlusVcomActivity::loop() {
  if (measurePending) {
    if (measuringShown) runMeasurement();
    return;  // no input while a measurement waits for its frame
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
    selectedIndex = ButtonNavigator::nextIndex(selectedIndex, ROW_COUNT);
    requestUpdate();
  });
  buttonNavigator.onPreviousRelease([this] {
    selectedIndex = ButtonNavigator::previousIndex(selectedIndex, ROW_COUNT);
    requestUpdate();
  });
}

void PlusVcomActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  auto& self = *static_cast<PlusVcomActivity*>(user);
  const auto& metrics = UITheme::getInstance().getMetrics();
  setUiContentMargin(screen, self.renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(self.renderer, self.mappedInput)),
                                 0, static_cast<int16_t>(UITheme::getButtonHintsReserve(self.renderer)), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = self.rows;
  props.count = ROW_COUNT;
  props.selectedIndex = static_cast<int16_t>(self.selectedIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  props.labelText = screen.theme().bodyText;
  configureUiList(props, screen.theme(), screen.body());
  props.topIndex = 0;
  screen.list(props);
}

void PlusVcomActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_PANEL_VCOM), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_PANEL_VCOM));
  }
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
  if (measurePending) measuringShown = true;
}
