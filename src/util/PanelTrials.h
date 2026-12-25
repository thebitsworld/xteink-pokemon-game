#pragma once

#include <HalDisplay.h>

#include <cstdint>

#include "CrossPointSettings.h"

// Changes to how the panel is driven that nobody has judged on a real screen yet. Each is one bit of the hidden
// setting "panelTrials" (0 = every reader draws as before; no row in Settings): put the sum of the wanted bits in
// /.crosspoint/settings.json and restart.
namespace panel_trials {
enum Bit : uint8_t {
  // Desk and the download / transfer screens drive only what changed (PLAN 169). UC8279 X4 Pro / X4 Classic: only the
  // changed rectangle is sent and scanned; UC8179: whole frames, no drive for pixels that stay. No effect elsewhere.
  CHANGED_AREA = 1 << 0,
};

inline bool on(const Bit bit) { return (SETTINGS.panelTrials & bit) != 0; }

// For a screen that repaints a small part again and again. Ask before each refresh, turn it off when the screen goes.
inline void changedAreaOnly([[maybe_unused]] const bool wanted) {
#ifndef SIMULATOR
  if (on(CHANGED_AREA)) display.setFastRefreshDiffWindow(wanted);
#endif
}
}  // namespace panel_trials
