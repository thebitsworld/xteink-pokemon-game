#pragma once

// iCalendar (.ics, RFC 5545) for Desk's agenda (PLAN 59): the events of a short window out of a calendar of any size.
// The text is fed in pieces and never kept: one line (up to 1 KB), one event and the window's events are in memory.
// Pure logic, no I/O. Tested on the host (test/desk/IcsTest.cpp).
//
// Read: all-day and timed events, several days long too; UTC, TZID with the file's own VTIMEZONE (daylight saving
// included) and times without a zone (the reader's); folded lines and escaped text; DTEND or DURATION;
// RRULE FREQ=DAILY / WEEKLY / MONTHLY / YEARLY with INTERVAL, COUNT, UNTIL, WKST, BYDAY (also 2TU, -1FR), BYMONTHDAY,
// BYMONTH and BYSETPOS; EXDATE; single meetings of a series moved or cancelled (RECURRENCE-ID, STATUS:CANCELLED).
// Not read: RDATE, BYHOUR / BYMINUTE / BYSECOND / BYYEARDAY / BYWEEKNO, numbered BYDAY in a year without BYMONTH, hourly
// and faster rules (each such event shows once, at its start); RECURRENCE-ID with RANGE=THISANDFUTURE (that one
// meeting only); a TZID without a VTIMEZONE before it (taken as the reader's own time); to-dos, journals and alarms.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace desk {

// Times are the reader's local minutes since 1970-01-01.
struct AgendaEvent {
  int64_t start = 0;
  int64_t end = 0;      // the first minute after it; = start when it has no length
  bool allDay = false;  // start and end are midnights
  std::string title;
};

class IcsParser {
 public:
  static constexpr size_t kMaxLine = 1024;
  static constexpr size_t kMaxTitle = 96;  // bytes

  // Events that touch [fromMinute, toMinute), at most maxEvents of them, the earliest.
  IcsParser(int64_t fromMinute, int64_t toMinute, int utcOffsetMinutes, size_t maxEvents);

  void feed(const char* data, size_t length);
  // Ask after finish(): whether the text was a calendar / had its end (a download cut short has not).
  bool sawCalendar() const { return sawCalendar_; }
  bool complete() const { return complete_; }
  // The events, by start time. Call once, after the last feed().
  std::vector<AgendaEvent> finish();

 private:
  enum class Kind : uint8_t { None, Date, Utc, Zoned, Floating };
  struct Time {
    Kind kind = Kind::None;
    int8_t zone = -1;
    int64_t wall = 0;  // minutes since 1970 on that clock
  };
  enum class Freq : uint8_t { None, Daily, Weekly, Monthly, Yearly, Unsupported };
  struct Rule {
    Freq freq = Freq::None;
    uint8_t weekStart = 0;     // 0 Monday
    uint8_t dayCount = 0;      // BYDAY entries
    uint8_t posCount = 0;      // BYSETPOS entries
    int16_t interval = 1;
    int32_t count = 0;         // 0: no COUNT
    uint32_t monthDays = 0;    // BYMONTHDAY 1..31 as bits 0..30
    uint32_t monthDaysBack = 0;  // -1..-31
    uint16_t months = 0;       // BYMONTH 1..12 as bits 0..11
    Time until;
    struct Day {
      int8_t nth;
      uint8_t weekday;
    } days[14];
    int16_t pos[4];
  };
  // One STANDARD or DAYLIGHT part of a VTIMEZONE.
  struct Observance {
    int64_t start = 0;  // wall time before the change
    int offset = 0;     // from UTC after it, minutes
    Rule rule;
  };
  struct Zone {
    uint32_t id = 0;  // hash of the TZID
    std::vector<Observance> parts;
  };
  struct ExDate {
    int64_t key;
    bool day;
  };
  struct Override {
    uint32_t uid;
    int64_t key;
    bool day;
  };
  struct Found {
    AgendaEvent event;
    uint32_t uid;
    int64_t key;
    int64_t wallDay;
    bool single;  // itself a moved meeting
  };
  enum class In : uint8_t { None, Event, TimeZone, ZonePart };

  void line();
  void property(const char* name, const std::string& params, const char* value);
  void endEvent();
  void endZonePart();
  static bool parseStamp(const char* value, Time& out);
  bool parseTime(const std::string& params, const char* value, Time& out);
  static bool parseRule(const char* value, Rule& out);
  int64_t toUtc(const Time& t) const;
  int zoneOffset(const Zone& zone, int64_t wall) const;
  static int64_t lastOnset(const Observance& part, int64_t wall);
  static uint32_t monthSet(const Rule& rule, int year, int month, int startDay);
  void emit(int64_t wall);
  template <typename Visit>
  static void expand(const Rule& rule, int64_t startDay, int64_t fromDay, int64_t toDay, Visit visit);

  const int64_t from_;
  const int64_t to_;
  const int utcOffset_;
  const size_t maxEvents_;

  std::string line_;
  bool lineEnded_ = false;
  bool sawCalendar_ = false;
  bool complete_ = false;

  In in_ = In::None;
  int nested_ = 0;  // depth inside a part that is skipped (alarms, to-dos)
  std::vector<Zone> zones_;
  Zone zone_;
  Observance part_;

  // The event being read.
  uint32_t uid_ = 0;
  Time start_, end_, recurrence_;
  int64_t duration_ = -1;
  bool cancelled_ = false;
  std::string title_;
  Rule rule_;
  std::vector<ExDate> exDates_;
  int64_t length_ = 0;

  std::vector<Found> found_;
  std::vector<Override> overrides_;
};

}  // namespace desk
