#pragma once

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include <atomic>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Metalio Plus panel VCOM (Screen calibration > Panel VCOM): what runs and where it came from, an automatic
// TPS65185 kick-back measurement, the number from the panel's label, and back to the default. Values live in
// src/platform/PlusVcom; the factory record from the Bluetooth chip, when there is one, still outranks them.
class PlusVcomActivity final : public Activity {
  using UiApp = freeink::ui::FreeInkApp<16, 4>;

 public:
  PlusVcomActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int ROW_IN_USE = 0;
  static constexpr int ROW_MEASURE = 1;
  static constexpr int ROW_ENTER = 2;
  static constexpr int ROW_RESET = 3;
  static constexpr int ROW_COUNT = 4;

  ButtonNavigator buttonNavigator;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  freeink::ui::ListItem rows[ROW_COUNT]{};
  int selectedIndex = ROW_MEASURE;

  // A measurement starts once the "Measuring..." frame is on the panel: the measurement holds the render lock.
  bool measurePending = false;
  std::atomic<bool> measuringShown{false};

  char inUseValue[24] = {};
  char inUseSubtitle[64] = {};
  char measureSubtitle[96] = {};
  char enterValue[24] = {};

  void refreshTexts();
  void activate(int row);
  void runMeasurement();
  void enterValueFromLabel();
  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
};
