#pragma once

#include <cstdint>

// Settings > Display > Dark Mode Schedule on the device: the clock it needs and the switch itself.
// The times' logic: util/DarkModeSchedule.h.
namespace dark_schedule {
enum class Clock : uint8_t { Ready, None, NotSet };

// None: no clock chip (the X4). NotSet: the clock was never set, or lost its time.
Clock clockState();

// Applies a switch time that has passed since the last one applied (into SETTINGS only). Main task, holding the
// RenderLock or before the first render. True: save the settings.
bool apply();
}  // namespace dark_schedule
