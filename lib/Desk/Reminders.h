#pragma once

// Reminders and alarms (Desk, PLAN 40): the list kept on the card in /.crosspoint/reminders.txt (one per line, so it
// can be edited from a PC), when each one is due, and the voice assistant's reminder tools. Pure logic on local
// minutes since 1970-01-01 (the reader's clock plus its UTC offset); no I/O. Tested on the host (test/desk).
//
// The file, one reminder per line ("#" starts a comment):
//   HH:MM  when  kind  label
//   when:  daily | weekdays | weekends | mon,tue,... (days, comma separated) | YYYY-MM-DD (once, that day)
//   kind:  alarm (rings until dismissed, up to a minute) | reminder (a short chime); optional, default reminder
//   A line that starts with "off" is kept but never rings.
// e.g. "07:00 weekdays alarm Wake up", "18:30 2026-12-24 reminder Call mum".

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace desk {

constexpr uint8_t kDaysAll = 0x7F;       // bit 0 Monday ... bit 6 Sunday
constexpr uint8_t kDaysWeekdays = 0x1F;  // Monday to Friday
constexpr uint8_t kDaysWeekends = 0x60;  // Saturday, Sunday
constexpr size_t kMaxReminders = 40;
constexpr size_t kMaxReminderLabel = 80;  // bytes

struct Reminder {
  uint8_t hour = 0, minute = 0;
  uint8_t days = 0;   // repeat days (kDays*); 0 = once, on `date`
  int32_t date = 0;   // once: local days since 1970-01-01
  bool alarm = false;  // alarm: rings until dismissed; reminder: a short chime
  bool enabled = true;
  std::string label;
};

// Calendar helpers on days since 1970-01-01 (proleptic Gregorian).
int32_t daysFromCivil(int year, int month, int day);
void civilFromDays(int32_t days, int& year, int& month, int& day);
// 0 Monday ... 6 Sunday.
int weekdayMon0(int32_t days);

// "7:05", "07:05", "7h05", "19h", "7.30", "7" (a bare hour); false when it is not a time of day.
bool parseClockTime(const std::string& text, int* hour, int* minute);
// "daily" / "every day", "weekdays", "weekends", "mon,wed,fri" (also "t2".."t7", "cn"); "" or "once" -> 0.
bool parseDays(const std::string& text, uint8_t* mask);
// The file's token for a repeat: "daily", "weekdays", "weekends" or "mon,wed,fri".
std::string daysToken(uint8_t mask);
// "YYYY-MM-DD".
bool parseDate(const std::string& text, int32_t* days);

bool parseReminderLine(const std::string& line, Reminder* out);
std::string formatReminderLine(const Reminder& r);
std::vector<Reminder> parseReminders(const std::string& text);
// The whole file: a short header explaining the format, then one line per reminder.
std::string formatReminders(const std::vector<Reminder>& list);

// The first minute after `afterMinute` at which `r` rings; -1 for none (off, or once and past).
int64_t nextDueMinute(const Reminder& r, int64_t afterMinute);
// The reminder due soonest after `afterMinute` (its index, the minute in `atMinute`); -1 for none.
int nextDue(const std::vector<Reminder>& list, int64_t afterMinute, int64_t* atMinute);

struct DueReminder {
  int index = -1;
  int64_t minute = 0;  // the latest time it was due in the range
};
// The reminders due in (fromExcl, toIncl], in list order, each once.
std::vector<DueReminder> dueBetween(const std::vector<Reminder>& list, int64_t fromExcl, int64_t toIncl);
// How long the reader may sleep before a reminder: until the next one after `nowMinute`, of whose minute `minuteLeftMs`
// are left, and 2 s more. One due since `checkedMinute` that did not ring yet: a second. 0: none.
uint64_t sleepMsToNext(const std::vector<Reminder>& list, int64_t checkedMinute, int64_t nowMinute, uint32_t minuteLeftMs);
// After they rang: one-off reminders among `due` are removed (repeating ones stay). True when the list changed.
bool dropFiredOnce(std::vector<Reminder>& list, const std::vector<DueReminder>& due);
// A one-off copy of `r` for `minutes` after `nowMinute` (Snooze).
Reminder snoozed(const Reminder& r, int64_t nowMinute, int minutes);

// "07:00" and, for the screen, when it repeats is the caller's (it needs translated day names).
std::string clockText(const Reminder& r);

// ---- The voice assistant's tools: set_alarm, add_reminder, list_reminders, cancel_reminder --------------------

// Runs one of the reminder tools on `list` at `nowMinute` with the call's arguments (all text, as AiToolArgs). The
// answer is English for the model. `changed`: the list was changed (save it). False with the answer as the error.
bool runReminderTool(const std::string& tool, const std::map<std::string, std::string>& args,
                     std::vector<Reminder>& list, int64_t nowMinute, std::string* answer, bool* changed);
// One reminder in words for the model: "07:00 on weekdays, alarm: Wake up (next: Monday 2026-12-07 07:00)".
std::string describeReminder(const Reminder& r, int64_t nowMinute);

// ---- The ring ---------------------------------------------------------------------------------------------------

// One cycle of the ring's sound, `rate` samples a second: an alarm is three short beeps and a pause (1.6 s), a
// reminder a two-note chime and a pause (2 s). Sample `i` of the cycle (i < ringCycleSamples).
size_t ringCycleSamples(bool alarm, int rate);
int16_t ringSample(bool alarm, size_t i, int rate);

}  // namespace desk
