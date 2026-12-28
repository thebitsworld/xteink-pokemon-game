#pragma once

#include <cstdint>

class GfxRenderer;

// Lays books out while the reader sleeps on a charger (PLAN 212; Settings > System > Power & battery, off by default):
// the book being read, then the other unfinished EPUBs of the recent list, so they open and change chapters without
// waiting. It runs between the sleep screen and deep sleep, with every other task stopped, and stops when Power wakes
// the reader or the cable goes; the pages of an unfinished chapter are kept. One line a run in
// /.crosspoint/charge-layout-log.txt.
namespace charging_layout {

enum class End : uint8_t {
  NotRun,    // off, no cable, no card
  Done,      // nothing left to lay out
  Unplugged,
  Woken,     // Power: the reader must start again instead of going to sleep
  Stuck,     // it did not stop in time and still holds the card and the render lock: only a restart helps
};

// Main task, after the last thing that uses the frame buffer and before the card goes down, without the render lock
// (the layout takes it). `stackBytes`: what laying
// out a chapter needs (the reader's render task).
End run(GfxRenderer& renderer, uint32_t stackBytes);

}  // namespace charging_layout
