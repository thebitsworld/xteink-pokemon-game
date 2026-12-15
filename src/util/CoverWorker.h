#pragma once

// Book covers made in the background (xteink-pokemon, PLAN 153), on readers with a second core and PSRAM (X4 Pro,
// Metalio Plus, the simulator).
//
// Owner's rule (2026-12-15): the book list comes first; covers are made behind it, only for the page on show, by a
// task of the lowest priority. A screen hands over the covers it is missing with want(), which replaces the earlier
// wish (a page turned: the new page's covers, in order). The task waits while the Library scan runs, for 2 s after a
// key or touch, and outside the tab screens (a book opening, USB Drive, sleep); a cover it was making is dropped and
// tried again later. Screens repaint when made() moves.
//
// The X3 / X4 (one core, little RAM) make covers on the main loop as before (cover_cache::make), after the scan.

#include <cstdint>
#include <string>
#include <vector>

class GfxRenderer;

namespace cover_worker {

struct Job {
  std::string bookPath;
  std::string coverTemplate;  // RecentBook::coverBmpPath
};

// True where the task exists: screens hand their covers to it instead of making them on the main loop.
bool enabled();

// The covers the screen on show is missing, most wanted first. Replaces the previous list. `place` names the screen
// in the cover log (a string literal).
void want(const char* place, std::vector<Job> jobs, GfxRenderer& renderer);

// Counts the covers made so far: a screen that saw it move repaints.
uint32_t made();

// Main loop, every pass (beside library_scan::tick): `allowed` = a tab screen is on show, `blocked` = USB Drive.
void tick(bool allowed, bool blocked, bool userInput);
// Before a screen opens: a cover in progress stops first when the screen is not a tab (a book needs the card).
void beforeScreen(const char* name);
// Before deep sleep.
void suspendForSleep();

}  // namespace cover_worker
