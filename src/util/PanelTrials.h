#pragma once

#include <HalDisplay.h>

#include <cstdint>

#include "CrossPointSettings.h"

// Changes to how the panel is driven that nobody has judged on a real screen yet. Each is one bit of the hidden
// setting "panelTrials" (0 = every reader draws as before; no row in Settings): put the sum of the wanted bits in
// /.crosspoint/crossink-settings.json ("panelTrials": 1) and restart.
namespace panel_trials {
enum Bit : uint8_t {
  // Desk and the download / transfer screens drive only what changed (PLAN 169). UC8279 X4 Pro / X4 Classic: only the
  // changed rectangle is sent and scanned; UC8179: whole frames, no drive for pixels that stay. No effect elsewhere.
  CHANGED_AREA = 1 << 0,
  // Bits 2, 4 and 8 are the SDK driver's (PanelDriver::Trial, PLAN 170): 2 a clean refresh from white on the X4 and
  // X4 Pro, 4 reader page turns that leave held pixels alone there (not on UC8279 0x68), 8 balanced first clean on the
  // X3 with UC8279d.
  // The sleep image goes over a white clean refresh instead of straight over the last screen (PLAN 170; one more Half
  // refresh per sleep). Not on the Metalio Plus, which has its own (plus_clean).
  SLEEP_FROM_WHITE = 1 << 4,
};

inline bool on(const Bit bit) { return (SETTINGS.panelTrials & bit) != 0; }

// For a screen that repaints a small part again and again. Ask before each refresh, turn it off when the screen goes.
inline void changedAreaOnly([[maybe_unused]] const bool wanted) {
#ifndef SIMULATOR
  if (on(CHANGED_AREA)) display.setFastRefreshDiffWindow(wanted);
#endif
}
}  // namespace panel_trials
