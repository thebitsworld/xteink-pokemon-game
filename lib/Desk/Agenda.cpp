#include "Agenda.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Reminders.h"

namespace desk {

namespace {

constexpr int64_t kDay = 1440;
constexpr char kHeader[] = "agenda 1";
constexpr size_t kMaxTaskText = 96;  // bytes kept of a task

std::string trim(const std::string& s) {
  const size_t from = s.find_first_not_of(" \t\r");
  if (from == std::string::npos) return "";
  return s.substr(from, s.find_last_not_of(" \t\r") - from + 1);
}

void cut(std::string& s, size_t max) {
  if (s.size() <= max) return;
  while (max > 0 && (static_cast<uint8_t>(s[max]) & 0xC0) == 0x80) --max;
  s.resize(max);
}

template <typename Line>
void eachLine(const std::string& text, Line line) {
  size_t at = 0;
  if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) at = 3;
  while (at < text.size()) {
    const size_t end = std::min(text.find('\n', at), text.size());
    line(text.substr(at, end - at));
    at = end + 1;
  }
}

bool startsWith(const std::string& s, const char* prefix) { return s.compare(0, std::strlen(prefix), prefix) == 0; }

std::string lower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
  }
  return s;
}

}  // namespace

std::vector<AgendaTask> parseTodo(const std::string& text) {
  std::vector<AgendaTask> out;
  eachLine(text, [&out](const std::string& raw) {
    std::string line = trim(raw);
    if (line.empty() || line[0] == '#') return;
    // "- [ ] text": a Markdown list.
    if (line[0] == '-' || line[0] == '*') {
      const size_t mark = line.find_first_not_of(" \t", 1);
      if (mark != std::string::npos && mark > 1 && line[mark] == '[') line = line.substr(mark);
    }
    if (line.size() >= 3 && line[0] == '[' && line[2] == ']') {
      if (line[1] == 'x' || line[1] == 'X') return;  // done
      if (line[1] == ' ') line = trim(line.substr(3));
    }
    AgendaTask task;
    if (line.size() > 11 && (line[10] == ' ' || line[10] == '\t') && parseDate(line.substr(0, 10), &task.due)) {
      line = trim(line.substr(11));
    } else {
      task.due = -1;
    }
    if (line.empty()) return;
    cut(line, kMaxTaskText);
    task.text = std::move(line);
    const uint32_t due = static_cast<uint32_t>(task.due);  // -1: after every day
    const auto at = std::upper_bound(out.begin(), out.end(), due, [](const uint32_t d, const AgendaTask& other) {
      return d < static_cast<uint32_t>(other.due);
    });
    if (at == out.end() && out.size() >= kMaxAgendaTasks) return;
    out.insert(at, std::move(task));
    if (out.size() > kMaxAgendaTasks) out.pop_back();
  });
  return out;
}

bool finishedSave(std::string& text) {
  if (text.empty() || text.back() != '\n') return false;
  const size_t at = text.rfind("#end ");
  if (at == std::string::npos) return false;
  char tail[24];
  std::snprintf(tail, sizeof(tail), "#end %u\n", static_cast<unsigned>(at));
  if (text.compare(at, std::string::npos, tail) != 0) return false;
  text.resize(at);
  return true;
}

// One line a value: "F" / "W" events (start end all-day title), "T" tasks (day text).
std::string formatAgenda(const Agenda& a) {
  std::string out = kHeader;
  char buf[96];
  std::snprintf(buf, sizeof(buf), "\nfiles %d %d %lu\nweb %lu %d %lu %lu\nlist %d\n", static_cast<int>(a.fileDay),
                a.fileOffset, static_cast<unsigned long>(a.fileStamp), static_cast<unsigned long>(a.webAddress),
                a.webOffset, static_cast<unsigned long>(a.webAt), static_cast<unsigned long>(a.webTried),
                a.haveList ? 1 : 0);
  out += buf;
  for (const auto* events : {&a.fileEvents, &a.webEvents}) {
    for (const AgendaEvent& e : *events) {
      std::snprintf(buf, sizeof(buf), "%c %lld %lld %d ", events == &a.fileEvents ? 'F' : 'W',
                    static_cast<long long>(e.start), static_cast<long long>(e.end), e.allDay ? 1 : 0);
      out += buf;
      out += e.title;
      out += '\n';
    }
  }
  for (const AgendaTask& t : a.tasks) {
    std::snprintf(buf, sizeof(buf), "T %d ", static_cast<int>(t.due));
    out += buf;
    out += t.text;
    out += '\n';
  }
  out += "end\n";
  return out;
}

bool parseAgenda(const std::string& text, Agenda& out) {
  out = Agenda{};
  bool header = false;
  bool whole = false;
  bool first = true;
  eachLine(text, [&](const std::string& line) {
    if (first) header = line == kHeader;
    first = false;
    if (!header) return;
    if (line == "end") whole = true;
    const char* p = line.c_str();
    char* next = nullptr;
    const auto number = [&next]() { return std::strtoll(next, &next, 10); };
    if (startsWith(line, "files ")) {
      next = const_cast<char*>(p) + 6;
      out.fileDay = static_cast<int32_t>(number());
      out.fileOffset = static_cast<int>(number());
      out.fileStamp = static_cast<uint32_t>(number());
    } else if (startsWith(line, "web ")) {
      next = const_cast<char*>(p) + 4;
      out.webAddress = static_cast<uint32_t>(number());
      out.webOffset = static_cast<int>(number());
      out.webAt = static_cast<uint32_t>(number());
      out.webTried = static_cast<uint32_t>(number());
    } else if (startsWith(line, "list ")) {
      out.haveList = line[5] == '1';
    } else if (startsWith(line, "F ") || startsWith(line, "W ")) {
      auto& events = line[0] == 'F' ? out.fileEvents : out.webEvents;
      if (events.size() >= kMaxAgendaEvents) return;
      AgendaEvent e;
      next = const_cast<char*>(p) + 2;
      e.start = number();
      e.end = number();
      e.allDay = number() != 0;
      e.title = *next == ' ' ? next + 1 : next;
      events.push_back(std::move(e));
    } else if (startsWith(line, "T ") && out.tasks.size() < kMaxAgendaTasks) {
      AgendaTask t;
      next = const_cast<char*>(p) + 2;
      t.due = static_cast<int32_t>(number());
      t.text = *next == ' ' ? next + 1 : next;
      out.tasks.push_back(std::move(t));
    }
  });
  if (!whole) out = Agenda{};
  return whole;
}

std::string calendarUrl(const std::string& typed) {
  std::string url = trim(typed);
  const std::string low = lower(url.substr(0, 9));
  if (startsWith(low, "webcal://")) {
    url = "https://" + url.substr(9);
  } else if (startsWith(low, "https://")) {
    url = "https://" + url.substr(8);
  } else if (url.find("://") == std::string::npos && !url.empty()) {
    url = "https://" + url;
  } else {
    return "";
  }
  const std::string host = calendarHost(url);
  if (host.find('.') == std::string::npos || url.find_first_of(" \t") != std::string::npos) return "";
  return url;
}

std::string calendarHost(const std::string& url) {
  size_t from = url.find("://");
  from = from == std::string::npos ? 0 : from + 3;
  std::string host = url.substr(from, url.find_first_of("/?#", from) - from);
  // "user:password@host" gives only the host.
  const size_t at = host.rfind('@');
  if (at != std::string::npos) host = host.substr(at + 1);
  return host;
}

uint32_t agendaHash(const std::string& text) {
  uint32_t h = 2166136261u;
  for (const char c : text) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
  return h == 0 ? 1 : h;
}

namespace {

// Both calendars' events in time order.
std::vector<const AgendaEvent*> merged(const Agenda& a) {
  std::vector<const AgendaEvent*> out;
  out.reserve(a.fileEvents.size() + a.webEvents.size());
  for (const AgendaEvent& e : a.fileEvents) out.push_back(&e);
  for (const AgendaEvent& e : a.webEvents) out.push_back(&e);
  std::stable_sort(out.begin(), out.end(),
                   [](const AgendaEvent* x, const AgendaEvent* y) { return x->start < y->start; });
  return out;
}

bool over(const AgendaEvent& e, const int64_t now) { return e.end <= now && !(e.end == e.start && e.start == now); }

}  // namespace

std::vector<AgendaRow> agendaRows(const Agenda& a, const int64_t nowMinute, const int maxRows) {
  const int32_t today = static_cast<int32_t>(nowMinute / kDay);
  const auto events = merged(a);
  std::vector<AgendaRow> rows;
  const auto add = [&rows](const AgendaRow::Kind kind, const int32_t day, const AgendaEvent* e, const AgendaTask* t) {
    AgendaRow row;
    row.kind = kind;
    row.day = day;
    row.event = e;
    row.task = t;
    rows.push_back(row);
  };

  // Today: what is going on or still comes, whole days first, then the tasks due.
  add(AgendaRow::Kind::Day, today, nullptr, nullptr);
  for (const bool allDay : {true, false}) {
    for (const AgendaEvent* e : events) {
      if (e->allDay == allDay && e->start < (today + 1) * kDay && !over(*e, nowMinute)) {
        add(AgendaRow::Kind::Event, today, e, nullptr);
      }
    }
  }
  std::vector<const AgendaTask*> noDay;
  for (const AgendaTask& t : a.tasks) {
    if (t.due < 0) noDay.push_back(&t);
    else if (t.due <= today) add(AgendaRow::Kind::Task, today, nullptr, &t);
  }

  // The days ahead, each under its heading.
  std::vector<AgendaRow> todayRows = std::move(rows);
  rows.clear();
  for (int32_t day = today + 1; day < today + kAgendaDays; ++day) {
    bool heading = false;
    const auto head = [&]() {
      if (!heading) add(AgendaRow::Kind::Day, day, nullptr, nullptr);
      heading = true;
    };
    for (const AgendaEvent* e : events) {
      if (e->start / kDay == day) head(), add(AgendaRow::Kind::Event, day, e, nullptr);
    }
    for (const AgendaTask& t : a.tasks) {
      if (t.due == day) head(), add(AgendaRow::Kind::Task, day, nullptr, &t);
    }
  }
  std::vector<AgendaRow> later = std::move(rows);
  rows.clear();
  if (!noDay.empty()) add(AgendaRow::Kind::NoDay, 0, nullptr, nullptr);
  for (const AgendaTask* t : noDay) add(AgendaRow::Kind::Task, 0, nullptr, t);
  std::vector<AgendaRow> undated = std::move(rows);

  // Too many: today keeps its place, the tasks without a day keep up to four rows, "+N" says what is left out.
  const auto isHeading = [](const AgendaRow& r) {
    return r.kind == AgendaRow::Kind::Day || r.kind == AgendaRow::Kind::NoDay;
  };
  std::vector<AgendaRow> out = std::move(todayRows);
  const int total = static_cast<int>(out.size() + later.size() + undated.size());
  if (total <= maxRows) {
    out.insert(out.end(), later.begin(), later.end());
    out.insert(out.end(), undated.begin(), undated.end());
    return out;
  }
  int hidden = 0;
  const auto trimTo = [&](std::vector<AgendaRow>& list, const int size) {
    while (static_cast<int>(list.size()) > std::max(size, 0) || (!list.empty() && isHeading(list.back()) && size > 0 &&
                                                                 list.size() > 1)) {
      if (!isHeading(list.back())) ++hidden;
      list.pop_back();
    }
    // A heading alone says nothing.
    if (list.size() == 1 && isHeading(list.back()) && &list != &out) list.clear();
  };
  const int room = std::max(1, maxRows - 1);  // the last row is "+N"
  if (static_cast<int>(out.size()) > room) trimTo(out, room);
  const int left = room - static_cast<int>(out.size());
  const int keepUndated = std::min(static_cast<int>(undated.size()), std::max(std::min(4, left), left - static_cast<int>(later.size())));
  trimTo(later, left - keepUndated);
  trimTo(undated, left - static_cast<int>(later.size()));
  out.insert(out.end(), later.begin(), later.end());
  out.insert(out.end(), undated.begin(), undated.end());
  AgendaRow more;
  more.kind = AgendaRow::Kind::More;
  more.count = hidden;
  if (hidden > 0) out.push_back(more);
  return out;
}

AgendaLine agendaLine(const Agenda& a, const int64_t nowMinute) {
  AgendaLine line;
  const int32_t today = static_cast<int32_t>(nowMinute / kDay);
  // A timed event says more than a whole day.
  for (const auto* events : {&a.fileEvents, &a.webEvents}) {
    for (const AgendaEvent& e : *events) {
      if (e.start >= (today + 1) * kDay || over(e, nowMinute)) continue;
      const bool better = line.event == nullptr || (line.event->allDay && !e.allDay) ||
                          (line.event->allDay == e.allDay && e.start < line.event->start);
      if (better) line.event = &e;
    }
  }
  for (const AgendaTask& t : a.tasks) {
    if (t.due < 0 || t.due > today) continue;
    if (line.firstDue == nullptr) line.firstDue = &t;
    ++line.tasksDue;
  }
  return line;
}

}  // namespace desk
