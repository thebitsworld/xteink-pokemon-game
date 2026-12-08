#pragma once
// Metalio Plus: a short buzz of the vibration motor (TCA9555 P0.3) as feedback for a touch on the screen or a front
// key. Strength from Settings > Controls > Vibration (CrossPointSettings::plusHaptics: 0 off, 1 weak, 2 medium,
// 3 strong). The motor is soft-PWM'd at a 20 ms period as inkdesk-metalio's metalio_vibe does (on 14 / 18 / 20 ms,
// pulses of 35 / 50 / 70 ms). The buzz runs on its own small task, so pulse() never blocks the caller.
// Every call does nothing on other readers.

namespace plus_haptics {

// One buzz at the strength set in Settings (nothing when it is off). A pulse while one is running is dropped.
void pulse();

// A strong buzz whatever the Vibration setting says: a reminder or an alarm ringing (ReminderAlertActivity).
void alarmPulse();

// Once per main-loop frame: a buzz on the frame a touch begins on the panel.
void tick();

}  // namespace plus_haptics
