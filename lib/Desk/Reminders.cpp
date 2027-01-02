#include "Reminders.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace desk {

namespace {

const char* const kDayTokens[7] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
const char* const kDayNames[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};

std::string lower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
  return s.substr(a, b - a);
}

// The next word of `s` from `pos` (spaces/tabs between words); "" at the end.
std::string nextWord(const std::string& s, size_t& pos) {
  while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t')) ++pos;
  const size_t start = pos;
  while (pos < s.size() && s[pos] != ' ' && s[pos] != '\t') ++pos;
  return s.substr(start, pos - start);
}

bool allDigits(const std::string& s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

int64_t floorDiv(const int64_t a, const int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// A label cut to kMaxReminderLabel bytes without splitting a UTF-8 character, line breaks as spaces.
std::string cleanLabel(const std::string& s) {
  std::string out = trim(s);
  for (char& c : out) {
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  }
  if (out.size() > kMaxReminderLabel) {
    size_t cut = kMaxReminderLabel;
    while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
    out.resize(cut);
  }
  return out;
}

std::string dateText(const int32_t days) {
  int y = 0, m = 0, d = 0;
  civilFromDays(days, y, m, d);
  char buf[16];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
  return buf;
}

std::string argOf(const std::map<std::string, std::string>& args, const char* key) {
  const auto it = args.find(key);
  return it == args.end() ? std::string() : trim(it->second);
}

}  // namespace

int32_t daysFromCivil(int year, const int month, const int day) {
  // Howard Hinnant's days_from_civil.
  year -= month <= 2;
  const int32_t era = (year >= 0 ? year : year - 399) / 400;
  const uint32_t yoe = static_cast<uint32_t>(year - era * 400);
  const uint32_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

void civilFromDays(int32_t z, int& year, int& month, int& day) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const uint32_t doe = static_cast<uint32_t>(z - era * 146097);
  const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const uint32_t mp = (5 * doy + 2) / 153;
  day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe) + era * 400 + (month <= 2);
}

int weekdayMon0(const int32_t days) {
  // 1970-01-01 was a Thursday (3 counting from Monday).
  return static_cast<int>(((static_cast<int64_t>(days) + 3) % 7 + 7) % 7);
}

bool parseClockTime(const std::string& text, int* hour, int* minute) {
  std::string s = lower(trim(text));
  if (s.empty()) return false;
  // "7h", "7h05", "7:05", "7.05"
  size_t sep = s.find_first_of(":h.");
  std::string hs = sep == std::string::npos ? s : s.substr(0, sep);
  std::string ms = sep == std::string::npos ? std::string() : s.substr(sep + 1);
  if (ms.empty()) ms = "0";  // "7h", "19h"
  if (!allDigits(hs) || hs.size() > 2 || !allDigits(ms) || ms.size() > 2) {
    // "0730" / "730"
    if (sep == std::string::npos && allDigits(s) && (s.size() == 3 || s.size() == 4)) {
      hs = s.substr(0, s.size() - 2);
      ms = s.substr(s.size() - 2);
    } else {
      return false;
    }
  }
  const int h = std::atoi(hs.c_str());
  const int m = std::atoi(ms.c_str());
  if (h < 0 || h > 23 || m < 0 || m > 59) return false;
  *hour = h;
  *minute = m;
  return true;
}

bool parseDays(const std::string& text, uint8_t* mask) {
  const std::string s = lower(trim(text));
  if (s.empty() || s == "once" || s == "none") {
    *mask = 0;
    return true;
  }
  if (s == "daily" || s == "every day" || s == "everyday" || s == "all") {
    *mask = kDaysAll;
    return true;
  }
  if (s == "weekdays" || s == "workdays") {
    *mask = kDaysWeekdays;
    return true;
  }
  if (s == "weekends" || s == "weekend") {
    *mask = kDaysWeekends;
    return true;
  }
  static const char* const kVi[7] = {"t2", "t3", "t4", "t5", "t6", "t7", "cn"};
  uint8_t m = 0;
  size_t pos = 0;
  while (pos <= s.size()) {
    size_t end = s.find_first_of(", ", pos);
    if (end == std::string::npos) end = s.size();
    const std::string tok = s.substr(pos, end - pos);
    pos = end + 1;
    if (tok.empty()) continue;
    bool found = false;
    for (int d = 0; d < 7 && !found; ++d) {
      // "mon", "monday", "mondays"
      if (tok.compare(0, 3, kDayTokens[d]) == 0 || tok == kVi[d]) {
        m |= static_cast<uint8_t>(1u << d);
        found = true;
      }
    }
    if (!found) return false;
  }
  if (m == 0) return false;
  *mask = m;
  return true;
}

std::string daysToken(const uint8_t mask) {
  const uint8_t m = mask & kDaysAll;
  if (m == kDaysAll) return "daily";
  if (m == kDaysWeekdays) return "weekdays";
  if (m == kDaysWeekends) return "weekends";
  std::string out;
  for (int d = 0; d < 7; ++d) {
    if (!(m & (1u << d))) continue;
    if (!out.empty()) out += ',';
    out += kDayTokens[d];
  }
  return out;
}

bool parseDate(const std::string& text, int32_t* days) {
  const std::string s = trim(text);
  int y = 0, m = 0, d = 0;
  char extra = 0;
  if (std::sscanf(s.c_str(), "%4d-%2d-%2d%c", &y, &m, &d, &extra) != 3) return false;
  if (y < 1970 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31) return false;
  const int32_t v = daysFromCivil(y, m, d);
  int cy = 0, cm = 0, cd = 0;
  civilFromDays(v, cy, cm, cd);
  if (cy != y || cm != m || cd != d) return false;  // 2026-02-30
  *days = v;
  return true;
}

bool parseReminderLine(const std::string& rawLine, Reminder* out) {
  const std::string line = trim(rawLine);
  if (line.empty() || line[0] == '#') return false;
  Reminder r;
  size_t pos = 0;
  std::string word = nextWord(line, pos);
  if (lower(word) == "off") {
    r.enabled = false;
    word = nextWord(line, pos);
  }
  int h = 0, m = 0;
  if (!parseClockTime(word, &h, &m)) return false;
  r.hour = static_cast<uint8_t>(h);
  r.minute = static_cast<uint8_t>(m);
  const std::string when = nextWord(line, pos);
  int32_t date = 0;
  if (parseDate(when, &date)) {
    r.days = 0;
    r.date = date;
  } else if (!parseDays(when, &r.days) || r.days == 0) {
    return false;  // a one-off needs its date in the file
  }
  const size_t afterWhen = pos;
  const std::string kind = lower(nextWord(line, pos));
  if (kind == "alarm") {
    r.alarm = true;
  } else if (kind != "reminder") {
    pos = afterWhen;  // no kind: the rest is the label
  }
  r.label = cleanLabel(line.substr(pos));
  *out = r;
  return true;
}

std::string clockText(const Reminder& r) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%02u:%02u", static_cast<unsigned>(r.hour), static_cast<unsigned>(r.minute));
  return buf;
}

std::string formatReminderLine(const Reminder& r) {
  std::string out = r.enabled ? "" : "off ";
  out += clockText(r);
  out += ' ';
  out += r.days == 0 ? dateText(r.date) : daysToken(r.days);
  out += r.alarm ? " alarm" : " reminder";
  if (!r.label.empty()) out += " " + r.label;
  return out;
}

std::vector<Reminder> parseReminders(const std::string& text) {
  std::vector<Reminder> list;
  size_t pos = 0;
  while (pos < text.size() && list.size() < kMaxReminders) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    Reminder r;
    if (parseReminderLine(text.substr(pos, end - pos), &r)) list.push_back(std::move(r));
    pos = end + 1;
  }
  return list;
}

std::string formatReminders(const std::vector<Reminder>& list) {
  std::string out =
      "# Reminders and alarms (Desk). One per line: HH:MM  when  kind  label\n"
      "# when: daily, weekdays, weekends, days (mon,wed,fri) or a date YYYY-MM-DD (once)\n"
      "# kind: alarm (rings until dismissed) or reminder (a short chime). \"off\" first keeps a line silent.\n";
  for (const Reminder& r : list) out += formatReminderLine(r) + "\n";
  return out;
}

int64_t nextDueMinute(const Reminder& r, const int64_t afterMinute) {
  if (!r.enabled) return -1;
  const int64_t tod = r.hour * 60 + r.minute;
  if (r.days == 0) {
    const int64_t t = static_cast<int64_t>(r.date) * 1440 + tod;
    return t > afterMinute ? t : -1;
  }
  const int64_t day = floorDiv(afterMinute, 1440);
  for (int k = 0; k <= 7; ++k) {
    const int64_t d = day + k;
    if (!(r.days & (1u << weekdayMon0(static_cast<int32_t>(d))))) continue;
    const int64_t t = d * 1440 + tod;
    if (t > afterMinute) return t;
  }
  return -1;
}

int nextDue(const std::vector<Reminder>& list, const int64_t afterMinute, int64_t* atMinute) {
  int best = -1;
  int64_t bestAt = 0;
  for (size_t i = 0; i < list.size(); ++i) {
    const int64_t t = nextDueMinute(list[i], afterMinute);
    if (t >= 0 && (best < 0 || t < bestAt)) {
      best = static_cast<int>(i);
      bestAt = t;
    }
  }
  if (best >= 0 && atMinute) *atMinute = bestAt;
  return best;
}

std::vector<DueReminder> dueBetween(const std::vector<Reminder>& list, const int64_t fromExcl, const int64_t toIncl) {
  std::vector<DueReminder> due;
  if (toIncl <= fromExcl) return due;
  for (size_t i = 0; i < list.size(); ++i) {
    int64_t t = nextDueMinute(list[i], fromExcl);
    if (t < 0 || t > toIncl) continue;
    // The latest time in the range (a daily one over a long sleep counts once, as late as it was).
    for (int64_t n = nextDueMinute(list[i], t); n >= 0 && n <= toIncl; n = nextDueMinute(list[i], t)) t = n;
    due.push_back({static_cast<int>(i), t});
  }
  return due;
}

uint64_t sleepMsToNext(const std::vector<Reminder>& list, const int64_t checkedMinute, const int64_t nowMinute,
                       const uint32_t minuteLeftMs) {
  if (!dueBetween(list, checkedMinute, nowMinute).empty()) return 1000;
  int64_t at = 0;
  if (nextDue(list, nowMinute, &at) < 0) return 0;
  return static_cast<uint64_t>(at - nowMinute - 1) * 60000ULL + minuteLeftMs + 2000;
}

bool dropFiredOnce(std::vector<Reminder>& list, const std::vector<DueReminder>& due) {
  std::vector<int> drop;
  for (const DueReminder& d : due) {
    if (d.index >= 0 && d.index < static_cast<int>(list.size()) && list[d.index].days == 0) drop.push_back(d.index);
  }
  std::sort(drop.begin(), drop.end());
  drop.erase(std::unique(drop.begin(), drop.end()), drop.end());
  for (auto it = drop.rbegin(); it != drop.rend(); ++it) list.erase(list.begin() + *it);
  return !drop.empty();
}

Reminder snoozed(const Reminder& r, const int64_t nowMinute, const int minutes) {
  Reminder s = r;
  const int64_t at = nowMinute + minutes;
  s.days = 0;
  s.enabled = true;
  s.date = static_cast<int32_t>(floorDiv(at, 1440));
  const int64_t tod = at - static_cast<int64_t>(s.date) * 1440;
  s.hour = static_cast<uint8_t>(tod / 60);
  s.minute = static_cast<uint8_t>(tod % 60);
  return s;
}

std::string describeReminder(const Reminder& r, const int64_t nowMinute) {
  std::string out = clockText(r);
  if (r.days == 0) {
    out += " on " + dateText(r.date);
  } else if (r.days == kDaysAll) {
    out += " every day";
  } else if (r.days == kDaysWeekdays) {
    out += " on weekdays";
  } else if (r.days == kDaysWeekends) {
    out += " at weekends";
  } else {
    out += " on";
    bool first = true;
    for (int d = 0; d < 7; ++d) {
      if (!(r.days & (1u << d))) continue;
      out += first ? " " : ", ";
      out += kDayNames[d];
      first = false;
    }
  }
  out += r.alarm ? ", alarm" : ", reminder";
  out += r.label.empty() ? std::string() : ": " + r.label;
  if (!r.enabled) {
    out += " (off)";
  } else {
    const int64_t next = nextDueMinute(r, nowMinute);
    if (next >= 0 && r.days != 0) {
      const int32_t day = static_cast<int32_t>(floorDiv(next, 1440));
      out += std::string(" (next: ") + kDayNames[weekdayMon0(day)] + " " + dateText(day) + ")";
    } else if (next < 0) {
      out += " (past)";
    }
  }
  return out;
}

bool runReminderTool(const std::string& tool, const std::map<std::string, std::string>& args,
                     std::vector<Reminder>& list, const int64_t nowMinute, std::string* answer, bool* changed) {
  *changed = false;
  if (tool == "list_reminders") {
    if (list.empty()) {
      *answer = "There are no reminders or alarms.";
      return true;
    }
    std::string out = "Reminders and alarms (number, time, repeat, kind, label):\n";
    for (size_t i = 0; i < list.size(); ++i) {
      out += std::to_string(i + 1) + ". " + describeReminder(list[i], nowMinute) + "\n";
    }
    *answer = out;
    return true;
  }
  if (tool == "cancel_reminder") {
    const std::string number = argOf(args, "number");
    const std::string text = lower(argOf(args, "text"));
    int index = -1;
    if (!number.empty()) {
      const int n = std::atoi(number.c_str());
      if (n < 1 || n > static_cast<int>(list.size())) {
        *answer = "There is no reminder " + number + " (list_reminders shows them, numbered).";
        return false;
      }
      index = n - 1;
    } else if (!text.empty()) {
      for (size_t i = 0; i < list.size() && index < 0; ++i) {
        if (lower(list[i].label).find(text) != std::string::npos || clockText(list[i]) == text) {
          index = static_cast<int>(i);
        }
      }
      if (index < 0) {
        *answer = "No reminder matches \"" + argOf(args, "text") + "\" (list_reminders shows them).";
        return false;
      }
    } else {
      *answer = "Give the reminder's number from list_reminders, or part of its label.";
      return false;
    }
    *answer = "Cancelled: " + describeReminder(list[index], nowMinute) + ".";
    list.erase(list.begin() + index);
    *changed = true;
    return true;
  }
  if (tool != "set_alarm" && tool != "add_reminder") {
    *answer = "Unknown reminder tool.";
    return false;
  }
  if (list.size() >= kMaxReminders) {
    *answer = "The list is full (" + std::to_string(kMaxReminders) + " reminders): cancel one first.";
    return false;
  }
  Reminder r;
  r.alarm = tool == "set_alarm";
  r.label = cleanLabel(argOf(args, r.alarm ? "label" : "text"));
  if (!r.alarm && r.label.empty()) {
    *answer = "Say what to remind about (text).";
    return false;
  }
  const std::string inMinutes = argOf(args, "in_minutes");
  const std::string time = argOf(args, "time");
  if (!inMinutes.empty() && time.empty()) {
    const int n = std::atoi(inMinutes.c_str());
    if (!allDigits(inMinutes) || n < 1 || n > 7 * 1440) {
      *answer = "in_minutes must be between 1 and 10080.";
      return false;
    }
    r = snoozed(r, nowMinute, n);
  } else {
    int h = 0, m = 0;
    if (!parseClockTime(time, &h, &m)) {
      *answer = time.empty() ? std::string("Give the time (HH:MM, 24-hour) or in_minutes.")
                             : "Not a time of day: \"" + time + "\" (use HH:MM, 24-hour).";
      return false;
    }
    r.hour = static_cast<uint8_t>(h);
    r.minute = static_cast<uint8_t>(m);
    const std::string days = argOf(args, "days");
    if (!parseDays(days, &r.days)) {
      *answer = "Not a repeat: \"" + days + "\" (daily, weekdays, weekends, or days such as mon,wed,fri).";
      return false;
    }
    if (r.days == 0) {
      const std::string date = lower(argOf(args, "date"));
      const int32_t today = static_cast<int32_t>(floorDiv(nowMinute, 1440));
      const int64_t tod = h * 60 + m;
      if (date.empty()) {
        // The next time it comes round: today if still ahead, else tomorrow.
        r.date = today + (static_cast<int64_t>(today) * 1440 + tod > nowMinute ? 0 : 1);
      } else if (date == "today") {
        r.date = today;
      } else if (date == "tomorrow") {
        r.date = today + 1;
      } else if (!parseDate(date, &r.date)) {
        *answer = "Not a date: \"" + date + "\" (use YYYY-MM-DD, today or tomorrow).";
        return false;
      }
      if (static_cast<int64_t>(r.date) * 1440 + tod <= nowMinute) {
        *answer = "That time has already passed.";
        return false;
      }
    }
  }
  list.push_back(r);
  *changed = true;
  *answer = std::string(r.alarm ? "Alarm set: " : "Reminder added: ") + describeReminder(r, nowMinute) +
            ". It rings on the reader at that time (the reader wakes for it from Desk's battery saver and, on this "
            "reader, from standby).";
  return true;
}

size_t ringCycleSamples(const bool alarm, const int rate) {
  return static_cast<size_t>(rate) * (alarm ? 1600 : 2000) / 1000;
}

int16_t ringSample(const bool alarm, const size_t i, const int rate) {
  // Notes: (start ms, length ms, Hz).
  struct Note {
    int start, length, hz;
  };
  static const Note kAlarm[3] = {{0, 150, 1760}, {250, 150, 1760}, {500, 150, 1760}};
  static const Note kChime[2] = {{0, 300, 880}, {320, 500, 1319}};
  const Note* notes = alarm ? kAlarm : kChime;
  const int count = alarm ? 3 : 2;
  const double tMs = static_cast<double>(i) * 1000.0 / rate;
  for (int n = 0; n < count; ++n) {
    const double into = tMs - notes[n].start;
    if (into < 0 || into >= notes[n].length) continue;
    // 5 ms ramps at both ends (no clicks); the chime's notes fade out.
    double env = std::min(1.0, std::min(into, notes[n].length - into) / 5.0);
    if (!alarm) env *= 1.0 - 0.7 * into / notes[n].length;
    const double phase = 2.0 * 3.14159265358979 * notes[n].hz * into / 1000.0;
    return static_cast<int16_t>(12000.0 * env * std::sin(phase));
  }
  return 0;
}

}  // namespace desk
