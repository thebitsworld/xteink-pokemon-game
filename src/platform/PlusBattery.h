#pragma once

#include <PlusBatteryLogic.h>

// Metalio E-INK4 Plus: the BQ27220 gauge and the CX25601N charger, read-only (decoding in lib/PlusBattery). Each
// register is one read under the shared bus lock (metalio_plus::i2cLock); nothing is ever written to either chip.
// Off the Plus, and in the Plus simulator, read() fills fixed sample values so the battery page can be laid out.
namespace plus_battery {

// True on the Plus (real chips) and in the Plus simulator (sample values).
bool supported();

// Reads every register once, ~15 short transfers. Call from the app task, at most every few seconds. Returns false
// when neither chip answered.
bool read(Reading& out);

// CMD:BOARD lines (test builds): one line with the raw values.
void reportLines(void (*emit)(const char* line));

}  // namespace plus_battery
