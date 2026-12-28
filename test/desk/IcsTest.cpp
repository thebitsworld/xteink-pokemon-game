// The iCalendar reader behind Desk's agenda (lib/Desk/Ics.h).
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "Ics.h"
#include "Reminders.h"

namespace {

int64_t at(int y, int m, int d, int h = 0, int mi = 0) {
  return static_cast<int64_t>(desk::daysFromCivil(y, m, d)) * 1440 + h * 60 + mi;
}

std::string when(const int64_t minute) {
  int y = 0, m = 0, d = 0;
  desk::civilFromDays(static_cast<int32_t>(minute / 1440), y, m, d);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02d-%02d %02d:%02d", m, d, static_cast<int>(minute % 1440 / 60),
                static_cast<int>(minute % 60));
  return buf;
}

// "12-28 09:00 Title|..." of the two weeks from Monday 2026-12-28, on a reader at UTC+7.
std::string read(const std::string& body, const size_t piece = 4096, const int offset = 420, const size_t max = 40,
                 int64_t from = at(2026, 12, 28), int days = 14) {
  const std::string text = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" + body + "END:VCALENDAR\r\n";
  desk::IcsParser parser(from, from + days * 1440, offset, max);
  for (size_t i = 0; i < text.size(); i += piece) parser.feed(text.data() + i, std::min(piece, text.size() - i));
  const auto events = parser.finish();
  EXPECT_TRUE(parser.sawCalendar() && parser.complete());
  std::string out;
  for (const auto& e : events) {
    out += (out.empty() ? "" : "|") + (e.allDay ? when(e.start).substr(0, 5) : when(e.start));
    if (e.end - e.start != (e.allDay ? 1440 : 60)) out += "+" + std::to_string(e.end - e.start);
    out += " " + e.title;
  }
  return out;
}

std::string event(const std::string& lines, const std::string& title = "A") {
  return "BEGIN:VEVENT\r\nUID:" + title + "\r\nSUMMARY:" + title + "\r\n" + lines + "END:VEVENT\r\n";
}
// An hour from 09:00 floating, on the given day, with a rule.
std::string daily(const std::string& day, const std::string& rule, const std::string& more = "") {
  return event("DTSTART:" + day + "T090000\r\nDTEND:" + day + "T100000\r\nRRULE:" + rule + "\r\n" + more);
}

const char* const kNewYork =
    "BEGIN:VTIMEZONE\r\nTZID:America/New_York\r\n"
    "BEGIN:DAYLIGHT\r\nTZOFFSETFROM:-0500\r\nTZOFFSETTO:-0400\r\nDTSTART:20070311T020000\r\n"
    "RRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2SU\r\nTZNAME:EDT\r\nEND:DAYLIGHT\r\n"
    "BEGIN:STANDARD\r\nTZOFFSETFROM:-0400\r\nTZOFFSETTO:-0500\r\nDTSTART:20071104T020000\r\n"
    "RRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=1SU\r\nTZNAME:EST\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n";

}  // namespace

TEST(Ics, TimesInUtcFloatingAndAllDay) {
  EXPECT_EQ(read(event("DTSTART:20261228T020000Z\r\nDTEND:20261228T030000Z\r\n")), "12-28 09:00 A");
  EXPECT_EQ(read(event("DTSTART:20261228T200000Z\r\nDURATION:PT1H\r\n")), "12-29 03:00 A");  // over midnight
  EXPECT_EQ(read(event("DTSTART:20261228T090000\r\nDTEND:20261228T103000\r\n")), "12-28 09:00+90 A");
  EXPECT_EQ(read(event("DTSTART;VALUE=DATE:20261231\r\nDTEND;VALUE=DATE:20270101\r\n")), "12-31 A");
  EXPECT_EQ(read(event("DTSTART;VALUE=DATE:20261231\r\n")), "12-31 A");
  EXPECT_EQ(read(event("DTSTART;VALUE=DATE:20261226\r\nDTEND;VALUE=DATE:20261230\r\n")), "12-26+5760 A");
  EXPECT_EQ(read(event("DTSTART:20261228T090000\r\n")), "12-28 09:00+0 A");
}

TEST(Ics, TheWindowsEdges) {
  // Ended as the window begins, begins as it ends.
  EXPECT_EQ(read(event("DTSTART:20261227T230000\r\nDTEND:20261228T000000\r\n")), "");
  EXPECT_EQ(read(event("DTSTART;VALUE=DATE:20261227\r\nDTEND;VALUE=DATE:20261228\r\n")), "");
  EXPECT_EQ(read(event("DTSTART:20270111T000000\r\nDTEND:20270111T010000\r\n")), "");
  EXPECT_EQ(read(event("DTSTART:20270110T230000\r\nDTEND:20270111T000000\r\n")), "01-10 23:00 A");
}

TEST(Ics, ZonesWithDaylightSaving) {
  const std::string winter =
      event("DTSTART;TZID=America/New_York:20261228T200000\r\nDTEND;TZID=America/New_York:20261228T210000\r\n");
  EXPECT_EQ(read(kNewYork + winter), "12-29 08:00 A");
  // A weekly meeting keeps its New York hour over the change of 2027-03-14.
  const std::string weekly = event(
      "DTSTART;TZID=\"America/New_York\":20260105T080000\r\nDURATION:PT1H\r\nRRULE:FREQ=WEEKLY;BYDAY=FR,MO\r\n");
  EXPECT_EQ(read(kNewYork + weekly, 4096, 420, 40, at(2027, 3, 12), 5), "03-12 20:00 A|03-15 19:00 A");
  // The hour of the change itself, and the days around November's.
  const std::string nov = event("DTSTART;TZID=America/New_York:20261031T013000\r\nDURATION:PT1H\r\nRRULE:FREQ=DAILY\r\n");
  EXPECT_EQ(read(kNewYork + nov, 4096, 0, 40, at(2026, 10, 31), 3), "10-31 05:30 A|11-01 05:30 A|11-02 06:30 A");
  // An unknown zone is the reader's own time; UTC by name needs no VTIMEZONE.
  EXPECT_EQ(read(event("DTSTART;TZID=Nowhere:20261228T090000\r\nDURATION:PT1H\r\n")), "12-28 09:00 A");
  EXPECT_EQ(read(event("DTSTART;TZID=Etc/UTC:20261228T020000\r\nDURATION:PT1H\r\n")), "12-28 09:00 A");
}

TEST(Ics, ZonesAsOutlookAndAppleWriteThem) {
  const std::string outlook =
      "BEGIN:VTIMEZONE\r\nTZID:W. Europe Standard Time\r\nBEGIN:STANDARD\r\nDTSTART:16010101T030000\r\n"
      "TZOFFSETFROM:+0200\r\nTZOFFSETTO:+0100\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10\r\nEND:STANDARD\r\n"
      "BEGIN:DAYLIGHT\r\nDTSTART:16010101T020000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\n"
      "RRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=3\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n";
  const std::string e = event("DTSTART;TZID=W. Europe Standard Time:20260601T090000\r\nDURATION:PT1H\r\nRRULE:FREQ=MONTHLY\r\n");
  EXPECT_EQ(read(outlook + e, 4096, 420, 40, at(2026, 12, 1), 1), "12-01 15:00 A");
  EXPECT_EQ(read(outlook + e, 4096, 420, 40, at(2026, 7, 1), 1), "07-01 14:00 A");
  // The whole history: old rules that ended, changes listed by RDATE, a zone that gave daylight saving up.
  std::string moscow = "BEGIN:VTIMEZONE\r\nTZID:Europe/Moscow\r\n";
  for (int y = 1981; y < 1993; ++y) {
    moscow += "BEGIN:DAYLIGHT\r\nTZOFFSETFROM:+0300\r\nTZOFFSETTO:+0400\r\nDTSTART:" + std::to_string(y) +
              "0401T000000\r\nEND:DAYLIGHT\r\n";
  }
  moscow +=
      "BEGIN:DAYLIGHT\r\nTZOFFSETFROM:+0300\r\nTZOFFSETTO:+0400\r\nDTSTART:19930328T020000\r\n"
      "RRULE:FREQ=YEARLY;UNTIL=20100327T230000Z;BYMONTH=3;BYDAY=-1SU\r\nEND:DAYLIGHT\r\n"
      "BEGIN:STANDARD\r\nTZOFFSETFROM:+0300\r\nTZOFFSETTO:+0400\r\nDTSTART:20110327T020000\r\nEND:STANDARD\r\n"
      "BEGIN:STANDARD\r\nTZOFFSETFROM:+0400\r\nTZOFFSETTO:+0300\r\nDTSTART:19931026T030000\r\n"
      "RDATE:20141026T020000\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n";
  EXPECT_EQ(read(moscow + event("DTSTART;TZID=Europe/Moscow:20261228T050000\r\nDURATION:PT1H\r\n")), "12-28 09:00 A");
}

TEST(Ics, FoldedLinesAndEscapes) {
  const std::string e =
      "BEGIN:VEVENT\r\nUID:x\r\nSUMMARY;LANGUAGE=vi:H\xE1\xBB\r\n \x8D" "p nh\r\n\t\xC3\xB3m\\, ph\xC3\xB2ng 2\\; l\xE1\xBA\xA7n 1\\nxong \\\\\r\n"
      "DESCRIPTION:" + std::string(5000, 'x') + "\r\nDTSTART:2026\r\n 1228T090000\r\nDTEND:20261228T100000\r\nEND:VEVENT\r\n";
  const std::string want = "12-28 09:00 H\xE1\xBB\x8Dp nh\xC3\xB3m, ph\xC3\xB2ng 2; l\xE1\xBA\xA7n 1 xong \\";
  for (const size_t piece : {1, 2, 3, 7, 64, 100000}) EXPECT_EQ(read(e, piece), want) << piece;
  // Lines that end in a bare line feed, and a title over the limit cut between letters.
  std::string title;
  for (int i = 0; i < 60; ++i) title += "\xE1\xBA\xA1";
  std::string lf = event("DTSTART:20261228T090000\r\nDURATION:PT1H\r\n", title);
  lf.erase(std::remove(lf.begin(), lf.end(), '\r'), lf.end());
  const std::string got = read(lf);
  EXPECT_EQ(got, "12-28 09:00 " + title.substr(0, 96));
}

TEST(Ics, WhatIsNotAnEventIsSkipped) {
  const std::string alarm = "BEGIN:VALARM\r\nTRIGGER:-PT15M\r\nDURATION:PT5M\r\nSUMMARY:Alarm\r\nEND:VALARM\r\n";
  EXPECT_EQ(read(event("DTSTART:20261228T090000\r\n" + alarm + "DTEND:20261228T100000\r\n")), "12-28 09:00 A");
  EXPECT_EQ(read("BEGIN:VTODO\r\nSUMMARY:T\r\nDTSTART:20261228T090000\r\nEND:VTODO\r\n"), "");
  EXPECT_EQ(read(event("DTSTART:20261228T090000\r\nSTATUS:CANCELLED\r\n")), "");
  EXPECT_EQ(read(event("DTSTART:20261332T090000\r\n")), "");
  EXPECT_EQ(read(event("DTSTART:junk\r\n")), "");
  desk::IcsParser html(0, 1440, 0, 10);
  const std::string page = "<!DOCTYPE html><html>Sign in</html>";
  html.feed(page.data(), page.size());
  EXPECT_TRUE(html.finish().empty());
  EXPECT_FALSE(html.sawCalendar());
}

TEST(Ics, Daily) {
  EXPECT_EQ(read(daily("20200101", "FREQ=DAILY;INTERVAL=5")), "12-30 09:00 A|01-04 09:00 A|01-09 09:00 A");
  EXPECT_EQ(read(daily("20261226", "FREQ=DAILY;COUNT=4")), "12-28 09:00 A|12-29 09:00 A");
  EXPECT_EQ(read(daily("20261226", "FREQ=DAILY;UNTIL=20261229")), "12-28 09:00 A|12-29 09:00 A");
  EXPECT_EQ(read(daily("20261226", "FREQ=DAILY;UNTIL=20261229T015959Z")), "12-28 09:00 A");
  EXPECT_EQ(read(daily("20261226", "FREQ=DAILY;UNTIL=20261229T020000Z")), "12-28 09:00 A|12-29 09:00 A");
  EXPECT_EQ(read(daily("20261228", "FREQ=DAILY;BYDAY=SA,SU")),
            "12-28 09:00 A|01-02 09:00 A|01-03 09:00 A|01-09 09:00 A|01-10 09:00 A");
}

TEST(Ics, Weekly) {
  EXPECT_EQ(read(daily("20250106", "FREQ=WEEKLY;BYDAY=WE,MO")),
            "12-28 09:00 A|12-30 09:00 A|01-04 09:00 A|01-06 09:00 A");
  EXPECT_EQ(read(daily("20250107", "FREQ=WEEKLY")), "12-29 09:00 A|01-05 09:00 A");
  // Every other week: which week counts depends on the day a week starts (RFC 5545's own example, moved here).
  EXPECT_EQ(read(daily("19970805", "FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=MO"), 4096, 0, 40, at(1997, 8, 1), 40),
            "08-05 09:00 A|08-10 09:00 A|08-19 09:00 A|08-24 09:00 A");
  EXPECT_EQ(read(daily("19970805", "FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=SU"), 4096, 0, 40, at(1997, 8, 1), 40),
            "08-05 09:00 A|08-17 09:00 A|08-19 09:00 A|08-31 09:00 A");
}

TEST(Ics, MonthlyAndYearly) {
  EXPECT_EQ(read(daily("20260831", "FREQ=MONTHLY")), "12-31 09:00 A");
  EXPECT_EQ(read(daily("20260131", "FREQ=MONTHLY"), 4096, 420, 40, at(2026, 2, 1), 60), "03-31 09:00 A");  // no 31 February
  EXPECT_EQ(read(daily("20260113", "FREQ=MONTHLY;BYDAY=2TU"), 4096, 420, 40, at(2027, 1, 1), 31), "01-12 09:00 A");
  EXPECT_EQ(read(daily("20260130", "FREQ=MONTHLY;BYDAY=-1FR")), "");
  EXPECT_EQ(read(daily("20260130", "FREQ=MONTHLY;BYDAY=-1FR"), 4096, 420, 40, at(2027, 1, 1), 31), "01-29 09:00 A");
  EXPECT_EQ(read(daily("20260130", "FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1")), "12-31 09:00 A");
  EXPECT_EQ(read(daily("20260115", "FREQ=MONTHLY;BYMONTHDAY=1,-1")), "12-31 09:00 A|01-01 09:00 A");
  EXPECT_EQ(read(daily("20001231", "FREQ=YEARLY")), "12-31 09:00 A");
  EXPECT_EQ(read(daily("20240229", "FREQ=YEARLY"), 4096, 420, 40, at(2027, 2, 1), 60), "");
  EXPECT_EQ(read(daily("20240229", "FREQ=YEARLY"), 4096, 420, 40, at(2028, 2, 1), 60), "02-29 09:00 A");
  EXPECT_EQ(read(daily("20001126", "FREQ=YEARLY;BYMONTH=1;BYDAY=1MO")), "01-04 09:00 A");
  EXPECT_EQ(read(daily("20250103", "FREQ=YEARLY;COUNT=3")), "01-03 09:00 A");
  EXPECT_EQ(read(daily("20240103", "FREQ=YEARLY;COUNT=3")), "");
}

TEST(Ics, RulesThatAreNotFollowedShowOnce) {
  EXPECT_EQ(read(daily("20261228", "FREQ=HOURLY")), "12-28 09:00 A");
  EXPECT_EQ(read(daily("20261228", "FREQ=DAILY;BYHOUR=9,15")), "12-28 09:00 A");
  EXPECT_EQ(read(daily("20261228", "FREQ=YEARLY;BYWEEKNO=1")), "12-28 09:00 A");
}

TEST(Ics, ExceptionsAndMovedMeetings) {
  EXPECT_EQ(read(daily("20261228", "FREQ=DAILY;COUNT=4", "EXDATE:20261229T090000,20261231T020000Z\r\n")),
            "12-28 09:00 A|12-30 09:00 A");
  EXPECT_EQ(read(daily("20261228", "FREQ=DAILY;COUNT=2", "EXDATE;VALUE=DATE:20261228\r\n")), "12-29 09:00 A");
  const std::string holiday =
      event("DTSTART;VALUE=DATE:20261228\r\nRRULE:FREQ=DAILY;COUNT=3\r\nEXDATE;VALUE=DATE:20261229\r\n");
  EXPECT_EQ(read(holiday), "12-28 A|12-30 A");
  // One meeting moved, one cancelled; written before or after the series.
  const std::string moved =
      "BEGIN:VEVENT\r\nUID:A\r\nSUMMARY:Moved\r\nRECURRENCE-ID:20261229T020000Z\r\nDTSTART:20261229T150000\r\n"
      "DTEND:20261229T160000\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:A\r\nSTATUS:CANCELLED\r\nRECURRENCE-ID:20261230T090000\r\nDTSTART:20261230T090000\r\n"
      "END:VEVENT\r\n";
  const std::string series = daily("20261228", "FREQ=DAILY;COUNT=4");
  const std::string want = "12-28 09:00 A|12-29 15:00 Moved|12-31 09:00 A";
  EXPECT_EQ(read(series + moved), want);
  EXPECT_EQ(read(moved + series), want);
  EXPECT_EQ(read(event("DTSTART:20261229T020000Z\r\nDURATION:PT1H\r\n", "B") + moved), "12-29 09:00 B|12-29 15:00 Moved");
}

TEST(Ics, KeepsTheEarliestOfTooMany) {
  std::string body;
  for (int i = 0; i < 300; ++i) {
    char day[16];
    std::snprintf(day, sizeof(day), "%02d%02d", 28 + (299 - i) % 3, (299 - i) % 24);
    body += event("DTSTART:202612" + std::string(day, 2) + "T" + std::string(day + 2, 2) + "0000\r\nDURATION:PT1H\r\n",
                  "E" + std::to_string(i));
  }
  desk::IcsParser parser(at(2026, 12, 28), at(2027, 1, 11), 0, 5);
  parser.feed(body.data(), body.size());
  const auto got = parser.finish();
  ASSERT_EQ(got.size(), 5u);
  for (const auto& e : got) EXPECT_EQ(e.start, at(2026, 12, 28));
}
