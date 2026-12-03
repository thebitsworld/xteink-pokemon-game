#pragma once
// Metalio Plus: this unit's panel VCOM from the factory record in the Bluetooth/audio chip (slot 470; findings in
// docs/development/metalio-e-ink4-plus.md "Panel VCOM"). The read takes a few seconds on UART1, so it runs in a
// background task after boot; the value it finds is cached in NVS (namespace "plus_vcom") so the next boot's first
// frame already runs at it. The chip's record outranks every other source (BoardMetalioPlus setBleChipVcomMv), and
// nothing here ever writes to the chip. Every call does nothing on other readers.

namespace plus_vcom {

// Before display.begin(): hands the value cached by an earlier boot to the board, so the first power-up uses it.
void loadCached();
// After setup: reads the chip once in a background task (no-op when already started this boot).
void startRead();
// CMD:BOARD lines: what was cached, what the chip said, which VCOM runs.
void reportLines(void (*emit)(const char* line));

}  // namespace plus_vcom
