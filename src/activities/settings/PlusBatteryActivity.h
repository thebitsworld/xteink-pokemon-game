#pragma once

#include <BatteryHistory.h>
#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include "activities/Activity.h"
#include "platform/PlusBattery.h"

#include <vector>

// Metalio Plus: Settings > System > Device > Battery. What the BQ27220 gauge and the CX25601N charger report (charge
// level, charging state and input, voltage, current, temperature, health, cycles, time to full/empty), read-only, read
// again every few seconds while the page is open (src/platform/PlusBattery). Nothing to select: a swipe (or Up/Down)
// scrolls the rows, Back leaves.
// Above the rows, the charge level since the last full charge with the screen-on and charging times and a dotted
// projection to empty (src/platform/PlusBatteryHistory), and rows for the time since that charge.
class PlusBatteryActivity final : public Activity {
  using UiApp = freeink::ui::FreeInkApp<4, 4>;

 public:
  PlusBatteryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int kMaxRows = 12;
  static constexpr uint32_t kMinChartSpanS = 6 * 3600;
  static constexpr unsigned long kRefreshMs = 5000;

  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  freeink::ui::ListItem rows[kMaxRows]{};
  int rowCount = 0;
  freeink::ui::ListNav listNav;  // scrolling only: no row is ever selected
  int topIndex = 0;
  unsigned long lastReadMs = 0;

  char levelValue[12] = {};
  char levelSubtitle[48] = {};
  char stateSubtitle[64] = {};
  char voltageValue[16] = {};
  char currentValue[16] = {};
  char tempValue[16] = {};
  char healthValue[12] = {};
  char learnSubtitle[96] = {};
  const char* learnValue = nullptr;
  char healthSubtitle[48] = {};
  char cyclesValue[8] = {};
  char timeValue[24] = {};

  // History (read once on entry): the samples of the chart's window and since the last charge, and its rows' texts.
  std::vector<battery_history::Sample> history;
  battery_history::Summary summary;
  uint32_t historyNow = 0;
  uint32_t chartFrom = 0, chartTo = 0;  // the chart's time axis
  uint32_t projectEndT = 0;             // the gauge's time to empty from now (0: none)
  uint8_t nowSoc = 0;
  uint32_t standbyLimitS = 0;
  char sinceValue[24] = {};
  char sinceSubtitle[48] = {};
  char onValue[24] = {};
  char onSubtitle[64] = {};

  void loadHistory(const plus_battery::Reading& r);
  int chartBlockHeight() const;
  void drawChart(int top) const;
  // Rebuilds the rows from a reading; true when any text changed.
  bool refresh(const plus_battery::Reading& r);
  static void listScreen(UiApp::ScreenType& screen, void* user);
};
