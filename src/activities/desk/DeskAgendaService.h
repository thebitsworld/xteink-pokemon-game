#pragma once

#if CROSSINK_DESK

#include <cstdint>

#include "Agenda.h"

// What Desk's agenda is made of (PLAN 59; the rules are in lib/Desk/Agenda.h and Ics.h):
//  - the to-do list of the To-do & Habits app;
//  - up to kMaxFiles .ics files in /calendars;
//  - one calendar address (Settings > Desk > Calendar address), loaded while Wi-Fi is up for the weather and at no
//    other time.
// Two small files keep the result, so that a tick on battery opens those and nothing else. The address is a secret:
// it is never logged nor written anywhere but the settings, only its hash is kept here.
namespace deskagenda {

constexpr const char* kTodoPath = "/.crosspoint/apps-data/todo/todo.txt";
constexpr const char* kCalendarDir = "/calendars";
constexpr const char* kFilesCache = "/.crosspoint/desk-agenda.txt";
constexpr const char* kWebCache = "/.crosspoint/desk-agenda-web.txt";
constexpr int kMaxFiles = 5;

// The kept agenda, on a clock utcOffset minutes from UTC. Empty when the page is off.
void load(desk::Agenda& out, int utcOffset);
// Reads the list and, when they or the day changed, the .ics files; true when `a` changed. today: the local day, -1
// without a clock (the calendars wait for one).
bool refreshFiles(desk::Agenda& a, int32_t today, int utcOffset);

// The next fetch goes ahead however young the kept events are (Refresh was pressed, or a new address).
void askNow();
// With Wi-Fi up: loads the calendar address when it is time to. Up to kFetchMs; the last good events stay after a
// failure. The caller load()s afterwards.
void fetchWeb(uint32_t nowUnix, int utcOffset);

// How the address reads in the settings list: the server's name only.
const char* addressText();

}  // namespace deskagenda

#endif  // CROSSINK_DESK
