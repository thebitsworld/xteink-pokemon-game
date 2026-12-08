#pragma once

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include "activities/Activity.h"
#include "platform/PlusBattery.h"

// Metalio Plus: Settings > System > Device > Battery. What the BQ27220 gauge and the CX25601N charger report (charge
// level, charging state and input, voltage, current, temperature, health, cycles, time to full/empty), read-only, read
// again every few seconds while the page is open (src/platform/PlusBattery). Nothing to select: Back leaves.
class PlusBatteryActivity final : public Activity {
  using UiApp = freeink::ui::FreeInkApp<4, 4>;

 public:
  PlusBatteryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int kMaxRows = 9;
  static constexpr unsigned long kRefreshMs = 5000;

  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  freeink::ui::ListItem rows[kMaxRows]{};
  int rowCount = 0;
  unsigned long lastReadMs = 0;

  char levelValue[12] = {};
  char levelSubtitle[48] = {};
  char stateSubtitle[64] = {};
  char voltageValue[16] = {};
  char currentValue[16] = {};
  char tempValue[16] = {};
  char healthValue[12] = {};
  char healthSubtitle[48] = {};
  char cyclesValue[8] = {};
  char timeValue[24] = {};

  // Rebuilds the rows from a reading; true when any text changed.
  bool refresh(const plus_battery::Reading& r);
  static void listScreen(UiApp::ScreenType& screen, void* user);
};
