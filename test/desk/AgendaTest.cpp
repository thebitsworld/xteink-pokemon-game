// Desk's agenda (lib/Desk/Agenda.h): the to-do list, the kept file, the page's rows.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include "Agenda.h"
#include "Reminders.h"

namespace {

const int32_t kToday = desk::daysFromCivil(2026, 12, 28);

int64_t at(const int day, const int h, const int mi = 0) { return static_cast<int64_t>(kToday + day) * 1440 + h * 60 + mi; }

desk::AgendaEvent timed(const int day, const int from, const int to, const char* title) {
  return {at(day, from), at(day, to), false, title};
}

desk::AgendaTask task(const int day, const char* text) { return {kToday + day, text}; }

std::string show(const desk::Agenda& a, const int64_t now, const int maxRows = 99) {
  std::string out;
  for (const auto& r : desk::agendaRows(a, now, maxRows)) {
    using K = desk::AgendaRow::Kind;
    if (!out.empty()) out += "|";
    if (r.kind == K::Day) out += "#" + std::to_string(r.day - kToday);
    if (r.kind == K::NoDay) out += "#-";
    if (r.kind == K::Event) out += r.event->title;
    if (r.kind == K::Task) out += "[" + r.task->text + "]";
    if (r.kind == K::More) out += "+" + std::to_string(r.count);
  }
  return out;
}

}  // namespace

// The same file test/lua_apps/todo_test.lua reads with the app's own code.
TEST(Agenda, ReadsTheAppsList) {
  std::ifstream file(std::string(DESK_TEST_DATA) + "/todo_sample.txt", std::ios::binary);
  std::stringstream text;
  text << file.rdbuf();
  const auto tasks = desk::parseTodo(text.str());
  const std::vector<std::pair<int, std::string>> want = {
      {desk::daysFromCivil(2026, 12, 1), "09:00 Dentist"},
      {desk::daysFromCivil(2026, 12, 28), "Pay the rent"},
      {desk::daysFromCivil(2027, 1, 1), "From a Markdown list"},
      {desk::daysFromCivil(2027, 2, 28), "Mua b\xC3\xA1nh ch\xC6\xB0ng"},
      {-1, "Call the bank"},
      {-1, "2026-02-30 Not a day"},
      {-1, "2026-12-31"},
  };
  ASSERT_EQ(tasks.size(), want.size());
  for (size_t i = 0; i < want.size(); ++i) {
    EXPECT_EQ(tasks[i].due, want[i].first) << i;
    EXPECT_EQ(tasks[i].text, want[i].second) << i;
  }
  // The soonest are kept of too many.
  std::string many;
  for (int i = 0; i < 100; ++i) many += "no day " + std::to_string(i) + "\n";
  many += "2026-12-28 due\n";
  const auto kept = desk::parseTodo(many);
  EXPECT_EQ(kept.size(), desk::kMaxAgendaTasks);
  EXPECT_EQ(kept[0].text, "due");
  EXPECT_EQ(kept[1].text, "no day 0");
}

TEST(Agenda, FinishedSaves) {
  std::string text = "[ ] one\n#end 8\n";
  EXPECT_TRUE(desk::finishedSave(text));
  EXPECT_EQ(text, "[ ] one\n");
  for (const char* cut : {"", "[ ] one\n", "[ ] one\n#end 8", "[ ] one\n#end 7\n", "[ ] on"}) {
    std::string s = cut;
    EXPECT_FALSE(desk::finishedSave(s)) << cut;
  }
  std::string empty = "#end 0\n";
  EXPECT_TRUE(desk::finishedSave(empty));
  EXPECT_EQ(empty, "");
}

TEST(Agenda, KeptFileComesBackWhole) {
  desk::Agenda a;
  a.fileEvents = {timed(0, 9, 10, "Stand-up 1"), {at(1, 0), at(3, 0), true, "Trip"}};
  a.webEvents = {timed(2, 1, 2, "")};
  a.tasks = {task(0, "Pay 2 bills"), {-1, "Someday"}};
  a.haveList = true;
  a.fileDay = kToday;
  a.fileOffset = -210;
  a.fileStamp = 4000000000u;
  a.webAddress = 4000000001u;
  a.webOffset = 420;
  a.webAt = 1798000000u;
  a.webTried = 1798000060u;
  const std::string text = desk::formatAgenda(a);
  desk::Agenda b;
  ASSERT_TRUE(desk::parseAgenda(text, b));
  EXPECT_EQ(desk::formatAgenda(b), text);
  EXPECT_EQ(b.fileEvents[1].end, at(3, 0));
  EXPECT_TRUE(b.fileEvents[1].allDay);
  EXPECT_EQ(b.tasks[1].due, -1);
  EXPECT_EQ(b.fileOffset, -210);
  EXPECT_EQ(b.webAddress, 4000000001u);
  // Cut short, or something else: nothing.
  EXPECT_FALSE(desk::parseAgenda(text.substr(0, text.size() - 4), b));
  EXPECT_FALSE(b.hasSource());
  EXPECT_FALSE(desk::parseAgenda("", b));
  EXPECT_FALSE(desk::parseAgenda("{\"a\":1}\nend\n", b));
}

TEST(Agenda, Addresses) {
  EXPECT_EQ(desk::calendarUrl(" webcal://cal.example.com/a.ics "), "https://cal.example.com/a.ics");
  EXPECT_EQ(desk::calendarUrl("HTTPS://cal.example.com/A?k=v"), "https://cal.example.com/A?k=v");
  EXPECT_EQ(desk::calendarUrl("cal.example.com/a.ics"), "https://cal.example.com/a.ics");
  for (const char* bad : {"", "http://cal.example.com/a.ics", "file:///etc/x", "https://", "calendar", "a b.com/x"}) {
    EXPECT_EQ(desk::calendarUrl(bad), "") << bad;
  }
  EXPECT_EQ(desk::calendarHost("https://me:pw@cal.example.com/private-123/basic.ics"), "cal.example.com");
}

TEST(Agenda, RowsByDay) {
  desk::Agenda a;
  a.fileEvents = {timed(0, 9, 10, "Early"), timed(0, 14, 15, "Late"), timed(1, 8, 9, "Tomorrow")};
  a.webEvents = {{at(-1, 0), at(1, 0), true, "Holiday"}, timed(0, 10, 12, "Now")};
  a.tasks = {task(-3, "late"), task(0, "today"), task(1, "next"), task(20, "far"), {-1, "undated"}};
  EXPECT_EQ(show(a, at(0, 11)), "#0|Holiday|Now|Late|[late]|[today]|#1|Tomorrow|[next]|#-|[undated]");
  EXPECT_EQ(show(a, at(0, 0)), "#0|Holiday|Early|Now|Late|[late]|[today]|#1|Tomorrow|[next]|#-|[undated]");
  // Past midnight the new day's list takes over.
  const auto rows = desk::agendaRows(a, at(1, 0), 99);
  EXPECT_EQ(rows[0].day, kToday + 1);
  EXPECT_EQ(rows[1].event->title, "Tomorrow");
  EXPECT_EQ(rows[2].task->text, "late");
  EXPECT_EQ(show(desk::Agenda{}, at(0, 9)), "#0");
}

TEST(Agenda, RowsThatDoNotFit) {
  desk::Agenda a;
  for (int i = 0; i < 6; ++i) a.fileEvents.push_back(timed(0, 10 + i, 11 + i, "e"));
  for (int i = 1; i < 6; ++i) a.fileEvents.push_back(timed(i, 9, 10, "f"));
  for (int i = 0; i < 9; ++i) a.tasks.push_back({-1, "u"});
  const int total = 6 + 5 + 9;
  for (int room = 2; room < 30; ++room) {
    const auto rows = desk::agendaRows(a, at(0, 8), room);
    EXPECT_LE(static_cast<int>(rows.size()), room);
    int items = 0, more = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
      using K = desk::AgendaRow::Kind;
      const bool heading = rows[i].kind == K::Day || rows[i].kind == K::NoDay;
      if (rows[i].kind == K::More) more = rows[i].count;
      if (rows[i].kind == K::Event || rows[i].kind == K::Task) ++items;
      if (heading && i > 0) {
        ASSERT_LT(i + 1, rows.size());
        EXPECT_TRUE(rows[i + 1].kind == K::Event || rows[i + 1].kind == K::Task) << room;
      }
    }
    EXPECT_EQ(items + more, total) << room;
  }
  EXPECT_EQ(show(a, at(0, 8), 14), "#0|e|e|e|e|e|e|#1|f|#-|[u]|[u]|[u]|+10");
}

TEST(Agenda, TheLineOnTheClockPage) {
  desk::Agenda a;
  EXPECT_EQ(desk::agendaLine(a, at(0, 9)).event, nullptr);
  a.webEvents = {{at(0, 0), at(1, 0), true, "Holiday"}, timed(0, 9, 10, "Stand-up"), timed(1, 9, 10, "Next day")};
  a.tasks = {task(-1, "late"), task(0, "today"), task(1, "next"), {-1, "undated"}};
  EXPECT_EQ(desk::agendaLine(a, at(0, 8)).event->title, "Stand-up");
  EXPECT_EQ(desk::agendaLine(a, at(0, 9, 59)).event->title, "Stand-up");
  EXPECT_EQ(desk::agendaLine(a, at(0, 10)).event->title, "Holiday");
  EXPECT_EQ(desk::agendaLine(a, at(0, 10)).tasksDue, 2);
  EXPECT_EQ(desk::agendaLine(a, at(0, 10)).firstDue->text, "late");
}
