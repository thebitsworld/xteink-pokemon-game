#pragma once

#include <cstdint>

#include "AppCapabilities.h"

// X4 Classic power-button log (PLAN 194, 2026-12-18): a reader reported that after Desk the X4 Classic only came back
// on with a held Power button. Nobody here has the reader, so each boot's reason, the wake press's hold check and
// Desk's exit decision go to /.crosspoint/power-log.txt for the owner to collect. A press that fails the hold check
// sleeps again before the card is up, so entries wait in RTC memory and are written at the next boot that mounts it.
#if CROSSINK_APP_DEVICE_X4CLASSIC && !defined(SIMULATOR)
#define CROSSINK_POWER_WAKE_LOG 1
#else
#define CROSSINK_POWER_WAKE_LOG 0
#endif

namespace power_wake_log {

#if CROSSINK_POWER_WAKE_LOG
// Early in setup(): the chip's reset reason, the sleep wakeup cause, whether a Desk battery run is armed, the "short
// press wakes" setting and whether Power is down now.
void noteBoot(int resetReason, int wakeCause, bool deskArmed, bool shortPressWakes, bool powerPressed);
// The wake press did not pass the hold check: the reader sleeps again (millis() then, about the press's length).
void noteSleepAgain(uint32_t uptimeMs);
// Desk's battery run ends on a press: held ms, and whether it powers off (long) or reopens Desk (short).
void noteDeskExit(uint32_t heldMs, bool powerOff, bool usb);
// A charger plugged in while asleep laid books out (runChargeBoot): how it ended (charging_layout::End) and millis().
void noteChargeBoot(uint8_t end, uint32_t uptimeMs);
// Once the card is mounted: writes the waiting entries.
void flush();
#else
inline void noteBoot(int, int, bool, bool, bool) {}
inline void noteSleepAgain(uint32_t) {}
inline void noteDeskExit(uint32_t, bool, bool) {}
inline void noteChargeBoot(uint8_t, uint32_t) {}
inline void flush() {}
#endif

}  // namespace power_wake_log
