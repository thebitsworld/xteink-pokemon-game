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
  // X4 Pro, 4 reader page turns that leave held pixels alone there (not on UC8279 0x67-0x69), 8 one balanced clean
  // after a gray picture on the X3 with UC8279d.
  // The sleep image goes over a white clean refresh instead of straight over the last screen (PLAN 170; one more Half
  // refresh per sleep). Not on the Metalio Plus, which has its own (plus_clean). That added clean always starts from a
  // white OLD plane on the X4 and X4 Pro, bit 2 or not (AddedClean).
  SLEEP_FROM_WHITE = 1 << 4,
};

inline bool on(const Bit bit) { return (SETTINGS.panelTrials & bit) != 0; }

// For a screen that repaints a small part again and again. Ask before each refresh, turn it off when the screen goes.
inline void changedAreaOnly([[maybe_unused]] const bool wanted) {
#ifndef SIMULATOR
  if (on(CHANGED_AREA)) display.setFastRefreshDiffWindow(wanted);
#endif
}

// While alive, a clean refresh starts from white (bit 2's way) whatever the setting says: a clean to white from the
// inverse would drive every pixel towards white, and the picture's own clean then drives its white pixels there again.
class AddedClean {
 public:
  AddedClean() { apply(SETTINGS.panelTrials | CLEAN_FROM_WHITE); }
  ~AddedClean() { apply(SETTINGS.panelTrials); }
  AddedClean(const AddedClean&) = delete;
  AddedClean& operator=(const AddedClean&) = delete;

 private:
  static constexpr uint8_t CLEAN_FROM_WHITE = 1 << 1;  // PanelDriver::TRIAL_CLEAN_FROM_WHITE
  static void apply([[maybe_unused]] const uint8_t bits) {
#ifndef SIMULATOR
    display.setPanelTrials(bits);
#endif
  }
};
}  // namespace panel_trials
