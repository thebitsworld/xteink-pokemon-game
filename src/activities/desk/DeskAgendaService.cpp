#include "DeskAgendaService.h"

#if CROSSINK_DESK

#include <Arduino.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <new>

#include "CrossPointSettings.h"
#include "DeskPower.h"
#include "DeskWeatherService.h"
#include "KOReaderSyncClient.h"
#include "network/HttpDownloader.h"

namespace deskagenda {

namespace {

constexpr char TAG[] = "DESKAG";
constexpr size_t kMaxCacheBytes = 16 * 1024;
constexpr size_t kMaxFileBytes = 4 * 1024 * 1024;  // of one .ics file, and of the address
constexpr uint32_t kReadMs = 15000;                // reading all the .ics files
constexpr uint32_t kFetchMs = 30000;
constexpr uint32_t kConnectMs = 12000;
// How old the address's events may get, and the wait after a failed try.
constexpr uint32_t kEverySecPower = 60 * 60;
constexpr uint32_t kEverySecBattery = 6 * 60 * 60;
constexpr uint32_t kRetrySecPower = 15 * 60;
constexpr uint32_t kRetrySecBattery = 2 * 60 * 60;

std::atomic<bool> asked{false};

std::string usableUrl() {
#ifdef SIMULATOR
  // Tests load from a server on this computer.
  if (std::strncmp(SETTINGS.deskCalendarUrl, "http://127.0.0.1", 16) == 0) return SETTINGS.deskCalendarUrl;
#endif
  return desk::calendarUrl(SETTINGS.deskCalendarUrl);
}

bool loadCache(const char* path, desk::Agenda& out) {
  std::string text;
  return Storage.exists(path) && Storage.readFileToString(TAG, path, kMaxCacheBytes, text) &&
         desk::parseAgenda(text, out);
}

void saveCache(const char* path, const desk::Agenda& a) {
  if (!Storage.writeFile(path, String(desk::formatAgenda(a).c_str()))) LOG_ERR(TAG, "Could not keep the agenda");
}

// The reader's clock was set to another offset since: timed events move, whole days do not.
void shiftEvents(std::vector<desk::AgendaEvent>& events, const int by) {
  if (by == 0) return;
  for (desk::AgendaEvent& e : events) {
    if (e.allDay) continue;
    e.start += by;
    e.end += by;
  }
}

struct CalendarFile {
  std::string path;
  size_t size = 0;
};

// The .ics files, and a number that changes with their names, sizes and times.
std::vector<CalendarFile> calendarFiles(uint32_t& stamp) {
  std::vector<CalendarFile> files;
  stamp = 0;
  if (!Storage.exists(kCalendarDir)) return files;
  auto dir = Storage.open(kCalendarDir);
  if (!dir || !dir.isDirectory()) return files;
  std::string seen;
  char name[128];
  int looked = 0;
  for (auto file = dir.openNextFile(); file && static_cast<int>(files.size()) < kMaxFiles && looked < 200;
       file = dir.openNextFile(), ++looked) {
    file.getName(name, sizeof(name));
    const size_t n = std::strlen(name);
    if (!file.isDirectory() && name[0] != '.' && n > 4 && strcasecmp(name + n - 4, ".ics") == 0) {
      files.push_back({std::string(kCalendarDir) + "/" + name, file.size()});
      seen += name;
      seen += '/' + std::to_string(file.size()) + '/' + std::to_string(file.modificationTime()) + '\n';
    }
    file.close();
  }
  if (!files.empty()) stamp = desk::agendaHash(seen);
  return files;
}

void addEvents(std::vector<desk::AgendaEvent>& to, std::vector<desk::AgendaEvent>&& from) {
  for (desk::AgendaEvent& e : from) to.push_back(std::move(e));
  std::stable_sort(to.begin(), to.end(),
                   [](const desk::AgendaEvent& a, const desk::AgendaEvent& b) { return a.start < b.start; });
  if (to.size() > desk::kMaxAgendaEvents) to.resize(desk::kMaxAgendaEvents);
}

std::vector<desk::AgendaEvent> readFiles(const std::vector<CalendarFile>& files, const int32_t today,
                                         const int utcOffset) {
  std::vector<desk::AgendaEvent> events;
  const int64_t from = static_cast<int64_t>(today) * 1440;
  std::unique_ptr<char[]> buffer(new (std::nothrow) char[1024]);
  if (!buffer) return events;
  const uint32_t t0 = millis();
  for (const CalendarFile& f : files) {
    HalFile file;
    if (f.size > kMaxFileBytes || !Storage.openFileForRead(TAG, f.path, file)) {
      LOG_ERR(TAG, "Calendar left out (%u bytes)", static_cast<unsigned>(f.size));
      continue;
    }
    desk::IcsParser parser(from, from + desk::kAgendaDays * 1440, utcOffset, desk::kMaxAgendaEvents);
    int got = 0;
    int pieces = 0;
    while (millis() - t0 < kReadMs && (got = file.read(buffer.get(), 1024)) > 0) {
      parser.feed(buffer.get(), static_cast<size_t>(got));
      if (++pieces % 32 == 0) {
        deskpower::watchdogFeed();
        delay(1);
      }
    }
    file.close();
    addEvents(events, parser.finish());
  }
  LOG_INF(TAG, "%u calendar files read in %lu ms: %u events", static_cast<unsigned>(files.size()),
          static_cast<unsigned long>(millis() - t0), static_cast<unsigned>(events.size()));
  return events;
}

// The app's list, or the save a power cut left finished beside it (apps/todo/safefile.lua).
bool readList(std::string& text) {
  const std::string saved = std::string(kTodoPath) + ".new";
  if (Storage.exists(saved.c_str()) && Storage.readFileToString(TAG, saved, desk::kMaxTodoBytes + 32, text) &&
      desk::finishedSave(text)) {
    return true;
  }
  text.clear();
  return Storage.exists(kTodoPath) && Storage.readFileToString(TAG, kTodoPath, desk::kMaxTodoBytes + 32, text);
}

bool sameTasks(const std::vector<desk::AgendaTask>& a, const std::vector<desk::AgendaTask>& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto& x, const auto& y) {
           return x.due == y.due && x.text == y.text;
         });
}

}  // namespace

void load(desk::Agenda& out, const int utcOffset) {
  out = desk::Agenda{};
  if (!SETTINGS.deskShowAgenda) return;
  loadCache(kFilesCache, out);
  shiftEvents(out.fileEvents, utcOffset - out.fileOffset);
  if (SETTINGS.deskCalendarUrl[0] == '\0') return;
  out.webAddress = desk::agendaHash(SETTINGS.deskCalendarUrl);
  desk::Agenda web;
  if (!loadCache(kWebCache, web) || web.webAddress != out.webAddress) return;
  out.webEvents = std::move(web.webEvents);
  out.webOffset = web.webOffset;
  out.webAt = web.webAt;
  out.webTried = web.webTried;
  shiftEvents(out.webEvents, utcOffset - web.webOffset);
}

bool refreshFiles(desk::Agenda& a, const int32_t today, const int utcOffset) {
  if (!SETTINGS.deskShowAgenda) return false;
  std::string text;
  const bool haveList = readList(text);
  std::vector<desk::AgendaTask> tasks = haveList ? desk::parseTodo(text) : std::vector<desk::AgendaTask>{};
  uint32_t stamp = 0;
  const std::vector<CalendarFile> files = calendarFiles(stamp);
  const bool filesChanged =
      stamp != a.fileStamp || (stamp != 0 && today >= 0 && (today != a.fileDay || utcOffset != a.fileOffset));
  if (haveList == a.haveList && sameTasks(tasks, a.tasks) && !filesChanged) return false;
  a.haveList = haveList;
  a.tasks = std::move(tasks);
  if (filesChanged) {
    a.fileEvents.clear();
    a.fileStamp = stamp;
    a.fileDay = today;
    a.fileOffset = utcOffset;
    if (stamp != 0 && today >= 0) a.fileEvents = readFiles(files, today, utcOffset);
  }
  // Nothing on the card any more: no file, and no reading it every minute.
  if (!a.haveList && a.fileStamp == 0) {
    Storage.remove(kFilesCache);
    return true;
  }
  desk::Agenda kept;
  kept.fileEvents = a.fileEvents;
  kept.tasks = a.tasks;
  kept.haveList = a.haveList;
  kept.fileDay = a.fileDay;
  kept.fileOffset = a.fileOffset;
  kept.fileStamp = a.fileStamp;
  saveCache(kFilesCache, kept);
  return true;
}

void askNow() { asked = true; }

void fetchWeb(const uint32_t nowUnix, const int utcOffset) {
  const bool now = asked.exchange(false);
  if (!SETTINGS.deskShowAgenda || SETTINGS.deskCalendarUrl[0] == '\0' || nowUnix == 0 || deskweather::cancelled()) {
    return;
  }
  const std::string url = usableUrl();
  if (url.empty()) return;  // the settings say so
  desk::Agenda web;
  const uint32_t address = desk::agendaHash(SETTINGS.deskCalendarUrl);
  if (!loadCache(kWebCache, web) || web.webAddress != address) {
    web = desk::Agenda{};
    web.webAddress = address;
  }
  const bool power = deskpower::externalPower();
  const uint32_t every = power ? kEverySecPower : kEverySecBattery;
  const uint32_t retry = power ? kRetrySecPower : kRetrySecBattery;
  const auto within = [nowUnix](const uint32_t since, const uint32_t wait) {
    return since != 0 && nowUnix >= since && nowUnix - since < wait;
  };
  if (!now && (within(web.webAt, every) || within(web.webTried, retry))) return;
#ifndef SIMULATOR
  if (ESP.getFreeHeap() < KOReaderSyncClient::MIN_FREE_HEAP_FOR_TLS ||
      ESP.getMaxAllocHeap() < KOReaderSyncClient::MIN_MAX_ALLOC_HEAP_FOR_TLS) {
    LOG_ERR(TAG, "Calendar not loaded: heap free %u, block %u", static_cast<unsigned>(ESP.getFreeHeap()),
            static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return;
  }
#endif
  // Noted before the try: one that ends in a watchdog restart must not be repeated at once.
  web.webTried = nowUnix;
  saveCache(kWebCache, web);

  const int64_t from = (static_cast<int64_t>(nowUnix) / 60 + utcOffset) / 1440 * 1440;
  desk::IcsParser parser(from, from + desk::kAgendaDays * 1440, utcOffset, desk::kMaxAgendaEvents);
  deskpower::watchdogFeed();
  const uint32_t t0 = millis();
  const auto stop = [t0] { return deskweather::cancelled() || millis() - t0 > kFetchMs; };
  HttpDownloader::DownloadOptions options(false, false, stop);
  options.maxBytes = kMaxFileBytes;
  options.connectTimeoutMs = kConnectMs;
  HttpRequestDiagnostics diag;
  size_t bytes = 0;
  const auto err = HttpDownloader::streamUrl(
      url,
      [&parser, &bytes](const uint8_t* data, const size_t length) {
        parser.feed(reinterpret_cast<const char*>(data), length);
        bytes += length;
        deskpower::watchdogFeed();
        return true;
      },
      nullptr, "", "", std::move(options), &diag);
  std::vector<desk::AgendaEvent> events = parser.finish();
  const bool good = err == HttpDownloader::OK && parser.sawCalendar() && parser.complete();
  LOG_INF(TAG, "Calendar address: error %d, HTTP %d, %u bytes, %lu ms, calendar %d, %u events", static_cast<int>(err),
          diag.status, static_cast<unsigned>(bytes), static_cast<unsigned long>(millis() - t0), good ? 1 : 0,
          static_cast<unsigned>(events.size()));
  if (!good) return;
  web.webEvents = std::move(events);
  web.webOffset = utcOffset;
  web.webAt = nowUnix;
  web.webTried = 0;
  saveCache(kWebCache, web);
}

const char* addressText() {
  if (SETTINGS.deskCalendarUrl[0] == '\0') return tr(STR_DESK_CALENDAR_NONE);
  static char text[64];
  const std::string url = usableUrl();
  if (url.empty()) return tr(STR_DESK_CALENDAR_BAD);
  std::snprintf(text, sizeof(text), "%.56s/...", desk::calendarHost(url).c_str());
  return text;
}

}  // namespace deskagenda

#endif  // CROSSINK_DESK
