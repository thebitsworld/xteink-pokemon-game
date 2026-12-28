#include "Ics.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <cstring>

#include "Reminders.h"

namespace desk {

namespace {

constexpr int64_t kDay = 1440;
constexpr int64_t kNever = INT64_MIN;
constexpr size_t kMaxZones = 32;
constexpr size_t kMaxZoneParts = 6;
constexpr size_t kMaxExDates = 64;
constexpr size_t kMaxOverrides = 128;
// Dates kept for EXDATE and RECURRENCE-ID: this far around the window (a long event may start well before it).
constexpr int64_t kKeyMargin = 60 * kDay;
constexpr size_t kSpare = 24;  // events kept over the most asked for: moved meetings are taken out at the end

int64_t floorDiv(const int64_t a, const int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

uint32_t hashOf(const char* s, const size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<uint8_t>(s[i])) * 16777619u;
  return h == 0 ? 1 : h;
}

char upper(const char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; }

bool same(const char* a, const char* b) {
  while (*a != '\0' && upper(*a) == *b) ++a, ++b;
  return *a == '\0' && *b == '\0';
}

// n digits at s, -1 when they are not digits.
int digits(const char* s, const int n) {
  int v = 0;
  for (int i = 0; i < n; ++i) {
    if (s[i] < '0' || s[i] > '9') return -1;
    v = v * 10 + (s[i] - '0');
  }
  return v;
}

int daysInMonth(const int year, const int month) {
  return daysFromCivil(month == 12 ? year + 1 : year, month == 12 ? 1 : month + 1, 1) - daysFromCivil(year, month, 1);
}

int weekdayCode(const char* s) {
  static const char* const kNames[7] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
  for (int i = 0; i < 7; ++i) {
    if (upper(s[0]) == kNames[i][0] && upper(s[1]) == kNames[i][1]) return i;
  }
  return -1;
}

// A parameter's value ("TZID" of ";TZID=Europe/Paris;VALUE=DATE"), without quotes; empty when it is not there.
std::string param(const std::string& params, const char* name) {
  const size_t n = std::strlen(name);
  size_t at = 0;
  while (at < params.size()) {
    size_t end = at;
    bool quoted = false;
    while (end < params.size() && (quoted || params[end] != ';')) {
      if (params[end] == '"') quoted = !quoted;
      ++end;
    }
    const size_t eq = params.find('=', at);
    if (eq != std::string::npos && eq < end && eq - at == n) {
      bool match = true;
      for (size_t i = 0; i < n; ++i) match = match && upper(params[at + i]) == name[i];
      if (match) {
        std::string value = params.substr(eq + 1, end - eq - 1);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        return value;
      }
    }
    at = end + 1;
  }
  return "";
}

// "P1DT2H30M", "PT45M", "P2W" in minutes; -1 when it is none (or runs backwards).
int64_t parseDuration(const char* s) {
  if (*s == '+') ++s;
  if (upper(*s) != 'P') return -1;
  ++s;
  int64_t total = 0;
  int64_t n = 0;
  for (; *s != '\0'; ++s) {
    const char c = upper(*s);
    if (c >= '0' && c <= '9') {
      n = std::min<int64_t>(n * 10 + (c - '0'), 1000000);
      continue;
    }
    if (c == 'W') total += n * 7 * kDay;
    else if (c == 'D') total += n * kDay;
    else if (c == 'H') total += n * 60;
    else if (c == 'M') total += n;
    else if (c != 'T' && c != 'S') return -1;
    n = 0;
  }
  return total;
}

// "+0530", "-0800", "+023000" in minutes.
bool parseOffset(const char* s, int& out) {
  if (*s != '+' && *s != '-') return false;
  const int hour = digits(s + 1, 2);
  const int minute = hour < 0 ? -1 : digits(s + 3, 2);
  if (minute < 0 || hour > 23 || minute > 59) return false;
  out = (hour * 60 + minute) * (*s == '-' ? -1 : 1);
  return true;
}

std::string cleanTitle(const char* s) {
  std::string out;
  for (; *s != '\0' && out.size() <= IcsParser::kMaxTitle + 4; ++s) {
    char c = *s;
    if (c == '\\' && s[1] != '\0') {
      c = *++s;
      if (c == 'n' || c == 'N') c = ' ';
    }
    if (static_cast<uint8_t>(c) < 32) c = ' ';
    if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
    out += c;
  }
  if (out.size() > IcsParser::kMaxTitle) {
    size_t cut = IcsParser::kMaxTitle;
    while (cut > 0 && (static_cast<uint8_t>(out[cut]) & 0xC0) == 0x80) --cut;
    out.resize(cut);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

}  // namespace

IcsParser::IcsParser(const int64_t fromMinute, const int64_t toMinute, const int utcOffsetMinutes,
                     const size_t maxEvents)
    : from_(fromMinute), to_(toMinute), utcOffset_(utcOffsetMinutes), maxEvents_(maxEvents) {
  line_.reserve(kMaxLine);
}

// Lines are joined before they are read: a line that begins with a space or a tab goes on the one before.
void IcsParser::feed(const char* data, const size_t length) {
  for (size_t i = 0; i < length; ++i) {
    const char c = data[i];
    if (c == '\r') continue;
    if (lineEnded_) {
      lineEnded_ = false;
      if (c == ' ' || c == '\t') continue;
      line();
      line_.clear();
    }
    if (c == '\n') {
      lineEnded_ = true;
    } else if (line_.size() < kMaxLine && c != '\0') {
      line_ += c;
    }
  }
}

void IcsParser::line() {
  if (line_.size() >= 3 && std::memcmp(line_.data(), "\xEF\xBB\xBF", 3) == 0) line_.erase(0, 3);
  // NAME;PARAM=VALUE;PARAM="a:b":value
  size_t colon = 0;
  bool quoted = false;
  while (colon < line_.size() && (quoted || line_[colon] != ':')) {
    if (line_[colon] == '"') quoted = !quoted;
    ++colon;
  }
  if (colon >= line_.size()) return;
  const size_t nameEnd = std::min(line_.find(';'), colon);
  if (nameEnd == 0 || nameEnd > 24) return;
  char name[25];
  for (size_t i = 0; i < nameEnd; ++i) name[i] = upper(line_[i]);
  name[nameEnd] = '\0';
  const char* value = line_.c_str() + colon + 1;

  const bool begin = std::strcmp(name, "BEGIN") == 0;
  const bool end = std::strcmp(name, "END") == 0;
  if (begin || end) {
    if (same(value, "VCALENDAR")) {
      (begin ? sawCalendar_ : complete_) = true;
      in_ = In::None;
      nested_ = 0;
      return;
    }
    if (nested_ > 0) {
      nested_ += begin ? 1 : -1;
      return;
    }
    if (begin) {
      if (in_ == In::None && same(value, "VEVENT")) {
        in_ = In::Event;
        uid_ = 0;
        start_ = end_ = recurrence_ = Time{};
        duration_ = -1;
        cancelled_ = false;
        title_.clear();
        rule_ = Rule{};
        exDates_.clear();
      } else if (in_ == In::None && same(value, "VTIMEZONE")) {
        in_ = In::TimeZone;
        zone_ = Zone{};
      } else if (in_ == In::TimeZone && (same(value, "STANDARD") || same(value, "DAYLIGHT"))) {
        in_ = In::ZonePart;
        part_ = Observance{};
        part_.start = kNever;
      } else {
        nested_ = 1;
      }
      return;
    }
    if (in_ == In::Event) {
      endEvent();
      in_ = In::None;
    } else if (in_ == In::ZonePart) {
      endZonePart();
      in_ = In::TimeZone;
    } else if (in_ == In::TimeZone) {
      if (zone_.id != 0 && !zone_.parts.empty() && zones_.size() < kMaxZones) zones_.push_back(std::move(zone_));
      zone_ = Zone{};
      in_ = In::None;
    }
    return;
  }
  if (nested_ > 0 || in_ == In::None) return;
  property(name, line_.substr(nameEnd, colon - nameEnd), value);
}

void IcsParser::property(const char* name, const std::string& paramsWithSemicolon, const char* value) {
  const std::string params = paramsWithSemicolon.empty() ? "" : paramsWithSemicolon.substr(1);
  Time t;
  if (in_ == In::TimeZone) {
    if (std::strcmp(name, "TZID") == 0) zone_.id = hashOf(value, std::strlen(value));
    return;
  }
  if (in_ == In::ZonePart) {
    if (std::strcmp(name, "DTSTART") == 0) {
      if (parseStamp(value, t)) part_.start = std::max(part_.start, t.wall);
    } else if (std::strcmp(name, "RDATE") == 0) {
      // Changes listed one by one: the last one before the window's end is the one that counts.
      for (const char* p = value; p != nullptr && *p != '\0'; p = std::strchr(p, ','), p = p ? p + 1 : p) {
        if (parseStamp(p, t) && t.wall < to_) part_.start = std::max(part_.start, t.wall);
      }
    } else if (std::strcmp(name, "TZOFFSETTO") == 0) {
      parseOffset(value, part_.offset);
    } else if (std::strcmp(name, "RRULE") == 0) {
      parseRule(value, part_.rule);
    }
    return;
  }

  if (std::strcmp(name, "SUMMARY") == 0) {
    title_ = cleanTitle(value);
  } else if (std::strcmp(name, "UID") == 0) {
    uid_ = hashOf(value, std::strlen(value));
  } else if (std::strcmp(name, "DTSTART") == 0) {
    if (parseTime(params, value, t)) start_ = t;
  } else if (std::strcmp(name, "DTEND") == 0) {
    if (parseTime(params, value, t)) end_ = t;
  } else if (std::strcmp(name, "DURATION") == 0) {
    duration_ = parseDuration(value);
  } else if (std::strcmp(name, "STATUS") == 0) {
    cancelled_ = same(value, "CANCELLED");
  } else if (std::strcmp(name, "RECURRENCE-ID") == 0) {
    if (parseTime(params, value, t)) recurrence_ = t;
  } else if (std::strcmp(name, "RRULE") == 0) {
    if (!parseRule(value, rule_)) rule_.freq = Freq::Unsupported;
  } else if (std::strcmp(name, "EXDATE") == 0) {
    for (const char* p = value; p != nullptr && *p != '\0'; p = std::strchr(p, ','), p = p ? p + 1 : p) {
      if (!parseTime(params, p, t)) continue;
      const int64_t key = toUtc(t);
      if (key < from_ - kKeyMargin || key > to_ + kKeyMargin || exDates_.size() >= kMaxExDates) continue;
      exDates_.push_back({key, t.kind == Kind::Date});
    }
  }
}

// "20261228", "20261228T090000", "20261228T090000Z" (a list goes on after a comma).
// Without a Z it is a time on some clock: Floating.
bool IcsParser::parseStamp(const char* value, Time& out) {
  const int year = digits(value, 4);
  const int month = year < 0 ? -1 : digits(value + 4, 2);
  const int day = month < 0 ? -1 : digits(value + 6, 2);
  if (year < 1600 || year > 9999 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month)) return false;
  out = Time{};
  out.wall = static_cast<int64_t>(daysFromCivil(year, month, day)) * kDay;
  if (upper(value[8]) != 'T') {
    out.kind = Kind::Date;
    return value[8] == '\0' || value[8] == ',';
  }
  const int hour = digits(value + 9, 2);
  const int minute = hour < 0 ? -1 : digits(value + 11, 2);
  if (minute < 0 || hour > 23 || minute > 59) return false;
  out.wall += hour * 60 + minute;
  const char* rest = value + 13;
  if (digits(rest, 2) >= 0) rest += 2;
  if (upper(*rest) == 'Z') {
    out.kind = Kind::Utc;
    return true;
  }
  out.kind = Kind::Floating;
  return true;
}

bool IcsParser::parseTime(const std::string& params, const char* value, Time& out) {
  if (!parseStamp(value, out)) return false;
  if (out.kind != Kind::Floating) return true;
  const std::string tzid = param(params, "TZID");
  if (tzid.empty()) return true;
  const uint32_t id = hashOf(tzid.data(), tzid.size());
  for (size_t i = 0; i < zones_.size(); ++i) {
    if (zones_[i].id == id) {
      out.kind = Kind::Zoned;
      out.zone = static_cast<int8_t>(i);
      return true;
    }
  }
  if (tzid == "UTC" || tzid == "Etc/UTC" || tzid == "GMT" || tzid == "Etc/GMT") out.kind = Kind::Utc;
  return true;
}

// False for a rule this parser does not follow.
bool IcsParser::parseRule(const char* value, Rule& out) {
  out = Rule{};
  bool good = true;
  const char* p = value;
  while (*p != '\0') {
    const char* const end = p + std::strcspn(p, ";");
    const char* const eq = static_cast<const char*>(std::memchr(p, '=', end - p));
    if (eq != nullptr) {
      char key[12] = {};
      for (size_t i = 0; i < sizeof(key) - 1 && p + i < eq; ++i) key[i] = upper(p[i]);
      const char* v = eq + 1;
      const auto next = [&end](const char* s) {
        while (s < end && *s != ',') ++s;
        return s < end ? s + 1 : end;
      };
      if (std::strcmp(key, "FREQ") == 0) {
        const char f = upper(*v);
        out.freq = f == 'D'                          ? Freq::Daily
                   : f == 'W'                        ? Freq::Weekly
                   : f == 'Y'                        ? Freq::Yearly
                   : f == 'M' && upper(v[1]) == 'O' ? Freq::Monthly
                                                     : Freq::Unsupported;
      } else if (std::strcmp(key, "INTERVAL") == 0) {
        out.interval = static_cast<int16_t>(std::clamp(std::atoi(v), 1, 1000));
      } else if (std::strcmp(key, "COUNT") == 0) {
        out.count = std::max(std::atoi(v), 1);
      } else if (std::strcmp(key, "UNTIL") == 0) {
        const std::string text(v, end);
        if (!parseStamp(text.c_str(), out.until)) good = false;
      } else if (std::strcmp(key, "WKST") == 0) {
        out.weekStart = static_cast<uint8_t>(std::max(end - v >= 2 ? weekdayCode(v) : 0, 0));
      } else if (std::strcmp(key, "BYDAY") == 0) {
        for (; v < end; v = next(v)) {
          char* after = nullptr;
          const long nth = std::strtol(v, &after, 10);
          const int weekday = end - after >= 2 ? weekdayCode(after) : -1;
          if (weekday < 0 || nth < -5 || nth > 5 || out.dayCount >= 14) {
            good = false;
            break;
          }
          out.days[out.dayCount++] = {static_cast<int8_t>(nth), static_cast<uint8_t>(weekday)};
        }
      } else if (std::strcmp(key, "BYMONTHDAY") == 0) {
        for (; v < end; v = next(v)) {
          const int n = std::atoi(v);
          if (n >= 1 && n <= 31) out.monthDays |= 1u << (n - 1);
          else if (n <= -1 && n >= -31) out.monthDaysBack |= 1u << (-n - 1);
          else good = false;
        }
      } else if (std::strcmp(key, "BYMONTH") == 0) {
        for (; v < end; v = next(v)) {
          const int n = std::atoi(v);
          if (n >= 1 && n <= 12) out.months |= static_cast<uint16_t>(1u << (n - 1));
          else good = false;
        }
      } else if (std::strcmp(key, "BYSETPOS") == 0) {
        for (; v < end; v = next(v)) {
          if (out.posCount >= 4) {
            good = false;
            break;
          }
          out.pos[out.posCount++] = static_cast<int16_t>(std::clamp(std::atoi(v), -31, 31));
        }
      } else if (std::strncmp(key, "BY", 2) == 0) {
        good = false;  // BYHOUR, BYWEEKNO, ...
      }
    }
    p = *end == ';' ? end + 1 : end;
  }
  if (out.freq == Freq::None || out.freq == Freq::Unsupported) return false;
  bool numbered = false;
  for (int i = 0; i < out.dayCount; ++i) numbered = numbered || out.days[i].nth != 0;
  if (numbered && out.freq != Freq::Monthly && !(out.freq == Freq::Yearly && out.months != 0)) good = false;
  // Every Monday of a whole year (no month named) is a set over the year, not over one month.
  if (out.freq == Freq::Yearly && out.months == 0 && out.dayCount > 0 && out.monthDays == 0) good = false;
  if (out.posCount > 0 && (out.freq == Freq::Daily || out.freq == Freq::Weekly)) good = false;
  const bool oneMonth = out.months != 0 && (out.months & (out.months - 1)) == 0;
  if (out.posCount > 0 && out.freq == Freq::Yearly && !oneMonth) good = false;
  return good;
}

// The days of a month a monthly or yearly rule falls on, as bits. startDay: the first event's day of the month, for a
// rule that names no days.
uint32_t IcsParser::monthSet(const Rule& rule, const int year, const int month, const int startDay) {
  if (rule.months != 0 && (rule.months & (1u << (month - 1))) == 0) return 0;
  const int length = daysInMonth(year, month);
  const int firstWeekday = weekdayMon0(daysFromCivil(year, month, 1));
  uint32_t set = 0;
  if (rule.dayCount == 0 && rule.monthDays == 0 && rule.monthDaysBack == 0) {
    return startDay <= length ? 1u << (startDay - 1) : 0;
  }
  const bool byMonthDay = rule.monthDays != 0 || rule.monthDaysBack != 0;
  for (int d = 1; d <= length; ++d) {
    if (byMonthDay && (rule.monthDays & (1u << (d - 1))) == 0 && (rule.monthDaysBack & (1u << (length - d))) == 0) {
      continue;
    }
    if (rule.dayCount > 0) {
      const int weekday = (firstWeekday + d - 1) % 7;
      bool match = false;
      for (int i = 0; i < rule.dayCount && !match; ++i) {
        const int nth = rule.days[i].nth;
        match = rule.days[i].weekday == weekday &&
                (nth == 0 || nth == (d - 1) / 7 + 1 || nth == -((length - d) / 7 + 1));
      }
      if (!match) continue;
    }
    set |= 1u << (d - 1);
  }
  if (rule.posCount == 0) return set;
  int total = 0;
  for (int d = 0; d < 31; ++d) total += (set >> d) & 1;
  uint32_t picked = 0;
  int seen = 0;
  for (int d = 0; d < 31; ++d) {
    if (((set >> d) & 1) == 0) continue;
    ++seen;
    for (int i = 0; i < rule.posCount; ++i) {
      if (rule.pos[i] == seen || rule.pos[i] == seen - total - 1) picked |= 1u << d;
    }
  }
  return picked;
}

// Calls visit(day, n) for the days after startDay the rule falls on, in order, n counting from 2 (startDay itself is the
// first); stops when visit returns false or after toDay. Days before fromDay are skipped, not visited, when the rule has
// no COUNT.
template <typename Visit>
void IcsParser::expand(const Rule& rule, const int64_t startDay, const int64_t fromDay, const int64_t toDay,
                       Visit visit) {
  int64_t n = 1;
  const bool counts = rule.count > 0;
  const int64_t skipDays = counts ? 0 : std::max<int64_t>(0, fromDay - startDay);
  const auto day = [&](const int64_t d) {
    if (d <= startDay) return true;
    if (d > toDay) return false;
    ++n;
    return visit(d, n);
  };
  const auto weekdayAllowed = [&rule](const int64_t d) {
    if (rule.dayCount == 0) return true;
    const int weekday = weekdayMon0(static_cast<int32_t>(d));
    for (int i = 0; i < rule.dayCount; ++i) {
      if (rule.days[i].weekday == weekday) return true;
    }
    return false;
  };

  if (rule.freq == Freq::Daily) {
    const bool filtered =
        rule.dayCount > 0 || rule.months != 0 || rule.monthDays != 0 || rule.monthDaysBack != 0;
    for (int64_t d = startDay + skipDays / rule.interval * rule.interval; d <= toDay; d += rule.interval) {
      if (filtered) {
        int y = 0, m = 0, dom = 0;
        civilFromDays(static_cast<int32_t>(d), y, m, dom);
        if ((monthSet(rule, y, m, dom) & (1u << (dom - 1))) == 0) continue;
      }
      if (!day(d)) return;
    }
  } else if (rule.freq == Freq::Weekly) {
    const int startWeekday = weekdayMon0(static_cast<int32_t>(startDay));
    const int64_t week = startDay - (startWeekday - rule.weekStart + 7) % 7;
    const int64_t step = 7LL * rule.interval;
    for (int64_t w = week + skipDays / step * step; w <= toDay; w += step) {
      for (int i = 0; i < 7; ++i) {
        const int64_t d = w + i;
        if (rule.dayCount == 0 ? (rule.weekStart + i) % 7 != startWeekday : !weekdayAllowed(d)) continue;
        if (rule.months != 0) {
          int y = 0, m = 0, dom = 0;
          civilFromDays(static_cast<int32_t>(d), y, m, dom);
          if ((rule.months & (1u << (m - 1))) == 0) continue;
        }
        if (!day(d)) return;
      }
    }
  } else if (rule.freq == Freq::Monthly || rule.freq == Freq::Yearly) {
    int startYear = 0, startMonth = 0, startDom = 0;
    civilFromDays(static_cast<int32_t>(startDay), startYear, startMonth, startDom);
    int fromYear = 0, fromMonth = 0, unused = 0;
    civilFromDays(static_cast<int32_t>(startDay + skipDays), fromYear, fromMonth, unused);
    if (rule.freq == Freq::Monthly) {
      const int first = startYear * 12 + startMonth - 1;
      const int skipped = (fromYear * 12 + fromMonth - 1 - first) / rule.interval * rule.interval;
      for (int k = first + skipped;; k += rule.interval) {
        const int64_t monthStart = daysFromCivil(k / 12, k % 12 + 1, 1);
        if (monthStart > toDay) return;
        const uint32_t set = monthSet(rule, k / 12, k % 12 + 1, startDom);
        for (int d = 0; d < 31; ++d) {
          if (((set >> d) & 1) != 0 && !day(monthStart + d)) return;
        }
      }
    }
    const bool everyMonth = rule.months == 0 && (rule.monthDays != 0 || rule.monthDaysBack != 0);
    for (int y = startYear + (fromYear - startYear) / rule.interval * rule.interval;; y += rule.interval) {
      if (daysFromCivil(y, 1, 1) > toDay) return;
      for (int m = 1; m <= 12; ++m) {
        if (rule.months == 0 && !everyMonth && m != startMonth) continue;
        const int64_t monthStart = daysFromCivil(y, m, 1);
        const uint32_t set = monthSet(rule, y, m, startDom);
        for (int d = 0; d < 31; ++d) {
          if (((set >> d) & 1) != 0 && !day(monthStart + d)) return;
        }
      }
    }
  }
}

// When this part of a zone last came into force at or before `wall`; kNever when it had not yet.
int64_t IcsParser::lastOnset(const Observance& part, const int64_t wall) {
  if (part.start == kNever || part.start > wall) return kNever;
  if (part.rule.freq == Freq::None) return part.start;
  int64_t last = part.start;
  const int64_t startDay = floorDiv(part.start, kDay);
  const int64_t time = part.start - startDay * kDay;
  const int64_t day = floorDiv(wall, kDay);
  // Yearly changes: two years back is enough to meet one, unless the rule ended before.
  int64_t from = day - 800;
  if (part.rule.until.kind != Kind::None) from = std::min(from, floorDiv(part.rule.until.wall, kDay) - 800);
  expand(part.rule, startDay, from, day, [&](const int64_t d, const int64_t n) {
    const int64_t at = d * kDay + time;
    if (at > wall || (part.rule.count > 0 && n > part.rule.count)) return false;
    if (part.rule.until.kind != Kind::None && at > part.rule.until.wall + kDay) return false;
    last = at;
    return true;
  });
  return last;
}

int IcsParser::zoneOffset(const Zone& zone, const int64_t wall) const {
  int64_t best = kNever;
  // Before the first change: the earliest part's own offset.
  int offset = zone.parts.front().offset;
  for (const Observance& part : zone.parts) {
    const int64_t at = lastOnset(part, wall);
    if (at != kNever && at >= best) {
      best = at;
      offset = part.offset;
    }
  }
  return offset;
}

// One clock for every kind of time: UTC minutes. A date stays its own midnight.
int64_t IcsParser::toUtc(const Time& t) const {
  switch (t.kind) {
    case Kind::Zoned:
      return t.wall - zoneOffset(zones_[t.zone], t.wall);
    case Kind::Floating:
      return t.wall - utcOffset_;
    default:
      return t.wall;
  }
}

void IcsParser::endZonePart() {
  if (part_.start == kNever || part_.rule.freq == Freq::Unsupported) return;
  if (zone_.parts.size() < kMaxZoneParts) {
    zone_.parts.push_back(part_);
    return;
  }
  // A zone with its whole history: the parts in force around the window matter, the one longest out of force goes.
  size_t oldest = 0;
  int64_t oldestAt = INT64_MAX;
  for (size_t i = 0; i < zone_.parts.size(); ++i) {
    const int64_t at = lastOnset(zone_.parts[i], to_);
    if (at < oldestAt) {
      oldestAt = at;
      oldest = i;
    }
  }
  if (lastOnset(part_, to_) > oldestAt) zone_.parts[oldest] = part_;
}

void IcsParser::endEvent() {
  const bool single = recurrence_.kind != Kind::None;
  if (single && uid_ != 0) {
    // A meeting of a series that was moved, changed or cancelled: the series skips it.
    const int64_t key = toUtc(recurrence_);
    if (key >= from_ - kKeyMargin && key <= to_ + kKeyMargin && overrides_.size() < kMaxOverrides) {
      overrides_.push_back({uid_, key, recurrence_.kind == Kind::Date});
    }
  }
  if (start_.kind == Kind::None || cancelled_) return;
  const bool allDay = start_.kind == Kind::Date;
  if (end_.kind != Kind::None) {
    length_ = std::max<int64_t>(0, toUtc(end_) - toUtc(start_));
  } else {
    length_ = duration_ > 0 ? duration_ : 0;
  }
  if (allDay) length_ = std::max(kDay, (length_ + kDay - 1) / kDay * kDay);

  emit(start_.wall);
  if (rule_.freq == Freq::None || rule_.freq == Freq::Unsupported || single) return;

  // On the event's own clock, with two days to spare for the difference to the reader's.
  const int64_t startDay = floorDiv(start_.wall, kDay);
  const int64_t time = start_.wall - startDay * kDay;
  const int64_t fromDay = floorDiv(from_ - length_, kDay) - 2;
  const int64_t toDay = floorDiv(to_, kDay) + 2;
  expand(rule_, startDay, fromDay, toDay, [&](const int64_t d, const int64_t n) {
    if (rule_.count > 0 && n > rule_.count) return false;
    Time t = start_;
    t.wall = d * kDay + time;
    if (rule_.until.kind == Kind::Date || (allDay && rule_.until.kind != Kind::None)) {
      if (d > floorDiv(rule_.until.wall, kDay)) return false;
    } else if (rule_.until.kind == Kind::Utc && d >= fromDay) {
      if (toUtc(t) > rule_.until.wall) return false;
    } else if (rule_.until.kind != Kind::None && t.wall > rule_.until.wall) {
      return false;
    }
    if (d >= fromDay) emit(t.wall);
    return true;
  });
}

// One occurrence, `wall` on the event's own clock.
void IcsParser::emit(const int64_t wall) {
  Time t = start_;
  t.wall = wall;
  const bool allDay = t.kind == Kind::Date;
  // Far from the window there is no need to know the zone.
  if (wall > to_ + 2 * kDay || wall + length_ < from_ - 2 * kDay) return;
  const int64_t key = toUtc(t);
  const int64_t start = allDay ? wall : key + utcOffset_;
  const int64_t end = start + length_;
  if (start >= to_ || (end <= from_ && !(length_ == 0 && start >= from_))) return;
  const int64_t wallDay = floorDiv(wall, kDay) * kDay;
  for (const ExDate& ex : exDates_) {
    if (ex.day ? ex.key == wallDay : ex.key == key) return;
  }
  const size_t keep = maxEvents_ + kSpare;
  if (found_.size() >= keep && start >= found_.back().event.start) return;
  Found f;
  f.event.start = start;
  f.event.end = end;
  f.event.allDay = allDay;
  f.event.title = title_;
  f.uid = uid_;
  f.key = key;
  f.wallDay = wallDay;
  f.single = recurrence_.kind != Kind::None;
  const auto at = std::upper_bound(found_.begin(), found_.end(), start,
                                   [](const int64_t s, const Found& other) { return s < other.event.start; });
  found_.insert(at, std::move(f));
  if (found_.size() > keep) found_.pop_back();
}

std::vector<AgendaEvent> IcsParser::finish() {
  if (!line_.empty()) line();
  line_.clear();
  std::vector<AgendaEvent> out;
  for (Found& f : found_) {
    bool replaced = false;
    for (const Override& o : overrides_) {
      if (!f.single && o.uid == f.uid && (o.day ? o.key == f.wallDay : o.key == f.key)) replaced = true;
    }
    if (!replaced && out.size() < maxEvents_) out.push_back(std::move(f.event));
  }
  found_.clear();
  return out;
}

}  // namespace desk
