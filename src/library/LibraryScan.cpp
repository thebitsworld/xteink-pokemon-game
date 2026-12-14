#include "LibraryScan.h"

#include <Arduino.h>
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

#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

#include "CrossPointSettings.h"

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
constexpr uint32_t RETRY_DEGRADED_MS = 600000;   // built short of RAM (unsorted ranks...): not again at once
constexpr size_t MAX_REMOVALS = 64;              // more deletions than this before the edit runs: a scan instead
constexpr uint32_t QUIET_MS = 2000;              // S3: the scan leaves the card alone this long after a key or a touch

std::atomic<Job> pendingJob{Job::None};  // handed to the worker
std::atomic<bool> working{false};        // the worker has a job
std::atomic<bool> stopFlag{false};
std::atomic<bool> pauseFlag{false};
std::atomic<uint32_t> lastInputMs{0};  // S3: when the reader was last touched or pressed (0 = never)
std::atomic<bool> sleeping{false};
std::atomic<bool> blockedFlag{false};  // USB Drive has the card
std::atomic<Install> install{Install::Idle};
std::atomic<bool> installOk{false};
std::atomic<int> holders{0};
std::atomic<uint32_t> installed{0};
std::atomic<bool> scanning{false};
std::atomic<bool> organizing{false};
std::atomic<uint16_t> books{0};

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
    if (stopFlag.load()) return true;
#if !LIBRARY_SCAN_SMALL_DEVICE
    // The worker has its own core, but the card is shared: while the reader is in use, the screen's reads go first.
    const uint32_t input = lastInputMs.load();
    const bool quiet = input == 0 || millis() - input >= QUIET_MS;
#else
    const bool quiet = true;
#endif
    if (!pauseFlag.load() && quiet) return false;
    delay(100);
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
  if (namesFirst) LOG_INF("LIBSCAN", "first scan: file names first");
  const bool ok = library::buildLibraryIndex("/", stats, useMetadata && !namesFirst, &callbacks);
  if (ok && namesFirst) library::invalidateLibraryIndex();  // the titles and authors next
  scanning = false;
  organizing = false;
  buildOk = ok;
  buildDegraded = ok && (stats.ranksDegraded || stats.dedupAllocFailed || stats.arrivalDegraded);
  buildCancelled = !ok && (stats.failure == library::BuildFailure::Cancelled || stopFlag.load() || sleeping.load());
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
    library::invalidateLibraryIndex();  // a full scan puts it right
    return;
  }
  if (removed > 0 && !installWhenFree(nullptr)) library::invalidateLibraryIndex();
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

void tick(const bool allowed, const bool blocked, const bool userInput) {
  if (userInput) sleeping = false;
  const uint32_t now = millis();
#if !LIBRARY_SCAN_SMALL_DEVICE
  if (userInput) lastInputMs = now | 1;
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
      const bool ok = library::installStagedLibraryIndex();
      installOk = ok;
      if (ok) installed.fetch_add(1);
      install = Install::Done;
    }
  }

  if (buildDone.exchange(false)) {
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
  const Job job = library::libraryIndexNeedsRefresh() ? Job::Build : haveRemovals ? Job::Edit : Job::None;
  if (job == Job::None) return;
  if (job == Job::Build) LOG_INF("LIBSCAN", "background scan starts");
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
  (void)name;
#endif
}

void suspendForSleep() {
  sleeping = true;
  stopFlag = true;
  waitStopped();
}

Status status() {
  Status s;
  s.scanning = scanning.load();
  s.organizing = organizing.load();
  s.books = books.load();
  return s;
}

bool running() { return working.load(); }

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
    library::invalidateLibraryIndex();
    return;
  }
  removals.push_back(library::clixPathHash(path.data(), path.size()));
}

}  // namespace library_scan
