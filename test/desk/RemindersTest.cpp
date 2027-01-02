#include <gtest/gtest.h>

#include "Reminders.h"

using desk::Reminder;

namespace {
// Local minutes since 1970 for a date and time.
int64_t at(int y, int mo, int d, int h, int mi) { return static_cast<int64_t>(desk::daysFromCivil(y, mo, d)) * 1440 + h * 60 + mi; }
}  // namespace

TEST(Reminders, CivilDaysRoundTrip) {
  EXPECT_EQ(desk::daysFromCivil(1970, 1, 1), 0);
  EXPECT_EQ(desk::weekdayMon0(0), 3);  // Thursday
  const int32_t d = desk::daysFromCivil(2026, 12, 5);
  EXPECT_EQ(desk::weekdayMon0(d), 5);  // Saturday
  int y = 0, m = 0, day = 0;
  desk::civilFromDays(d, y, m, day);
  EXPECT_EQ(y, 2026);
  EXPECT_EQ(m, 12);
  EXPECT_EQ(day, 5);
  desk::civilFromDays(desk::daysFromCivil(2028, 2, 29), y, m, day);
  EXPECT_EQ(m, 2);
  EXPECT_EQ(day, 29);
}

TEST(Reminders, ParsesClockTimes) {
  int h = -1, m = -1;
  EXPECT_TRUE(desk::parseClockTime("7:05", &h, &m));
  EXPECT_EQ(h, 7);
  EXPECT_EQ(m, 5);
  EXPECT_TRUE(desk::parseClockTime("19h", &h, &m));
  EXPECT_EQ(h, 19);
  EXPECT_EQ(m, 0);
  EXPECT_TRUE(desk::parseClockTime("6h30", &h, &m));
  EXPECT_EQ(m, 30);
  EXPECT_TRUE(desk::parseClockTime("0730", &h, &m));
  EXPECT_EQ(h, 7);
  EXPECT_EQ(m, 30);
  EXPECT_FALSE(desk::parseClockTime("24:00", &h, &m));
  EXPECT_FALSE(desk::parseClockTime("7:60", &h, &m));
  EXPECT_FALSE(desk::parseClockTime("hello", &h, &m));
  EXPECT_FALSE(desk::parseClockTime("", &h, &m));
}

TEST(Reminders, ParsesDays) {
  uint8_t mask = 0xFF;
  EXPECT_TRUE(desk::parseDays("", &mask));
  EXPECT_EQ(mask, 0);
  EXPECT_TRUE(desk::parseDays("Weekdays", &mask));
  EXPECT_EQ(mask, desk::kDaysWeekdays);
  EXPECT_TRUE(desk::parseDays("mon,wed, Friday", &mask));
  EXPECT_EQ(mask, 0x15);
  EXPECT_TRUE(desk::parseDays("t7,cn", &mask));
  EXPECT_EQ(mask, desk::kDaysWeekends);
  EXPECT_FALSE(desk::parseDays("someday", &mask));
  EXPECT_EQ(desk::daysToken(0x15), "mon,wed,fri");
  EXPECT_EQ(desk::daysToken(desk::kDaysAll), "daily");
}

TEST(Reminders, FileRoundTrip) {
  const std::string text =
      "# comment\n"
      "07:00 weekdays alarm Wake up\r\n"
      "18:30 2026-12-24 reminder Call mum\n"
      "off 9:15 sat,sun Gym\n"
      "garbage line\n"
      "12:00 2026-02-30 bad date\n"
      "8:00 daily\n";
  const auto list = desk::parseReminders(text);
  ASSERT_EQ(list.size(), 4u);
  EXPECT_TRUE(list[0].alarm);
  EXPECT_EQ(list[0].label, "Wake up");
  EXPECT_EQ(list[0].days, desk::kDaysWeekdays);
  EXPECT_FALSE(list[1].alarm);
  EXPECT_EQ(list[1].days, 0);
  EXPECT_EQ(list[1].date, desk::daysFromCivil(2026, 12, 24));
  EXPECT_FALSE(list[2].enabled);
  EXPECT_FALSE(list[2].alarm);  // no kind: a reminder, the rest is the label
  EXPECT_EQ(list[2].label, "Gym");
  EXPECT_EQ(list[3].label, "");
  const auto again = desk::parseReminders(desk::formatReminders(list));
  ASSERT_EQ(again.size(), list.size());
  for (size_t i = 0; i < list.size(); ++i) EXPECT_EQ(desk::formatReminderLine(again[i]), desk::formatReminderLine(list[i]));
  EXPECT_EQ(desk::formatReminderLine(list[2]), "off 09:15 weekends reminder Gym");
}

TEST(Reminders, NextDueFollowsRepeatDays) {
  Reminder r;
  r.hour = 7;
  r.days = desk::kDaysWeekdays;
  // Saturday 2026-12-05 10:00 -> Monday 07:00.
  EXPECT_EQ(desk::nextDueMinute(r, at(2026, 12, 5, 10, 0)), at(2026, 12, 7, 7, 0));
  // Monday 06:59 -> the same day; at 07:00 exactly it is past (strictly after).
  EXPECT_EQ(desk::nextDueMinute(r, at(2026, 12, 7, 6, 59)), at(2026, 12, 7, 7, 0));
  EXPECT_EQ(desk::nextDueMinute(r, at(2026, 12, 7, 7, 0)), at(2026, 12, 8, 7, 0));
  r.enabled = false;
  EXPECT_EQ(desk::nextDueMinute(r, at(2026, 12, 7, 6, 0)), -1);
  Reminder once;
  once.hour = 18;
  once.date = desk::daysFromCivil(2026, 12, 24);
  EXPECT_EQ(desk::nextDueMinute(once, at(2026, 12, 5, 0, 0)), at(2026, 12, 24, 18, 0));
  EXPECT_EQ(desk::nextDueMinute(once, at(2026, 12, 24, 18, 0)), -1);
}

TEST(Reminders, DueBetweenCountsEachOnceAtItsLatest) {
  std::vector<Reminder> list(2);
  list[0].hour = 7;
  list[0].days = desk::kDaysAll;
  list[1].hour = 7;
  list[1].minute = 30;
  list[1].date = desk::daysFromCivil(2026, 12, 6);
  // A sleep over two mornings: the daily one once, at its latest.
  const auto due = desk::dueBetween(list, at(2026, 12, 5, 6, 0), at(2026, 12, 6, 8, 0));
  ASSERT_EQ(due.size(), 2u);
  EXPECT_EQ(due[0].index, 0);
  EXPECT_EQ(due[0].minute, at(2026, 12, 6, 7, 0));
  EXPECT_EQ(due[1].minute, at(2026, 12, 6, 7, 30));
  EXPECT_TRUE(desk::dueBetween(list, at(2026, 12, 6, 7, 0), at(2026, 12, 6, 7, 29)).empty());
  EXPECT_TRUE(desk::dueBetween(list, at(2026, 12, 6, 8, 0), at(2026, 12, 6, 8, 0)).empty());
  int64_t when = 0;
  EXPECT_EQ(desk::nextDue(list, at(2026, 12, 6, 7, 10), &when), 1);
  EXPECT_EQ(when, at(2026, 12, 6, 7, 30));
  // Rung: the one-off goes, the daily one stays.
  EXPECT_TRUE(desk::dropFiredOnce(list, due));
  ASSERT_EQ(list.size(), 1u);
  EXPECT_EQ(list[0].days, desk::kDaysAll);
}

TEST(Reminders, ASleepEndsForTheNextOne) {
  Reminder r;
  r.enabled = true;
  r.hour = 7;
  r.minute = 30;
  r.days = 0x7F;
  const std::vector<Reminder> list{r};
  // 7:28, 10 s left of the minute: past 7:29 and 2 s into 7:30.
  EXPECT_EQ(desk::sleepMsToNext(list, at(2026, 12, 7, 7, 27), at(2026, 12, 7, 7, 28), 10000), 72000u);
  // It came due on the way to sleep, also minutes ago: at once.
  EXPECT_EQ(desk::sleepMsToNext(list, at(2026, 12, 7, 7, 29), at(2026, 12, 7, 7, 30), 10000), 1000u);
  EXPECT_EQ(desk::sleepMsToNext(list, at(2026, 12, 7, 7, 29), at(2026, 12, 7, 7, 45), 10000), 1000u);
  // It rang (the minute was checked): the next day's, never again at once.
  EXPECT_EQ(desk::sleepMsToNext(list, at(2026, 12, 7, 7, 30), at(2026, 12, 7, 7, 30), 10000),
            1439u * 60000u + 12000u);
  EXPECT_EQ(desk::sleepMsToNext({}, at(2026, 12, 7, 7, 29), at(2026, 12, 7, 7, 30), 10000), 0u);
}

TEST(Reminders, SnoozeCrossesMidnight) {
  Reminder r;
  r.hour = 23;
  r.minute = 55;
  r.days = desk::kDaysAll;
  r.alarm = true;
  r.label = "Late";
  const Reminder s = desk::snoozed(r, at(2026, 12, 31, 23, 55), 10);
  EXPECT_EQ(s.days, 0);
  EXPECT_EQ(s.date, desk::daysFromCivil(2027, 1, 1));
  EXPECT_EQ(s.hour, 0);
  EXPECT_EQ(s.minute, 5);
  EXPECT_TRUE(s.alarm);
  EXPECT_EQ(s.label, "Late");
}

TEST(Reminders, VoiceToolsAddListCancel) {
  std::vector<Reminder> list;
  const int64_t now = at(2026, 12, 5, 21, 0);  // Saturday
  std::string answer;
  bool changed = false;
  // An alarm for 6:30 with no date: tomorrow.
  ASSERT_TRUE(desk::runReminderTool("set_alarm", {{"time", "6:30"}, {"label", "Wake up"}}, list, now, &answer, &changed));
  EXPECT_TRUE(changed);
  ASSERT_EQ(list.size(), 1u);
  EXPECT_TRUE(list[0].alarm);
  EXPECT_EQ(list[0].date, desk::daysFromCivil(2026, 12, 6));
  // A reminder in 20 minutes.
  ASSERT_TRUE(desk::runReminderTool("add_reminder", {{"text", "Tea"}, {"in_minutes", "20"}}, list, now, &answer, &changed));
  EXPECT_EQ(list[1].hour, 21);
  EXPECT_EQ(list[1].minute, 20);
  EXPECT_FALSE(list[1].alarm);
  // Repeating.
  ASSERT_TRUE(desk::runReminderTool("add_reminder", {{"text", "Pills"}, {"time", "08:00"}, {"days", "daily"}}, list,
                                    now, &answer, &changed));
  EXPECT_EQ(list[2].days, desk::kDaysAll);
  // Mistakes are answered, nothing added.
  EXPECT_FALSE(desk::runReminderTool("add_reminder", {{"time", "08:00"}}, list, now, &answer, &changed));
  EXPECT_FALSE(desk::runReminderTool("set_alarm", {{"time", "25:00"}}, list, now, &answer, &changed));
  EXPECT_FALSE(desk::runReminderTool("set_alarm", {{"time", "20:00"}, {"date", "today"}}, list, now, &answer, &changed));
  EXPECT_FALSE(desk::runReminderTool("set_alarm", {{"time", "20:00"}, {"days", "soon"}}, list, now, &answer, &changed));
  EXPECT_FALSE(changed);
  EXPECT_EQ(list.size(), 3u);
  ASSERT_TRUE(desk::runReminderTool("list_reminders", {}, list, now, &answer, &changed));
  EXPECT_NE(answer.find("1. 06:30 on 2026-12-06, alarm: Wake up"), std::string::npos);
  EXPECT_NE(answer.find("3. 08:00 every day, reminder: Pills (next: Sunday 2026-12-06)"), std::string::npos);
  // Cancel by label, then by number.
  ASSERT_TRUE(desk::runReminderTool("cancel_reminder", {{"text", "tea"}}, list, now, &answer, &changed));
  EXPECT_TRUE(changed);
  EXPECT_EQ(list.size(), 2u);
  EXPECT_FALSE(desk::runReminderTool("cancel_reminder", {{"number", "5"}}, list, now, &answer, &changed));
  ASSERT_TRUE(desk::runReminderTool("cancel_reminder", {{"number", "1"}}, list, now, &answer, &changed));
  ASSERT_EQ(list.size(), 1u);
  EXPECT_EQ(list[0].label, "Pills");
}

TEST(Reminders, RingHasSoundAndSilence) {
  const int rate = 16000;
  const size_t n = desk::ringCycleSamples(true, rate);
  EXPECT_EQ(n, 25600u);
  int loud = 0;
  for (size_t i = 0; i < 2400; ++i) loud = std::max(loud, std::abs(static_cast<int>(desk::ringSample(true, i, rate))));
  EXPECT_GT(loud, 8000);
  for (size_t i = 12000; i < n; i += 97) EXPECT_EQ(desk::ringSample(true, i, rate), 0);  // the pause
  EXPECT_EQ(desk::ringSample(false, 0, rate), 0);  // starts from silence (ramp)
}
