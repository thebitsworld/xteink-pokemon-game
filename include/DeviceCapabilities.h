#pragma once

#include <HalGPIO.h>

#include "AppCapabilities.h"

// Current button-only images target X3/X4/X4 Classic. Use the image capability
// so a failed touch probe on another device cannot advertise front buttons.
inline constexpr bool deviceHasFrontButtons() { return !CROSSINK_APP_CAP_TOUCH; }

// Picco's physical slide switch locks screen input across the whole app.
// Host tests can exercise this policy without enabling Picco hardware drivers.
inline constexpr bool deviceUsesGlobalTouchscreenLock() {
#if FREEINK_DEVICE_PICCO || (defined(SIMULATOR) && defined(CROSSINK_SIMULATOR_GLOBAL_TOUCHSCREEN_LOCK))
  return true;
#else
  return false;
#endif
}

inline bool deviceHasEdgeSideButtons(const HalGPIO& gpio) {
#ifdef SIMULATOR
  return gpio.deviceIsX3();
#else
  return gpio.hasEdgeSideButtons();
#endif
}

// Portrait side-button geometry for orientation-aware menu and slider input.
// Keep the legacy side-button hint layout separate.
// xteink-pokemon: false on every reader. Upstream swapped the pairs on edge-button readers (X3, X4 Pro/Classic), so a
// menu's Up/Down were the front keys; the Inkdex UI moves with the side keys (Up/Down) and changes tab or value with
// the front ones (Left/Right), and the menus follow it (owner's report on the X3's reader menu, 2026-12-01). Landscape
// still swaps them in menuButton().
inline bool deviceUsesHorizontalSideButtonsForMenus(const HalGPIO& gpio) {
  (void)gpio;
  return false;
}

inline bool deviceUsesSideButtonHintGutters(const HalGPIO& gpio) {
  if (!deviceHasEdgeSideButtons(gpio)) return false;
#if CROSSINK_APP_CAP_TOUCH
  return !gpio.hasTouch();
#else
  return true;
#endif
}

// Touch readers can safely dedicate both side buttons to a chord because Back
// and Confirm remain available on-screen. X4 Classic has the same two edge
// buttons plus a separate four-button front cluster, so it has the same escape
// path without a touchscreen.
inline bool deviceSupportsSideButtonChord(const HalGPIO& gpio) {
#if FREEINK_DEVICE_EEGO_A4
  // EEGO reserves Up + Down for a hardware reset.
  return false;
#elif CROSSINK_APP_DEVICE_X4CLASSIC || defined(SIMULATOR_DEVICE_X4_CLASSIC)
  return true;
#else
  return gpio.hasTouch();
#endif
}
