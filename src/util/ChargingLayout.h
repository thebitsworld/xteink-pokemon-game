#pragma once

#include <cstdint>

#include "ChargingLayoutPolicy.h"

class GfxRenderer;

// Lays books out while the reader sleeps on a charger (PLAN 212; Settings > System > Power & battery, off by default):
// the book being read, then the other unfinished EPUBs of the recent list, so they open and change chapters without
// waiting. A book whose layout crashed or hung twice is left out until it or the firmware changes (Tries). It runs between
// the sleep screen and deep sleep, with every other task stopped, and stops when Power wakes the reader or the cable
// goes; the pages of an unfinished chapter are kept. One line a run in /.crosspoint/charge-layout-log.txt. A charger plugged in while the reader sleeps starts it for the same work
// (runChargeBoot in main.cpp, PLAN 260).
namespace charging_layout {

enum class Trigger : uint8_t {
  GoingToSleep,
  PluggedInAsleep,  // ends after PLUGGED_IN_LIMIT_MS too; Power held down since the boot counts as a press
};

// Main task, after the last thing that uses the frame buffer and before the card goes down, without the render lock
// (the layout takes it). `stackBytes`: what laying
// out a chapter needs (the reader's render task).
// `reminderMs`: the next reminder is due then, nothing rings before this ends (0: none).
End run(GfxRenderer& renderer, uint32_t stackBytes, Trigger trigger = Trigger::GoingToSleep, uint64_t reminderMs = 0);

// The tries of a sleeping reader (Tries); which books to leave out is run()'s own affair.
// startTry: false when there have been enough, or it could not be written down.
bool startTry();
void endTry();
void forgetTries();

// One line in the log file.
void note(const char* text);

// Whether a press of Power is waiting that wakes the reader; a held one is followed to its end.
bool powerWakes(bool shortPressWakes);

}  // namespace charging_layout
