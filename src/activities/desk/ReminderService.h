#pragma once

#if CROSSINK_DESK && CROSSINK_REMINDERS

#include <Reminders.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Reminders and alarms (PLAN 40) on the device: the list from /.crosspoint/reminders.txt (lib/Desk/Reminders.h has the
// format; the file can be edited from a PC and is read again every few minutes), the reader's local time, and which
// reminders came due. The main loop asks takeDue() each frame and opens ReminderAlertActivity for them; Desk's battery
// loop asks dueNow() at each tick and restarts into Desk for them; the sleep paths ask sleepMsToNext() for a timer
// wake. The last minute checked lives in RTC memory, so a restart (a Desk tick, the Plus's standby, a deep sleep on
// the X4 Pro) does not lose or repeat a reminder; a cold boot looks back two minutes.
namespace reminders {

constexpr const char* kPath = "/.crosspoint/reminders.txt";
constexpr int kSnoozeMinutes = 10;

// The reader's local time in minutes since 1970-01-01 (RTC + Settings' UTC offset); false without a set clock.
bool nowLocalMinute(int64_t* out);

// The list, read from the card on first use.
std::vector<desk::Reminder>& list();
void reload();
bool save();

// The reminder due soonest from now (index, minute); -1 for none.
int next(int64_t* atMinute);
// Whole minutes from now to the next reminder (0: this minute is past, it rings at the next); -1 for none.
int64_t minutesToNext();
// For a sleep: desk::sleepMsToNext from now. One due since the last takeDue() counts, which the next start's takeDue()
// takes, so it wakes the reader once.
uint64_t sleepMsToNext(uint32_t minuteLeftMs);

struct Due {
  desk::Reminder reminder;
  int64_t minute = 0;
  bool late = false;  // missed by more than a few minutes (the reader was off): shown, not rung
};
// Main loop: the reminders that came due since the last call (one-off ones leave the list). False when none.
bool takeDue(std::vector<Due>* out);
// Desk's battery loop: something is due since the last takeDue() (nothing is consumed).
bool dueNow();
// Snooze: a one-off copy of `r` kSnoozeMinutes from now.
void snooze(const desk::Reminder& r);

// The voice assistant's reminder tools (desk::runReminderTool on this list, saved when changed).
std::string runTool(const std::string& tool, const std::map<std::string, std::string>& args, bool* error);

}  // namespace reminders

#endif  // CROSSINK_DESK && CROSSINK_REMINDERS
