#pragma once
// When to pulse the FT6336U touch chip's reset at init (question 207). The vendor and other firmware pulse it on EVERY
// init; tenor/reader currently pulses only after a soft restart. everyBoot = the TR_TOUCH_PULSE_EVERY_BOOT flag (off by
// default until the founder tries deep sleep, 2026-11-19).
#include <cstdint>

// The FT6336U touch chip hibernates before deep sleep (the original reader's deep-sleep path), and RST is pulsed on wake
// (P1.2, shared with the 4G module). Off until the sleep current is measured on a unit (N032).
#ifndef TR_TOUCH_HIBERNATE
#define TR_TOUCH_HIBERNATE 0
#endif

namespace freeink::metalio_plus {

enum class BootReason : uint8_t { Software, PowerOn, DeepSleep, Other };

// FT6336U: address, power mode register (ID_G_PMODE), hibernate value. Only an RST pulse brings it out of hibernate.
constexpr uint8_t TOUCH_ADDR = 0x38, TOUCH_REG_PMODE = 0xA5, TOUCH_PMODE_HIBERNATE = 0x03;

// timerWake: a wake by the light-sleep timer goes straight back to sleep, so the 310 ms pulse only costs battery and can
// swallow the press that wakes the unit.
// touchHibernated: the TR_TOUCH_HIBERNATE flag. The chip may have hibernated, so every boot must pulse, timer wakes
// included (on the cable the unit keeps running), as must a panic, watchdog or brown-out that slips in between the
// hibernate command and the sleep.
inline bool shouldPulseTouchReset(BootReason reason, bool everyBoot, bool timerWake, bool touchHibernated) {
  // Soft restart: the existing behaviour, the flags do not change it.
  if (reason == BootReason::Software) return true;  // TOUCH_PULSE_1
  if (touchHibernated) return true;  // TOUCH_PULSE_4
  if (!everyBoot) return false;                     // TOUCH_PULSE_2
  return !timerWake;                                // TOUCH_PULSE_3
}

}  // namespace freeink::metalio_plus
