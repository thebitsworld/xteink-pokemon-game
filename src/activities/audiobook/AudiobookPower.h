#pragma once

// What the main loop asks the audiobook player (xteink-pokemon, CROSSINK_AUDIOBOOK): a playing book keeps the reader
// awake (the idle timer neither sleeps it nor slows the CPU), and a press that would sleep it (Power, or a key set to
// Sleep) shows the "Now playing" lock screen instead while the sound goes on; Power on the lock screen returns to the
// player. Once the sound stops (pause, end, sleep timer) the usual sleep path applies again.

#if CROSSINK_AUDIOBOOK

#include "CrossPointSettings.h"

namespace audiobook {

// A book is playing (or the speaker is opening for it).
bool keepsAwake();
// The lock screen is up: only Power acts.
bool screenLocked();
// A Power press (or another key's Sleep action) with `action`: true when the player took it.
bool claimPowerPress(CrossPointSettings::SHORT_PWRBTN action);

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
