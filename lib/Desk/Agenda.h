#pragma once

// Desk's agenda (PLAN 59): the open tasks of the to-do list and the events of the calendars, as rows for the page and
// one line for the clock page. Pure logic on local days and minutes since 1970-01-01, no I/O; tested on the host
// (test/desk/AgendaTest.cpp).
//
// The to-do list is the plain file the To-do & Habits app writes (apps/todo/store.lua says how it looks, tasks.lua
// reads it; change both together). The agenda is kept on the card as a small file of its own (formatAgenda), so that a minute's tick on
// battery reads neither the list nor a calendar.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Ics.h"

namespace desk {

constexpr int kAgendaDays = 14;           // how far ahead calendars are read
constexpr size_t kMaxAgendaEvents = 40;   // of the files, and again of the address
constexpr size_t kMaxAgendaTasks = 40;    // open ones, the soonest first
constexpr size_t kMaxTodoBytes = 8192;    // twice what the app keeps: the file may be written by hand
constexpr size_t kMaxCalendarUrl = 320;

struct AgendaTask {
  int32_t due = -1;  // local day, -1 without one
  std::string text;
};

struct Agenda {
  std::vector<AgendaEvent> fileEvents;  // the .ics files on the card
  std::vector<AgendaEvent> webEvents;   // the calendar address
  std::vector<AgendaTask> tasks;
  bool haveList = false;     // the to-do file is there
  int32_t fileDay = -1;      // the day the files were read for
  int fileOffset = 0;        // the reader's UTC offset then
  uint32_t fileStamp = 0;    // the files' names, sizes and times; 0: no files
  uint32_t webAddress = 0;   // hash of the address the web events are from; 0: none
  int webOffset = 0;
  uint32_t webAt = 0;        // when they were loaded (Unix time), 0: never
  uint32_t webTried = 0;     // the last try

  // Something to show an agenda for: a list, a calendar file or an address.
  bool hasSource() const { return haveList || fileStamp != 0 || webAddress != 0; }
};

// The open tasks of todo.txt, the soonest first, then those without a day.
std::vector<AgendaTask> parseTodo(const std::string& text);
// The text of a finished todo.txt.new (apps/todo/safefile.lua), false when the app's save was cut short.
bool finishedSave(std::string& text);

std::string formatAgenda(const Agenda& a);
bool parseAgenda(const std::string& text, Agenda& out);

// "webcal://" and a bare "host/path" become "https://"; empty for anything else that is not https (a private address
// must not travel in the clear).
std::string calendarUrl(const std::string& typed);
// Only the server's name, for the screen and the log: the rest of the address is a secret.
std::string calendarHost(const std::string& url);
uint32_t agendaHash(const std::string& text);

struct AgendaRow {
  enum class Kind : uint8_t { Day, NoDay, Event, Task, More } kind = Kind::Day;
  int32_t day = 0;                     // Day: its heading; Event, Task: the day it is under
  const AgendaEvent* event = nullptr;  // into the Agenda
  const AgendaTask* task = nullptr;
  int count = 0;                       // More: rows left out
};
// At most maxRows rows: today (events not over yet, tasks due or late), the days ahead, then tasks without a day.
std::vector<AgendaRow> agendaRows(const Agenda& a, int64_t nowMinute, int maxRows);

struct AgendaLine {
  const AgendaEvent* event = nullptr;  // the next event of today, running or to come
  int tasksDue = 0;                    // else: open tasks due today or late
  const AgendaTask* firstDue = nullptr;
};
AgendaLine agendaLine(const Agenda& a, int64_t nowMinute);

}  // namespace desk
