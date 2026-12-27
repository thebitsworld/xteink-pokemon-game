#pragma once

// What the rest of the firmware asks read aloud in the open book (xteink-pokemon, CROSSINK_TTS; EpubReaderActivity).
// While the voice speaks, a Power press that would sleep the reader (Power set to Sleep, a key set to Sleep, or a short
// Power press with no action set) turns only the screen off: the light goes out, a lock screen stays on the panel and
// the reading goes on, chapter after chapter. Power turns it on again at the sentence being read. Once the voice has
// ended or is paused the lock screen stays and the usual idle sleep follows. All of it runs on the main loop, except
// screenOff(), which any task may call.

#if CROSSINK_TTS

#include "CrossPointSettings.h"

namespace readaloud {

// The screen is off: only Power acts.
bool screenOff();
// The voice is between two chapters with the screen off: no idle sleep yet.
bool keepsAwake();
// The idle timer opens Desk in place of the book (Sleep opens Desk): the mode ends with the light still out.
void endScreenOffForDesk();
// A Power press with `action` (IGNORE: a short press with no action set). True when read aloud took it.
bool claimPowerPress(CrossPointSettings::SHORT_PWRBTN action);
// Before deep sleep: the mode ends with the light still out, and the frame buffer holds the page again for the sleep
// screens that keep it. `pageStays`: the sleep leaves that page on the panel (Quick Resume), so it is drawn cleanly.
void endScreenOffForSleep(bool pageStays);

}  // namespace readaloud

#endif  // CROSSINK_TTS
