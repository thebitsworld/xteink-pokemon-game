#pragma once

// What the rest of the firmware asks the open audiobook (xteink-pokemon, CROSSINK_AUDIOBOOK; AudiobookSession).
// A playing book keeps the reader awake on any screen (the idle timer neither sleeps it nor slows the CPU), and a
// Power press that would sleep it (Power set to Sleep, a key set to Sleep, or a short Power press with no action set)
// shows the "Now playing" lock screen instead while the sound goes on; Power on the lock screen returns to where the
// listener was. Once the sound stops (pause, end, sleep timer) the usual sleep path applies again.

#if CROSSINK_AUDIOBOOK

#include "CrossPointSettings.h"

namespace audiobook {

// A book is playing (or the speaker is opening for it).
bool keepsAwake();
// The lock screen is up: only Power acts.
bool screenLocked();
// A Power press with `action` (IGNORE: a short press with no action set). True when the audiobook took it.
bool claimPowerPress(CrossPointSettings::SHORT_PWRBTN action);
// Main loop, every pass.
void tickSession();
// Read aloud and the AI call this before they open the speaker: a playing book pauses (and is saved).
void releaseSpeaker();
// Before deep sleep.
void stopForSleep();

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
