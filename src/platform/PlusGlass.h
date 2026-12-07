#pragma once
// Metalio Plus: the wake after a light-sleep standby turns the page with A3 from the frame still on the glass instead
// of a blind clear (a whole-screen black/white flash), as thebitsworld/reader's wake path does. EpdiyLcd keeps the
// glass record in RTC memory, which the standby's soft restart keeps and a power-off loses; the 4 bpp frame itself
// goes to the SD card. A stale, short or missing file only fails the CRC match: the wake then clears as before.

namespace plus_glass {

// Last thing before sleep that touches the panel, with the SD card still up: copies the frame on the glass to the
// card and seals the glass record. False when nothing was sealed.
bool saveBeforeSleep();
// After display.begin() and before the first push of a wake: loads the frame as the panel's old image when it
// matches the sealed record (drives nothing). True when matched.
bool restoreAfterWake();
// What the last restoreAfterWake() found (Desk's battery log, "-g"): 0 not a standby wake, 1 matched, 2 no card / no
// file, 3 the driver already knew the glass (a push had run), 4 the frame on the card was not the sealed one.
int lastRestore();

}  // namespace plus_glass
