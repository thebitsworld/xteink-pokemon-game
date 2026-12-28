#pragma once

#include <HalDisplay.h>
#include <HalGPIO.h>

#include <cstdint>

#include "util/PanelTrials.h"

// Network workflows replace large parts of the screen as their state changes.
// X4-class panels use a single-pass clean refresh for those transitions;
// repeated renders within the same state (progress, signal strength, selection)
// remain fast, and drive only what changed where that trial is on.
class ScreenTransitionRefresh {
 public:
  ScreenTransitionRefresh() = default;
  ScreenTransitionRefresh(const ScreenTransitionRefresh&) = delete;
  ScreenTransitionRefresh& operator=(const ScreenTransitionRefresh&) = delete;
  ~ScreenTransitionRefresh() {
    if (hasRendered_) panel_trials::changedAreaOnly(false);
  }

  HalDisplay::RefreshMode modeFor(const uint8_t screenState) {
    const bool screenChanged = !hasRendered_ || screenState != lastScreenState_;
    lastScreenState_ = screenState;
    hasRendered_ = true;
    panel_trials::changedAreaOnly(true);
    return screenChanged && !gpio.deviceIsX3() ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
  }

 private:
  uint8_t lastScreenState_ = 0;
  bool hasRendered_ = false;
};
