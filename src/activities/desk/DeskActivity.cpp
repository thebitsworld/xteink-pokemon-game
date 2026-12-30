#include "DeskActivity.h"

#if CROSSINK_DESK

#include <Arduino.h>
#include <CrossInkHalFrontlight.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>
#ifndef SIMULATOR
#include <esp_system.h>
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <new>
#include <cmath>

#include <cstdio>
#include <cstring>

#include "BluetoothInput.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "DeskAgendaService.h"
#include "DeskAgentService.h"
#include "DeskClockFaces.h"
#include "DeskFonts.h"
#include "DeskPower.h"
#include "Lunar.h"
#if CROSSINK_REMINDERS
#include "ReminderService.h"
#endif
#include "components/InkTheme.h"
#include "components/WeatherGlyph.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/home/RecentBookProgress.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/settings/SettingsActivity.h"
#include "activities/util/PhotoRender.h"
#include "network/WifiUtils.h"
#include "platform/PlusGlass.h"
#include "sync/AutoSync.h"
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
#include <EpdiyLcd.h>
#endif
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/PanelTrials.h"
#include "util/PowerWakeLog.h"

namespace {

constexpr size_t kMaxPhotos = 500;

// Open-Meteo gives °C; the reader shows °C or °F (desk.json "unit").
int shownTemp(const int c, const bool f) { return f ? static_cast<int>(std::lround(c * 9.0 / 5.0 + 32.0)) : c; }

constexpr uint32_t kPollMs = 1000;
constexpr int kHalfRefreshEveryMinutes = 60;          // USB default of "Full refresh" (plan)
constexpr uint32_t kWeatherEveryMs = 10 * 60 * 1000;  // USB default of "Weather"
constexpr uint32_t kWeatherRetryMs = 2 * 60 * 1000;   // after a failed attempt
constexpr uint32_t kPcEveryMs = 60 * 1000;            // USB default of "PC + Claude"
constexpr uint32_t kPcRetryMs = 2 * 60 * 1000;
constexpr uint32_t kPcFreshSec = 5 * 60;  // older PC numbers are hidden from the main screen
constexpr int kMarginBase = 16;
constexpr uint32_t kBatteryIdleMs = 30 * 1000;       // no input this long on battery: battery loop
// "Weather on battery" (SETTINGS.deskBatteryWeather): 30, 60 or 120 minutes.
uint32_t batteryWeatherSec() {
  switch (SETTINGS.deskBatteryWeather) {
    case 0:
      return 30 * 60;
    case 2:
      return 120 * 60;
    default:
      return 60 * 60;
  }
}
constexpr uint32_t kBatteryWeatherRetrySec = 15 * 60;  // after a failed try (was: every minute)
// Failed tries in a row stretch the wait: 15, 30, then 60 minutes. Out of Wi-Fi range overnight
// the X3 tried every 15 min for 9 hours, 20 s at ~87 mA each time (battery log, 2026-11-25/26).
uint32_t batteryWeatherRetrySec(const int failStreak) {
  if (failStreak >= 3) return 60 * 60;
  if (failStreak == 2) return 30 * 60;
  return kBatteryWeatherRetrySec;
}
constexpr int kBatteryHalfRefreshEvery = 180;        // battery default of "Full refresh": 3 h
constexpr int kDeepTickHalfRefreshEvery = 15;        // X4 Pro deep-sleep ticks: 15 min
constexpr uint32_t kBatteryWatchdogMs = 60 * 1000;   // > a 10 s sleep chunk and a weather fetch
constexpr uint32_t kJoinWaitMs = 5 * 1000;           // a screen waits for a closed Desk's job to let go of the radio
constexpr uint32_t kPhotoUnattendedMs = 60 * 60 * 1000;  // photo / PC page on battery: back to the clock
constexpr uint32_t kAddressHoldMs = 800;               // hold Select on the PC page: PC address
constexpr uint32_t kNetTaskStackBytes = 10240;         // HTTPS + JSON; the loop task has 8192
constexpr int kPhotoStripHBase = 128;                      // the info strip under a photo
constexpr int kBottomSafeBase = 24;
constexpr char kPcPhotoPath[] = "/.crosspoint/desk-pc-photo.png";  // the PC photo on screen
constexpr int kNightTickMinutes = 30;                  // battery loop at night: a tick per half hour                        // the X3's bezel hides the panel's last rows
constexpr int kPhotoStripGapBase = 10;

// Desk's layout is in X4 pixels (219 PPI). px() turns them into this panel's: unchanged on the X3/X4, x1.35 on the
// Metalio Plus (297 PPI), so every page keeps its physical size; its UI fonts are already the larger ones there.
int gDeskScale = 100;
int px(const int v) { return v * gDeskScale / 100; }
// x1.35 at 297 PPI (the Metalio Plus), x1 on the X3/X4. Set by every way into Desk: onEnter() and the battery loop's
// boot (resumeBatteryFromBoot never runs onEnter: its pages were laid out at x1 with the Plus's fonts, the weather
// overflowing its card - owner's report 2026-12-06).
void setDeskScale() { gDeskScale = inkUiTheme().ppi >= 280 ? 135 : 100; }
#define kMargin px(kMarginBase)
#define kPhotoStripH px(kPhotoStripHBase)
#define kBottomSafe px(kBottomSafeBase)
#define kPhotoStripGap px(kPhotoStripGapBase)
#define kTouchBarH px(kTouchBarHBase)
#define kTouchBarBottom px(kTouchBarBottomBase)
#define kTouchBarGap px(kTouchBarGapBase)

// ---- text in the reader's language (I18n: English and Vietnamese; others show English) ----

void rainHintText(const desk::WeatherReport& w, const uint32_t nowUnix, char* out, const size_t size) {
  out[0] = '\0';
  if (!desk::weatherFresh(w, nowUnix)) return;
  const int in = desk::hoursUntilRain(w);
  if (in == 0) {
    snprintf(out, size, "%s", tr(STR_DESK_RAIN_NOW));
  } else if (in > 0) {
    snprintf(out, size, tr(STR_DESK_RAIN_AT), (w.firstHour + in) % 24);
  } else {
    snprintf(out, size, tr(STR_DESK_NO_RAIN), desk::kForecastHours);
  }
}

const char* weekdayText(const int wd) {
  switch (wd) {
    case 0:
      return tr(STR_DESK_WEEKDAY_0);
    case 1:
      return tr(STR_DESK_WEEKDAY_1);
    case 2:
      return tr(STR_DESK_WEEKDAY_2);
    case 3:
      return tr(STR_DESK_WEEKDAY_3);
    case 4:
      return tr(STR_DESK_WEEKDAY_4);
    case 5:
      return tr(STR_DESK_WEEKDAY_5);
    default:
      return tr(STR_DESK_WEEKDAY_6);
  }
}

const char* weekdayShortText(const int wd) {
  switch (wd) {
    case 0:
      return tr(STR_DESK_WEEKDAY_SHORT_0);
    case 1:
      return tr(STR_DESK_WEEKDAY_SHORT_1);
    case 2:
      return tr(STR_DESK_WEEKDAY_SHORT_2);
    case 3:
      return tr(STR_DESK_WEEKDAY_SHORT_3);
    case 4:
      return tr(STR_DESK_WEEKDAY_SHORT_4);
    case 5:
      return tr(STR_DESK_WEEKDAY_SHORT_5);
    default:
      return tr(STR_DESK_WEEKDAY_SHORT_6);
  }
}

const char* lunarMonthText(const int m) {
  switch (m) {
    case 1:
      return tr(STR_DESK_LUNAR_MONTH_1);
    case 2:
      return tr(STR_DESK_LUNAR_MONTH_2);
    case 3:
      return tr(STR_DESK_LUNAR_MONTH_3);
    case 4:
      return tr(STR_DESK_LUNAR_MONTH_4);
    case 5:
      return tr(STR_DESK_LUNAR_MONTH_5);
    case 6:
      return tr(STR_DESK_LUNAR_MONTH_6);
    case 7:
      return tr(STR_DESK_LUNAR_MONTH_7);
    case 8:
      return tr(STR_DESK_LUNAR_MONTH_8);
    case 9:
      return tr(STR_DESK_LUNAR_MONTH_9);
    case 10:
      return tr(STR_DESK_LUNAR_MONTH_10);
    case 11:
      return tr(STR_DESK_LUNAR_MONTH_11);
    default:
      return tr(STR_DESK_LUNAR_MONTH_12);
  }
}

void eventText(const desk::CalendarEvent& ev, char* out, const size_t size) {
  using K = desk::EventKind;
  const char* fixed = nullptr;
  switch (ev.kind) {
    case K::Tet:
      fixed = tr(STR_DESK_EV_TET);
      break;
    case K::Lantern:
      fixed = tr(STR_DESK_EV_LANTERN);
      break;
    case K::HungKings:
      fixed = tr(STR_DESK_EV_HUNG);
      break;
    case K::DoanNgo:
      fixed = tr(STR_DESK_EV_DOAN_NGO);
      break;
    case K::VuLan:
      fixed = tr(STR_DESK_EV_VU_LAN);
      break;
    case K::MidAutumn:
      fixed = tr(STR_DESK_EV_MID_AUTUMN);
      break;
    case K::KitchenGods:
      fixed = tr(STR_DESK_EV_KITCHEN);
      break;
    case K::NewYear:
      fixed = tr(STR_DESK_EV_NEW_YEAR);
      break;
    case K::Reunification:
      fixed = tr(STR_DESK_EV_REUNIFICATION);
      break;
    case K::Labour:
      fixed = tr(STR_DESK_EV_LABOUR);
      break;
    case K::National:
      fixed = tr(STR_DESK_EV_NATIONAL);
      break;
    case K::FullMoon:
    case K::FirstDay:
      snprintf(out, size, ev.kind == K::FullMoon ? tr(STR_DESK_EV_FULL_MOON) : tr(STR_DESK_EV_FIRST_DAY),
               lunarMonthText(ev.lunarMonth), ev.leap ? tr(STR_DESK_LEAP) : "");
      return;
    case K::None:
      break;
  }
  snprintf(out, size, "%s", fixed != nullptr ? fixed : ev.name);
}

// "Lunar 16/11 · Bính Ngọ year" and "Day ... · month ...".
void lunarLineText(const int day, const int month, const int year, char* out, const size_t size) {
  const desk::LunarDate lunar = desk::solarToLunar(day, month, year);
  char yearName[32];
  desk::canChiOfYear(lunar.year, yearName, sizeof(yearName));
  snprintf(out, size, tr(STR_DESK_LUNAR_LINE), lunar.day, lunar.month, lunar.leap ? tr(STR_DESK_LEAP) : "", yearName);
}

void canChiLineText(const int day, const int month, const int year, char* out, const size_t size) {
  char dayName[32];
  char monthName[32];
  desk::canChiOfDay(desk::julianDay(day, month, year), dayName, sizeof(dayName));
  desk::canChiOfMonth(desk::solarToLunar(day, month, year), monthName, sizeof(monthName));
  snprintf(out, size, tr(STR_DESK_CANCHI_LINE), dayName, monthName);
}

const char* phaseText(const desk::Pomodoro::Phase p) {
  switch (p) {
    case desk::Pomodoro::Phase::Focus:
      return tr(STR_DESK_FOCUS);
    case desk::Pomodoro::Phase::ShortBreak:
      return tr(STR_DESK_SHORT_BREAK);
    case desk::Pomodoro::Phase::LongBreak:
      return tr(STR_DESK_LONG_BREAK);
    case desk::Pomodoro::Phase::Idle:
      break;
  }
  return tr(STR_DESK_READY);
}

void uptimeText(const uint32_t seconds, char* out, const size_t size) {
  const unsigned long days = seconds / 86400;
  const unsigned long hours = (seconds % 86400) / 3600;
  const unsigned long minutes = (seconds % 3600) / 60;
  if (days > 0) {
    snprintf(out, size, tr(STR_DESK_UPTIME_DH), days, hours);
  } else if (hours > 0) {
    snprintf(out, size, tr(STR_DESK_UPTIME_HM), hours, minutes);
  } else {
    snprintf(out, size, tr(STR_DESK_UPTIME_M), minutes);
  }
}

char decimalMark() { return tr(STR_DESK_DECIMAL_MARK)[0]; }

}  // namespace

bool DeskActivity::batteryNowRequested = false;
bool DeskActivity::open = false;
uint32_t DeskActivity::openedAtMs = 0;
bool DeskActivity::agendaShown = false;

// ---- time ------------------------------------------------------------------------------------

uint32_t DeskActivity::nowSec() { return millis() / 1000; }

int DeskActivity::utcOffsetMinutes() {
  // The reader's UTC offset in quarter hours, biased by 48 (as HalClock::formatTime reads it).
  const uint8_t biased = SETTINGS.clockUtcOffsetQ > 104 ? 104 : SETTINGS.clockUtcOffsetQ;
  return (static_cast<int>(biased) - 48) * 15;
}

bool DeskActivity::readUtcUnix(uint32_t& out) {
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (!halClock.getDateTime(y, mo, d, h, mi)) return false;
  const int32_t days = desk::julianDay(d, mo, y) - 2440588;  // 1970-01-01
  if (days < 0) return false;
  out = static_cast<uint32_t>(days) * 86400u + h * 3600u + mi * 60u;
  return true;
}

void DeskActivity::formatLocalHm(const uint32_t unixSec, char* out, const size_t size) {
  const int localMin = (static_cast<int>((unixSec / 60) % 1440) + utcOffsetMinutes() + 2 * 1440) % 1440;
  snprintf(out, size, "%02d:%02d", localMin / 60, localMin % 60);
}

DeskActivity::LocalTime DeskActivity::readLocalTime() {
  LocalTime t;
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (!halClock.getDateTime(y, mo, d, h, mi)) return t;
  // The RTC keeps UTC; apply the reader's UTC offset.
  int total = h * 60 + mi + utcOffsetMinutes();
  int32_t jd = desk::julianDay(d, mo, y);
  while (total < 0) {
    total += 1440;
    --jd;
  }
  while (total >= 1440) {
    total -= 1440;
    ++jd;
  }
  desk::gregorianFromJulianDay(jd, t.day, t.month, t.year);
  t.hour = total / 60;
  t.minute = total % 60;
  t.valid = true;
  return t;
}

// ---- lifecycle and scheduling ------------------------------------------------------------------

void DeskActivity::loadState() {
  page = Page::Main;
  shown = readLocalTime();
  forceHalfRefresh = true;
  minutesSinceFull = 0;
  lastPollMs = millis();
  enteredMs = lastPollMs;
  lastInputMs = lastPollMs;
  deskweather::loadConfig(config);
  // Before Settings > System > Desk (2026-11-23) these lived in desk.json: move them over once.
  bool moved = false;
  if (config.city[0] != '\0' && SETTINGS.deskCity[0] == '\0') {
    snprintf(SETTINGS.deskCity, sizeof(SETTINGS.deskCity), "%s", config.city);
    moved = true;
  }
  if (config.agent[0] != '\0' && SETTINGS.deskPcAddress[0] == '\0') {
    snprintf(SETTINGS.deskPcAddress, sizeof(SETTINGS.deskPcAddress), "%s", config.agent);
    moved = true;
  }
  if (config.fahrenheit && SETTINGS.deskTempUnit == 0) {
    SETTINGS.deskTempUnit = 1;
    moved = true;
  }
  if (moved) {
    SETTINGS.saveToFile();
    syncConfigFromSettings();
    deskweather::saveConfig(config);  // without those keys from now on
  }
  syncConfigFromSettings();
  if (!pageEnabled(page)) page = Page::Main;
  deskweather::loadCache(weather);
  loadReadingBook();
  loadAgenda();
}

int64_t DeskActivity::minuteOf(const LocalTime& t) {
  return static_cast<int64_t>(desk::julianDay(t.day, t.month, t.year) - 2440588) * 1440 + t.hour * 60 + t.minute;
}

// The kept agenda from the card.
void DeskActivity::loadAgenda() {
  desk::Agenda next;
  deskagenda::load(next, utcOffsetMinutes());
  agendaShown = next.hasSource();
  std::swap(agenda, next);
}

// The to-do list and the .ics files, when they or the day changed since they were read.
void DeskActivity::checkAgendaFiles() {
  agendaCheckPending = false;
  const LocalTime t = readLocalTime();
  desk::Agenda next = agenda;
  if (!deskagenda::refreshFiles(next, t.valid ? static_cast<int32_t>(minuteOf(t) / 1440) : -1, utcOffsetMinutes())) {
    return;
  }
  if (batteryMode) {
    agenda = std::move(next);  // the saver draws by itself
    agendaShown = agenda.hasSource();
    return;
  }
  {
    RenderLock lock(*this);
    agenda = std::move(next);
    agendaShown = agenda.hasSource();
    if (!pageEnabled(page)) page = Page::Main;
  }
  if (page == Page::Main || page == Page::Agenda) requestUpdate();
}

// The reading strip's book: the first recent book still on the card, as Today's book card picks it.
void DeskActivity::loadReadingBook() {
  readingTitle.clear();
  readingPct = -1.0f;
  if (!SETTINGS.deskReadingStrip) return;
  RECENT_BOOKS.ensureLoaded();
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    readingTitle = book.title.empty() ? book.path.substr(book.path.find_last_of('/') + 1) : book.title;
    readingPct = RecentBookProgress::loadPercentForList(book);
    break;
  }
}

void DeskActivity::onEnter() {
  Activity::onEnter();
  setDeskScale();
  // Wi-Fi does not start beside the Bluetooth radio (X4 Pro: ESP_ERR_NO_MEM): Desk has no use for it.
  bt::pauseForWifi();
  open = true;
  openedAtMs = millis();
  loadState();
  uint32_t now = 0;
  const bool haveNow = readUtcUnix(now);
  // Fetch at once unless the cached forecast is younger than the interval.
  weatherFetchPending = !(weather.valid && haveNow && now >= weather.fetchedAt &&
                          now - weather.fetchedAt < kWeatherEveryMs / 1000);
  weatherAttempted = false;
  pcPollPending = true;
  pcAttempted = false;
  pcFailStreak = 0;
  agendaCheckPending = true;
  loadPhotos();
  lastPhotoChangeMs = millis();
  requestUpdate();
}

// The photo frame shows Photo Slideshow's folder with its settings (owner's choice,
// 2026-11-23): folder from APP_STATE, Fit/Crop, random order, interval.
std::string DeskActivity::photoFolder() {
  std::string dir = APP_STATE.slideshowFolderPath;
  while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
  return dir;
}

// The next photo: from the SD card it is drawn at once; from the PC it is drawn once downloaded.
void DeskActivity::nextPhoto() {
  if (!photos.empty()) photoIndex = (photoIndex + 1) % static_cast<int>(photos.size());
  lastPhotoChangeMs = millis();
  if (pcPhotos()) {
    pcPhotoFailed = false;  // loop() starts the download; the photo is drawn when it is in
    return;
  }
  requestUpdate();
}

void DeskActivity::loadPhotos() {
  photos.clear();
  photoIndex = 0;
  if (pcPhotos()) {
    // The agent's photos by number (its count comes with the PC numbers).
    for (int i = 0; i < pc.photoCount && i < static_cast<int>(kMaxPhotos); ++i) photos.push_back(std::to_string(i));
    if (SETTINGS.slideshowRandomOrder && photos.size() > 1) {
      for (size_t i = photos.size() - 1; i > 0; --i) {
        const size_t j = static_cast<size_t>(random(static_cast<long>(i + 1)));
        std::swap(photos[i], photos[j]);
      }
    }
    pcPhotoLoaded = -1;
    pcPhotoFailed = false;
    return;
  }
  const std::string folder = photoFolder();
  if (folder.empty()) return;
  auto dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return;
  }
  char name[256];
  for (auto file = dir.openNextFile(); file && photos.size() < kMaxPhotos; file = dir.openNextFile()) {
    if (!file.isDirectory()) {
      file.getName(name, sizeof(name));
      const std::string n(name);
      // The slideshow's rule: BMP or PNG, no hidden files or macOS "._" sidecars.
      if (name[0] != '.' && (FsHelpers::hasBmpExtension(n) || FsHelpers::hasPngExtension(n))) photos.push_back(n);
    }
    file.close();
  }
  dir.close();
  FsHelpers::sortFileList(photos);
  if (SETTINGS.slideshowRandomOrder && photos.size() > 1) {
    for (size_t i = photos.size() - 1; i > 0; --i) {
      const size_t j = static_cast<size_t>(random(static_cast<long>(i + 1)));
      std::swap(photos[i], photos[j]);
    }
  }
}

void DeskActivity::switchPage(const Page to) {
  page = to;
  forceHalfRefresh = true;
  requestUpdate();
}

void DeskActivity::onExit() {
  panel_trials::changedAreaOnly(false);
  // A job still running is told to give up and left to finish on its own (NetJob): Desk closes at
  // once. Waiting held the exit for as long as a request blocked (a 20 s Wi-Fi wait, X3 owner's
  // report 2026-11-24; a 60 s TLS connect, X4 Pro owner's report 2026-12-01).
  bool jobLeftRunning = false;
  if (netBusy && netJob && !netJob->done) {
    netJob->wifiWasKept = wifiKeptForUsb;
    deskweather::setCancel(true);
    jobLeftRunning = !netJob->handedOver.exchange(true);
    // The job ended in between: its results are written, only its own `done` is still on the way.
    if (!jobLeftRunning) netJob->done = true;
  }
  // Nothing left to cancel (beforeScreen() may have asked too). A job that has just ended may still count as running;
  // without one of its own, Desk leaves alone the flag of a job that an earlier Desk left behind.
  if (!jobLeftRunning && (netBusy || !netHandover.jobRunning())) deskweather::setCancel(false);
  netUserAsked = false;  // leaving: no Wi-Fi picker
  if (!jobLeftRunning) applyNetJob();
  netBusy = false;
  netJob.reset();
  Activity::onExit();
  if (deskOrientation != CrossPointOrientation::PORTRAIT) {
    deskOrientation = CrossPointOrientation::PORTRAIT;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  open = false;
  batteryNowRequested = false;
  // After a job left running, tickNetHandover() does it.
  if (wifiKeptForUsb && !jobLeftRunning) deskweather::wifiDown();
  wifiKeptForUsb = false;
  // Back once Wi-Fi is down: after a job left running, when it has finished.
  bt::resumeAfterWifi([] { return netHandover.busy(); });
}

bool DeskActivity::preventAutoSleep() {
  // The photo frame and the PC page stay up on battery too (back to the clock after an hour alone).
  return deskpower::externalPower() || netBusy || pomodoro.running() || page == Page::Photo || page == Page::Pc ||
         lightKeepsAwake();
}

bool DeskActivity::lightKeepsAwake() {
  // The light's PWM stops in light and deep sleep, so a lit Desk can only stay awake. Below 10 %
  // the battery saver (light off) or the reader's sleep takes over again.
  return SETTINGS.deskLightAwake && Frontlight.present() && Frontlight.isOn() &&
         (deskpower::externalPower() || powerManager.getBatteryPercentage() >= 10);
}

desk::NetHandover DeskActivity::netHandover;

void DeskActivity::beforeScreen(const char* name, const bool deskCloses) {
  if (!autosync::usesWifi(name)) return;
  if (deskCloses && open && netHandover.jobRunning()) deskweather::setCancel(true);  // onExit() would, too late
  if (!deskweather::joining()) return;
  const uint32_t t0 = millis();
  while (deskweather::joining() && millis() - t0 < kJoinWaitMs) delay(10);
}

void DeskActivity::tickNetHandover() {
  if (!netHandover.busy()) return;
  const bool inUse = autosync::running() || activityManager.anyActivityName(&autosync::usesWifi);
  if (!netHandover.turnOffNow(inUse) || WiFi.getMode() == WIFI_MODE_NULL) return;
  deskweather::wifiDown();
  if (WiFi.getMode() == WIFI_MODE_NULL) LOG_INF("DESK", "Wi-Fi off after a job that outlived Desk");
}

void DeskActivity::startNetJob(const bool wantWeather, const bool wantPc, const bool userAsked, const int photoIndex) {
  if (netBusy || (!wantWeather && !wantPc && photoIndex < 0)) return;
  // A job a closed Desk left behind still holds the radio: this one starts once it is done (the
  // pending flags stay set, so loop() asks again).
  if (netHandover.jobRunning()) return;
  netPhotoIndex = photoIndex;
  if (wantWeather) weatherFetchPending = false;
  if (wantPc) pcPollPending = false;
  netWantWeather = wantWeather;
  netWantPc = wantPc;
  netUserAsked = userAsked;
  netPcRan = false;
  uint32_t now = 0;
  if (!readUtcUnix(now)) now = weather.fetchedAt;
  netNow = now;
  // The PC page polls every minute and PC photos come one by one: keep Wi-Fi up for them.
  netKeepWifi = deskpower::externalPower() || page == Page::Pc || (page == Page::Photo && pcPhotos());
  netConfig = config;
  netWeather = weather;
  netPc = pc;
  weatherFetching = wantWeather;  // "Updating..." on the weather card
  pcPolling = wantPc;
  netJob = std::make_shared<NetJob>();
  netJob->wantWeather = wantWeather;
  netJob->wantPc = wantPc;
  netJob->photoIndex = photoIndex;
  netJob->now = netNow;
  netJob->config = netConfig;
  netJob->weather = netWeather;
  netJob->pc = netPc;
  netBusy = true;
  deskweather::setCancel(false);
  netHandover.jobStarted();
  auto* taskJob = new (std::nothrow) std::shared_ptr<NetJob>(netJob);
  if (taskJob == nullptr ||
      xTaskCreate(&DeskActivity::netTaskEntry, "DeskNet", kNetTaskStackBytes, taskJob, 1, nullptr) != pdPASS) {
    delete taskJob;
    LOG_ERR("DESK", "net task not started: running inline");
    runNetJob(*netJob);
    netJob->done = true;
    netHandover.jobEnded(false);
  }
  if (page == Page::Main && wantWeather) requestUpdate();
}

void DeskActivity::netTaskEntry(void* arg) {
  auto* job = static_cast<std::shared_ptr<NetJob>*>(arg);
  runNetJob(**job);
  bool wifiLeftOn = false;
  if ((*job)->handedOver.exchange(true)) {
    // Desk closed meanwhile: nothing will apply the results (the forecast is in the cache already).
    // Wi-Fi may serve another screen by now: the main loop decides (tickNetHandover).
    wifiLeftOn = (*job)->wifiStarted || (*job)->wifiWasKept;
    deskweather::setCancel(false);
    LOG_INF("DESK", "net job finished after Desk closed");
  }
  (*job)->done = true;
  delete job;
  netHandover.jobEnded(wifiLeftOn);
  vTaskDelete(nullptr);
}

void DeskActivity::runNetJob(NetJob& job) {
  // Wi-Fi stays up after every step (keepWifi): turning it off is the main loop's.
  if (job.wantWeather) {
    job.weatherResult = deskweather::refresh(job.config, job.weather, job.now, true, &job.wifiStarted);
    // No network at all: the PC poll would only fail the same way.
    if (job.weatherResult == deskweather::Result::NoSavedWifi || job.weatherResult == deskweather::Result::WifiFailed) {
      return;
    }
  }
  if (deskweather::cancelled()) return;  // Desk is closing
  if (job.wantPc) {
    job.pcResult = deskagent::poll(job.config, job.pc, job.now, true, &job.wifiStarted);
    job.pcRan = true;
  }
  if (job.photoIndex >= 0 && !deskweather::cancelled()) {
    job.photoResult = deskagent::downloadPhoto(job.config, job.photoIndex, kPcPhotoPath, true, &job.wifiStarted);
  }
}

void DeskActivity::waitNetJob() {
  if (!netBusy || !netJob) return;
  while (!netJob->done) delay(20);
  netUserAsked = false;  // leaving or going to the battery loop: no Wi-Fi picker
  applyNetJob();
}

namespace {
void batteryLogNow(const char* event);
}  // namespace

bool DeskActivity::applyNetJob() {
  if (!netBusy || !netJob || !netJob->done) return false;
  netBusy = false;
  // The job's results into the fields the rest of Desk reads.
  netConfig = netJob->config;
  netWeather = netJob->weather;
  netPc = netJob->pc;
  netPcRan = netJob->pcRan;
  netWeatherResult = netJob->weatherResult;
  netPcResult = netJob->pcResult;
  netPhotoResult = netJob->photoResult;
  // Kept up, or started and not wanted any longer: loop() turns it off then.
  wifiKeptForUsb = wifiKeptForUsb || netKeepWifi || netJob->wifiStarted;
  const bool notJoined = netJob->wifiStarted && !hasActiveStationWifiConnection();
  netJob.reset();
  const uint32_t nowMs = millis();
  config = netConfig;
  if (notJoined) {  // nothing to keep: the next try, or the picker below, starts afresh
    deskweather::wifiDown();
    wifiKeptForUsb = false;
  }
  if (netWantWeather) {
    weather = netWeather;
    weatherResult = netWeatherResult;
    weatherFetching = false;
    // Failed updates outside the battery loop go to the same log ("net-weather-..."), whatever
    // failed (Wi-Fi, the place, the request, the reply), so a slow one can be traced.
    if (!deskweather::cancelled() && weatherResult != deskweather::Result::Ok) {
      const deskweather::FetchInfo info = deskweather::lastFetchInfo();
      char event[48];
      snprintf(event, sizeof(event), "net-weather-%d-s%d-h%d-m%d", static_cast<int>(weatherResult), info.status,
               info.freeKb, info.maxBlockKb);
      batteryLogNow(event);
    }
    weatherAttempted = true;
    lastWeatherAttemptMs = nowMs;
    if (SETTINGS.deskCalendarUrl[0] != '\0') {  // the job may have loaded the calendar address
      RenderLock lock(*this);
      loadAgenda();
    }
    // A new forecast is drawn with the fast refresh like the minute: a forced half refresh here
    // flashed the screen black at every update (every 10 min on USB; owner's report on the X3,
    // 2026-11-25). The hourly half refresh (kHalfRefreshEveryMinutes) still cleans the panel.
  }
  if (netWantPc) {
    pcPolling = false;
    if (netPcRan) {
      pc = netPc;
      pcResult = netPcResult;
      pcAttempted = true;
      lastPcAttemptMs = nowMs;
      if (pcResult == deskweather::Result::Ok) {
        pcFailStreak = 0;
      } else if (pcFailStreak < 255) {
        ++pcFailStreak;
      }
    }
  }
  if (netPhotoIndex >= 0) {
    const bool sameShown = netPhotoIndex == photoIndex;
    if (netPhotoResult == deskweather::Result::Ok) {
      pcPhotoLoaded = netPhotoIndex;
    } else if (sameShown) {
      pcPhotoFailed = true;
    }
    netPhotoIndex = -1;
    if (page == Page::Photo && sameShown) requestUpdate();
  }
  // The PC's photo count changed: a new list (a PC photo page shows the first one).
  if (pcPhotos() && netWantPc && netPcRan && static_cast<int>(photos.size()) != pc.photoCount) {
    loadPhotos();
    if (page == Page::Photo) requestUpdate();
  }
  if (page != Page::Photo) requestUpdate();  // a photo is not redrawn for new numbers

  const bool noNetwork = netWantWeather && (weatherResult == deskweather::Result::NoSavedWifi ||
                                            weatherResult == deskweather::Result::WifiFailed);
  if (!netUserAsked || !noNetwork || !open) return false;
  // No network to use: pick or join one (the picker saves it), then fetch again.
  uprightForSubScreen();
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             wifiKeptForUsb = true;  // the picker leaves it on: Desk's to turn off
                             weatherFetchPending = true;
                             pcPollPending = true;
                           }
                           lastInputMs = millis();
                           forceHalfRefresh = true;
                           requestUpdate();
                         });
  return true;
}

// Settings > System > Desk, opened straight away (hold Select on any page). Desk reads its
// settings from SETTINGS; the service config takes the place and PC address from there.
void DeskActivity::openSettings() {
  if (netBusy) return;  // the job holds a copy of the config
  const std::string oldCity = SETTINGS.deskCity;
  const std::string oldPc = SETTINGS.deskPcAddress;
  const uint8_t oldPhotoSource = SETTINGS.deskPhotoSource;
  const uint32_t oldCalendar = desk::agendaHash(SETTINGS.deskCalendarUrl);
  auto settings = std::make_unique<SettingsActivity>(renderer, mappedInput, false, true);
  settings->openDeskSettingsOnEnter();
  uprightForSubScreen();
  startActivityForResult(std::move(settings), [this, oldCity, oldPc, oldPhotoSource,
                                               oldCalendar](const ActivityResult&) {
    lastInputMs = millis();
    forceHalfRefresh = true;
    syncConfigFromSettings();
    if (oldCity != SETTINGS.deskCity) {
      config.resolvedFor[0] = '\0';  // resolve the place again on the next fetch
      config.place.valid = false;
      weather = desk::WeatherReport{};  // the old place's forecast must not linger
      weatherFetchPending = true;
    }
    if (oldPc != SETTINGS.deskPcAddress) {
      pc = desk::AgentStats{};  // numbers from another PC must not linger
      pcPollPending = true;
      pcFailStreak = 0;
    }
    if (oldPhotoSource != SETTINGS.deskPhotoSource) loadPhotos();
    if (oldCalendar != desk::agendaHash(SETTINGS.deskCalendarUrl) && SETTINGS.deskCalendarUrl[0] != '\0') {
      deskagenda::askNow();
      weatherFetchPending = true;  // the calendar is loaded with the weather
    }
    loadAgenda();
    agendaCheckPending = true;
    if (!pageEnabled(page)) page = Page::Main;
    loadReadingBook();  // the strip may have been switched on or off
    requestUpdate();
  });
}

// SETTINGS -> the service config (place by name, PC address).
void DeskActivity::syncConfigFromSettings() {
  snprintf(config.city, sizeof(config.city), "%s", SETTINGS.deskCity);
  snprintf(config.agent, sizeof(config.agent), "%s", SETTINGS.deskPcAddress);
}

bool DeskActivity::pageEnabled(const Page p) {
  switch (p) {
    case Page::Calendar:
      return SETTINGS.deskShowCalendar;
    case Page::Agenda:
      return SETTINGS.deskShowAgenda && agendaShown;
    case Page::Pc:
      return SETTINGS.deskShowPc;
    case Page::Photo:
      return SETTINGS.deskShowPhoto;
    case Page::Pomodoro:
      return SETTINGS.deskShowPomodoro;
    default:
      return true;
  }
}

const char* DeskActivity::pageName(const Page p) {
  switch (p) {
    case Page::Main:
      return tr(STR_DESK_TAB_CLOCK);
    case Page::Calendar:
      return tr(STR_DESK_TAB_CALENDAR);
    case Page::Agenda:
      return tr(STR_DESK_TAB_AGENDA);
    case Page::Pc:
      return tr(STR_DESK_TAB_PC);
    case Page::Photo:
      return tr(STR_DESK_TAB_PHOTO);
    case Page::Pomodoro:
    case Page::Count:
      break;
  }
  return tr(STR_DESK_TAB_POMO);  // "Pomodoro" does not fit a button
}

DeskActivity::Page DeskActivity::neighbour(const Page p, const int step) {
  // The next page that is turned on (Settings > System > Desk); the clock always is.
  const int n = static_cast<int>(Page::Count);
  int i = static_cast<int>(p);
  for (int tries = 0; tries < n; ++tries) {
    i = (i + step + n) % n;
    if (pageEnabled(static_cast<Page>(i))) return static_cast<Page>(i);
  }
  return Page::Main;
}

// Back, Select, and the two page buttons named after the pages they open (no arrows:
// "« Pomodoro" does not fit a button).
void DeskActivity::drawPageHints(const char* back, const char* confirm) const {
  drawHints(back, confirm, pageName(neighbour(page, -1)), pageName(neighbour(page, 1)));
}

namespace {
constexpr int kTouchBarHBase = 44;
constexpr int kTouchBarBottomBase = 6;
constexpr int kTouchBarGapBase = 6;
}  // namespace

void DeskActivity::drawHints(const char* back, const char* confirm, const char* prev, const char* next) const {
  if (!mappedInput.hasTouch()) {
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(back), confirm, prev, next);
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    return;
  }
  const int w = renderer.getScreenWidth();
  const int y = renderer.getScreenHeight() - kTouchBarBottom - kTouchBarH;
  const int cellW = (w - 2 * kMargin - 3 * kTouchBarGap) / 4;
  const char* labels[] = {back, confirm, prev, next};
  const int textY = y + (kTouchBarH - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  for (int i = 0; i < 4; ++i) {
    if (labels[i] == nullptr || labels[i][0] == '\0') continue;
    touchBarMask |= 1u << i;
    const int x = kMargin + i * (cellW + kTouchBarGap);
    renderer.fillRect(x, y, cellW, kTouchBarH, false);
    renderer.drawRect(x, y, cellW, kTouchBarH);
    const std::string text = renderer.truncatedText(UI_10_FONT_ID, labels[i], cellW - px(8));
    renderer.drawText(UI_10_FONT_ID, x + (cellW - renderer.getTextWidth(UI_10_FONT_ID, text.c_str())) / 2, textY,
                      text.c_str());
  }
}

int DeskActivity::touchHintAt(const int x, const int y) const {
  const int top = renderer.getScreenHeight() - kTouchBarBottom - kTouchBarH;
  if (y < top - px(8) || x < kMargin) return -1;  // a little slack above the bar
  const int cellW = (renderer.getScreenWidth() - 2 * kMargin - 3 * kTouchBarGap) / 4;
  const int i = std::min((x - kMargin) / (cellW + kTouchBarGap), 3);
  return touchBarMask & (1u << i) ? i : -1;
}

// Quiet hours (Settings > System > Desk): from deskNightStart to deskNightEnd, local time.
bool DeskActivity::isNight(const LocalTime& t) {
  if (!SETTINGS.deskNightMode || !t.valid) return false;
  const int from = SETTINGS.deskNightStart % 24;
  const int to = SETTINGS.deskNightEnd % 24;
  if (from == to) return false;
  return from < to ? (t.hour >= from && t.hour < to) : (t.hour >= from || t.hour < to);
}

// No PC answering (switched off, agent not running, none at all): each try brings Wi-Fi up and,
// without a fixed address, waits on an mDNS query. The wait doubles with every miss in a row -
// 2, 4, 8, 16 min - and stays at 30 min; an answer, a new address or Refresh starts it over.
uint32_t DeskActivity::pcRetryMs() const {
  constexpr uint32_t kMaxMs = 30 * 60 * 1000;
  const uint8_t doublings = pcFailStreak > 1 ? static_cast<uint8_t>(std::min<int>(pcFailStreak - 1, 4)) : 0;
  return std::min<uint32_t>(kPcRetryMs << doublings, kMaxMs);
}

bool DeskActivity::pcFresh(const uint32_t nowUnix) const {
  return pc.valid && nowUnix >= pc.receivedAt && nowUnix - pc.receivedAt <= kPcFreshSec;
}

// ---- battery loop (phase 5) ------------------------------------------------------------------

void DeskActivity::resumeBatteryFromBoot() {
  setDeskScale();
  loadState();
  const deskpower::BootWake wake = deskpower::bootWake();
  deskpower::TickState tick{};
  const bool haveTick = deskpower::loadTickState(tick);
  deskpower::clearTickState();
  if (wake == deskpower::BootWake::PowerButton) {
    // The press that woke a deep-sleep tick: millis() is about how long it has been down. The Plus's sleep waited
    // for the release itself and measured the hold (its key is on the I2C expander, already up by now).
    batteryMode = true;
    const uint32_t measuredMs = deskpower::powerHeldAtWakeMs();
    leaveBatteryLoop(false, measuredMs > 0 ? measuredMs : millis(), measuredMs > 0);
  }
  if (wake == deskpower::BootWake::Timer && haveTick) runBatteryLoop(true, &tick);
  deskpower::countBatteryReset();
  runBatteryLoop(true);
}

namespace {
void batteryLogNow(const char* event) {
  char when[24] = "--";
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (halClock.getDateTime(y, mo, d, h, mi)) {
    snprintf(when, sizeof(when), "%04u-%02u-%02u %02u:%02uZ", y, mo, d, h, mi);  // UTC, as the RTC keeps it
  }
  deskpower::logBattery(event, when, deskpower::readGauge(), deskpower::batteryResets());
}
}  // namespace

void DeskActivity::leaveBatteryLoop(const bool touch, const uint32_t heldBeforeMs, const bool heldMeasured) {
  deskpower::clearTickState();
  // The press that woke the sleep is still held: restarting now would hand its release to the
  // new boot as a short press, i.e. a sleep (owner's report, 2026-11-23).
  // A press let go before now counts as short (a wake's boot takes longer than a tap).
  const uint32_t waitedMs = deskpower::waitPowerButtonRelease();
  const uint32_t heldMs = heldMeasured ? heldBeforeMs : waitedMs > 0 ? heldBeforeMs + waitedMs : 0;
  // A long press powers off (a real sleep from a fresh boot, so the RAM a long run has split
  // up starts whole again); a short one opens the full Desk (owner's request, 2026-11-24).
  const bool powerOff =
      !touch && !deskpower::externalPower() && heldMs >= SETTINGS.getPowerButtonLongPressDuration();
  if (!touch) power_wake_log::noteDeskExit(heldMs, powerOff, deskpower::externalPower());
  batteryLogNow(deskpower::externalPower() ? "exit-usb"
                : touch                    ? "exit-touch"
                : powerOff                 ? "exit-off"
                                           : "exit-button");
  deskpower::watchdogDisarm();
  deskpower::setBatteryRunArmed(false);
  if (powerOff) {
    deskpower::requestSleepAfterRestart();
  } else {
    deskpower::requestOpenDeskAfterRestart();
  }
  ESP.restart();
  for (;;) {
    delay(1000);
  }
}

void DeskActivity::runBatteryLoop(const bool fromBoot, const deskpower::TickState* tick) {
  page = Page::Main;
  batteryMode = true;
  // Portrait for the run: a deep-sleep tick boots in portrait and must redraw the frame the panel shows.
  deskOrientation = CrossPointOrientation::PORTRAIT;
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  // A deep-sleep tick goes on with the run's own count. A reset inside a run draws a half
  // refresh: the X3's resets can be power-on resets that wipe the panel controller's RAM too, and
  // a fast refresh over that turned almost the whole screen white (owner's report, 2026-11-26).
  if (!fromBoot) {
    waitNetJob();  // the loop owns Wi-Fi from here on
    // Let a render already queued finish before the loop draws without the render task.
    requestUpdateAndWait();
    // And let the panel finish it: the loop's clean refresh started on top of it, and on the X4
    // Pro a third of the screen came out washed out (owner's video and log, 2026-11-26).
    deskpower::waitPanelIdle(300, 10000);
  }
  // Set after that render, which used to take the run's half refresh for itself (the loop's
  // first frame then went out as a fast refresh right over it).
  forceHalfRefresh = tick == nullptr;
  if (wifiKeptForUsb || WiFi.getMode() != WIFI_MODE_NULL) deskweather::wifiDown();
  wifiKeptForUsb = false;
  // The frontlight's PWM stops in light sleep, so a light left on blinked on and off with every
  // tick (X4 Pro, owner's report 2026-11-23). Off for the run; leaving it restarts the reader,
  // which restores the light by its own settings.
  Frontlight.setOn(false);
#ifndef SIMULATOR
  gpio.stopButtonCapture();
#endif
  // Full CPU speed for the whole run (light sleep stops the clock anyway, so this only costs the
  // ~0.5 s awake per tick). Desk on battery does not prevent auto-sleep, so the main loop had
  // dropped the CPU to 10 MHz before the loop began; on the X3 the APB clock follows the CPU below
  // 80 MHz, which throws off the panel's SPI timing. Runs stopped after one or two ticks that way
  // (battery log, 2026-11-23), while probe v6 - which kept full speed - ran 25.
  HalPowerManager::Lock powerLock;
  deskpower::setBatteryRunArmed(true);
  deskpower::watchdogArm(kBatteryWatchdogMs);
  if (tick == nullptr) {
    // With the last reset's cause (esp_reset_reason_t: 1 power-on, 3 software restart, 6/7 task
    // watchdog, 9 RTC watchdog...), so a freeze cleared by hand shows up as the next run's cause.
    char event[48];
#ifndef SIMULATOR
    const int reason = static_cast<int>(esp_reset_reason());
#else
    const int reason = 0;
#endif
    // And where the last run was when it stopped ("-c1": in light sleep, see setCrumb), and the
    // task that restarted it ("-t<name>") when that was a software restart.
    char task[12] = "";
    const bool haveTask = deskpower::takeRestartTask(task, sizeof(task));
    // "-x": the chip's own reset reason.
    snprintf(event, sizeof(event), "%s-r%d-c%u%s%s-x%d", fromBoot ? "resume" : "enter", reason,
             static_cast<unsigned>(deskpower::lastCrumb()), haveTask ? "-t" : "", haveTask ? task : "",
             deskpower::rawResetReason());
    batteryLogNow(event);
    deskpower::setCrumb(0);
  }

  int ticksSinceHalf = tick ? tick->ticksSinceHalf : 0;
  uint32_t lastWeatherTry = tick ? tick->lastWeatherTry : 0;  // RTC seconds of the last failed try in this run
  int weatherFailStreak = tick ? tick->weatherFailStreak : 0;  // failed tries in a row
  bool firstFrame = tick == nullptr;  // the run's first frame (not a deep-sleep tick's)
  if (tick) {
    shown.year = tick->year;  // the day the last tick showed, for the new-day check
    shown.month = tick->month;
    shown.day = tick->day;
#ifndef SIMULATOR
    // Deep sleep wipes the panel controller's previous-frame plane, and a fast refresh diffs
    // against it: over that garbage parts of the screen came out faded (X4 Pro, owner's photo
    // 2026-11-25). Draw the frame the panel shows (the last tick's) and load it into the plane
    // without a refresh, so this tick's fast refresh diffs against the real picture.
    if (tick->shownValid) {
      shown.valid = true;
      shown.hour = tick->hour;
      shown.minute = tick->minute;
      renderer.clearScreen();
      renderMain(tick->shownUnix);
      panel_trials::changedAreaOnly(true);  // before the frame goes in: the driver keeps a copy to compare with
      display.seedPreviousFrame();
    }
#endif
  }
  for (;;) {
    deskpower::watchdogFeed();
    if (deskpower::externalPower()) leaveBatteryLoop();  // charging: the full Desk again
    {
      // How the light sleeps since the last tick went: "-s" returned OK, "-j" rejected (with
      // "-e" the error), "-z" seconds actually asleep. The X3 drew ~22 mA between ticks instead
      // of ~3 (2026-11-25), as if it barely slept.
      uint32_t ok = 0, rejected = 0, slept = 0;
      int lastErr = 0, rejectCause = -1;
      deskpower::takeSleepStats(ok, rejected, lastErr, slept, rejectCause);
      // "-w": the wakeup cause pending at the last rejection (esp_sleep_wakeup_cause_t: 4 timer,
      // 5 touch, 7 GPIO, 8 UART, 9 Wi-Fi, 10 COCPU, 12 BT...).
      char tickEvent[56];
      snprintf(tickEvent, sizeof(tickEvent), "tick-s%lu-j%lu-e%x-w%d-z%lu", static_cast<unsigned long>(ok),
               static_cast<unsigned long>(rejected), static_cast<unsigned>(lastErr), rejectCause,
               static_cast<unsigned long>(slept / 1000));
#if !defined(SIMULATOR) && FREEINK_DEVICE_METALIO_PLUS
      // The Plus ticks in a fresh boot: what the standby before it did - "p" slices (deep: wakes), "z" seconds
      // asleep, "t" timer ends, "y" stray wakes, "d" 2 deep / 0 light.
      HalPowerManager::StandbyStats st;
      if (HalPowerManager::plusLastStandbyStats(st)) {
        snprintf(tickEvent, sizeof(tickEvent), "tick-p%lu-z%lu-t%lu-y%lu-d%lu-i%04lx",
                 static_cast<unsigned long>(st.slices), static_cast<unsigned long>(st.sleptS),
                 static_cast<unsigned long>(st.timerWakes), static_cast<unsigned long>(st.strayWakes),
                 static_cast<unsigned long>(st.deep), static_cast<unsigned long>(st.strayInputs & 0xFFFF));
      }
#endif
      batteryLogNow(tickEvent);
    }
    deskpower::setCrumb(4);

#if CROSSINK_REMINDERS
    // A reminder or an alarm came due (PLAN 40): out of the saver, as a short Power press does. The restart opens
    // Desk, and the main loop shows the alert (the last minute checked is kept in RTC memory).
    if (reminders::dueNow()) {
      batteryLogNow("exit-reminder");
      deskpower::clearTickState();
      deskpower::watchdogDisarm();
      deskpower::setBatteryRunArmed(false);
      deskpower::requestOpenDeskAfterRestart();
      ESP.restart();
    }
#endif

    const LocalTime t = readLocalTime();
    const bool newDay = t.day != shown.day || t.month != shown.month || t.year != shown.year;
    shown = t;
    if (newDay) {
      pomodoro.newDay();
      forceHalfRefresh = true;
    }
    // The X4 Pro's deep-sleep ticks redraw with a partial refresh over a restored baseline, and
    // parts of the screen faded after a while (owner's report, 2026-11-26): a clean refresh every
    // 15 minutes there, every 3 hours elsewhere.
    const int halfEvery = deskpower::deepSleepTicks() ? kDeepTickHalfRefreshEvery : kBatteryHalfRefreshEvery;
    if (++ticksSinceHalf >= halfEvery) forceHalfRefresh = true;
    if (forceHalfRefresh) ticksSinceHalf = 0;

    uint32_t now = 0;
    const bool haveNow = readUtcUnix(now);
    const bool due = !weather.valid || now < weather.fetchedAt || now - weather.fetchedAt >= batteryWeatherSec();
    const bool backingOff = lastWeatherTry != 0 && now >= lastWeatherTry &&
                            now - lastWeatherTry < batteryWeatherRetrySec(weatherFailStreak);
    const bool night = isNight(t);
    if (haveNow && due && !backingOff && !night) {
      const uint32_t startMs = millis();
      weatherResult = deskweather::refresh(config, weather, now, false);
      weatherAttempted = true;
      lastWeatherTry = weatherResult == deskweather::Result::Ok ? 0 : now;
      weatherFailStreak = weatherResult == deskweather::Result::Ok ? 0 : std::min(weatherFailStreak + 1, 100);
      deskpower::watchdogFeed();
      if (agendaShown) {
        // The calendar address may have been loaded; the .ics files are read again once a day, on this wake.
        loadAgenda();
        if (agenda.fileStamp != 0 && t.valid && agenda.fileDay != minuteOf(t) / 1440) checkAgendaFiles();
        deskpower::watchdogFeed();
      }
      // In the battery log: why a forecast went missing, and how long Wi-Fi was up.
      // A failed fetch adds its HTTP status and the heap (free / largest block, KB) as it began.
      char event[64];
      const deskweather::FetchInfo info = deskweather::lastFetchInfo();
      if (weatherResult == deskweather::Result::FetchFailed || weatherResult == deskweather::Result::PlaceFailed) {
        snprintf(event, sizeof(event), "weather-%d-%lums-s%d-h%d-m%d", static_cast<int>(weatherResult),
                 static_cast<unsigned long>(millis() - startMs), info.status, info.freeKb, info.maxBlockKb);
      } else {
        snprintf(event, sizeof(event), "weather-%d-%lums", static_cast<int>(weatherResult),
                 static_cast<unsigned long>(millis() - startMs));
      }
      batteryLogNow(event);
    }

    deskpower::setCrumb(5);
    uint32_t drawnUnix = 0;
    readUtcUnix(drawnUnix);  // as drawPage() reads it
    const bool drewHalf = forceHalfRefresh;
    const uint32_t drawStartMs = millis();
    drawPage();
    const uint32_t drawMs = millis() - drawStartMs;
    // The X4 Pro's first frame in the saver (a half refresh, then deep sleep at once) came out
    // partly faded (owner's report 2026-11-25): let the panel settle before the deep sleep.
    // Neither 600 ms nor 3 s helped: the owner's video (2026-11-26) showed the clean refresh still
    // running when the deep sleep powered the panel down. The wait is now on the panel's BUSY line
    // being idle for good (deepSleepFor), and its length goes to the log ("-b<ms>").
    uint32_t busyMs = 0;
    if (deskpower::deepSleepTicks()) busyMs = deskpower::waitPanelIdle(300, 10000);
    (void)firstFrame;
    deskpower::setCrumb(6);
    // A run that stops after "tick" hangs drawing, after "drawn" sleeping. With how long the draw
    // took ("h": a half refresh was asked for) and the panel controller ("u": UC8279), so a tick
    // that flashes the whole screen (owner's report on the X3, 2026-11-25) shows up as a slow one.
    char drawnEvent[80];
    bool uc8279 = false;
#ifndef SIMULATOR
    uc8279 = BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX3Uc8279 ||
             BoardConfig::ACTIVE.displayController == BoardConfig::DisplayController::UC8279;
#endif
    // "-a": ms since boot - on the Plus and the X4 Pro, whose ticks are fresh boots, how long each tick is awake.
    snprintf(drawnEvent, sizeof(drawnEvent), "drawn-%lums%s%s-b%lu-a%lu", static_cast<unsigned long>(drawMs),
             drewHalf ? "-h" : "", uc8279 ? "-u" : "", static_cast<unsigned long>(busyMs),
             static_cast<unsigned long>(millis()));
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
    {
      // Plus: "-g" what the boot's glass restore found (plus_glass::lastRestore), "-c1" when this draw drove a clean
      // (whole-screen flash), "-k<blind>/<mismatch>" the driver's running counts of wakes that could not name the glass.
      uint32_t blind = 0, mismatch = 0;
      freeink::epdiyLcdWakeCounts(&blind, &mismatch);
      const size_t used = strlen(drawnEvent);
      snprintf(drawnEvent + used, sizeof(drawnEvent) - used, "-g%d-c%d-k%lu/%lu", plus_glass::lastRestore(),
               freeink::epdiyLcdLastClean() ? 1 : 0, static_cast<unsigned long>(blind),
               static_cast<unsigned long>(mismatch));
    }
#endif
#if !defined(SIMULATOR) && !FREEINK_DEVICE_METALIO_PLUS
    {
      // "-p" the panel controller found at boot (BoardConfig::DisplayController: 0 SSD1677, 6 UC8279, 7 UC8179) and
      // "-m" the waveform the driver really ran (F full, H half, f fast, ? not reported): a tick that flashes the
      // whole screen shows as -mF (PLAN 194, X4 Classic on battery).
      const int8_t ran = display.lastRefreshMode();
      const char ranChar = ran == 0 ? 'F' : ran == 1 ? 'H' : ran == 2 ? 'f' : '?';
      const size_t used = strlen(drawnEvent);
      snprintf(drawnEvent + used, sizeof(drawnEvent) - used, "-p%u-m%c",
               static_cast<unsigned>(BoardConfig::ACTIVE.displayController), ranChar);
    }
#endif
    batteryLogNow(drawnEvent);
    uint32_t sleepMs = deskpower::msToNextMinute();
    if (night && t.valid) {
      // At night the clock moves on the half hour: sleep to the next :00 or :30.
      const int minutesLeft = kNightTickMinutes - (t.minute % kNightTickMinutes);
      sleepMs += static_cast<uint32_t>(minutesLeft - 1) * 60000u;
    }
#if CROSSINK_REMINDERS
    // Not past the next reminder (the night ticks are half an hour apart).
    const int64_t reminderIn = reminders::minutesToNext();
    if (reminderIn >= 0 && reminderIn < 24 * 60) {
      const uint32_t untilReminder = deskpower::msToNextMinute() + static_cast<uint32_t>(reminderIn) * 60000u;
      if (untilReminder < sleepMs) sleepMs = untilReminder;
    }
#endif
    if (deskpower::deepSleepTicks()) {
      deskpower::TickState next{};
      next.ticksSinceHalf = ticksSinceHalf;
      next.lastWeatherTry = lastWeatherTry;
      next.weatherFailStreak = static_cast<uint8_t>(weatherFailStreak);
      next.year = static_cast<uint16_t>(t.year);
      next.month = static_cast<uint8_t>(t.month);
      next.day = static_cast<uint8_t>(t.day);
      next.hour = static_cast<uint8_t>(t.hour);
      next.minute = static_cast<uint8_t>(t.minute);
      next.shownValid = t.valid ? 1 : 0;
      next.shownUnix = drawnUnix;
      deskpower::deepSleepFor(next, sleepMs);  // the next tick is a fresh boot
    }
    const deskpower::Wake wake = deskpower::sleepFor(sleepMs);
    deskpower::setCrumb(3);
    if (wake != deskpower::Wake::Timer) leaveBatteryLoop(wake == deskpower::Wake::Touch);
  }
}

void DeskActivity::loop() {
  // Touch (X4 Pro, which has no front buttons to spare): the touch bar's buttons act as the keys
  // they stand for, and a sideways swipe across the screen turns the page (left: next). A swipe
  // in from the left edge is the system's Back, taken below before any page turn.
  int tapX = 0;
  int tapY = 0;
  const bool touch = mappedInput.hasTouch();
  const bool tappedAnywhere = touch && mappedInput.wasScreenTapped(tapX, tapY);
  const int tapped = tappedAnywhere ? touchHintAt(tapX, tapY) : -1;
  const auto swipe = touch ? mappedInput.wasSwipe() : MappedInputManager::SwipeDir::None;
  const bool swipePrev = swipe == MappedInputManager::SwipeDir::Right;
  const bool swipeNext = swipe == MappedInputManager::SwipeDir::Left;
  // On the X3 the two right-hand front buttons report Left/Right; Up/Down are the side keys.
  const bool up = mappedInput.wasPressed(MappedInputManager::Button::Up) ||
                  mappedInput.wasPressed(MappedInputManager::Button::Left) || swipePrev || tapped == 2;
  const bool down = mappedInput.wasPressed(MappedInputManager::Button::Down) ||
                    mappedInput.wasPressed(MappedInputManager::Button::Right) || swipeNext || tapped == 3;
  const bool back = mappedInput.wasPressed(MappedInputManager::Button::Back) || tapped == 0;
  // Select acts on release: a short press is the page's action, a hold opens Desk settings. The
  // hold is measured while the button is down (the held time is gone once it is released) and
  // acted on at the release, so the release does not reach the screen it opens.
  const bool selectReleased =
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) && millis() - enteredMs > 400;
  if (mappedInput.isPressed(MappedInputManager::Button::Confirm) && millis() - enteredMs > 400 &&
      mappedInput.getHeldTime() >= kAddressHoldMs) {
    selectWasHeld = true;
  }
  const bool selectHeld = selectReleased && selectWasHeld;
  if (selectReleased) selectWasHeld = false;
  const bool select = selectReleased || tapped == 1;
  if (up || down || select || back || tappedAnywhere || swipe != MappedInputManager::SwipeDir::None) {
    lastInputMs = millis();
  }

  if (netHandover.takeOver()) wifiKeptForUsb = true;  // a closed Desk's job left Wi-Fi on: Desk's again
  if (applyNetJob()) return;  // opened the Wi-Fi picker

  // Once the first frame is on its way: a changed calendar can take a second or two to read.
  if (agendaCheckPending && (batteryNowRequested || millis() - enteredMs > 500)) checkAgendaFiles();

  // A sleep asked for (power button, idle timeout) with "Sleep opens Desk" on: battery loop now.
  if (batteryNowRequested) {
    batteryNowRequested = false;
    if (!deskpower::externalPower() && deskpower::batteryLoopSupported() && !lightKeepsAwake()) runBatteryLoop(false);
  }
  // On battery and left alone: the minute-tick loop in light sleep (does not return).
  if (deskpower::batteryLoopSupported() && !deskpower::externalPower() && !pomodoro.running() && !lightKeepsAwake() &&
      !weatherFetchPending && !pcPollPending && !netBusy &&
      millis() - lastInputMs > kBatteryIdleMs && page != Page::Photo && page != Page::Pc) {
    runBatteryLoop(false);
  }

  if (back) {
    if (page != Page::Main) {
      switchPage(Page::Main);
      return;
    }
    finish();
    return;
  }
  // The side keys (Up/Down) always switch pages. The two right-hand front buttons (Left/Right)
  // switch pages too, except where their labels say otherwise: on the calendar they change the
  // month, and with a Pomodoro timer set they skip the phase and reset. The side keys changed
  // the month once, which left them no way off the calendar (owner's report, 2026-11-23).
  // The touch bar's last two buttons carry the same labels as the front buttons; a swipe always
  // turns the page.
  const bool frontPrev = mappedInput.wasPressed(MappedInputManager::Button::Left) || tapped == 2;
  const bool frontNext = mappedInput.wasPressed(MappedInputManager::Button::Right) || tapped == 3;
  if (page == Page::Pomodoro && pomodoro.phase() != desk::Pomodoro::Phase::Idle && (frontPrev || frontNext)) {
    if (frontPrev) {
      pomodoro.skip(nowSec());
    } else {
      pomodoro.reset();
    }
    requestUpdate();
    return;
  }
  if (page == Page::Calendar && (frontPrev || frontNext)) {
    calendarOffset += frontNext ? 1 : -1;
    requestUpdate();
    return;
  }
  if (up || down) {
    calendarOffset = 0;
    switchPage(neighbour(page, down ? 1 : -1));
    return;
  }
  if (selectHeld) {
    openSettings();
    return;
  }
  if (select) {
    switch (page) {
      case Page::Main:
        shown = readLocalTime();
        deskagenda::askNow();
        startNetJob(true, true, true);
        break;
      case Page::Agenda:
        agendaCheckPending = true;
        if (SETTINGS.deskCalendarUrl[0] != '\0') {
          deskagenda::askNow();
          startNetJob(true, false, true);
        }
        break;
      case Page::Pc:
        pcFailStreak = 0;  // asked for: back to the short retries
        startNetJob(false, true, false);
        break;
      case Page::Calendar:
        calendarOffset = 0;
        requestUpdate();
        break;
      case Page::Photo:
        nextPhoto();
        break;
      case Page::Pomodoro:
        pomodoro.toggle(nowSec());
        requestUpdate();
        break;
      case Page::Count:
        break;
    }
    return;
  }

  // Pomodoro runs on every page; the screen jumps to it when a phase ends.
  if (pomodoro.update(nowSec()) == desk::Pomodoro::Event::PhaseEnded && pageEnabled(Page::Pomodoro)) {
    switchPage(Page::Pomodoro);
    return;
  }
  if (page == Page::Pomodoro && pomodoro.remainingMinutes(nowSec()) != shownPomodoroMinutes) {
    requestUpdate();
  }

  const uint32_t nowMs = millis();
  const uint32_t photoEveryMs = static_cast<uint32_t>(SETTINGS.slideshowIntervalSeconds) * 1000u;
  if ((page == Page::Photo || page == Page::Pc) && !deskpower::externalPower() &&
      nowMs - lastInputMs >= kPhotoUnattendedMs) {
    switchPage(Page::Main);  // on battery: the clock (and its battery loop) after an hour alone
    return;
  }
  // Off the PC page on battery: Wi-Fi goes down after each job (not just before one that is due).
  if (wifiKeptForUsb && !netBusy && !weatherFetchPending && !pcPollPending &&
      page != Page::Pc && !deskpower::externalPower()) {
    deskweather::wifiDown();
    wifiKeptForUsb = false;
  }
  if (page == Page::Photo && photos.size() > 1 && photoEveryMs > 0 && nowMs - lastPhotoChangeMs >= photoEveryMs &&
      (!pcPhotos() || pcPhotoLoaded == photoIndex || pcPhotoFailed)) {
    nextPhoto();
    return;
  }
  // Photos from the PC: the count comes with the PC numbers, each photo is downloaded when shown.
  if (page == Page::Photo && pcPhotos() && !netBusy) {
    if (photos.empty()) {
      if (!pcPollPending && (!pcAttempted || nowMs - lastPcAttemptMs >= pcRetryMs())) pcPollPending = true;
    } else if (pcPhotoLoaded != photoIndex && !pcPhotoFailed) {
      startNetJob(false, false, false, photoIndex);
      return;
    }
  }
  if (!netBusy) {
    bool wantWeather = weatherFetchPending;
    bool wantPc = pcPollPending;
    if (deskpower::externalPower() && !isNight(shown)) {
      const uint32_t weatherWait = weatherResult == deskweather::Result::Ok ? kWeatherEveryMs : kWeatherRetryMs;
      wantWeather = wantWeather || (weatherAttempted && nowMs - lastWeatherAttemptMs >= weatherWait);
    } else if (lightKeepsAwake() && !isNight(shown)) {
      // Awake on battery for the light: weather at the battery saver's pace.
      const uint32_t weatherWait =
          (weatherResult == deskweather::Result::Ok ? batteryWeatherSec() : kBatteryWeatherRetrySec) * 1000u;
      wantWeather = wantWeather || (weatherAttempted && nowMs - lastWeatherAttemptMs >= weatherWait);
    }
    if (deskpower::externalPower() || page == Page::Pc) {
      const uint32_t pcWait = pcResult == deskweather::Result::Ok ? kPcEveryMs : pcRetryMs();
      wantPc = wantPc || (pcAttempted && nowMs - lastPcAttemptMs >= pcWait);
    }
    if (wantWeather || wantPc) startNetJob(wantWeather, wantPc, false);
  }

  if (nowMs - lastPollMs < kPollMs) return;
  lastPollMs = nowMs;
  const LocalTime t = readLocalTime();
  if (t.valid == shown.valid && t.minute == shown.minute && t.hour == shown.hour && t.day == shown.day) return;
  const bool newDay = t.day != shown.day || t.month != shown.month || t.year != shown.year;
  shown = t;
  if (newDay) pomodoro.newDay();
  if (newDay) agendaCheckPending = true;
  if (page == Page::Photo) return;  // a photo is not redrawn for the clock
  if (newDay || ++minutesSinceFull >= kHalfRefreshEveryMinutes) forceHalfRefresh = true;
  requestUpdate();
}

// ---- drawing ---------------------------------------------------------------------------------

void DeskActivity::drawStatusBar(const char* title, const char* middle) const {
  const int w = renderer.getScreenWidth();
  char buf[32];
  renderer.drawText(UI_10_FONT_ID, kMargin, px(14), title, true, EpdFontFamily::BOLD);
  if (deskpower::externalPower()) {
    snprintf(buf, sizeof(buf), "%s", tr(STR_DESK_CHARGING));
  } else {
    snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
  }
  const int rightW = renderer.getTextWidth(UI_10_FONT_ID, buf);
  renderer.drawText(UI_10_FONT_ID, w - kMargin - rightW, px(14), buf);
  if (middle != nullptr && middle[0] != '\0') {
    // Centred, but never into the title or the battery: the X4 Pro's wider font ran a long city
    // into them. Cut with "…" when it does not fit between them.
    const int titleW = renderer.getTextWidth(UI_10_FONT_ID, title, EpdFontFamily::BOLD);
    const int sideW = std::max(titleW, rightW) + kMargin + px(12);
    const int maxW = w - 2 * sideW;
    if (maxW > 0) {
      // The small font first, then "…".
      const int font = renderer.getTextWidth(UI_10_FONT_ID, middle) <= maxW ? UI_10_FONT_ID : SMALL_FONT_ID;
      const std::string fit = renderer.truncatedText(font, middle, maxW);
      renderer.drawCenteredText(font, px(14) + (renderer.getLineHeight(UI_10_FONT_ID) - renderer.getLineHeight(font)) / 2,
                                fit.c_str());
    }
  }
  renderer.fillRect(0, px(44), w, px(2), true);
}

void DeskActivity::drawCentered(const int font, const int y, const char* text, const bool black,
                                const EpdFontFamily::Style style) const {
  // Kept inside the margins: on the X4 Pro (480 pixels across) some lines ran past the screen
  // edges. A line that does not fit goes one font size down (12 -> 10 -> small), centred on the
  // same row, and is cut with "…" only when the small font is still too wide.
  // In a column (the landscape page's halves) the column is the width; else the screen less its margins.
  const int maxW = colW > 0 ? colW : renderer.getScreenWidth() - 2 * kMargin;
  int use = font;
  while (renderer.getTextWidth(use, text, style) > maxW && (use == UI_12_FONT_ID || use == UI_10_FONT_ID)) {
    use = use == UI_12_FONT_ID ? UI_10_FONT_ID : SMALL_FONT_ID;
  }
  const int at = y + (renderer.getLineHeight(font) - renderer.getLineHeight(use)) / 2;
  if (renderer.getTextWidth(use, text, style) <= maxW) {
    if (colW > 0) {
      renderer.drawText(use, colX + (colW - renderer.getTextWidth(use, text, style)) / 2, at, text, black, style);
    } else {
      renderer.drawCenteredText(use, at, text, black, style);
    }
    return;
  }
  const std::string fit = renderer.truncatedText(use, text, maxW, style);
  if (colW > 0) {
    renderer.drawText(use, colX + (colW - renderer.getTextWidth(use, fit.c_str(), style)) / 2, at, fit.c_str(), black,
                      style);
  } else {
    renderer.drawCenteredText(use, at, fit.c_str(), black, style);
  }
}

int DeskActivity::drawCenteredWrapped(const int font, const int y, const char* text, const bool black,
                                      const EpdFontFamily::Style style) const {
  const int maxW = renderer.getScreenWidth() - 2 * kMargin;
  const auto lines = renderer.wrappedText(font, text, maxW, 2, style);
  int at = y;
  for (const auto& line : lines) {
    renderer.drawCenteredText(font, at, line.c_str(), black, style);
    at += renderer.getLineHeight(font);
  }
  return at;
}

void DeskActivity::drawBar(const int x, const int y, const int w, const int h, const int pct) const {
  renderer.drawRect(x, y, w, h, px(2), true);
  const int inner = (w - 4) * (pct < 0 ? 0 : (pct > 100 ? 100 : pct)) / 100;
  if (inner > 0) renderer.fillRect(x + px(2), y + px(2), inner, h - px(4), true);
}

// A three-quarter ring gauge (owner's pick, design C, 2026-11-23) centred on (cx, cy): a band of
// the given thickness from lower left, over the top, to lower right (270 degrees), filled black
// clockwise up to pct and outlined beyond; the gap at the bottom is left for a label. Drawn
// pixel by pixel so the band is solid at any size.
void DeskActivity::drawGauge(const int cx, const int cy, const int r, int pct, const int thickness) const {
  pct = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
  constexpr double kStart = 0.75 * M_PI;  // lower left, screen angles (y down, clockwise)
  constexpr double kSweep = 1.5 * M_PI;
  const int ri = r - thickness;
  const int outer2 = r * r;
  const int inner2 = ri * ri;
  const int edgeOut2 = (r - px(2)) * (r - px(2));
  const int edgeIn2 = (ri + px(2)) * (ri + px(2));
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > outer2 || d2 < inner2) continue;
      double a = std::atan2(static_cast<double>(dy), static_cast<double>(dx)) - kStart;
      while (a < 0) a += 2 * M_PI;
      if (a > kSweep) continue;  // the gap at the bottom
      const double f = a / kSweep;
      const double d = std::sqrt(static_cast<double>(d2));
      const bool filled = pct > 0 && f * 100.0 <= pct;
      const bool outline = d2 >= edgeOut2 || d2 <= edgeIn2 || a * d <= 2.0 || (kSweep - a) * d <= 2.0;
      if (filled || outline) renderer.drawPixel(cx + dx, cy + dy, true);
    }
  }
}

void DeskActivity::drawSkyIcon(const int x, const int y, const int s, const desk::Sky sky, const bool day) const {
  drawWeatherSkyIcon(renderer, x, y, s, sky, day);
}

void DeskActivity::drawWeatherCard(const int top, const int height, const uint32_t nowUnix, int left,
                                   int cardW) const {
  if (left < 0) {
    left = kMargin;
    cardW = renderer.getScreenWidth() - 2 * kMargin;
  }
  char buf[96];
  renderer.drawRoundedRect(left, top, cardW, height, px(2), px(10), true);

  if (!weather.valid) {
    const char* msg = weatherFetching
                          ? tr(STR_DESK_UPDATING)
                          : (weatherAttempted ? deskweather::resultText(weatherResult) : tr(STR_DESK_NO_DATA));
    drawCentered(UI_12_FONT_ID, top + height / 2 - px(26), tr(STR_DESK_WEATHER), true, EpdFontFamily::BOLD);
    drawCentered(UI_10_FONT_ID, top + height / 2 + px(6), msg[0] ? msg : tr(STR_DESK_NO_DATA));
    return;
  }

  const bool fresh = desk::weatherFresh(weather, nowUnix);
  const int pad = px(14);
  drawSkyIcon(left + pad, top + pad, px(72), fresh ? weather.sky : desk::Sky::Unknown, weather.isDay);

  const bool f = SETTINGS.deskTempUnit == 1;
  snprintf(buf, sizeof(buf), "%d°", shownTemp(weather.tempC, f));
  const int tempX = left + pad + px(84);
  renderer.drawText(DESK_DIGITS_FONT_ID, tempX, top + pad + px(4), buf);
  // The digits font has no letters: the unit in the UI font beside it.
  const int unitX = tempX + renderer.getTextWidth(DESK_DIGITS_FONT_ID, buf) + px(2);
  const char* unit = f ? "F" : "C";
  renderer.drawText(UI_12_FONT_ID, unitX, top + pad + px(8), unit, true, EpdFontFamily::BOLD);
  const int textX = unitX + renderer.getTextWidth(UI_12_FONT_ID, unit, EpdFontFamily::BOLD) + px(14);
  renderer.drawText(UI_12_FONT_ID, textX, top + pad + px(6), weatherSkyText(weather.sky), true, EpdFontFamily::BOLD);
  snprintf(buf, sizeof(buf), tr(STR_DESK_LOW_HIGH), shownTemp(weather.tempMin, f), shownTemp(weather.tempMax, f));
  renderer.drawText(UI_10_FONT_ID, textX, top + pad + px(42), buf);

  int y = top + pad + px(86);
  char hint[64];
  rainHintText(weather, nowUnix, hint, sizeof(hint));
  if (weatherFetching) {
    snprintf(hint, sizeof(hint), "%s", tr(STR_DESK_UPDATING));
  } else if (!fresh) {
    snprintf(hint, sizeof(hint), "%s%s%s", tr(STR_DESK_STALE), weatherAttempted ? " · " : "",
             weatherAttempted ? deskweather::resultText(weatherResult) : "");
  }
  // The rain hint and the air quality share the line. When both do not fit (the X4 Pro has 480
  // pixels across to the X3's 528: "No rain in the next 12 h" was cut, owner's report
  // 2026-11-25), the line goes to the small font; only if that is still too wide does the air
  // quality drop its level word ("AQI 60"), and then the hint is cut.
  const int lineW = cardW - 2 * pad;
  const int level = desk::aqiLevel(weather.aqi);
  const bool showAir = SETTINGS.deskAirQuality && fresh && level >= 0;
  char air[48] = "";
  if (showAir) {
    static const StrId kLevels[6] = {StrId::STR_DESK_AQI_0, StrId::STR_DESK_AQI_1, StrId::STR_DESK_AQI_2,
                                     StrId::STR_DESK_AQI_3, StrId::STR_DESK_AQI_4, StrId::STR_DESK_AQI_5};
    snprintf(air, sizeof(air), "AQI %d · %s", weather.aqi, I18N.get(kLevels[level]));
  }
  auto lineFits = [&](const int font) {
    const int airW = showAir ? renderer.getTextWidth(font, air, EpdFontFamily::BOLD) + px(20) : 0;
    return renderer.getTextWidth(font, hint, EpdFontFamily::BOLD) + airW <= lineW;
  };
  int font = UI_10_FONT_ID;
  if (!lineFits(font)) {
    font = SMALL_FONT_ID;
    if (showAir && !lineFits(font)) snprintf(air, sizeof(air), "AQI %d", weather.aqi);
  }
  // Keep a smaller font's line centred on the same row.
  const int textY = y + (renderer.getLineHeight(UI_10_FONT_ID) - renderer.getLineHeight(font)) / 2;
  const int hintMax = showAir ? lineW - renderer.getTextWidth(font, air, EpdFontFamily::BOLD) - px(20) : lineW;
  if (hintMax > 0) {
    const std::string hintFit = renderer.truncatedText(font, hint, hintMax, EpdFontFamily::BOLD);
    renderer.drawText(font, left + pad, textY, hintFit.c_str(), true, EpdFontFamily::BOLD);
  }
  if (showAir) {
    const int airW = renderer.getTextWidth(font, air, EpdFontFamily::BOLD);
    const int airX = left + cardW - pad - airW;
    if (level >= 2) {
      // Unhealthy for some or worse: white on black so it is seen from across the room.
      renderer.fillRoundedRect(airX - px(8), y - px(2), airW + px(16), px(30), px(6), Color::Black);
      renderer.drawText(font, airX, textY, air, false, EpdFontFamily::BOLD);
    } else {
      renderer.drawText(font, airX, textY, air, true, EpdFontFamily::BOLD);
    }
  }
  y += px(34);

  renderer.drawLine(left + pad, y, left + cardW - pad, y, 1, true);
  y += px(10);
  const int slotW = (cardW - 2 * pad) / 4;
  for (int i = 0; i < 4; ++i) {
    const int idx = i * 3;  // now, +3 h, +6 h, +9 h
    const int cx = left + pad + slotW * i + slotW / 2;
    snprintf(buf, sizeof(buf), tr(STR_DESK_HOUR), (weather.firstHour + idx) % 24);
    renderer.drawText(UI_10_FONT_ID, cx - renderer.getTextWidth(UI_10_FONT_ID, buf) / 2, y, buf);
    // An icon, not the sky's name: "Partly cloudy" ran into the next slot (X4 Pro, owner's photo
    // 2026-11-25), and other languages' names are longer still. Day by the slot's local hour.
    const int hour = (weather.firstHour + idx) % 24;
    const int kSlotIcon = px(32);
    // Under the hour's text whatever its height (the Plus's font is taller than px() scales).
    const int iconY = y + std::max(px(26), renderer.getLineHeight(UI_10_FONT_ID) + px(2));
    drawSkyIcon(cx - kSlotIcon / 2, iconY, kSlotIcon, weather.hourly[idx], hour >= 6 && hour < 18);
    snprintf(buf, sizeof(buf), "%d°", shownTemp(weather.hourlyTemp[idx], f));
    renderer.drawText(UI_10_FONT_ID, cx - renderer.getTextWidth(UI_10_FONT_ID, buf) / 2,
                      std::max(y + px(60), iconY + kSlotIcon + px(2)), buf);
  }
}

bool DeskActivity::landscape() const { return renderer.getScreenWidth() > renderer.getScreenHeight(); }

// A sub-screen (Settings, the Wi-Fi picker) is laid out for portrait; Desk's next frame turns back.
void DeskActivity::uprightForSubScreen() {
  if (renderer.getOrientation() == GfxRenderer::Orientation::Portrait) return;
  RenderLock lock(*this);
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
}

bool DeskActivity::handleAutoOrientation(const uint8_t orientation) {
  if (page != Page::Main || batteryMode || orientation > CrossPointOrientation::LANDSCAPE_CCW ||
      orientation == deskOrientation) {
    return false;
  }
  deskOrientation = orientation;
  forceHalfRefresh = true;
  requestUpdate();  // drawPage turns the renderer
  return true;
}

int DeskActivity::autoRotateFrom() const {
  if (page != Page::Main || batteryMode) return -1;
  return deskOrientation;
}

// The next reminder within a day (PLAN 40), as a pill text and a name; shown = false when there is none.
DeskActivity::ReminderLine DeskActivity::nextReminderLine() const {
  ReminderLine line;
#if CROSSINK_REMINDERS
  int64_t reminderAt = 0;
  int64_t nowLocal = 0;
  const int reminderIndex = reminders::nowLocalMinute(&nowLocal) ? reminders::next(&reminderAt) : -1;
  if (reminderIndex >= 0 && reminderAt - nowLocal <= 24 * 60) {
    const desk::Reminder& r = reminders::list()[reminderIndex];
    const bool today = reminderAt / 1440 == nowLocal / 1440;
    snprintf(line.pill, sizeof(line.pill), "%s %s", today ? tr(STR_DESK_TODAY) : tr(STR_DESK_TOMORROW),
             desk::clockText(r).c_str());
    line.label = r.label.empty() ? std::string(r.alarm ? tr(STR_ALARM) : tr(STR_REMINDER)) : r.label;
    line.shown = true;
  }
#endif
  return line;
}

// A black pill and a name beside it, centred in the column (the whole screen in portrait).
void DeskActivity::drawEventPill(const int y, const char* pill, const char* name) const {
  const int left = colW > 0 ? colX : kMargin;
  const int width = colW > 0 ? colW : renderer.getScreenWidth() - 2 * kMargin;
  const int pillW = renderer.getTextWidth(UI_10_FONT_ID, pill, EpdFontFamily::BOLD) + px(20);
  const std::string fit = renderer.truncatedText(UI_10_FONT_ID, name, std::max(0, width - pillW - px(10)));
  const int nameW = renderer.getTextWidth(UI_10_FONT_ID, fit.c_str());
  const int x0 = left + (width - (pillW + px(10) + nameW)) / 2;
  // As tall as the text needs (the Plus's font is taller than px() scales), 30 px on the X3/X4.
  renderer.fillRect(x0, y - px(4), pillW, std::max(px(30), renderer.getLineHeight(UI_10_FONT_ID) + px(8)), true);
  renderer.drawText(UI_10_FONT_ID, x0 + px(10), y, pill, false, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, x0 + pillW + px(10), y, fit.c_str());
}

int DeskActivity::clockBlockHeight() const {
  return renderer.getLineHeight(DESK_CLOCK_FONT_ID) + px(2) + px(38) + px(34) + px(38) + px(44);
}

// The clock in the chosen face (SETTINGS.deskClockFace), the date, the lunar and can-chi lines and the event line,
// centred in the column from y; returns the y under them. Every face takes clockBlockHeight(). A reminder passed in takes the event line (the strip did not take it).
int DeskActivity::drawClockBlock(int y, const ReminderLine& reminderOnLine) {
  char buf[96];
  if (!shown.valid) {
    drawCentered(DESK_CLOCK_FONT_ID, y, "--:--");
    y += renderer.getLineHeight(DESK_CLOCK_FONT_ID) + px(10);
    drawCentered(UI_12_FONT_ID, y, tr(STR_DESK_NO_CLOCK), true, EpdFontFamily::BOLD);
    y += px(34);
    drawCentered(UI_10_FONT_ID, y, tr(STR_DESK_NO_CLOCK_HINT));
    y += px(40);
    return y;
  }
  const desk::ClockFace face = desk::clockFaceOf(SETTINGS.deskClockFace);
  if (face == desk::ClockFace::Dial || face == desk::ClockFace::Calendar) {
    const int bottom = y + clockBlockHeight();
    drawDateFace(face, y, bottom - px(44));
    drawEventLine(bottom - px(44), reminderOnLine);
    return bottom;
  }
  const int clockH = renderer.getLineHeight(DESK_CLOCK_FONT_ID);
  const int left = colW > 0 ? colX : kMargin;
  const int width = colW > 0 ? colW : renderer.getScreenWidth() - 2 * kMargin;
  if (face == desk::ClockFace::Cards) {
    desk_faces::drawCards(renderer, left, y + px(4), width, clockH - px(12), shown.hour, shown.minute);
  } else if (face == desk::ClockFace::Segments) {
    desk_faces::drawSegments(renderer, left, y + px(10), width, clockH - px(28), shown.hour, shown.minute);
  } else {
    snprintf(buf, sizeof(buf), "%02d:%02d", shown.hour, shown.minute);
    drawCentered(DESK_CLOCK_FONT_ID, y, buf);
  }
  y += clockH + px(2);

  const int32_t jd = desk::julianDay(shown.day, shown.month, shown.year);
  snprintf(buf, sizeof(buf), "%s, %d/%d/%d", weekdayText(desk::weekdayOf(jd)), shown.day, shown.month, shown.year);
  drawCentered(UI_12_FONT_ID, y, buf, true, EpdFontFamily::BOLD);
  y += px(38);
  lunarLineText(shown.day, shown.month, shown.year, buf, sizeof(buf));
  drawCentered(UI_12_FONT_ID, y, buf);
  y += px(34);
  canChiLineText(shown.day, shown.month, shown.year, buf, sizeof(buf));
  drawCentered(UI_10_FONT_ID, y, buf);
  y += px(38);
  drawEventLine(y, reminderOnLine);
  y += px(44);
  return y;
}

// The faces that set the date beside the clock, between top and bottom: a dial with the day next to it and the lunar
// line below, or a calendar sheet with the time and the lunar lines next to it.
void DeskActivity::drawDateFace(const desk::ClockFace face, const int top, const int bottom) {
  char buf[96];
  const int savedX = colX;
  const int savedW = colW;
  const int left = colW > 0 ? colX : kMargin;
  const int width = colW > 0 ? colW : renderer.getScreenWidth() - 2 * kMargin;
  const int gap = px(16);
  const char* weekday = weekdayText(desk::weekdayOf(desk::julianDay(shown.day, shown.month, shown.year)));
  const int digitsH = renderer.getLineHeight(DESK_DIGITS_FONT_ID);
  const int line12 = renderer.getLineHeight(UI_12_FONT_ID);

  if (face == desk::ClockFace::Dial) {
    const int lunarY = bottom - px(38);
    const int size = std::min(lunarY - px(8) - top, width * 11 / 20);
    const int dayW = std::min(width - size - gap, size);
    const int x0 = left + (width - size - gap - dayW) / 2;
    const int cy = top + (lunarY - px(8) - top) / 2;
    desk_faces::drawDial(renderer, x0 + size / 2, cy, size / 2 - 1, shown.hour, shown.minute);
    colX = x0 + size + gap;
    colW = dayW;
    int y = cy - (2 * line12 + digitsH) / 2;
    drawCentered(UI_12_FONT_ID, y, weekday, true, EpdFontFamily::BOLD);
    y += line12;
    snprintf(buf, sizeof(buf), "%d", shown.day);
    drawCentered(DESK_DIGITS_FONT_ID, y, buf);
    y += digitsH;
    snprintf(buf, sizeof(buf), "%d/%d", shown.month, shown.year);
    drawCentered(UI_12_FONT_ID, y, buf);
    colX = savedX;
    colW = savedW;
    lunarLineText(shown.day, shown.month, shown.year, buf, sizeof(buf));
    drawCentered(UI_12_FONT_ID, lunarY, buf);
    return;
  }

  const int sheetH = bottom - px(14) - top;
  const int sheetW = std::min(px(230), (width - gap) * 11 / 20);
  const int sideW = std::min(width - sheetW - gap, px(240));
  const int x0 = left + (width - sheetW - gap - sideW) / 2;
  const int bandH = line12 + px(10);
  renderer.fillRoundedRect(x0, top, sheetW, bandH, px(10), true, true, false, false, Color::Black);
  renderer.drawRoundedRect(x0, top, sheetW, sheetH, px(3), px(10), true);
  colX = x0 + px(6);
  colW = sheetW - px(12);
  snprintf(buf, sizeof(buf), "%d/%d", shown.month, shown.year);
  drawCentered(UI_12_FONT_ID, top + px(5), buf, false, EpdFontFamily::BOLD);
  const int weekdayY = top + sheetH - line12 - px(12);
  snprintf(buf, sizeof(buf), "%d", shown.day);
  drawCentered(DESK_CLOCK_FONT_ID,
               top + bandH + (weekdayY - top - bandH - renderer.getLineHeight(DESK_CLOCK_FONT_ID)) / 2, buf);
  drawCentered(UI_12_FONT_ID, weekdayY, weekday, true, EpdFontFamily::BOLD);

  colX = x0 + sheetW + gap;
  colW = sideW;
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID) + px(4);
  int y = top + (sheetH - digitsH - px(12) - 4 * lineH) / 2;
  snprintf(buf, sizeof(buf), "%02d:%02d", shown.hour, shown.minute);
  drawCentered(DESK_DIGITS_FONT_ID, y, buf);
  y += digitsH + px(12);
  lunarLineText(shown.day, shown.month, shown.year, buf, sizeof(buf));
  y = drawCenteredParts(UI_10_FONT_ID, y, lineH, buf);
  canChiLineText(shown.day, shown.month, shown.year, buf, sizeof(buf));
  drawCenteredParts(UI_10_FONT_ID, y, lineH, buf);
  colX = savedX;
  colW = savedW;
}

// A "one · two" line as two centred lines (the calendar face's narrow column); returns the y under them.
int DeskActivity::drawCenteredParts(const int font, int y, const int lineH, char* text) const {
  constexpr char kDot[] = " · ";
  char* dot = strstr(text, kDot);
  if (dot != nullptr) *dot = '\0';
  drawCentered(font, y, text);
  y += lineH;
  if (dot != nullptr) {
    drawCentered(font, y, dot + sizeof(kDot) - 1);
    y += lineH;
  }
  return y;
}

// The next reminder within a day (unless the reading strip shows it); then today's next event of the agenda, the tasks
// due today; otherwise the next holiday or lunar date.
void DeskActivity::drawEventLine(const int y, const ReminderLine& reminder) const {
  const desk::CalendarEvent ev = desk::nextCalendarEvent(shown.day, shown.month, shown.year);
  const int64_t now = minuteOf(shown);
  const desk::AgendaLine mine = agendaShown ? desk::agendaLine(agenda, now) : desk::AgendaLine{};
  if (reminder.shown) {
    drawEventPill(y, reminder.pill, reminder.label.c_str());
  } else if (mine.event != nullptr) {
    char pill[32];
    if (mine.event->allDay) {
      snprintf(pill, sizeof(pill), "%s", tr(STR_DESK_TODAY));
    } else if (mine.event->start <= now) {
      snprintf(pill, sizeof(pill), "%s", tr(STR_DESK_AGENDA_NOW));
    } else {
      const int minute = static_cast<int>(mine.event->start % 1440);
      snprintf(pill, sizeof(pill), "%02d:%02d", minute / 60, minute % 60);
    }
    drawEventPill(y, pill, mine.event->title.empty() ? tr(STR_DESK_CALENDAR) : mine.event->title.c_str());
  } else if (mine.tasksDue > 0) {
    char count[32];
    snprintf(count, sizeof(count), tr(STR_DESK_AGENDA_TASKS), mine.tasksDue);
    drawEventPill(y, tr(STR_DESK_TODAY), mine.tasksDue == 1 ? mine.firstDue->text.c_str() : count);
  } else if (ev.found) {
    char pill[32];
    if (ev.daysUntil == 0) {
      snprintf(pill, sizeof(pill), "%s", tr(STR_DESK_TODAY));
    } else if (ev.daysUntil == 1) {
      snprintf(pill, sizeof(pill), "%s", tr(STR_DESK_TOMORROW));
    } else {
      snprintf(pill, sizeof(pill), tr(STR_DESK_DAYS_LEFT), ev.daysUntil);
    }
    char evName[64];
    eventText(ev, evName, sizeof(evName));
    drawEventPill(y, pill, evName);
  }
}

// Two rows - the book, then the reminder - when both share a portrait strip (the title was cut to a word on the
// Plus); one row otherwise.
int DeskActivity::readingStripRows(const ReminderLine& reminder) const {
  return !readingTitle.empty() && reminder.shown && !landscape() ? 2 : 1;
}

int DeskActivity::readingStripHeight(const ReminderLine& reminder) const {
  const int rowH = renderer.getLineHeight(UI_10_FONT_ID) + px(18);
  return readingStripRows(reminder) == 2 ? 2 * rowH - px(6) : rowH;
}

// The reading strip: the book open last with its progress (Today's book card) and, when there is one within a day,
// the next reminder on the right as the event line's black pill.
void DeskActivity::drawReadingStrip(const int x, const int y, const int w, const ReminderLine& reminder) const {
  const int h = readingStripHeight(reminder);
  const bool twoRows = readingStripRows(reminder) == 2;
  const int rowH = twoRows ? h / 2 : h;  // the book's row (the top one of two)
  const int hair = std::max(1, px(1));
  renderer.drawRoundedRect(x, y, w, h, px(2), px(10), true);
  const int pad = px(14);
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int textY = y + (rowH - lineH) / 2;
  int bookRight = x + w - pad;
  if (reminder.shown) {
    // Its own row under the book's, or beside the book (up to half the strip), or the whole strip.
    const int ry = twoRows ? y + rowH : y;
    const int rh = twoRows ? h - rowH : h;
    const int rTextY = ry + (rh - lineH) / 2;
    const int pillW = renderer.getTextWidth(UI_10_FONT_ID, reminder.pill, EpdFontFamily::BOLD) + px(20);
    const int maxW = readingTitle.empty() || twoRows ? w - 2 * pad : (w - 2 * pad) / 2;
    const std::string name =
        renderer.truncatedText(UI_10_FONT_ID, reminder.label.c_str(), std::max(0, maxW - pillW - px(10)));
    const int partW = pillW + px(10) + renderer.getTextWidth(UI_10_FONT_ID, name.c_str());
    const int x0 = readingTitle.empty() || twoRows ? x + pad : x + w - pad - partW;
    const int pillH = std::min(rh - px(8), std::max(px(30), lineH + px(8)));
    renderer.fillRoundedRect(x0, ry + (rh - pillH) / 2, pillW, pillH, px(6), Color::Black);
    renderer.drawText(UI_10_FONT_ID, x0 + px(10), rTextY, reminder.pill, false, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, x0 + pillW + px(10), rTextY, name.c_str());
    if (twoRows) {
      renderer.fillRect(x + pad, y + rowH, w - 2 * pad, hair, true);
    } else if (!readingTitle.empty()) {
      renderer.fillRect(x0 - pad, y + px(8), hair, h - px(16), true);
      bookRight = x0 - 2 * pad;
    }
  }
  if (readingTitle.empty()) return;
  int titleRight = bookRight;
  if (RecentBookProgress::hasPercent(readingPct)) {
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(readingPct + 0.5f));
    const int pctW = renderer.getTextWidth(UI_10_FONT_ID, pct, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, bookRight - pctW, textY, pct, true, EpdFontFamily::BOLD);
    const int barW = px(64);
    const int barX = bookRight - pctW - px(10) - barW;
    const int barH = px(10);
    const int barY = y + (rowH - barH) / 2;
    renderer.drawRect(barX, barY, barW, barH, hair, true);
    const int fill = std::clamp(static_cast<int>(readingPct * (barW - 4) / 100.0f), 0, barW - 4);
    if (fill > 0) renderer.fillRect(barX + 2, barY + 2, fill, barH - 4, true);
    titleRight = barX - px(12);
  }
  const int titleX = x + pad;
  if (titleRight - titleX > px(20)) {
    const std::string title =
        renderer.truncatedText(UI_10_FONT_ID, readingTitle.c_str(), titleRight - titleX, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, titleX, textY, title.c_str(), true, EpdFontFamily::BOLD);
  }
}

// PC strip: three bars, shown while the agent's numbers are fresh.
void DeskActivity::drawPcStrip(const int x0, int y, const int width, const uint32_t nowUnix) const {
  (void)nowUnix;
  char buf[32];
  renderer.fillRect(x0, y, width, px(2), true);
  y += px(10);
  struct Item {
    const char* label;
    int pct;
    bool known;  // false: "–" and an empty bar
  };
  Item items[3] = {
      {"CPU", pc.cpuPct, true}, {"RAM", desk::percentOf(pc.ramUsedGb, pc.ramTotalGb), true}, {"", 0, true}};
  if (pc.claude.known) {
    items[2] = {"Claude 5h", pc.claude.sessionPct, pc.claude.sessionKnown};
  } else if (pc.diskCount > 0) {
    // A drive letter fits the column; a long mount path does not.
    static char diskLabel[16];
    if (strlen(pc.disks[0].name) <= 3) {
      snprintf(diskLabel, sizeof(diskLabel), tr(STR_DESK_DISK), pc.disks[0].name);
    } else {
      snprintf(diskLabel, sizeof(diskLabel), "%s", tr(STR_DESK_DISK_ANY));
    }
    items[2] = {diskLabel, desk::percentOf(pc.disks[0].usedGb, pc.disks[0].totalGb), true};
  }
  const int colWidth = width / 3;
  for (int i = 0; i < 3; ++i) {
    if (items[i].label[0] == '\0') continue;
    const int x = x0 + i * colWidth;
    if (items[i].known) {
      snprintf(buf, sizeof(buf), "%d%%", items[i].pct);
    } else {
      snprintf(buf, sizeof(buf), "%s", "–");
    }
    const int valueW = renderer.getTextWidth(UI_10_FONT_ID, buf, EpdFontFamily::BOLD);
    // The label gets what the value leaves: "Claude 5h" ran into "26%" on the X4 Pro, whose
    // screen is 480 pixels across (owner's report, 2026-11-25). It goes to the small font
    // first, then drops to "Claude", then is cut with "…".
    const int labelMax = colWidth - px(14) - valueW - px(8);
    const char* label = items[i].label;
    std::string fit;
    int labelFont = UI_10_FONT_ID;
    if (renderer.getTextWidth(labelFont, label) > labelMax) {
      labelFont = SMALL_FONT_ID;
      if (renderer.getTextWidth(labelFont, label) > labelMax) {
        if (i == 2 && pc.claude.known) label = "Claude";
        if (renderer.getTextWidth(labelFont, label) > labelMax) {
          fit = renderer.truncatedText(labelFont, label, labelMax);
          label = fit.c_str();
        }
      }
    }
    renderer.drawText(labelFont, x, y + (renderer.getLineHeight(UI_10_FONT_ID) - renderer.getLineHeight(labelFont)) / 2,
                      label);
    renderer.drawText(UI_10_FONT_ID, x + colWidth - px(14) - valueW, y, buf, true, EpdFontFamily::BOLD);
    drawBar(x, y + px(28), colWidth - px(14), px(12), items[i].known ? items[i].pct : 0);
  }
}

void DeskActivity::renderMain(const uint32_t nowUnix) {
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();

  char middle[64] = "";
  if (weather.valid && config.place.valid) {
    // The time of the last good forecast, said as such: a bare "Hà Nội · 15:00" next to a
    // 17:00 clock read as a wrong clock (owner's report, 2026-11-23).
    char hm[8];
    char updated[32];
    formatLocalHm(weather.fetchedAt, hm, sizeof(hm));
    snprintf(updated, sizeof(updated), tr(STR_DESK_UPDATED), hm);
    snprintf(middle, sizeof(middle), "%s · %s", config.place.name, updated);
  }
  drawStatusBar("Desk", middle);

  // The reading strip takes the reminder when it is shown; otherwise the reminder keeps the event line.
  const ReminderLine reminder = nextReminderLine();
  bool strip = SETTINGS.deskReadingStrip && (!readingTitle.empty() || reminder.shown);
  const bool pcShown = pcFresh(nowUnix);
  const int pcH = px(14) + px(52);
  // The bottom of the page's content: above the touch bar, or the battery saver's line.
  const int barTop = batteryMode ? h - kBottomSafe - renderer.getLineHeight(UI_10_FONT_ID)
                                 : h - kTouchBarBottom - kTouchBarH;
  // The X3/X4 portrait page has room for the strip or the PC strip, not both: the PC's numbers win (someone set up
  // the agent for them).
  if (strip && pcShown && !landscape() &&
      px(62) + clockBlockHeight() + px(254) + readingStripHeight(reminder) + px(14) + pcH > barTop) {
    strip = false;
  }
  const ReminderLine onLine = strip ? ReminderLine{} : reminder;
  const int stripH = strip ? readingStripHeight(reminder) : 0;

  if (landscape()) {
    // On its side (Metalio Plus auto-rotate): the clock block on the left, the weather card (and the PC strip) on
    // the right, both centred in the height; the reading strip across the bottom.
    const int top = px(56);
    const int contentBottom = barTop - px(10) - (strip ? stripH + px(12) : 0);
    const int gap = px(20);
    const int half = (w - 2 * kMargin - gap) / 2;
    colX = kMargin;
    colW = half;
    const int leftH = shown.valid ? clockBlockHeight() : renderer.getLineHeight(DESK_CLOCK_FONT_ID) + px(84);
    drawClockBlock(top + std::max(0, (contentBottom - top - leftH) / 2), onLine);
    const int cardH = px(240);
    const int rightH = cardH + (pcShown ? pcH : 0);
    int ry = top + std::max(0, (contentBottom - top - rightH) / 2);
    colX = kMargin + half + gap;
    drawWeatherCard(ry, cardH, nowUnix, colX, half);
    ry += cardH + px(14);
    if (pcShown) drawPcStrip(colX, ry, half, nowUnix);
    colX = colW = 0;
    if (strip) drawReadingStrip(kMargin, contentBottom + px(12), w - 2 * kMargin, reminder);
  } else {
    int y = px(62);
    if (gDeskScale > 100) {
      // A taller screen (the Metalio Plus): the clock's digits do not grow with px(), so the page's block - clock,
      // date lines, weather card, reading strip, PC strip - is centred between the status line and the touch bar
      // instead of leaving the bottom third empty.
      const int blockH = clockBlockHeight() + px(240) + (strip ? px(14) + stripH : 0) + (pcShown ? pcH : 0);
      y += std::max(0, (barTop - px(10) - y - blockH) / 2);
    }
    y = drawClockBlock(y, onLine);
    drawWeatherCard(y, px(240), nowUnix);
    y += px(240) + px(14);
    if (strip) {
      drawReadingStrip(kMargin, y, w - 2 * kMargin, reminder);
      y += stripH + px(14);
    }
    if (pcShown) drawPcStrip(kMargin, y, w - 2 * kMargin, nowUnix);
  }

  if (batteryMode) {
    // The front buttons cannot wake the light sleep: only the power button can.
    drawCentered(UI_10_FONT_ID, h - kBottomSafe - renderer.getLineHeight(UI_10_FONT_ID),
                 isNight(shown) ? tr(STR_DESK_NIGHT_SAVER) : tr(STR_DESK_BATTERY_SAVER));
    return;
  }
  drawPageHints(tr(STR_DESK_EXIT), tr(STR_DESK_REFRESH));
}

void DeskActivity::renderPc(const uint32_t nowUnix) {
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  char buf[96];
  char hm[8];
  drawStatusBar(tr(STR_DESK_PC), config.agent[0] != '\0' ? config.agent : tr(STR_DESK_PC_AUTO));

  if (!pc.valid || !pcFresh(nowUnix)) {
    int y = h / 2 - px(90);
    drawCentered(UI_12_FONT_ID, y, pcPolling ? tr(STR_DESK_PC_SEARCHING) : tr(STR_DESK_PC_NOT_FOUND), true,
                              EpdFontFamily::BOLD);
    y += px(44);
    drawCentered(UI_10_FONT_ID, y, tr(STR_DESK_PC_HINT1));
    y += px(30);
    drawCentered(UI_10_FONT_ID, y, tr(STR_DESK_PC_HINT2));
    y += px(44);
    if (pcAttempted && pcResult != deskweather::Result::Ok) {
      drawCentered(UI_10_FONT_ID, y, deskweather::resultText(pcResult));
      y += px(30);
    }
    if (pc.valid) {
      formatLocalHm(pc.receivedAt, hm, sizeof(hm));
      snprintf(buf, sizeof(buf), tr(STR_DESK_LAST_SEEN), hm);
      drawCentered(UI_10_FONT_ID, y, buf);
      y += px(30);
    }
    y += px(14);
    drawCentered(UI_10_FONT_ID, y, tr(STR_DESK_PC_ADDRESS_HINT), true, EpdFontFamily::BOLD);
  } else {
    // A tall screen (the Metalio Plus) shows as many disks as fit, up to the agent's four, gives the Claude rings the
    // main rings' band and a little more size, and centres the page's block between the status line and the bar. The
    // X3/X4 keep their layout (tall is false there).
    const bool tall = gDeskScale > 100;
    const int claudeGrow = tall && pc.claude.known ? px(12) : 0;
    const int cardBlockH = pc.claude.known ? px(236) + 2 * claudeGrow : px(64);
    const int fixedH = px(142) + px(122) + px(12) + px(40) + cardBlockH;  // host row to the end of the card
    const int barTop = renderer.getScreenHeight() - kTouchBarBottom - kTouchBarH - px(10);
    int maxDisks = pc.claude.known ? 2 : 3;
    if (tall) maxDisks = std::clamp((barTop - px(58) - fixedH) / px(54), maxDisks, desk::kMaxAgentDisks);
    const int shownDisks = std::min(pc.diskCount, maxDisks);
    const int offset = tall ? std::max(0, (barTop - px(58) - fixedH - shownDisks * px(54)) / 2) : 0;
    int y = px(58) + offset;
    renderer.drawText(UI_12_FONT_ID, kMargin, y, pc.host, true, EpdFontFamily::BOLD);
    formatLocalHm(pc.receivedAt, hm, sizeof(hm));
    snprintf(buf, sizeof(buf), tr(STR_DESK_UPDATED), hm);
    renderer.drawText(UI_10_FONT_ID, w - kMargin - renderer.getTextWidth(UI_10_FONT_ID, buf), y + px(6), buf);

    // CPU and RAM: two equal three-quarter rings, the percent in the middle, the name in the gap.
    const int r = px(96);
    const int cy = px(200) + offset;  // the rings' centre
    const int ramPct = desk::percentOf(pc.ramUsedGb, pc.ramTotalGb);
    char ramText[32];
    desk::formatSize(pc.ramUsedGb, pc.ramTotalGb, ramText, sizeof(ramText), decimalMark());
    const struct {
      const char* name;
      int pct;
      const char* detail;
    } dials[2] = {{"CPU", pc.cpuPct, ""}, {"RAM", ramPct, ramText}};
    const int digitsH = renderer.getLineHeight(DESK_DIGITS_FONT_ID);
    for (int i = 0; i < 2; ++i) {
      const int cx = w / 4 + i * w / 2;
      drawGauge(cx, cy, r, dials[i].pct, px(24));
      snprintf(buf, sizeof(buf), "%d%%", dials[i].pct);
      renderer.drawText(DESK_DIGITS_FONT_ID, cx - renderer.getTextWidth(DESK_DIGITS_FONT_ID, buf) / 2,
                        cy - digitsH / 2 - px(4), buf);
      renderer.drawText(UI_10_FONT_ID, cx - renderer.getTextWidth(UI_10_FONT_ID, dials[i].name, EpdFontFamily::BOLD) / 2,
                        cy + px(58), dials[i].name, true, EpdFontFamily::BOLD);
      if (dials[i].detail[0] != '\0') {
        renderer.drawText(UI_10_FONT_ID, cx - renderer.getTextWidth(UI_10_FONT_ID, dials[i].detail) / 2, cy + px(86),
                          dials[i].detail);
      }
    }
    y = cy + px(122);
    // Drives the page has no room for: "+N drives" at the divider's right end (the agent sends the fullest first).
    const int hiddenDisks = std::max(pc.diskTotal, pc.diskCount) - shownDisks;
    int lineEnd = w - kMargin;
    if (hiddenDisks > 0) {
      snprintf(buf, sizeof(buf), tr(STR_DESK_MORE_DISKS), hiddenDisks);
      const int moreW = renderer.getTextWidth(SMALL_FONT_ID, buf);
      lineEnd -= moreW + px(8);
      const auto bounds = renderer.getTextVerticalBounds(SMALL_FONT_ID, "Hx");
      renderer.drawText(SMALL_FONT_ID, w - kMargin - moreW, y - (bounds.top + bounds.bottom) / 2, buf);
    }
    renderer.drawLine(kMargin, y, lineEnd, y, 1, true);
    y += px(12);

    // Disks: thin bars (up to 3; 2 when the Claude card needs the room; on a tall screen what fits, see above).
    for (int i = 0; i < shownDisks; ++i) {
      char label[24];
      snprintf(label, sizeof(label), tr(STR_DESK_DISK), pc.disks[i].name);
      desk::formatSize(pc.disks[i].usedGb, pc.disks[i].totalGb, buf, sizeof(buf), decimalMark());
      renderer.drawText(UI_10_FONT_ID, kMargin, y, label);
      renderer.drawText(UI_10_FONT_ID, w - kMargin - renderer.getTextWidth(UI_10_FONT_ID, buf, EpdFontFamily::BOLD), y,
                        buf, true, EpdFontFamily::BOLD);
      drawBar(kMargin, y + px(28), w - 2 * kMargin, px(14), desk::percentOf(pc.disks[i].usedGb, pc.disks[i].totalGb));
      y += px(54);
    }

    // Network and uptime on one line.
    char down[24];
    char up[24];
    char uptime[32];
    char upFor[48];
    desk::formatRate(pc.netDownBps, down, sizeof(down), decimalMark());
    desk::formatRate(pc.netUpBps, up, sizeof(up), decimalMark());
    uptimeText(pc.uptimeSec, uptime, sizeof(uptime));
    snprintf(upFor, sizeof(upFor), tr(STR_DESK_UP_FOR), uptime);
    // "↓ 1 KB/s  ↑ 13 KB/s  ·  Up for 5 d": no UI font carries the arrows (they came out as missing-glyph boxes), so
    // they are drawn - a stem and a head the height of the text's x-height. The small font when the line is too wide.
    snprintf(buf, sizeof(buf), "  ·  %s", upFor);
    int font = UI_10_FONT_ID;
    const int gap = px(5);
    const int sep = px(16);
    auto lineWidth = [&](const int f) {
      const int aw = renderer.getLineHeight(f) * 3 / 5;
      return 2 * (aw + gap) + renderer.getTextWidth(f, down) + sep + renderer.getTextWidth(f, up) +
             renderer.getTextWidth(f, buf);
    };
    if (lineWidth(font) > w - 2 * kMargin) font = SMALL_FONT_ID;
    const int lh = renderer.getLineHeight(font);
    const int aw = lh * 3 / 5;
    int x = (w - lineWidth(font)) / 2;
    const auto arrow = [&](const int ax, const bool pointsDown) {
      const int top = y + lh / 5, bottom = y + lh * 4 / 5;
      const int cx = ax + aw / 2;
      const int head = aw / 2 + 1;
      renderer.fillRect(cx - px(1), pointsDown ? top : top + head, std::max(2, px(2)), bottom - top - head, true);
      const int tipY = pointsDown ? bottom : top;
      const int baseY = pointsDown ? bottom - head : top + head;
      const int xs[3] = {cx - head, cx + head, cx};
      const int ys[3] = {baseY, baseY, tipY};
      renderer.fillPolygon(xs, ys, 3, true);
    };
    arrow(x, true);
    x += aw + gap;
    renderer.drawText(font, x, y, down);
    x += renderer.getTextWidth(font, down) + sep;
    arrow(x, false);
    x += aw + gap;
    renderer.drawText(font, x, y, up);
    x += renderer.getTextWidth(font, up);
    renderer.drawText(font, x, y, buf);
    y += px(40);

    // Claude: two smaller three-quarter rings (5-hour session, week) with their reset times.
    const int cardW = w - 2 * kMargin;
    if (!pc.claude.known) {
      renderer.drawRoundedRect(kMargin, y, cardW, px(64), px(2), px(10), true);
      renderer.drawText(UI_12_FONT_ID, kMargin + px(14), y + px(14), "Claude", true, EpdFontFamily::BOLD);
      const std::string noSource =
          renderer.truncatedText(UI_10_FONT_ID, tr(STR_DESK_CLAUDE_NO_SOURCE), cardW - px(120) - px(14));
      renderer.drawText(UI_10_FONT_ID, kMargin + px(120), y + px(20), noSource.c_str());
    } else {
      const int qr = px(58) + claudeGrow;
      const int cardH = cardBlockH;
      renderer.drawRoundedRect(kMargin, y, cardW, cardH, px(2), px(10), true);
      renderer.drawText(UI_12_FONT_ID, kMargin + px(14), y + px(10), "Claude", true, EpdFontFamily::BOLD);
      if (pc.claude.savedAt != 0) {
        // When Claude Code last reported them: the numbers only move while a Claude Code session
        // runs on the PC, so an old time says they may be behind.
        formatLocalHm(pc.claude.savedAt, hm, sizeof(hm));
        char when[32];
        if (nowUnix > pc.claude.savedAt + 20 * 3600) {
          const int64_t localSec = static_cast<int64_t>(pc.claude.savedAt) + utcOffsetMinutes() * 60;
          const int wd = desk::weekdayOf(static_cast<int32_t>(2440588 + localSec / 86400));
          char dayHm[24];
          snprintf(dayHm, sizeof(dayHm), "%s %s", weekdayShortText(wd), hm);
          snprintf(when, sizeof(when), tr(STR_DESK_UPDATED), dayHm);
        } else {
          snprintf(when, sizeof(when), tr(STR_DESK_UPDATED), hm);
        }
        renderer.drawText(UI_10_FONT_ID, kMargin + cardW - px(14) - renderer.getTextWidth(UI_10_FONT_ID, when), y + px(16),
                          when);
      }
      const struct {
        const char* label;
        int pct;
        uint32_t reset;
        bool known;
      } q[2] = {{tr(STR_DESK_CLAUDE_SESSION), pc.claude.sessionPct, pc.claude.sessionReset, pc.claude.sessionKnown},
                {tr(STR_DESK_CLAUDE_WEEK), pc.claude.weekPct, pc.claude.weekReset, pc.claude.weekKnown}};
      const int qcy = y + px(110) + claudeGrow;
      for (int i = 0; i < 2; ++i) {
        const int cx = kMargin + cardW / 4 + i * cardW / 2;
        drawGauge(cx, qcy, qr, q[i].known ? q[i].pct : 0, tall ? px(24) : px(16));
        if (q[i].known) {
          snprintf(buf, sizeof(buf), "%d%%", q[i].pct);
        } else {
          snprintf(buf, sizeof(buf), "%s", "–");  // Claude Code has not reported this window
        }
        renderer.drawText(UI_12_FONT_ID, cx - renderer.getTextWidth(UI_12_FONT_ID, buf, EpdFontFamily::BOLD) / 2,
                          qcy - px(16), buf, true, EpdFontFamily::BOLD);
        renderer.drawText(UI_10_FONT_ID, cx - renderer.getTextWidth(UI_10_FONT_ID, q[i].label, EpdFontFamily::BOLD) / 2,
                          qcy + px(58) + claudeGrow, q[i].label, true, EpdFontFamily::BOLD);
        if (q[i].reset != 0) {
          formatLocalHm(q[i].reset, hm, sizeof(hm));
          char when[24];
          if (q[i].reset > nowUnix + 20 * 3600) {
            // The weekly reset is days away: its weekday too ("Thu 14:00").
            const int64_t localSec = static_cast<int64_t>(q[i].reset) + utcOffsetMinutes() * 60;
            const int wd = desk::weekdayOf(static_cast<int32_t>(2440588 + localSec / 86400));  // JDN of 1970-01-01
            snprintf(when, sizeof(when), "%s %s", weekdayShortText(wd), hm);
          } else {
            snprintf(when, sizeof(when), "%s", hm);
          }
          snprintf(buf, sizeof(buf), tr(STR_DESK_RESETS_AT), when);
          renderer.drawText(UI_10_FONT_ID, cx - renderer.getTextWidth(UI_10_FONT_ID, buf) / 2,
                            qcy + px(84) + claudeGrow, buf);
        }
      }
    }
  }

  drawPageHints(tr(STR_DESK_BACK), tr(STR_DESK_REFRESH));
}

void DeskActivity::renderPhoto(const uint32_t nowUnix) {
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  char line1[64];
  char line2[96];

  if (pcPhotos() && (photos.empty() || pcPhotoLoaded != photoIndex)) {
    // From the PC: none yet, still downloading, or the download failed.
    renderer.clearScreen();
    drawStatusBar(tr(STR_DESK_PHOTOS), "");
    const char* head = photos.empty() ? (pcAttempted && pcResult != deskweather::Result::Ok
                                             ? deskweather::resultText(pcResult)
                                             : (pc.valid ? tr(STR_DESK_PC_NO_PHOTOS) : tr(STR_DESK_PC_SEARCHING)))
                                      : (pcPhotoFailed ? tr(STR_DESK_PHOTO_ERROR) : tr(STR_DESK_PC_PHOTO_LOADING));
    drawCentered(UI_12_FONT_ID, h / 2 - px(40), head, true, EpdFontFamily::BOLD);
    if (photos.empty()) drawCenteredWrapped(UI_10_FONT_ID, h / 2 + px(4), tr(STR_DESK_PC_PHOTOS_HINT));
    drawPageHints(tr(STR_DESK_BACK), "");
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }

  if (photos.empty()) {
    renderer.clearScreen();
    drawStatusBar(tr(STR_DESK_PHOTOS), "");
    drawCentered(UI_12_FONT_ID, h / 2 - px(60), tr(STR_DESK_NO_PHOTOS), true, EpdFontFamily::BOLD);
    const std::string folder = photoFolder();
    if (!folder.empty()) {
      snprintf(line1, sizeof(line1), tr(STR_DESK_PHOTOS_FOLDER), folder.c_str());
      drawCentered(UI_10_FONT_ID, h / 2 - px(16), line1);
    }
    drawCenteredWrapped(UI_10_FONT_ID, h / 2 + px(14), tr(STR_DESK_PHOTOS_HINT), true, EpdFontFamily::BOLD);
    drawPageHints(tr(STR_DESK_BACK), "");
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }

  // The info strip, centred: the clock, then date, lunar date and temperature. The panel has no
  // partial refresh, so the clock is the time the photo was drawn: it moves on with each photo
  // (owner's choice, 2026-11-23: no whole-photo redraw every minute).
  const LocalTime t = readLocalTime();
  char clock[8] = "";
  line1[0] = '\0';
  if (t.valid) {
    snprintf(clock, sizeof(clock), "%02d:%02d", t.hour, t.minute);
    const int32_t jd = desk::julianDay(t.day, t.month, t.year);
    const int wd = desk::weekdayOf(jd);
    const desk::LunarDate lunar = desk::solarToLunar(t.day, t.month, t.year);
    snprintf(line1, sizeof(line1), tr(STR_DESK_DATE_LUNAR_SHORT), weekdayShortText(wd), t.day, t.month, lunar.day,
             lunar.month);
  }
  line2[0] = '\0';
  if (weather.valid && desk::weatherFresh(weather, nowUnix)) {
    snprintf(line2, sizeof(line2), line1[0] != '\0' ? "%s · %d°%s" : "%s%d°%s", line1,
             shownTemp(weather.tempC, SETTINGS.deskTempUnit == 1), SETTINGS.deskTempUnit == 1 ? "F" : "C");
  } else {
    snprintf(line2, sizeof(line2), "%s", line1);
  }
  // The photo is fitted above the strip (photo::render's reserveBottom), so the strip sits on
  // blank paper. The B/W pass draws it and keeps a 1-bit copy; the gray passes need it again on
  // panels with absolute gray planes (the X3: the planes alone make the final picture, so text
  // drawn on the B/W pass only came out as a blank white strip - owner's report, 2026-11-23).
  // On non-absolute planes (cleared to "no gray") the strip needs nothing there.
  const int stripX = kMargin;
  const int stripY = h - kPhotoStripH;
  const int stripW = w - 2 * kMargin;
  const int stripRowBytes = (stripW + 7) / 8;
  std::vector<uint8_t> stripMask;
  const auto overlay = [&](const bool gray) {
    if (!gray) {
      renderer.drawLine(stripX, stripY + px(4), stripX + stripW, stripY + px(4), px(2), true);
      // Laid out from the bottom, clear of the bezel (text ran off the bottom on the X3).
      int y = h - kBottomSafe - renderer.getLineHeight(UI_10_FONT_ID);
      drawCentered(UI_10_FONT_ID, y, line2);
      if (clock[0] != '\0') {
        y -= renderer.getLineHeight(DESK_DIGITS_FONT_ID);
        drawCentered(DESK_DIGITS_FONT_ID, y, clock);
      }
      stripMask.assign(static_cast<size_t>(stripRowBytes) * kPhotoStripH, 0);
      for (int y = 0; y < kPhotoStripH; ++y) {
        for (int x = 0; x < stripW; ++x) {
          if (renderer.isPixelBlack(stripX + x, stripY + y)) {
            stripMask[y * stripRowBytes + x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
          }
        }
      }
      return;
    }
    if (!renderer.grayPlanesAreAbsolute() || stripMask.empty()) return;
    for (int y = 0; y < kPhotoStripH; ++y) {
      for (int x = 0; x < stripW; ++x) {
        if (stripMask[y * stripRowBytes + x / 8] & (0x80 >> (x % 8))) renderer.drawPixel(stripX + x, stripY + y, true);
      }
    }
  };

  const std::string path = pcPhotos() ? std::string(kPcPhotoPath) : photoFolder() + "/" + photos[photoIndex];
  const bool crop = SETTINGS.slideshowScaleMode == CrossPointSettings::SLIDESHOW_CROP;
  if (photo::render(renderer, path, crop, overlay, kPhotoStripH + kPhotoStripGap) != photo::Result::Ok) {
    renderer.clearScreen();
    drawStatusBar(tr(STR_DESK_PHOTOS), "");
    drawCentered(UI_12_FONT_ID, h / 2 - px(30), tr(STR_DESK_PHOTO_ERROR), true, EpdFontFamily::BOLD);
    drawCentered(UI_10_FONT_ID, h / 2 + px(10), photos[photoIndex].c_str());
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }
}

void DeskActivity::renderPomodoro() {
  const int w = renderer.getScreenWidth();
  const uint32_t t = nowSec();
  char buf[96];
  drawStatusBar("Pomodoro", "");

  const bool idle = pomodoro.phase() == desk::Pomodoro::Phase::Idle;
  int y = px(66);
  drawCentered(UI_12_FONT_ID, y, phaseText(pomodoro.phase()), true, EpdFontFamily::BOLD);

  // A ring of one dot per minute of the phase; filled dots are the minutes left.
  const uint32_t minutes = pomodoro.remainingMinutes(t);
  shownPomodoroMinutes = minutes;
  const int total = static_cast<int>(pomodoro.phaseLengthSec() / 60);
  const int cx = w / 2;
  const int cy = px(300);
  const int radius = px(160);
  for (int i = 0; i < total; ++i) {
    const double a = -M_PI / 2 + 2 * M_PI * i / total;
    const int dx = cx + static_cast<int>(std::lround(radius * std::cos(a)));
    const int dy = cy + static_cast<int>(std::lround(radius * std::sin(a)));
    const int r = px(9);
    if (i < static_cast<int>(minutes)) {
      renderer.fillRoundedRect(dx - r, dy - r, 2 * r, 2 * r, r, Color::Black);
    } else {
      renderer.drawRoundedRect(dx - r, dy - r, 2 * r, 2 * r, px(2), r, true);
    }
  }
  snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(minutes));
  drawCentered(DESK_CLOCK_FONT_ID, cy - renderer.getLineHeight(DESK_CLOCK_FONT_ID) / 2 - px(14), buf);
  drawCentered(UI_10_FONT_ID, cy + px(58), pomodoro.paused() ? tr(STR_DESK_PAUSED) : tr(STR_DESK_MIN_LEFT));

  y = cy + radius + px(40);
  // Round dots: done rounds filled.
  snprintf(buf, sizeof(buf), tr(STR_DESK_ROUND), pomodoro.round(), pomodoro.rounds());
  const int labelW = renderer.getTextWidth(UI_12_FONT_ID, buf);
  const int dotsW = pomodoro.rounds() * px(24);
  int x = (w - (labelW + px(16) + dotsW)) / 2;
  renderer.drawText(UI_12_FONT_ID, x, y, buf);
  x += labelW + px(16);
  for (int i = 0; i < pomodoro.rounds(); ++i) {
    const bool done = i < pomodoro.round() - 1 || (i == pomodoro.round() - 1 &&
                                                   pomodoro.phase() != desk::Pomodoro::Phase::Focus && !idle);
    if (done) {
      renderer.fillRoundedRect(x + i * px(24), y + px(6), px(16), px(16), px(8), Color::Black);
    } else {
      renderer.drawRoundedRect(x + i * px(24), y + px(6), px(16), px(16), px(2), px(8), true);
    }
  }
  y += px(44);

  if (idle) {
    drawCentered(UI_10_FONT_ID, y, tr(STR_DESK_POMO_HINT));
  } else if (shown.valid && !pomodoro.paused()) {
    const int endMin = (shown.hour * 60 + shown.minute + static_cast<int>(minutes)) % 1440;
    snprintf(buf, sizeof(buf), tr(STR_DESK_ENDS_AT), endMin / 60, endMin % 60);
    drawCentered(UI_10_FONT_ID, y, buf);
  }
  y += px(40);
  renderer.drawLine(kMargin, y, w - kMargin, y, 1, true);
  y += px(12);
  snprintf(buf, sizeof(buf), tr(STR_DESK_POMO_TODAY), pomodoro.focusRoundsToday(),
           static_cast<unsigned long>(pomodoro.focusMinutesToday()));
  drawCentered(UI_10_FONT_ID, y, buf);

  const char* selectLabel = idle ? tr(STR_DESK_START) : (pomodoro.paused() ? tr(STR_DESK_RESUME) : tr(STR_DESK_PAUSE));
  if (idle) {
    drawPageHints(tr(STR_DESK_BACK), selectLabel);
  } else {
    drawHints(tr(STR_DESK_BACK), selectLabel, tr(STR_DESK_SKIP), tr(STR_DESK_RESET));
  }
}

// Month calendar: Monday-first grid, each day with its lunar day ("1/11" on a lunar month's
// first day; the lunar 1st and 15th in bold), today inverted; under it today's lunar date, its
// stem-branch (can chi) names and the auspicious hours (giờ hoàng đạo). Front buttons: previous / next month; Select: back to this month; side
// keys: other pages.
void DeskActivity::renderCalendar() {
  const int w = renderer.getScreenWidth();
  char buf[128];
  const LocalTime t = shown.valid ? shown : readLocalTime();
  const int baseYear = t.valid ? t.year : 2026;
  const int baseMonth = t.valid ? t.month : 1;
  const int index = baseYear * 12 + (baseMonth - 1) + calendarOffset;
  const int year = index / 12;
  const int month = index % 12 + 1;
  snprintf(buf, sizeof(buf), tr(STR_DESK_MONTH_YEAR), month, year);
  drawStatusBar(tr(STR_DESK_CALENDAR), buf);

  const int32_t jd1 = desk::julianDay(1, month, year);
  const int days = desk::julianDay(1, month == 12 ? 1 : month + 1, month == 12 ? year + 1 : year) - jd1;
  const int offset = (desk::weekdayOf(jd1) + 6) % 7;  // Monday first
  const int rows = (offset + days + 6) / 7;
  const int gridX = px(12);
  const int cellW = (w - 2 * gridX) / 7;
  const int cellH = rows == 6 ? px(62) : px(70);
  int y = px(58);
  for (int c = 0; c < 7; ++c) {
    const char* name = weekdayShortText((c + 1) % 7);
    renderer.drawText(UI_10_FONT_ID,
                      gridX + c * cellW + (cellW - renderer.getTextWidth(UI_10_FONT_ID, name, EpdFontFamily::BOLD)) / 2,
                      y, name, true, EpdFontFamily::BOLD);
  }
  y += px(30);
  renderer.drawLine(gridX, y, w - gridX, y, px(2), true);
  y += px(4);
  for (int d = 1; d <= days; ++d) {
    const int cell = offset + d - 1;
    const int x0 = gridX + (cell % 7) * cellW;
    const int y0 = y + (cell / 7) * cellH;
    const desk::LunarDate ld = desk::solarToLunar(d, month, year);
    const bool today = t.valid && t.year == year && t.month == month && t.day == d;
    if (today) renderer.fillRoundedRect(x0 + px(3), y0 + px(2), cellW - px(6), cellH - px(6), px(8), Color::Black);
    snprintf(buf, sizeof(buf), "%d", d);
    renderer.drawText(UI_12_FONT_ID, x0 + (cellW - renderer.getTextWidth(UI_12_FONT_ID, buf, EpdFontFamily::BOLD)) / 2,
                      y0 + px(6), buf, !today, EpdFontFamily::BOLD);
    if (ld.day == 1) {
      snprintf(buf, sizeof(buf), "%d/%d", ld.day, ld.month);
    } else {
      snprintf(buf, sizeof(buf), "%d", ld.day);
    }
    const auto style = (ld.day == 1 || ld.day == 15) ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    renderer.drawText(UI_10_FONT_ID, x0 + (cellW - renderer.getTextWidth(UI_10_FONT_ID, buf, style)) / 2, y0 + px(34),
                      buf, !today, style);
  }
  for (int r = 1; r < rows; ++r) renderer.drawLine(gridX, y + r * cellH - 2, w - gridX, y + r * cellH - 2, 1, true);
  y += rows * cellH + px(6);
  renderer.drawLine(gridX, y, w - gridX, y, px(2), true);
  y += px(12);

  if (calendarOffset == 0 && t.valid) {
    const int32_t jd = desk::julianDay(t.day, t.month, t.year);
    const desk::LunarDate lunar = desk::solarToLunar(t.day, t.month, t.year);
    snprintf(buf, sizeof(buf), tr(STR_DESK_DATE_LUNAR_SHORT), weekdayText(desk::weekdayOf(jd)), t.day, t.month,
             lunar.day, lunar.month);
    drawCentered(UI_12_FONT_ID, y, buf, true, EpdFontFamily::BOLD);
    y += px(36);
    char dayName[32];
    char monthName[32];
    char yearName[32];
    desk::canChiOfDay(jd, dayName, sizeof(dayName));
    desk::canChiOfMonth(lunar, monthName, sizeof(monthName));
    desk::canChiOfYear(lunar.year, yearName, sizeof(yearName));
    snprintf(buf, sizeof(buf), tr(STR_DESK_CANCHI_FULL), dayName, monthName, yearName);
    drawCentered(UI_10_FONT_ID, y, buf);
    y += px(34);
    // Auspicious hours, three a line: "Dần 3-5 · Mão 5-7 · Tỵ 9-11".
    drawCentered(UI_10_FONT_ID, y, tr(STR_DESK_GOOD_HOURS), true, EpdFontFamily::BOLD);
    y += px(28);
    const uint16_t bits = desk::auspiciousHours(jd);
    char line[96] = "";
    int inLine = 0;
    for (int i = 0; i < 12; ++i) {
      if (!(bits & (1u << i))) continue;
      char item[32];
      snprintf(item, sizeof(item), "%s%s %d-%d", inLine ? " · " : "", desk::branchName(i), (i * 2 + 23) % 24,
               (i * 2 + 1) % 24);
      strncat(line, item, sizeof(line) - strlen(line) - 1);
      if (++inLine == 3) {
        drawCentered(UI_10_FONT_ID, y, line);
        y += px(28);
        line[0] = '\0';
        inLine = 0;
      }
    }
    if (inLine) drawCentered(UI_10_FONT_ID, y, line);
  } else {
    const desk::LunarDate first = desk::solarToLunar(1, month, year);
    const desk::LunarDate last = desk::solarToLunar(days, month, year);
    char yearName[32];
    desk::canChiOfYear(last.year, yearName, sizeof(yearName));
    snprintf(buf, sizeof(buf), tr(STR_DESK_CAL_LUNAR_SPAN), first.day, first.month, last.day, last.month, yearName);
    drawCentered(UI_10_FONT_ID, y, buf);
    y += px(34);
  }
  if (mappedInput.hasTouch()) {
    drawCentered(UI_10_FONT_ID,
                              renderer.getScreenHeight() - kTouchBarBottom - kTouchBarH - px(8) -
                                  renderer.getLineHeight(UI_10_FONT_ID),
                              tr(STR_DESK_CAL_HINT_TOUCH));
  } else {
    // Just above the key-hint bar, whose height comes from the theme (the X3's is taller than px(40)).
    drawCentered(UI_10_FONT_ID,
                 renderer.getScreenHeight() - UITheme::getButtonHintsReserve(renderer) - px(8) -
                     renderer.getLineHeight(UI_10_FONT_ID),
                 tr(STR_DESK_CAL_HINT));
  }
  drawHints(tr(STR_DESK_BACK), tr(STR_DESK_TODAY), tr(STR_DESK_PREV_MONTH), tr(STR_DESK_NEXT_MONTH));
}

// Today and the days ahead: events with their time, open tasks with a box.
void DeskActivity::renderAgenda() {
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  char buf[96] = "";
  if (shown.valid) snprintf(buf, sizeof(buf), "%02d:%02d", shown.hour, shown.minute);
  drawStatusBar(tr(STR_DESK_AGENDA), buf);
  drawPageHints(tr(STR_DESK_BACK), tr(STR_DESK_REFRESH));
  if (!shown.valid) {
    drawCentered(UI_12_FONT_ID, h / 2 - px(40), tr(STR_DESK_NO_CLOCK), true, EpdFontFamily::BOLD);
    drawCentered(UI_10_FONT_ID, h / 2, tr(STR_DESK_NO_CLOCK_HINT));
    return;
  }

  using Kind = desk::AgendaRow::Kind;
  const int font = UI_10_FONT_ID;
  const int lineH = renderer.getLineHeight(font);
  const int rowH = lineH + px(12);
  const int top = px(56);
  const int bottom = (mappedInput.hasTouch() ? h - kTouchBarBottom - kTouchBarH
                                             : h - UITheme::getButtonHintsReserve(renderer)) -
                     px(8);
  int maxRows = std::max(4, (bottom - top) / rowH);
  const int64_t now = minuteOf(shown);
  const int32_t today = static_cast<int32_t>(now / 1440);
  // An address that never loaded, or not for over a day, is said so in the last row.
  if (agenda.webAddress != 0) {
    const int64_t loadedAt = static_cast<int64_t>(agenda.webAt) / 60 + utcOffsetMinutes();
    buf[0] = '\0';
    if (agenda.webAt == 0) {
      snprintf(buf, sizeof(buf), "%s", tr(STR_DESK_AGENDA_NOT_LOADED));
    } else if (now - loadedAt > 24 * 60) {
      int year = 0, month = 0, day = 0;
      desk::gregorianFromJulianDay(static_cast<int32_t>(loadedAt / 1440) + 2440588, day, month, year);
      snprintf(buf, sizeof(buf), tr(STR_DESK_AGENDA_OLD), day, month);
    }
    if (buf[0] != '\0') {
      --maxRows;
      drawCentered(font, bottom - lineH, buf);
    }
  }
  auto rows = desk::agendaRows(agenda, now, maxRows);
  const bool freeToday = rows.size() < 2 || rows[1].kind == Kind::Day || rows[1].kind == Kind::NoDay;
  if (freeToday) rows = desk::agendaRows(agenda, now, maxRows - 1);

  const int left = kMargin;
  const int right = w - kMargin;
  const int timeW = std::max(renderer.getTextWidth(font, "00:00", EpdFontFamily::BOLD),
                             renderer.getTextWidth(font, tr(STR_DESK_AGENDA_ALL_DAY)));
  const int textX = left + px(6) + timeW + px(14);
  int y = top;
  const auto text = [&](const int x, const char* s, const int maxW, const EpdFontFamily::Style style) {
    renderer.drawText(font, x, y + (rowH - lineH) / 2, renderer.truncatedText(font, s, maxW, style).c_str(), true,
                      style);
  };
  for (const desk::AgendaRow& row : rows) {
    int year = 0, month = 0, day = 0;
    if (row.kind == Kind::Day || row.kind == Kind::NoDay) {
      if (row.kind == Kind::NoDay) {
        snprintf(buf, sizeof(buf), "%s", tr(STR_DESK_AGENDA_NO_DAY));
      } else {
        const int32_t jd = row.day + 2440588;
        desk::gregorianFromJulianDay(jd, day, month, year);
        const char* name = row.day == today       ? tr(STR_DESK_TODAY)
                           : row.day == today + 1 ? tr(STR_DESK_TOMORROW)
                                                  : weekdayText(desk::weekdayOf(jd));
        snprintf(buf, sizeof(buf), "%s, %d/%d", name, day, month);
      }
      text(left, buf, right - left, EpdFontFamily::BOLD);
      renderer.fillRect(left, y + rowH - px(4), right - left, std::max(1, px(1)), true);
    } else if (row.kind == Kind::Event) {
      const desk::AgendaEvent& e = *row.event;
      const bool running = !e.allDay && e.start <= now;
      if (e.allDay) {
        snprintf(buf, sizeof(buf), "%s", tr(STR_DESK_AGENDA_ALL_DAY));
      } else if (e.start / 1440 < row.day) {
        snprintf(buf, sizeof(buf), "%s", tr(STR_DESK_AGENDA_NOW));  // since another day
      } else {
        const int minute = static_cast<int>(e.start % 1440);
        snprintf(buf, sizeof(buf), "%02d:%02d", minute / 60, minute % 60);
      }
      const auto style = running ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
      text(left + px(6), buf, timeW, style);
      text(textX, e.title.empty() ? tr(STR_DESK_CALENDAR) : e.title.c_str(), right - textX, style);
    } else if (row.kind == Kind::Task) {
      const desk::AgendaTask& t = *row.task;
      const int box = px(16);
      renderer.drawRect(textX - px(14) - box, y + (rowH - box) / 2, box, box, std::max(1, px(2)), true);
      int textRight = right;
      if (t.due >= 0 && t.due < today) {
        desk::gregorianFromJulianDay(t.due + 2440588, day, month, year);
        snprintf(buf, sizeof(buf), "%s %d/%d", tr(STR_DESK_AGENDA_LATE), day, month);
        const int lateW = renderer.getTextWidth(font, buf);
        text(right - lateW, buf, lateW, EpdFontFamily::REGULAR);
        textRight = right - lateW - px(12);
      }
      text(textX, t.text.c_str(), textRight - textX, EpdFontFamily::REGULAR);
    } else {
      snprintf(buf, sizeof(buf), tr(STR_DESK_AGENDA_MORE), row.count);
      text(textX, buf, right - textX, EpdFontFamily::REGULAR);
    }
    y += rowH;
    if (freeToday && &row == &rows.front()) {
      text(textX, tr(STR_DESK_AGENDA_FREE), right - textX, EpdFontFamily::REGULAR);
      y += rowH;
    }
  }
}

void DeskActivity::render(RenderLock&&) { drawPage(); }

void DeskActivity::drawPage() {
  uint32_t nowUnix = 0;
  readUtcUnix(nowUnix);
  // Only the main page turns with the device; the others are laid out for portrait.
  const auto want = ReaderUtils::toRendererOrientation(page == Page::Main ? deskOrientation
                                                                           : CrossPointOrientation::PORTRAIT);
  if (renderer.getOrientation() != want) {
    renderer.setOrientation(want);
    forceHalfRefresh = true;
  }
  touchBarMask = 0;  // drawHints sets the buttons this screen shows
  if (page == Page::Photo) {
    forceHalfRefresh = false;
    minutesSinceFull = 0;
    renderPhoto(nowUnix);  // pushes to the panel itself
    return;
  }
  renderer.clearScreen();
  if (page == Page::Pc) {
    renderPc(nowUnix);
  } else if (page == Page::Calendar) {
    renderCalendar();
  } else if (page == Page::Agenda) {
    renderAgenda();
  } else if (page == Page::Pomodoro) {
    renderPomodoro();
  } else {
    renderMain(nowUnix);
  }
  const bool half = forceHalfRefresh;
  forceHalfRefresh = false;
  if (half) minutesSinceFull = 0;
  panel_trials::changedAreaOnly(true);
  renderer.displayBuffer(half ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}

#endif  // CROSSINK_DESK
