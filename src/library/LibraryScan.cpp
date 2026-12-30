#include "LibraryScan.h"

#include <AppVersion.h>
#include <Arduino.h>
#ifndef SIMULATOR
#include <HalSpiBus.h>  // the stall watch of test builds only; the simulator has no SPI bus
#endif
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <LibraryFileTypes.h>
#include <LibraryFormat.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#if !defined(SIMULATOR) && !defined(CONFIG_IDF_TARGET_ESP32C3)
#include <esp_heap_caps.h>
#include <freertos/idf_additions.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include "CrossPointSettings.h"
#include "util/CoverWorker.h"

namespace library_scan {
namespace {

// The X3 / X4 (ESP32-C3): one core, no PSRAM. The scan's task lives only while it works (its stack is internal RAM),
// runs below the main loop (it gets the core whenever the UI waits) and stops when a book opens.
#if !defined(SIMULATOR) && defined(CONFIG_IDF_TARGET_ESP32C3)
#define LIBRARY_SCAN_SMALL_DEVICE 1
#else
#define LIBRARY_SCAN_SMALL_DEVICE 0
#endif

enum class Job : uint8_t { None, Build, Edit };
enum class Install : uint8_t { Idle, Waiting, Installing, Done };

constexpr uint32_t SETTLE_MS = 3000;             // the allowed screens on show this long before a scan starts
constexpr uint32_t RETRY_CANCELLED_MS = 2000;    // stopped (a book opened, USB Drive...): again on the next visit
constexpr uint32_t RETRY_FAILED_MS = 60000;      // a card error or no memory
// Scans that failed (not stopped) in a row before the scan gives up until the card changes in a way the reader knows
// of, Rescan books, or a restart. On the owner's X3 a card with a bad block failed each 22-minute scan at the same
// place and the scan began again every minute, writing its scratch files to the failing card each time.
constexpr uint8_t MAX_FAILED_SCANS = 2;
uint8_t failedScans = 0;
bool gaveUp = false;
constexpr uint32_t RETRY_DEGRADED_MS = 600000;   // built short of RAM (unsorted ranks...): not again at once
constexpr size_t MAX_REMOVALS = 64;              // more deletions than this before the edit runs: a scan instead
constexpr uint32_t QUIET_MS = 10000;             // S3: the scan leaves the card alone this long after a key or a touch
// Book reads (title, author...) one scan does before the rest of the new books are listed by file name; a second scan
// reads those (they are in the index then, which the limit does not touch). ~0.3-0.5 s a read on the X4 Pro / Plus.
constexpr uint16_t METADATA_PARSE_LIMIT = 150;
// Present while the index lists books whose titles are still to be read: a restart scans again (main.cpp).
constexpr char META_PENDING_PATH[] = "/.crosspoint/library-meta-pending";

std::atomic<Job> pendingJob{Job::None};  // handed to the worker
std::atomic<bool> working{false};        // the worker has a job
std::atomic<bool> stopFlag{false};     // tick()'s answer, set again every main loop pass
std::atomic<bool> restartFlag{false};  // restart(): stop this scan for one with new settings (kept until a job starts)
std::atomic<bool> pauseFlag{false};
std::atomic<uint32_t> lastInputMs{0};  // S3: when the reader was last touched or pressed (0 = never)
// S3: a screen is being drawn (its covers, art and fonts come from the card), and when the last one ended. With 10k
// books in one folder each of the scan's file opens reads the whole folder under the card's lock, and a carousel's
// hundreds of small reads queued behind them for 7-54 s (PLAN 153).
std::atomic<int> rendering{0};
std::atomic<uint32_t> lastRenderEndMs{0};
constexpr uint32_t AFTER_RENDER_MS = 300;
std::atomic<bool> sleeping{false};
std::atomic<bool> blockedFlag{false};  // USB Drive has the card
std::atomic<Install> install{Install::Idle};
std::atomic<bool> installOk{false};
std::atomic<int> holders{0};
std::atomic<uint32_t> installed{0};
std::atomic<bool> scanning{false};
std::atomic<bool> organizing{false};
std::atomic<uint16_t> books{0};

// Diagnostics (PLAN 153): the worker fills these, tick() writes them to the scan log on the main loop.
constexpr char LOG_PATH[] = "/.crosspoint/library-scan-log.txt";
constexpr char LOG_OLD_PATH[] = "/.crosspoint/library-scan-log.old.txt";
constexpr size_t MAX_LOG_BYTES = 32u * 1024u;
constexpr uint32_t PROGRESS_LOG_MS = 10000;  // a progress line this often while a scan runs
constexpr uint32_t AFTER_LOG_MS = 30000;     // the loop's timings this long after a scan ends, to compare
std::atomic<uint32_t> waitInputMs{0};        // time the scan waited for the owner's keys / touches (QUIET_MS)
std::atomic<uint32_t> waitScreenMs{0};       // time it waited outside the allowed screens
std::atomic<uint32_t> waitCoversMs{0};       // S3: time it waited for the cover task (the page on show)
std::atomic<bool> startLogged{false};
bool scanNamesFirst = false;
bool scanMetadata = false;
library::BuildStats lastStats;  // written by the worker before buildDone
uint32_t scanStartMs = 0;
uint32_t lastProgressLogMs = 0;
uint32_t afterLogAt = 0;
uint32_t lastTickMs = 0;
// The main loop's pass times since the last line: the longest gap and how many passes took over 200 ms / 1 s.
uint32_t loopMaxGap = 0, loopSlow = 0, loopVerySlow = 0, loopPasses = 0;
bool wasPaused = false;
const char* startReason = "-";  // why the index was stale when tick() started the build

// Test builds on the X4 Pro / Plus (PLAN 153): when the main loop stands still for 2 s, a watcher says what it waits
// for - its task state (1 ready / 0 running = computing, 2 blocked) and which task holds the card and the SPI bus.
#if !LIBRARY_SCAN_SMALL_DEVICE && !defined(SIMULATOR) && defined(CROSSINK_SERIAL_INPUT)
#define LIBRARY_SCAN_STALL_WATCH 1
std::atomic<uint32_t> heartbeatMs{0};
TaskHandle_t mainTask = nullptr;
TaskHandle_t watchTask = nullptr;

const char* holderName(SemaphoreHandle_t mutex) {
  TaskHandle_t holder = mutex ? xSemaphoreGetMutexHolder(mutex) : nullptr;
  return holder ? pcTaskGetName(holder) : "-";
}

void stallWatch(void*) {
  uint32_t lastReport = 0;
  while (true) {
    delay(500);
    const uint32_t beat = heartbeatMs.load();
    const uint32_t now = millis();
    if (beat == 0 || static_cast<int32_t>(now - beat) < 2000 || now - lastReport < 2000) continue;
    lastReport = now;
    LOG_INF("STALL", "loop still for %lums: main=%d card=%s spi=%s covers=%d scan=%d paused=%d",
            static_cast<unsigned long>(now - beat), mainTask ? static_cast<int>(eTaskGetState(mainTask)) : -1,
            holderName(Storage.debugMutex()), holderName(HalSpiBus::getInstance().debugMutex()),
            cover_worker::wantsCard() ? 1 : 0, working.load() ? 1 : 0, pauseFlag.load() ? 1 : 0);
  }
}
#else
#define LIBRARY_SCAN_STALL_WATCH 0
#endif

uint32_t freePsram() {
#if !defined(SIMULATOR) && !defined(CONFIG_IDF_TARGET_ESP32C3)
  return static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#else
  return 0;
#endif
}

void takeLoopStats(char* out, const size_t len) {
  snprintf(out, len, "loop_max=%lu slow200=%lu slow1000=%lu passes=%lu", static_cast<unsigned long>(loopMaxGap),
           static_cast<unsigned long>(loopSlow), static_cast<unsigned long>(loopVerySlow),
           static_cast<unsigned long>(loopPasses));
  loopMaxGap = loopSlow = loopVerySlow = loopPasses = 0;
}

// The last build's outcome, read by tick() once `buildDone`.
std::atomic<bool> buildDone{false};
std::atomic<bool> buildOk{false};
std::atomic<bool> buildDegraded{false};
std::atomic<bool> buildCancelled{false};

std::mutex removalsMutex;
std::vector<uint64_t> removals;  // path hashes of books deleted on the reader

TaskHandle_t task = nullptr;
uint32_t allowedSince = 0;
uint32_t retryAt = 0;
bool retryArmed = false;

// Polled by the build between bounded units: waits while paused, stops when told to.
bool cancelRequested(void*) {
  while (true) {
    if (stopFlag.load() || restartFlag.load()) return true;
#if !LIBRARY_SCAN_SMALL_DEVICE
    // The worker has its own core, but the card is shared: while the reader is in use, the screen's reads go first.
    const uint32_t input = lastInputMs.load();
    const uint32_t drawn = lastRenderEndMs.load();
    const bool quiet = (input == 0 || millis() - input >= QUIET_MS) && rendering.load() == 0 &&
                       (drawn == 0 || millis() - drawn >= AFTER_RENDER_MS);
    // The covers of the page on show go first (cover_worker).
    const bool covers = cover_worker::wantsCard();
#else
    const bool quiet = true;
    const bool covers = false;
#endif
    if (!pauseFlag.load() && quiet && !covers) return false;
    delay(100);
    (pauseFlag.load() ? waitScreenMs : !quiet ? waitInputMs : waitCoversMs).fetch_add(100);
  }
}

void onProgress(void*, const library::BuildProgress& progress) {
  organizing = progress.phase == library::BuildPhase::Organizing;
  books = progress.books;
}

// Sleep or USB Drive: the card must be let go of now.
bool mustLetGo() { return sleeping.load() || blockedFlag.load(); }

// The staged index goes live once no screen has the old one open: tick() installs it on the main loop.
bool installWhenFree(void*) {
  install = Install::Waiting;
  while (true) {
    const Install now = install.load();
    if (now == Install::Done) break;
    // Only sleep or USB Drive give up a finished index; a book opening waits (the Library lets go of its index first).
    if (now == Install::Waiting && mustLetGo()) {
      Install expected = Install::Waiting;
      if (install.compare_exchange_strong(expected, Install::Idle)) return false;  // tick() did not take it
      continue;
    }
    delay(20);
  }
  install = Install::Idle;
  return installOk.load();
}

void runBuild() {
  {
    // Deletions so far are on the card already: the walk sees them.
    std::lock_guard<std::mutex> lock(removalsMutex);
    removals.clear();
  }
  books = 0;
  organizing = false;
  scanning = true;
  // The first scan of a card (no index to show) lists the books by file name first, so the Library can be used
  // within the walk; the books' own titles and authors come in a second scan right after. Each EPUB read there is
  // kept in library.meta at once, so a second scan that stops (a book opened on the X3) goes on where it was.
  const bool useMetadata = SETTINGS.libraryUseMetadata != 0;
  bool namesFirst = false;
  if (useMetadata) {
    library::LibraryIndexFile index;
    namesFirst = !index.open(library::libraryIndexPath()) &&
                 !index.openForReconciliation(library::libraryIndexPath());
  }
  library::BuildStats stats;
  library::BuildCallbacks callbacks;
  callbacks.cancelRequested = &cancelRequested;
  callbacks.progress = &onProgress;
  callbacks.install = &installWhenFree;
  callbacks.metadataParseLimit = METADATA_PARSE_LIMIT;
  callbacks.partialIndexes = true;  // a card without an index fills the Library at 100 / 500 / 2,000 / 5,000 books
  if (namesFirst) LOG_INF("LIBSCAN", "first scan: file names first");
  scanNamesFirst = namesFirst;
  scanMetadata = useMetadata && !namesFirst;
  waitInputMs = 0;
  waitScreenMs = 0;
  waitCoversMs = 0;
  startLogged = true;  // tick() writes the start line
  const bool ok = library::buildLibraryIndex("/", stats, useMetadata && !namesFirst, &callbacks);
  if (ok && namesFirst) library::invalidateLibraryIndex("names_first_done");  // the titles and authors next
  if (ok && !namesFirst && useMetadata) {
    // Many new books: the index lists the rest by file name now, the next scan reads them.
    if (stats.metadataDeferred > 0) {
      if (HalFile marker = Storage.open(META_PENDING_PATH, O_WRONLY | O_CREAT)) marker.close();
      library::invalidateLibraryIndex("metadata_deferred");
    } else if (Storage.exists(META_PENDING_PATH)) {
      Storage.remove(META_PENDING_PATH);
    }
  }
  // Book metadata turned off: no titles are waiting to be read any more.
  if (ok && !useMetadata && Storage.exists(META_PENDING_PATH)) Storage.remove(META_PENDING_PATH);
  scanning = false;
  organizing = false;
  buildOk = ok;
  buildDegraded = ok && (stats.ranksDegraded || stats.dedupAllocFailed || stats.arrivalDegraded);
  buildCancelled = !ok && (stats.failure == library::BuildFailure::Cancelled || stopFlag.load() ||
                           restartFlag.load() || sleeping.load());
  lastStats = stats;
  LOG_INF("LIBSCAN", "scan %s: %u books", ok ? "done" : buildCancelled.load() ? "stopped" : "failed",
          static_cast<unsigned>(stats.books));
  buildDone = true;
}

void runEdit() {
  std::vector<uint64_t> hashes;
  {
    std::lock_guard<std::mutex> lock(removalsMutex);
    hashes.swap(removals);
  }
  if (hashes.empty() || library::libraryIndexNeedsRefresh()) return;
  uint16_t removed = 0;
  if (!library::stageLibraryIndexWithout(hashes.data(), hashes.size(), removed, &mustLetGo)) {
    library::invalidateLibraryIndex("edit_failed");  // a full scan puts it right
    return;
  }
  if (removed > 0 && !installWhenFree(nullptr)) library::invalidateLibraryIndex("edit_not_installed");
}

void runJob(const Job job) {
  if (job == Job::Build) runBuild();
  if (job == Job::Edit) runEdit();
}

#if LIBRARY_SCAN_SMALL_DEVICE
void workerOnce(void* arg) {
  runJob(static_cast<Job>(reinterpret_cast<uintptr_t>(arg)));
  task = nullptr;
  working = false;
  vTaskDelete(nullptr);
}
#else
void workerLoop(void*) {
  while (true) {
    const Job job = pendingJob.exchange(Job::None);
    if (job == Job::None) {
      delay(50);
      continue;
    }
    runJob(job);
    working = false;
  }
}
#endif

bool startJob(const Job job) {
  stopFlag = false;
  restartFlag = false;
  working = true;
#if LIBRARY_SCAN_SMALL_DEVICE
  // Priority 0, the idle task's: the scan has the core only while the main loop waits, so keys stay quick.
  if (xTaskCreate(&workerOnce, "LibraryScan", 10 * 1024, reinterpret_cast<void*>(static_cast<uintptr_t>(job)),
                  tskIDLE_PRIORITY, &task) != pdPASS) {
    task = nullptr;
    working = false;
    LOG_ERR("LIBSCAN", "cannot start the scan task (no memory)");
    return false;
  }
#else
  if (!task) {
#ifdef SIMULATOR
    xTaskCreate(&workerLoop, "LibraryScan", 64 * 1024, nullptr, 1, &task);
#else
    // PSRAM stack, core 0 (the main loop has core 1), like the CBZ conversion.
    if (xTaskCreatePinnedToCoreWithCaps(&workerLoop, "LibraryScan", 16 * 1024, nullptr, 1, &task, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
      task = nullptr;
    }
#endif
    if (!task) {
      working = false;
      LOG_ERR("LIBSCAN", "cannot start the scan task");
      return false;
    }
  }
  pendingJob = job;
#endif
  return true;
}

void waitStopped() {
  for (int i = 0; working.load() && i < 150; i++) delay(20);
}

}  // namespace

void scanLog(const char* format, ...) {
  char body[300];
  va_list args;
  va_start(args, format);
  vsnprintf(body, sizeof(body), format, args);
  va_end(args);
  LOG_INF("LIBSCAN", "%s", body);
  char line[360];
  const int len = snprintf(line, sizeof(line), "%lu,%s,%s\n", static_cast<unsigned long>(millis()),
                           AppVersion::version(), body);
  if (len <= 0) return;
  const size_t n = std::min(static_cast<size_t>(len), sizeof(line) - 1);
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile file = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return;
  if (file.size() >= MAX_LOG_BYTES) {
    file.close();
    Storage.remove(LOG_OLD_PATH);
    Storage.rename(LOG_PATH, LOG_OLD_PATH);
    file = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
    if (!file) return;
  }
  file.write(line, n);
  file.close();
}

void tick(const bool allowed, const bool blocked, const bool userInput) {
  if (userInput) sleeping = false;
  const uint32_t now = millis();
  if (lastTickMs != 0) {
    const uint32_t gap = now - lastTickMs;
    loopMaxGap = std::max(loopMaxGap, gap);
    if (gap > 200) ++loopSlow;
    if (gap > 1000) ++loopVerySlow;
    ++loopPasses;
  }
  lastTickMs = now;
#if !LIBRARY_SCAN_SMALL_DEVICE
  if (userInput) lastInputMs = now | 1;
#endif
#if LIBRARY_SCAN_STALL_WATCH
  heartbeatMs = now | 1;
  if (!watchTask) {
    mainTask = xTaskGetCurrentTaskHandle();
    xTaskCreatePinnedToCore(&stallWatch, "StallWatch", 3072, nullptr, 5, &watchTask, 0);
  }
#endif

  bool stop = blocked || sleeping.load();
#if LIBRARY_SCAN_SMALL_DEVICE
  if (!allowed) stop = true;  // a book (or a game) needs the RAM: start over later
  pauseFlag = false;
#else
  pauseFlag = !allowed && !stop;  // waits where it is
#endif
  stopFlag = stop;
  blockedFlag = blocked;
  if (blocked && working.load()) waitStopped();

  // A finished scan or edit goes live once no screen has the old index open.
  if (install.load() == Install::Waiting && holders.load() == 0) {
    Install expected = Install::Waiting;
    if (install.compare_exchange_strong(expected, Install::Installing)) {
      const uint32_t t0 = millis();
      const bool ok = library::installStagedLibraryIndex();
      scanLog("install %s in %lums", ok ? "ok" : "FAILED", static_cast<unsigned long>(millis() - t0));
      installOk = ok;
      if (ok) installed.fetch_add(1);
      install = Install::Done;
    }
  }

  if (startLogged.exchange(false)) {
    scanStartMs = now;
    lastProgressLogMs = now;
    afterLogAt = 0;
    char loop[96];
    takeLoopStats(loop, sizeof(loop));
    scanLog("start reason=%s names_first=%d metadata=%d rescan_at_startup=%d free=%u block=%u psram=%u before:%s",
        startReason, scanNamesFirst ? 1 : 0,
        scanMetadata ? 1 : 0, SETTINGS.libraryRescanAtStartup ? 1 : 0, static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(ESP.getMaxAllocHeap()), static_cast<unsigned>(freePsram()), loop);
  }
  if (scanning.load() && now - lastProgressLogMs >= PROGRESS_LOG_MS) {
    lastProgressLogMs = now;
    char loop[96];
    takeLoopStats(loop, sizeof(loop));
    scanLog("progress t=%lus books=%u phase=%s wait_input=%lums wait_screen=%lums wait_covers=%lums %s",
        static_cast<unsigned long>((now - scanStartMs) / 1000), static_cast<unsigned>(books.load()),
        organizing.load() ? "organizing" : "walk", static_cast<unsigned long>(waitInputMs.load()),
        static_cast<unsigned long>(waitScreenMs.load()), static_cast<unsigned long>(waitCoversMs.load()), loop);
  }
  const bool pausedNow = pauseFlag.load() && working.load();
  if (pausedNow != wasPaused) {
    wasPaused = pausedNow;
    scanLog("%s", pausedNow ? "paused: screen" : "resumed: screen");
  }
  if (afterLogAt != 0 && static_cast<int32_t>(now - afterLogAt) >= 0) {
    afterLogAt = 0;
    char loop[96];
    takeLoopStats(loop, sizeof(loop));
    scanLog("after scan, %lus: %s", static_cast<unsigned long>(AFTER_LOG_MS / 1000), loop);
  }

  if (buildDone.exchange(false)) {
    const library::BuildStats& st = lastStats;
    char loop[96];
    takeLoopStats(loop, sizeof(loop));
    scanLog("end %s failure=%u t=%lus books=%u folders=%u walk=%lums resumed=%u@%u partial=%u unchanged=%u added=%u renamed=%u "
        "removed=%u "
        "parsed=%u deferred=%u meta_cached=%u meta_reused=%u unreadable=%u dups=%u degraded=%d%d%d wait_input=%lums "
        "wait_screen=%lums wait_covers=%lums %s",
        buildOk.load() ? "ok" : buildCancelled.load() ? "stopped" : "failed", static_cast<unsigned>(st.failure),
        static_cast<unsigned long>((now - scanStartMs) / 1000), static_cast<unsigned>(st.books),
        static_cast<unsigned>(st.folders), static_cast<unsigned long>(st.walkMs),
        static_cast<unsigned>(st.resumedPhase), static_cast<unsigned>(st.resumedAt),
        static_cast<unsigned>(st.partialIndexes), static_cast<unsigned>(st.unchanged),
        static_cast<unsigned>(st.added), static_cast<unsigned>(st.renamed), static_cast<unsigned>(st.removed),
        static_cast<unsigned>(st.parsed), static_cast<unsigned>(st.metadataDeferred),
        static_cast<unsigned>(st.metadataCached),
        static_cast<unsigned>(st.metadataReused), static_cast<unsigned>(st.unreadableSkipped),
        static_cast<unsigned>(st.duplicatesDropped), st.ranksDegraded ? 1 : 0, st.dedupAllocFailed ? 1 : 0,
        st.arrivalDegraded ? 1 : 0, static_cast<unsigned long>(waitInputMs.load()),
        static_cast<unsigned long>(waitScreenMs.load()), static_cast<unsigned long>(waitCoversMs.load()), loop);
    const bool failed = !buildOk.load() && !buildCancelled.load();
    // A scan that got through can have met an error as well (a card read that worked on a later try).
    if ((failed || buildOk.load()) && library::lastBuildError()[0] != '\0') {
      scanLog("%s: %s", failed ? "error" : "note", library::lastBuildError());
    }
    if (failed) {
      if (++failedScans >= MAX_FAILED_SCANS && !gaveUp) {
        gaveUp = true;
        scanLog("%u scans failed in a row: no more until Rescan books, a change on the card or a restart",
                static_cast<unsigned>(failedScans));
      }
    } else if (buildOk.load()) {
      failedScans = 0;
    }
    if (library::libraryIndexNeedsRefresh()) {
      scanLog("index still stale after the scan: %s", library::libraryIndexDirtyReason());
    }
    afterLogAt = (now + AFTER_LOG_MS) | 1;
    retryArmed = true;
    retryAt = now + (buildCancelled.load() ? RETRY_CANCELLED_MS
                     : !buildOk.load()     ? RETRY_FAILED_MS
                     : buildDegraded.load() ? RETRY_DEGRADED_MS
                                            : 0);
  }

  if (!allowed || stop) {
    allowedSince = 0;
    return;
  }
  if (allowedSince == 0) allowedSince = now | 1;
  if (working.load() || now - allowedSince < SETTLE_MS) return;
  if (retryArmed && static_cast<int32_t>(now - retryAt) < 0) return;
  bool haveRemovals = false;
  {
    std::lock_guard<std::mutex> lock(removalsMutex);
    haveRemovals = !removals.empty();
  }
  Job job = library::libraryIndexNeedsRefresh() ? Job::Build : haveRemovals ? Job::Edit : Job::None;
  if (job == Job::Build && gaveUp) {
    // Still only the failed scan asking: wait. Anything else (Rescan books, a transfer, a setting) tries again.
    if (strcmp(library::libraryIndexDirtyReason(), "build_failed") == 0) {
      job = haveRemovals ? Job::Edit : Job::None;
    } else {
      gaveUp = false;
      failedScans = 0;
    }
  }
  if (job == Job::None) return;
  if (job == Job::Build) {
    LOG_INF("LIBSCAN", "background scan starts");
    startReason = library::libraryIndexDirtyReason();
  }
  if (job == Job::Edit) scanLog("edit: removing deleted books from the index");
  if (!startJob(job)) {
    retryArmed = true;
    retryAt = now + RETRY_FAILED_MS;
  }
}

bool screenAllowsScan(const char* name) {
  if (!name) return false;
  for (const char* allowed : {"Home", "Library", "LibraryMore", "FileBrowser", "PokemonTab", "Applications", "Settings"}) {
    if (strcmp(name, allowed) == 0) return true;
  }
  return false;
}

void beforeScreen(const char* name) {
#if LIBRARY_SCAN_SMALL_DEVICE
  if (!working.load() || screenAllowsScan(name)) return;
  stopFlag = true;
  waitStopped();
#else
  // Pause now, not on the next loop pass: a book's first open (its spine and contents read from the card) took 13 s
  // on the X4 Pro while the scan kept reading the card beside it (PLAN 153). The scan stops at its next poll.
  if (!screenAllowsScan(name)) pauseFlag = true;
#endif
}

void suspendForSleep() {
  sleeping = true;
  stopFlag = true;
  waitStopped();
}

void restart() {
  // Its own flag: tick() sets stopFlag again on every main loop pass, before the scan's next poll could see it.
  if (working.load()) restartFlag = true;
}

Status status() {
  Status s;
  s.scanning = scanning.load();
  s.organizing = organizing.load();
  s.books = books.load();
  return s;
}

bool running() { return working.load(); }

void renderStarted() {
#if !LIBRARY_SCAN_SMALL_DEVICE
  rendering.fetch_add(1);
#endif
}

void renderEnded() {
#if !LIBRARY_SCAN_SMALL_DEVICE
  lastRenderEndMs = millis() | 1;
  if (rendering.fetch_sub(1) <= 0) rendering = 0;
#endif
}

bool metadataReadPending() { return SETTINGS.libraryUseMetadata && Storage.exists(META_PENDING_PATH); }

void holdIndex() { holders.fetch_add(1); }

void releaseIndex() {
  if (holders.fetch_sub(1) <= 0) holders = 0;
}

bool installPending() {
  const Install now = install.load();
  return now == Install::Waiting || now == Install::Installing;
}

uint32_t generation() { return installed.load(); }

void bookRemoved(const std::string& path) {
  if (!library::fileTypeFor(path) || library::libraryIndexNeedsRefresh()) return;  // not a book, or a scan is due
  std::lock_guard<std::mutex> lock(removalsMutex);
  if (removals.size() >= MAX_REMOVALS) {
    removals.clear();
    library::invalidateLibraryIndex("too_many_removals");
    return;
  }
  removals.push_back(library::clixPathHash(path.data(), path.size()));
}

}  // namespace library_scan
