#include "PlusBatteryActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;
namespace pb = plus_battery;

namespace {

const char* chargeText(const pb::Charge c) {
  switch (c) {
    case pb::Charge::Charging:
      return tr(STR_BAT_CHARGING);
    case pb::Charge::Full:
      return tr(STR_BAT_FULL);
    case pb::Charge::NotCharging:
      return tr(STR_BAT_NOT_CHARGING);
    case pb::Charge::OnBattery:
      return tr(STR_BAT_ON_BATTERY);
    default:
      return tr(STR_BAT_UNKNOWN);
  }
}

// The input the charger detected; nullptr when it reads none (or OTG), which is also what it reads once its D+/D-
// detection is off.
const char* sourceText(const pb::Source s) {
  switch (s) {
    case pb::Source::UsbSdp:
      return tr(STR_BAT_SRC_SDP);
    case pb::Source::UsbCdp:
      return tr(STR_BAT_SRC_CDP);
    case pb::Source::UsbDcp:
      return tr(STR_BAT_SRC_DCP);
    case pb::Source::NonStandard:
      return tr(STR_BAT_SRC_NONSTD);
    case pb::Source::Unknown:
    case pb::Source::Adapter:
      return tr(STR_BAT_SRC_ADAPTER);
    default:
      return nullptr;
  }
}

const char* phaseText(const pb::Phase p) {
  switch (p) {
    case pb::Phase::ConstantCurrent:
      return tr(STR_BAT_PHASE_CC);
    case pb::Phase::ConstantVoltage:
      return tr(STR_BAT_PHASE_CV);
    case pb::Phase::TopOff:
      return tr(STR_BAT_PHASE_TOPOFF);
    default:
      return nullptr;
  }
}

void formatMinutes(char* out, const size_t size, const uint16_t minutes) {
  if (minutes < 60) {
    std::snprintf(out, size, tr(STR_BAT_MINUTES), static_cast<unsigned>(minutes));
  } else {
    std::snprintf(out, size, tr(STR_BAT_HOURS_MINUTES), static_cast<unsigned>(minutes / 60),
                  static_cast<unsigned>(minutes % 60));
  }
}

// "a · b" from the parts that are set.
void joinParts(char* out, const size_t size, const char* a, const char* b) {
  out[0] = '\0';
  if (a && *a) std::snprintf(out, size, "%s", a);
  if (b && *b) {
    const size_t used = std::strlen(out);
    std::snprintf(out + used, size - used, "%s%s", used ? " \xC2\xB7 " : "", b);
  }
}

}  // namespace

PlusBatteryActivity::PlusBatteryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PlusBattery", renderer, mappedInput), uiTarget(makeUiTarget(renderer)), app(uiTarget, uiTarget.deviceContext()) {}

void PlusBatteryActivity::onEnter() {
  Activity::onEnter();
  pb::Reading r;
  pb::read(r);
  refresh(r);
  lastReadMs = millis();
  applySharedUiTheme(app, uiTarget);
  app.setScreen(&PlusBatteryActivity::listScreen, this);
  requestUpdate();
}

bool PlusBatteryActivity::refresh(const pb::Reading& r) {

  // Keep the old texts to tell whether a repaint is needed (an e-ink refresh every few seconds only on a change).
  char before[sizeof(levelValue) + sizeof(levelSubtitle) + sizeof(stateSubtitle) + sizeof(voltageValue) +
              sizeof(currentValue) + sizeof(tempValue) + sizeof(healthValue) + sizeof(healthSubtitle) +
              sizeof(cyclesValue) + sizeof(timeValue) + 8];
  std::snprintf(before, sizeof(before), "%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%d", levelValue, levelSubtitle, stateSubtitle,
                voltageValue, currentValue, tempValue, healthValue, healthSubtitle, cyclesValue, timeValue, rowCount);

  const pb::Charge charge = pb::chargeState(r);
  rowCount = 0;
  auto add = [&](const char* label, const char* value, const char* subtitle) {
    if (rowCount >= kMaxRows) return;
    fui::ListItem& row = rows[rowCount++];
    row = fui::ListItem{};
    row.label = label;
    row.value = value && *value ? value : nullptr;
    row.subtitle = subtitle && *subtitle ? subtitle : nullptr;
  };

  // Charge level: what the status line shows (gauge SoC, else the voltage estimate), with the capacity left.
  uint16_t percent = 0;
  const bool charging = charge == pb::Charge::Charging;
  if (pb::displayPercent(r.socKnown, r.soc, r.mvKnown, r.mv, percent, charging)) {
    std::snprintf(levelValue, sizeof(levelValue), "%u%%", static_cast<unsigned>(percent));
  } else {
    std::snprintf(levelValue, sizeof(levelValue), "--");
  }
  const bool fromGauge = pb::socUsable(r.socKnown, r.soc, r.mvKnown, r.mv);
  if (!r.socKnown && !r.mvKnown) {
    std::snprintf(levelSubtitle, sizeof(levelSubtitle), "%s", tr(STR_BAT_NO_GAUGE));
  } else if (!fromGauge) {
    std::snprintf(levelSubtitle, sizeof(levelSubtitle), "%s", tr(STR_BAT_FROM_VOLTAGE));
  } else if (r.remainingKnown) {
    std::snprintf(levelSubtitle, sizeof(levelSubtitle), tr(STR_BAT_REMAINING), static_cast<unsigned>(r.remainingMah));
  } else {
    levelSubtitle[0] = '\0';
  }
  add(tr(STR_BAT_LEVEL), levelValue, levelSubtitle);

  // Status: the charge state, then the input the charger saw and its phase.
  const char* source = r.chargerKnown ? sourceText(pb::sourceFromStatus1(r.status1)) : nullptr;
  const char* phase = charging && r.chargerKnown ? phaseText(pb::phaseFromStatus1(r.status1)) : nullptr;
  joinParts(stateSubtitle, sizeof(stateSubtitle), source, phase);
  add(tr(STR_BAT_STATE), chargeText(charge), stateSubtitle);

  if (r.mvKnown) {
    std::snprintf(voltageValue, sizeof(voltageValue), "%u.%03u V", static_cast<unsigned>(r.mv / 1000),
                  static_cast<unsigned>(r.mv % 1000));
    add(tr(STR_BAT_VOLTAGE), voltageValue, nullptr);
  } else {
    voltageValue[0] = '\0';
  }

  if (r.currentKnown) {
    const int ma = r.currentMa;
    std::snprintf(currentValue, sizeof(currentValue), "%d mA", std::abs(ma));
    const char* direction = ma > pb::CURRENT_DEADBAND_MA    ? tr(STR_BAT_CURRENT_IN)
                            : ma < -pb::CURRENT_DEADBAND_MA ? tr(STR_BAT_CURRENT_OUT)
                                                            : tr(STR_BAT_CURRENT_IDLE);
    add(tr(STR_BAT_CURRENT), currentValue, direction);
  } else {
    currentValue[0] = '\0';
  }

  if (r.tempKnown) {
    const int dc = pb::deciCelsius(r.tempDeciK);
    std::snprintf(tempValue, sizeof(tempValue), "%s%d.%d \xC2\xB0" "C", dc < 0 ? "-" : "", std::abs(dc) / 10,
                  std::abs(dc) % 10);
    add(tr(STR_BAT_TEMPERATURE), tempValue, nullptr);
  } else {
    tempValue[0] = '\0';
  }

  uint16_t health = 0;
  if (pb::healthPercent(r, health)) {
    std::snprintf(healthValue, sizeof(healthValue), "%u%%", static_cast<unsigned>(health));
    std::snprintf(healthSubtitle, sizeof(healthSubtitle), tr(STR_BAT_CAPACITY_OF), static_cast<unsigned>(r.fullMah),
                  static_cast<unsigned>(r.designMah));
    add(tr(STR_BAT_HEALTH), healthValue, healthSubtitle);
  } else {
    healthValue[0] = healthSubtitle[0] = '\0';
  }

  if (r.cyclesKnown) {
    std::snprintf(cyclesValue, sizeof(cyclesValue), "%u", static_cast<unsigned>(r.cycles));
    add(tr(STR_BAT_CYCLES), cyclesValue, nullptr);
  } else {
    cyclesValue[0] = '\0';
  }

  // Time to full while charging, time left on battery: only when the gauge reports one.
  timeValue[0] = '\0';
  if (charging && r.ttfKnown && pb::timeKnown(r.ttfMin)) {
    formatMinutes(timeValue, sizeof(timeValue), r.ttfMin);
    add(tr(STR_BAT_TIME_TO_FULL), timeValue, nullptr);
  } else if (!charging && r.tteKnown && pb::timeKnown(r.tteMin)) {
    formatMinutes(timeValue, sizeof(timeValue), r.tteMin);
    add(tr(STR_BAT_TIME_TO_EMPTY), timeValue, nullptr);
  }

  char after[sizeof(before)];
  std::snprintf(after, sizeof(after), "%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%d", levelValue, levelSubtitle, stateSubtitle,
                voltageValue, currentValue, tempValue, healthValue, healthSubtitle, cyclesValue, timeValue, rowCount);
  return std::strcmp(before, after) != 0;
}

void PlusBatteryActivity::loop() {
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  const unsigned long now = millis();
  if (now - lastReadMs >= kRefreshMs) {
    lastReadMs = now;
    pb::Reading r;
    pb::read(r);  // the bus, outside the render lock
    bool changed = false;
    {
      RenderLock lock(*this);  // the rows' texts change under a frame being drawn otherwise
      changed = refresh(r);
    }
    if (changed) requestUpdate();
  }
}

void PlusBatteryActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  auto& self = *static_cast<PlusBatteryActivity*>(user);
  const auto& metrics = UITheme::getInstance().getMetrics();
  setUiContentMargin(screen, self.renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(self.renderer, self.mappedInput)),
                                 0, static_cast<int16_t>(UITheme::getButtonHintsReserve(self.renderer)), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = self.rows;
  props.count = static_cast<uint16_t>(self.rowCount);
  props.selectedIndex = -1;  // read-only: nothing to select
  props.inputMask = 0;
  props.valueInset = 8;
  props.labelText = screen.theme().bodyText;
  configureUiList(props, screen.theme(), screen.body());
  props.topIndex = 0;
  screen.list(props);
}

void PlusBatteryActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_BATTERY), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_BATTERY));
  }
  renderUiApp(app, uiTarget);
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
