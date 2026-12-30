#include "AutoSync.h"

#include <Arduino.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <KOReaderCredentialStore.h>
#include <KOReaderSyncClient.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstring>

#include "AutoSyncDecision.h"
#include "BluetoothInput.h"
#include "BookSyncFile.h"
#include "BookmarkSync.h"
#include "GfxRenderer.h"
#include "SdCardFontSystem.h"
#include "SyncParked.h"
#include "SyncPending.h"
#include "WifiControl.h"
#include "WifiCredentialStore.h"
#include "network/BookmarksUpload.h"
#include "network/ReadingSyncUpload.h"
#include "network/WifiUtils.h"

extern GfxRenderer renderer;

namespace autosync {
namespace {
constexpr const char* TAG = "AUTOSYNC";

#if defined(CONFIG_IDF_TARGET_ESP32C3) || defined(SIMULATOR_DEVICE_X3)
constexpr bool BACKGROUND = false;
#else
constexpr bool BACKGROUND = true;
#endif

constexpr uint32_t SETTLE_MS = 1500;  // after the page or Home was drawn
constexpr uint32_t WIFI_MS = 10000;
constexpr uint32_t REQUEST_MS = 6000;
constexpr uint32_t BACKGROUND_MS = 25000;
constexpr uint32_t SLEEP_MS = 30000;
constexpr uint32_t STOP_WAIT_MS = 8000;  // a connection being made cannot be broken off before REQUEST_MS
constexpr uint8_t MIN_BATTERY = 20;
constexpr uint32_t MIN_INTERNAL_HEAP = 80 * 1024;  // the task's stack and a TLS connection beside an open book

enum class Kind : uint8_t { None, Open, Close };
enum class Outcome : uint8_t { Failed, Done };

// Handed to the task, handed back when `finished` is set; only one side touches it at a time.
struct Job {
  Kind kind = Kind::None;
  std::string path;
  std::string document;
  AutoSyncDecision::Input input;
  uint32_t visit = 0;  // of this path; a later opening or closing makes the result old
  Outcome outcome = Outcome::Failed;
  AutoSyncDecision::Action action = AutoSyncDecision::Action::Nothing;
  KOReaderProgress remote;
};
Job job;
std::atomic<bool> working{false};
std::atomic<bool> finished{false};
std::atomic<bool> cancelFlag{false};
std::atomic<bool> radioTaken{false};  // somebody else uses Wi-Fi now: leave it on
std::atomic<uint32_t> startedAt{0};
std::atomic<uint32_t> limitMs{0};

// Main task only.
Kind waiting = Kind::None;
std::string waitingPath;
float waitingPercent = 0;
uint32_t waitingSince = 0;
uint32_t visit = 0;
std::string lastClosed;
std::string offerPath;
std::unique_ptr<KeptPosition::Offer> offer;
bool sleepAbort = false;
bool powerReleased = false;

bool cancelled() { return cancelFlag.load() || millis() - startedAt.load() > limitMs.load(); }

struct Limits {
  explicit Limits(const uint32_t total) {
    cancelFlag = false;
    startedAt = millis();
    limitMs = total;
    KOReaderSyncClient::limits = {REQUEST_MS, &cancelled};
  }
  ~Limits() { KOReaderSyncClient::limits = {}; }
};

// Joins a saved network unless one is joined already; brought down again only when this brought it up.
class Radio {
  bool started = false;

 public:
  bool up() {
#ifdef SIMULATOR
    return true;  // the computer's network
#else
    if (hasActiveStationWifiConnection()) return true;
    started = true;
    if (!wifictl::beginSavedNetwork()) return false;
    const uint32_t from = millis();
    while (!hasActiveStationWifiConnection()) {
      if (cancelled() || millis() - from > WIFI_MS) {
        LOG_INF(TAG, "No Wi-Fi; trying again next time");
        return false;
      }
      delay(50);
    }
    return true;
#endif
  }
  ~Radio() {
#ifndef SIMULATOR
    if (!started || radioTaken.load() || wifictl::stayConnected()) return;
    WiFi.disconnect(true);
    delay(30);
    WiFi.mode(WIFI_OFF);
#endif
  }
};

// Everything that must hold before the radio is touched.
bool mayStart() {
  if (!KOREADER_STORE.hasCredentials() || !wifictl::allowed() || WIFI_STORE.getCredentialCount() == 0) return false;
  const uint16_t battery = powerManager.getBatteryPercentage();
  // 0: the gauge did not answer (a battery that empty does not run the reader).
  if (battery != 0 && battery < MIN_BATTERY) {
    LOG_INF(TAG, "Battery at %u%%: no sync", battery);
    return false;
  }
  return true;
}

// Fetches the server's position and decides. False when the server could not be asked.
bool compare(Job& work) {
  const auto result = KOReaderSyncClient::getProgress(work.document, work.remote);
  if (result != KOReaderSyncClient::OK && result != KOReaderSyncClient::NOT_FOUND) {
    LOG_INF(TAG, "Position not read: %s", KOReaderSyncClient::errorString(result).c_str());
    return false;
  }
  work.input.hasRemote = result == KOReaderSyncClient::OK;
  work.input.remote = work.remote.percentage;
  work.action = AutoSyncDecision::decide(work.input);
  LOG_INF(TAG, "local=%.4f%s remote=%.4f seen=%.4f -> %d", work.input.local, work.input.localChanged ? "*" : "",
          work.input.hasRemote ? work.input.remote : -1.0f, work.input.hasSeen ? work.input.seen : -1.0f,
          static_cast<int>(work.action));
  return true;
}

// Compares and, when this reader is ahead, sends its position.
void syncPosition(Job& work, const KOReaderProgress& local) {
  work.input.local = local.percentage;
  if (!compare(work)) return;
  if (work.action == AutoSyncDecision::Action::Upload) {
    const auto sent = KOReaderSyncClient::updateProgress(local);
    if (sent != KOReaderSyncClient::OK) {
      LOG_INF(TAG, "Position not sent: %s", KOReaderSyncClient::errorString(sent).c_str());
      return;
    }
  }
  work.outcome = Outcome::Done;
}

void readSeen(Job& work) {
  BookSyncFile record;
  if (!BookSyncFile::read(BookSyncFile::cachePathFor(work.path), record)) return;
  work.input.hasSeen = record.hasSeen;
  work.input.seen = record.seenPercentage;
}

KOReaderProgressChange changeFrom(const Job& work) {
  KOReaderProgressChange change;
  change.document = work.document;
  change.percentage = work.remote.percentage;
  change.progress = work.remote.progress;
  change.position = work.remote.position;
  change.device = work.remote.device;
  change.timestamp = work.remote.timestamp;
  return change;
}

// Main task: writes down what a finished sync settled. `current`: the book was not opened or closed again meanwhile.
void settle(Job& work, const bool current) {
  if (work.outcome != Outcome::Done) return;
  using Action = AutoSyncDecision::Action;
  switch (work.action) {
    case Action::Upload:
      if (work.kind != Kind::Close) break;  // opening only looks
      BookSyncFile::rememberRemote(work.path, work.input.local);
      SyncParked::remove(work.document);
      if (current) SyncPending::clear(work.path, SyncPending::PROGRESS_BIT);
      break;
    case Action::InSync:
      BookSyncFile::rememberRemote(work.path, work.input.remote);
      SyncParked::remove(work.document);
      if (work.kind == Kind::Close && current) SyncPending::clear(work.path, SyncPending::PROGRESS_BIT);
      break;
    case Action::Nothing:
      if (work.input.hasRemote && !work.input.localChanged)
        BookSyncFile::rememberRemote(work.path, work.input.remote);
      break;
    case Action::Offer:
    case Action::BothMoved:
      if (!SyncParked::park(changeFrom(work))) LOG_ERR(TAG, "Cannot keep the server's position");
      if (work.kind != Kind::Open || !current) break;
      offer = makeUniqueNoThrow<KeptPosition::Offer>();
      if (!offer) break;  // kept: asked at the next opening
      offer->document = work.document;
      offer->bothMoved = work.action == Action::BothMoved;
      if (!SyncParked::find(work.document, offer->entry)) offer.reset();
      offerPath = work.path;
      break;
  }
}

void run() {
  const Limits limits(BACKGROUND_MS);
  KOReaderProgress local;
  // The place in the text needs the EPUB and heap: before the radio.
  if (job.kind == Kind::Close && !ReadingSyncUpload::prepareProgress(job.path, local)) return;
  if (cancelled()) return;
  Radio radio;
  if (!radio.up()) return;
  if (job.kind == Kind::Close) {
    syncPosition(job, local);
  } else if (compare(job)) {
    job.outcome = Outcome::Done;
  }
}

void taskMain(void*) {
  run();
  LOG_DBG(TAG, "Stack left %u", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  finished = true;
  working = false;
  vTaskDelete(nullptr);
}

void start(const Kind kind) {
  Job next;
  next.kind = kind;
  next.path = waitingPath;
  next.visit = visit;
  next.input.localChanged = (SyncPending::bitsFor(next.path) & SyncPending::PROGRESS_BIT) != 0;
  next.input.local = waitingPercent;
  if (kind == Kind::Close && !next.input.localChanged) return;  // nothing new to send
  if (!mayStart() || bt::running()) return;
  next.document = BookSyncFile::documentId(next.path);
  if (next.document.empty()) return;
  readSeen(next);
  if (kind == Kind::Open) next.input.tolerance = 0.01f;
#ifndef SIMULATOR
  const size_t internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (internal < MIN_INTERNAL_HEAP) {
    LOG_INF(TAG, "Only %u bytes of internal RAM: no sync", static_cast<unsigned>(internal));
    return;
  }
  constexpr uint32_t STACK = 16 * 1024;
#else
  constexpr uint32_t STACK = 256 * 1024;
#endif
  job = std::move(next);
  finished = false;
  radioTaken = false;
  working = true;
  // Below the main loop's work; the stack is internal RAM because Wi-Fi may write its settings to flash.
  if (xTaskCreate(&taskMain, "AutoSync", STACK, nullptr, 1, nullptr) != pdPASS) {
    LOG_ERR(TAG, "Cannot start the sync task");
    working = false;
  }
}

bool sleepCancelled() {
  if (sleepAbort || cancelled()) return true;
  gpio.update();
  const bool pressed = gpio.isPressed(HalGPIO::BTN_POWER);
  // The press that put the reader to sleep may still be down.
  if (!pressed) powerReleased = true;
  if (pressed && powerReleased) {
    LOG_INF(TAG, "Power pressed: sync given up");
    sleepAbort = true;
  }
  return sleepAbort;
}
}  // namespace

bool backgroundSupported() { return BACKGROUND; }
bool running() { return working.load(); }

void bookOpened(const std::string& path, const float percent) {
  ++visit;
  offer.reset();
  waiting = Kind::None;
  if (working.load()) cancelFlag = true;  // the book that just closed, still being sent: it stays marked
  if (!BACKGROUND || !KOREADER_STORE.getSyncOnOpenClose()) return;
  waiting = Kind::Open;
  waitingPath = path;
  waitingPercent = percent;
  waitingSince = millis();
}

void bookClosed(const std::string& path) {
  ++visit;
  lastClosed = path;
  offer.reset();
  waiting = Kind::None;
  if (working.load()) cancelFlag = true;
  if (!BACKGROUND || !KOREADER_STORE.getSyncOnOpenClose()) return;
  waiting = Kind::Close;
  waitingPath = path;
  waitingSince = millis();
}

std::unique_ptr<KeptPosition::Offer> takeOffer(const std::string& path) {
  if (!offer || offerPath != path) return nullptr;
  return std::move(offer);
}

void tick(const bool idle) {
  if (working.load()) return;
  if (finished.exchange(false)) {
    settle(job, job.visit == visit);
    job = Job{};
  }
  if (waiting == Kind::None || !idle || millis() - waitingSince < SETTLE_MS) return;
  const Kind kind = waiting;
  waiting = Kind::None;
  start(kind);
}

void stop() {
  if (!working.load()) return;
  cancelFlag = true;
  const uint32_t from = millis();
  while (working.load() && millis() - from < STOP_WAIT_MS) delay(10);
  if (working.load()) {
    radioTaken = true;
    LOG_ERR(TAG, "The sync did not stop in time");
  }
}

bool usesWifi(const char* name) {
  if (!name) return false;
  for (const char* online :
       {"KOReaderSync", "KOReaderSettings", "KOReaderAuth", "StatsUpload", "WifiSelection", "ClockSync", "OtaUpdate",
        "FontDownload", "QuoteDownload", "LanguageBundleDownload", "ContentDownload", "AssetDownload",
        "PluginHubInstall", "PluginCatalog", "HyphenationManager", "ReleaseNotes", "App Store", "CalibreConnect", "NearbyStatsSync",
        "NearbyBookPositionSync", "OpdsBookBrowser", "CrossPointWebServer", "Desk", "DeskProbe", "AiSettings",
        "AiAssistant", "AiAnswer", "AiKeyPage", "Welcome"}) {
    if (strcmp(name, online) == 0) return true;
  }
  return false;
}

void beforeScreen(const char* name) {
  if (!usesWifi(name)) return;
  waiting = Kind::None;
  stop();
}

void syncBeforeSleep() {
  stop();
  if (working.load()) return;
  radioTaken = false;
  tick(false);  // what the background sync settled
  waiting = Kind::None;
  const std::string path = std::move(lastClosed);
  lastClosed.clear();
  if (path.empty() || !KOREADER_STORE.getSyncOnSleep() || !mayStart()) return;

  const uint8_t dirty = SyncPending::bitsFor(path);
  Job work;
  work.kind = Kind::Close;
  work.path = path;
  work.document = BookSyncFile::documentId(path);
  if (work.document.empty()) return;

  // The EPUB work first: it needs the heap that TLS takes later.
  size_t bookmarksToSend = 0;
  const bool bookmarks =
      KOREADER_STORE.getSyncBookmarks() && BookmarkSync::prepare(path, work.document, &bookmarksToSend);
  if (!dirty && bookmarksToSend == 0) return;  // nothing changed: the radio stays off
  sleepAbort = false;
  powerReleased = false;
  const Limits limits(SLEEP_MS);
  KOReaderSyncClient::limits.cancelled = &sleepCancelled;
  work.input.localChanged = (dirty & SyncPending::PROGRESS_BIT) != 0;
  readSeen(work);
  KOReaderProgress local;
  const bool position = work.input.localChanged && ReadingSyncUpload::prepareProgress(path, local);
  if (sleepCancelled()) return;

  LOG_INF(TAG, "Sync before sleep: bits=%u bookmarks=%u", dirty, static_cast<unsigned>(bookmarksToSend));
  sdFontSystem.releaseForNetwork(renderer);
  {
    Radio radio;
    if (!radio.up()) return;
    WiFi.setSleep(false);
    if (position) syncPosition(work, local);
    local = KOReaderProgress{};
    settle(work, true);
    // A server that did not answer the first request, or refused the account, is not asked three more times.
    const int code = KOReaderSyncClient::lastHttpCode;
    const bool reachable = !position || work.outcome == Outcome::Done || (code > 0 && code != 401 && code != 403);
    const auto cancel = [](void*) { return sleepCancelled(); };
    if (reachable && bookmarks && !sleepCancelled()) {
      const auto result = BookmarksUpload::sync(path, work.document, cancel);
      LOG_INF(TAG, "Bookmarks: %s", StatsUploadClient::resultString(result));
    }
    uint8_t settled = 0;
    bool globalSettled = true;
    if (reachable && KOREADER_STORE.getSyncStats() && (dirty & SyncPending::STATS_BIT) && !sleepCancelled())
      globalSettled = StatsUploadClient::settled(ReadingSyncUpload::globalStats());
    if (reachable && (dirty & (SyncPending::STATS_BIT | SyncPending::CLIPPINGS_BIT)) && !sleepCancelled()) {
      const auto extras = ReadingSyncUpload::extras(path, work.document, cancel);
      if (KOREADER_STORE.getSyncStats() && globalSettled && StatsUploadClient::settled(extras.stats))
        settled |= SyncPending::STATS_BIT;
      if (KOREADER_STORE.getSyncClippings() && StatsUploadClient::settled(extras.clippings))
        settled |= SyncPending::CLIPPINGS_BIT;
    }
    settled &= dirty;
    if (settled) SyncPending::clear(path, settled);
  }
  LOG_INF(TAG, "Sync before sleep took %lu ms", static_cast<unsigned long>(millis() - startedAt.load()));
}
}  // namespace autosync
