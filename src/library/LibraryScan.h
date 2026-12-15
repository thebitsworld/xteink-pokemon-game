#pragma once

// The Library's book scan in the background (xteink-pokemon).
//
// The Library opens at once with the index it has; when the card may have changed (a cold boot, books copied over
// USB or Wi-Fi) the scan runs on its own task while the owner browses, and the Library shows the new index when it
// is ready. On the X3 / X4 (ESP32-C3, no PSRAM) it runs only while Home or the Library is on show and stops when
// anything else opens (a book needs the RAM); it starts over on the next visit. The X4 Pro and the Plus keep it
// waiting outside those screens and go on where it was.
//
// A book deleted on the reader leaves the index without a scan: bookRemoved() rewrites the index without its row.

#include <cstdint>
#include <string>

namespace library_scan {

// Main loop, every pass. `allowed`: the screen on show lets a scan run. `blocked`: USB Drive (or another owner of the
// card) is taking it: a running scan stops and lets go first. `userInput`: the owner did something (the simulator's
// deep sleep returns).
void tick(bool allowed, bool blocked, bool userInput);
// The screens a scan runs under: the tabs, the Library and its folders. Anything else (a book, a game, Wi-Fi) pauses
// it (X4 Pro, Plus) or stops it (X3 / X4).
bool screenAllowsScan(const char* name);
// Before a screen opens (ActivityManager): on the X3 / X4 a running scan stops first when the screen is not one of
// those, so a book opens with the scan's RAM given back.
void beforeScreen(const char* name);
// Before deep sleep: a running scan stops (it starts over after the wake if the card still needs one).
void suspendForSleep();
// A setting the scan reads at its start changed (Use book metadata): a running scan stops at its next poll and the
// next one starts with the new setting (the index must already be invalidated). Does not wait.
void restart();

struct Status {
  bool scanning = false;    // a full scan is running (or waiting outside the allowed screens)
  bool organizing = false;  // past the walk: sorting and writing
  uint16_t books = 0;       // books found so far
};
Status status();
// A scan or an index edit is running: the CPU clock stays up (main.cpp).
bool running();
// The index lists books by file name whose titles a scan has still to read (many books copied at once: the first
// scan lists them all quickly, the next reads them). main.cpp scans again at boot when this is set.
bool metadataReadPending();
// Around every screen render (ActivityManager): on the X4 Pro / Plus a running scan waits at its next stop until the
// render is done (and 300 ms more), so the screen's card reads do not queue behind the scan's.
void renderStarted();
void renderEnded();

// Library screens keep the index open while they show it. A finished scan waits until none has it open: a screen
// that sees installPending() closes its index (releaseIndex()), and opens the new one once installPending() is false.
void holdIndex();
void releaseIndex();
bool installPending();
// Moves at every installed index.
uint32_t generation();

// One line in /.crosspoint/library-scan-log.txt (and on serial): why scans start, how far they get, how long the main
// loop waited meanwhile (PLAN 153). Main loop only: the file write shares the card with the scan.
void scanLog(const char* format, ...) __attribute__((format(printf, 1, 2)));

// A book deleted (or moved away) on the reader: its row leaves the index without a scan, when the index is current.
void bookRemoved(const std::string& path);

}  // namespace library_scan
