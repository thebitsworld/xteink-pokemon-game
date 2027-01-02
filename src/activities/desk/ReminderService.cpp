#include "ReminderService.h"

#if CROSSINK_DESK && CROSSINK_REMINDERS

#include <Arduino.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>

#include "CrossPointSettings.h"

#ifndef SIMULATOR
#include <esp_attr.h>
#endif

namespace reminders {

namespace {

constexpr uint32_t kCheckMagic = 0x52454D31;  // "REM1"
constexpr int64_t kLookBackMinutes = 12 * 60;  // reminders missed while off longer ago are not shown
constexpr int64_t kLateMinutes = 5;            // missed by more: shown without ringing
constexpr uint32_t kReloadEveryMs = 5 * 60 * 1000;  // the file may have been edited from a PC

#ifndef SIMULATOR
RTC_NOINIT_ATTR uint32_t s_checkMagic;
RTC_NOINIT_ATTR int64_t s_lastChecked;
#else
uint32_t s_checkMagic = 0;
int64_t s_lastChecked = 0;
#endif

std::vector<desk::Reminder> s_list;
bool s_loaded = false;
uint32_t s_loadedMs = 0;
uint32_t s_lastPollMs = 0;

// The last minute checked, from RTC memory; on a cold boot two minutes back (a reminder that woke the reader just
// now still rings).
int64_t lastChecked(const int64_t now) {
  if (s_checkMagic != kCheckMagic || s_lastChecked > now + 1440 || s_lastChecked < now - 400LL * 1440) {
    s_checkMagic = kCheckMagic;
    s_lastChecked = now - 2;
  }
  return s_lastChecked;
}

void ensureLoaded() {
  if (!s_loaded || millis() - s_loadedMs > kReloadEveryMs) reload();
}

}  // namespace

bool nowLocalMinute(int64_t* out) {
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (!halClock.getDateTime(y, mo, d, h, mi) || y < 2024) return false;
  // The UTC offset in quarter hours, biased by 48 (as HalClock::formatTime reads it).
  const int offset = (std::min<int>(SETTINGS.clockUtcOffsetQ, 104) - 48) * 15;
  *out = static_cast<int64_t>(desk::daysFromCivil(y, mo, d)) * 1440 + h * 60 + mi + offset;
  return true;
}

std::vector<desk::Reminder>& list() {
  ensureLoaded();
  return s_list;
}

void reload() {
  s_loaded = true;
  s_loadedMs = millis();
  std::string text;
  if (!Storage.ready() || !Storage.exists(kPath) || !Storage.readFileToString("REM", kPath, 16 * 1024, text)) {
    // No file (or no card yet): keep what is in memory (an empty list at boot).
    return;
  }
  s_list = desk::parseReminders(text);
}

bool save() {
  if (!Storage.ready()) return false;
  Storage.mkdir("/.crosspoint");
  const std::string text = desk::formatReminders(s_list);
  const bool ok = Storage.writeFile(kPath, String(text.c_str()));
  if (!ok) LOG_ERR("REM", "could not save %s", kPath);
  s_loadedMs = millis();
  return ok;
}

int next(int64_t* atMinute) {
  int64_t now = 0;
  if (!nowLocalMinute(&now)) return -1;
  return desk::nextDue(list(), now, atMinute);
}

int64_t minutesToNext() {
  int64_t at = 0;
  int64_t now = 0;
  if (!nowLocalMinute(&now) || desk::nextDue(list(), now, &at) < 0) return -1;
  return at - now - 1;  // the rest of this minute counts apart (deskpower::msToNextMinute)
}

uint64_t sleepMsToNext(const uint32_t minuteLeftMs) {
  int64_t now = 0;
  if (!nowLocalMinute(&now)) return 0;
  return desk::sleepMsToNext(list(), std::max(lastChecked(now), now - kLookBackMinutes), now, minuteLeftMs);
}

bool takeDue(std::vector<Due>* out) {
  // Once a second is plenty.
  if (millis() - s_lastPollMs < 1000) return false;
  s_lastPollMs = millis();
  int64_t now = 0;
  if (!nowLocalMinute(&now)) return false;
  const int64_t from = std::max(lastChecked(now), now - kLookBackMinutes);
  if (now <= from) return false;
  auto& l = list();
  const auto due = desk::dueBetween(l, from, now);
  s_lastChecked = now;
  if (due.empty()) return false;
  out->clear();
  for (const auto& d : due) {
    Due item;
    item.reminder = l[d.index];
    item.minute = d.minute;
    item.late = now - d.minute > kLateMinutes;
    out->push_back(std::move(item));
  }
  if (desk::dropFiredOnce(l, due)) save();
  LOG_INF("REM", "%u reminder(s) due", static_cast<unsigned>(out->size()));
  return true;
}

bool dueNow() {
  int64_t now = 0;
  if (!nowLocalMinute(&now)) return false;
  const int64_t from = std::max(lastChecked(now), now - kLookBackMinutes);
  return now > from && !desk::dueBetween(list(), from, now).empty();
}

void snooze(const desk::Reminder& r) {
  int64_t now = 0;
  if (!nowLocalMinute(&now)) return;
  auto& l = list();
  if (l.size() >= desk::kMaxReminders) l.erase(l.begin());
  l.push_back(desk::snoozed(r, now, kSnoozeMinutes));
  save();
}

std::string runTool(const std::string& tool, const std::map<std::string, std::string>& args, bool* error) {
  int64_t now = 0;
  if (!nowLocalMinute(&now)) {
    *error = true;
    return "The reader's clock is not set (Settings > System > Sync Date/Time), so it cannot keep reminders.";
  }
  reload();  // the file may have been edited from a PC since
  std::string answer;
  bool changed = false;
  *error = !desk::runReminderTool(tool, args, s_list, now, &answer, &changed);
  if (changed && !save()) {
    *error = true;
    return "The reminders file on the SD card could not be written.";
  }
  return answer;
}

}  // namespace reminders

#endif  // CROSSINK_DESK && CROSSINK_REMINDERS
