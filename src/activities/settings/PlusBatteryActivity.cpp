#include "PlusBatteryActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "platform/PlusBatteryHistory.h"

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

// Minutes, hours and minutes, or days and hours.
void formatDuration(char* out, const size_t size, const uint32_t seconds) {
  const uint32_t minutes = seconds / 60;
  if (minutes >= 48 * 60) {
    std::snprintf(out, size, tr(STR_BAT_DAYS_HOURS), static_cast<unsigned>(minutes / (24 * 60)),
                  static_cast<unsigned>(minutes / 60 % 24));
  } else {
    formatMinutes(out, size, static_cast<uint16_t>(minutes));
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
  loadHistory(r);
  refresh(r);
  lastReadMs = millis();
  listNav.reset(-1);
  topIndex = 0;
  applySharedUiTheme(app, uiTarget);
  app.setScreen(&PlusBatteryActivity::listScreen, this);
  requestUpdate();
}

void PlusBatteryActivity::loadHistory(const pb::Reading& r) {
  namespace bh = battery_history;
  history.clear();
  summary = bh::Summary{};
  sinceValue[0] = sinceSubtitle[0] = onValue[0] = onSubtitle[0] = '\0';
  const time_t now = time(nullptr);
  if (!pb::supported() || now < static_cast<time_t>(bh::MIN_VALID_TIME) || !r.socKnown) return;
  historyNow = static_cast<uint32_t>(now);
  // A week back at most: the file keeps about that much.
  if (!plus_battery_history::load(history, historyNow - 7 * 24 * 3600)) return;
  // The reading now closes the history (the chart's line reaches the right edge).
  bh::Sample cur;
  cur.t = historyNow;
  cur.soc = static_cast<uint8_t>(r.soc > 100 ? 100 : r.soc);
  cur.mah = r.remainingKnown ? r.remainingMah : 0;
  cur.ev = bh::EV_AWAKE;
  const pb::Charge c = pb::chargeState(r);
  cur.charging = c == pb::Charge::Charging || c == pb::Charge::Full || c == pb::Charge::NotCharging;
  if (history.back().t < cur.t) history.push_back(cur);

  // How long a standby lasted before the power-off: Immediately = none, Never = no limit.
  standbyLimitS = SETTINGS.plusStandbyPowerOffSeconds();
  if (standbyLimitS == CrossPointSettings::PLUS_STANDBY_OFF_NOW_S) {
    standbyLimitS = 0;
  } else if (standbyLimitS == 0) {
    standbyLimitS = bh::STANDBY_UNLIMITED;
  }
  summary = bh::summarize(history.data(), history.size(), historyNow, standbyLimitS);
  nowSoc = cur.soc;

  // The chart's axis: from the end of the last full charge to now, and on to the gauge's time to empty (Android's
  // dotted prediction) while on battery. At least kMinChartSpanS wide so a fresh charge is not one smear.
  chartFrom = summary.sinceT;
  projectEndT = 0;
  if (!summary.chargingNow && r.tteKnown && pb::timeKnown(r.tteMin) && r.tteMin > 0) {
    const uint32_t tteS = static_cast<uint32_t>(r.tteMin) * 60;
    projectEndT = historyNow + (tteS < 7 * 24 * 3600 ? tteS : 7 * 24 * 3600);
  }
  chartTo = projectEndT > historyNow ? projectEndT : historyNow;
  if (chartTo - chartFrom < kMinChartSpanS) chartTo = chartFrom + kMinChartSpanS;

  if (!summary.any || summary.chargingNow || historyNow <= summary.sinceT) return;

  formatDuration(sinceValue, sizeof(sinceValue), historyNow - summary.sinceT);
  const unsigned used = summary.socUsed;
  if (summary.mahUsed) {
    std::snprintf(sinceSubtitle, sizeof(sinceSubtitle), tr(STR_BAT_USED_MAH), used,
                  static_cast<unsigned>(summary.mahUsed));
  } else {
    std::snprintf(sinceSubtitle, sizeof(sinceSubtitle), tr(STR_BAT_USED), used);
  }
  formatDuration(onValue, sizeof(onValue), summary.on);
  char standby[24], off[24], a[40] = {}, b[40] = {};
  formatDuration(standby, sizeof(standby), summary.standby);
  std::snprintf(a, sizeof(a), tr(STR_BAT_STANDBY_FOR), standby);
  if (summary.off >= 60) {
    formatDuration(off, sizeof(off), summary.off);
    std::snprintf(b, sizeof(b), tr(STR_BAT_OFF_FOR), off);
  }
  joinParts(onSubtitle, sizeof(onSubtitle), a, b);
}

bool PlusBatteryActivity::refresh(const pb::Reading& r) {

  // Keep the old texts to tell whether a repaint is needed (an e-ink refresh every few seconds only on a change).
  char before[sizeof(levelValue) + sizeof(levelSubtitle) + sizeof(stateSubtitle) + sizeof(voltageValue) +
              sizeof(currentValue) + sizeof(tempValue) + sizeof(healthValue) + sizeof(healthSubtitle) +
              sizeof(cyclesValue) + sizeof(timeValue) + sizeof(learnSubtitle) + 64];
  std::snprintf(before, sizeof(before), "%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%d", levelValue, levelSubtitle, stateSubtitle,
                voltageValue, currentValue, tempValue, healthValue, healthSubtitle, cyclesValue, timeValue,
                learnValue ? learnValue : "", learnSubtitle, rowCount);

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
  if (sinceValue[0]) {
    add(summary.fromCharge ? tr(STR_BAT_SINCE_CHARGE) : tr(STR_BAT_SINCE_START), sinceValue, sinceSubtitle);
    add(tr(STR_BAT_SCREEN_ON), onValue, onSubtitle);
  }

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

  // Capacity learning: whether the discharge under way will let the gauge relearn its full capacity (the health row).
  learnValue = nullptr;
  learnSubtitle[0] = '\0';
  const unsigned minMa = pb::learningMinCurrentMa(r.designKnown && r.designMah ? r.designMah : 1871);
  switch (pb::learningState(r, charge == pb::Charge::Charging || charge == pb::Charge::Full ||
                                   charge == pb::Charge::NotCharging)) {
    case pb::Learning::ConfigMode:
      learnValue = tr(STR_BAT_LEARN_CONFIG);
      std::snprintf(learnSubtitle, sizeof(learnSubtitle), "%s", tr(STR_BAT_LEARN_CONFIG_HINT));
      break;
    case pb::Learning::Charging:
      learnValue = tr(STR_BAT_LEARN_CHARGING);
      std::snprintf(learnSubtitle, sizeof(learnSubtitle), "%s", tr(STR_BAT_LEARN_CHARGING_HINT));
      break;
    case pb::Learning::Qualified:
      learnValue = tr(STR_BAT_LEARN_OK);
      std::snprintf(learnSubtitle, sizeof(learnSubtitle), tr(STR_BAT_LEARN_OK_HINT), minMa);
      break;
    case pb::Learning::AtEdv2:
      learnValue = tr(STR_BAT_LEARN_EDV2);
      std::snprintf(learnSubtitle, sizeof(learnSubtitle), tr(STR_BAT_LEARN_EDV2_HINT), minMa);
      break;
    case pb::Learning::NotQualified:
      learnValue = tr(STR_BAT_LEARN_NO);
      std::snprintf(learnSubtitle, sizeof(learnSubtitle), "%s", tr(STR_BAT_LEARN_NO_HINT));
      break;
    default:
      break;
  }
  if (learnValue) add(tr(STR_BAT_LEARN), learnValue, learnSubtitle);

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
  std::snprintf(after, sizeof(after), "%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%d", levelValue, levelSubtitle, stateSubtitle,
                voltageValue, currentValue, tempValue, healthValue, healthSubtitle, cyclesValue, timeValue,
                learnValue ? learnValue : "", learnSubtitle, rowCount);
  return std::strcmp(before, after) != 0;
}

void PlusBatteryActivity::loop() {
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  // The rows below the chart do not all fit: a swipe or Up/Down pages them.
  const auto swipe = mappedInput.wasSwipe();
  int dir = 0;
  if (swipe == MappedInputManager::SwipeDir::Up || mappedInput.wasPressed(MappedInputManager::Button::Down) ||
      mappedInput.wasPressed(MappedInputManager::Button::PageForward)) {
    dir = 1;
  } else if (swipe == MappedInputManager::SwipeDir::Down || mappedInput.wasPressed(MappedInputManager::Button::Up) ||
             mappedInput.wasPressed(MappedInputManager::Button::PageBack)) {
    dir = -1;
  }
  if (dir != 0) {
    {
      RenderLock lock(*this);
      listNav.top = topIndex;
      listNav.scrollBy(dir * listNav.pageRowsFor(rowCount), rowCount);
      topIndex = listNav.top;
    }
    requestUpdate();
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
  if (const int chart = self.chartBlockHeight()) screen.spacer(static_cast<int16_t>(chart));
  fui::ListProps props;
  props.items = self.rows;
  props.count = static_cast<uint16_t>(self.rowCount);
  props.selectedIndex = -1;  // read-only: nothing to select
  props.inputMask = 0;
  props.valueInset = 8;
  props.labelText = screen.theme().bodyText;
  configureUiList(props, screen.theme(), screen.body());
  self.listNav.selected = -1;
  self.listNav.top = self.topIndex;
  self.listNav.syncToProps(screen.body(), props.rowHeight, props.rowGap, self.rowCount, props);
  self.topIndex = self.listNav.top;
  screen.list(props);
}

void PlusBatteryActivity::render(RenderLock&&) {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  // Subtitled rows are taller than the list's estimate: rebuild until the measured page is stable.
  for (int pass = 0; pass < 4; ++pass) {
    renderer.clearScreen();
    if (mappedInput.hasTouchHardware()) {
      TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_BATTERY), false);
    } else {
      GUI.drawHeader(renderer, header, tr(STR_BATTERY));
    }
    renderUiApp(app, uiTarget);
    topIndex = listNav.top;
    if (!listNav.consumeRebuildNeeded()) break;
  }
  if (chartBlockHeight()) {
    drawChart(TouchHeaderBackButton::contentTop(renderer, mappedInput) +
              UITheme::getInstance().getMetrics().verticalSpacing);
  }
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}

// The chart block: a title line, the plot, the screen-on / charging strip, the hour labels, a gap.
int PlusBatteryActivity::chartBlockHeight() const {
  if (history.size() < 2) return 0;
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  return small + renderer.getScreenHeight() / 6 + small / 2 + small + small;
}

// Android's battery chart in ink: the level over the last 24 hours as a line over a light fill (dark while charging;
// no fill and a dotted line while the reader was off), a black strip under it where the screen was on, hour labels
// in local time.
void PlusBatteryActivity::drawChart(const int top) const {
  namespace bh = battery_history;
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  const int left = metrics.contentSidePadding;
  const int axisW = renderer.getTextWidth(SMALL_FONT_ID, "100%") + small / 2;
  const int width = renderer.getScreenWidth() - 2 * left - axisW;
  const int plotTop = top + small;
  const int plotH = renderer.getScreenHeight() / 6;
  const int plotBottom = plotTop + plotH;
  const int stripTop = plotBottom + small / 4;
  const int stripH = small / 4 > 4 ? small / 4 : 4;
  if (width < 48) return;

  renderer.drawText(SMALL_FONT_ID, left, top, summary.fromCharge ? tr(STR_BAT_SINCE_CHARGE) : tr(STR_BAT_SINCE_START));

  // Gridlines at 0/50/100%, dotted, with their labels at the right.
  for (int pct = 0; pct <= 100; pct += 50) {
    const int y = plotBottom - pct * plotH / 100;
    for (int x = left; x < left + width; x += 6) renderer.drawLine(x, y, x + 1, y, true);
    char label[8];
    std::snprintf(label, sizeof(label), "%d%%", pct);
    renderer.drawText(SMALL_FONT_ID, left + width + small / 4, y - small / 2, label);
  }

  // One column per pixel: the level and the kind of time at that moment (-1: nothing recorded).
  const uint32_t from = chartFrom, span = chartTo - chartFrom;
  if (span == 0) return;
  std::vector<int8_t> level(static_cast<size_t>(width), -1);
  std::vector<uint8_t> kind(static_cast<size_t>(width), 0);
  auto columnOf = [&](const uint32_t t) {
    return static_cast<int>(static_cast<uint64_t>(t - from) * static_cast<uint64_t>(width) / span);
  };
  bh::forEachSegment(history.data(), history.size(), from, historyNow, standbyLimitS,
                     [&](const uint32_t t0, const uint32_t t1, const int l0, const int l1, const bh::Kind k) {
                       const int x0 = columnOf(t0);
                       int x1 = columnOf(t1);
                       if (x1 >= width) x1 = width - 1;
                       if (x0 > x1) return;
                       for (int x = x0; x <= x1; ++x) {
                         const int l = x1 == x0 ? l1 : l0 + (l1 - l0) * (x - x0) / (x1 - x0);
                         level[static_cast<size_t>(x)] = static_cast<int8_t>(l < 0 ? 0 : l > 100 ? 100 : l);
                         kind[static_cast<size_t>(x)] = static_cast<uint8_t>(k);
                       }
                     });

  auto yOf = [&](const int l) { return plotBottom - l * plotH / 100; };
  for (int x = 0; x < width; ++x) {
    const int l = level[static_cast<size_t>(x)];
    if (l < 0) continue;
    const auto k = static_cast<bh::Kind>(kind[static_cast<size_t>(x)]);
    const int y = yOf(l);
    if (k != bh::Kind::Off && plotBottom > y) {
      renderer.fillRectDither(left + x, y, 1, plotBottom - y,
                              k == bh::Kind::Charging ? Color::DarkGray : Color::LightGray);
    }
    if (k == bh::Kind::ScreenOn) renderer.fillRect(left + x, stripTop, 1, stripH, true);
    if (k == bh::Kind::Charging) renderer.fillRectDither(left + x, stripTop, 1, stripH, Color::DarkGray);
  }
  // The level line, 3 px; dotted (every other 6 px) while off.
  for (int x = 1; x < width; ++x) {
    const int a = level[static_cast<size_t>(x - 1)], b = level[static_cast<size_t>(x)];
    if (a < 0 || b < 0) continue;
    if (static_cast<bh::Kind>(kind[static_cast<size_t>(x)]) == bh::Kind::Off && (x / 6) % 2) continue;
    renderer.drawLine(left + x - 1, yOf(a), left + x, yOf(b), 3, true);
  }
  // The prediction: a dotted line from the level now down to 0% at the gauge's time to empty.
  if (projectEndT > historyNow) {
    const int x0 = columnOf(historyNow);
    int x1 = columnOf(projectEndT);
    if (x1 >= width) x1 = width - 1;
    for (int x = x0; x < x1; x += 8) {
      const int l = static_cast<int>(nowSoc) - static_cast<int>(nowSoc) * (x - x0) / (x1 - x0);
      renderer.fillRect(left + x, yOf(l) - 1, 3, 3, true);
    }
  }
  renderer.drawLine(left, plotBottom, left + width - 1, plotBottom, true);

  // Time labels in local time, with dotted verticals: hours every 6 or 12 hours, or dates at midnight on a long cycle.
  const int offsetS = (static_cast<int>(SETTINGS.clockUtcOffsetQ) - 48) * 15 * 60;
  const int64_t localFrom = static_cast<int64_t>(from) + offsetS;
  const int labelTop = stripTop + stripH + small / 4;
  const int64_t step = span <= 30 * 3600 ? 6 * 3600 : span <= 3 * 24 * 3600 ? 12 * 3600 : 24 * 3600;
  for (int64_t mark = (localFrom / step + 1) * step; mark < localFrom + span; mark += step) {
    const int x = left + static_cast<int>((mark - localFrom) * width / span);
    for (int y = plotTop; y < plotBottom; y += 6) renderer.drawLine(x, y, x, y + 1, true);
    char label[8];
    if (step < 24 * 3600) {
      std::snprintf(label, sizeof(label), "%02d:00", static_cast<int>(mark / 3600 % 24));
    } else {
      const time_t day = static_cast<time_t>(mark);
      struct tm tmv {};
      gmtime_r(&day, &tmv);  // mark is already local
      std::snprintf(label, sizeof(label), "%02d/%02d", tmv.tm_mday, tmv.tm_mon + 1);
    }
    const int w = renderer.getTextWidth(SMALL_FONT_ID, label);
    int lx = x - w / 2;
    if (lx < left) lx = left;
    if (lx + w > left + width) lx = left + width - w;
    renderer.drawText(SMALL_FONT_ID, lx, labelTop, label);
  }
}
