#include "util/CoverWorker.h"

#include <Arduino.h>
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

#include "library/LibraryScan.h"
#include "util/CoverCache.h"

namespace cover_worker {
namespace {

#if defined(SIMULATOR) || (defined(BOARD_HAS_PSRAM) && !defined(CONFIG_IDF_TARGET_ESP32C3))
#define COVER_WORKER_ENABLED 1
#else
#define COVER_WORKER_ENABLED 0
#endif

#if COVER_WORKER_ENABLED
constexpr uint32_t QUIET_MS = 2000;  // after a key or touch the screen has the card to itself this long
constexpr uint32_t IDLE_POLL_MS = 100;

std::mutex queueMutex;
std::vector<Job> queue;     // the screen's wish, most wanted first
const char* place = "bg";   // the screen that asked, for the cover log
uint32_t wish = 0;          // moves with every want(): a cover in progress for an older wish stops
GfxRenderer* renderer = nullptr;

std::atomic<uint32_t> wishSeen{0};  // the wish the task is working on
std::atomic<uint32_t> madeCount{0};
std::atomic<bool> allowedFlag{false};
std::atomic<bool> blockedFlag{false};
std::atomic<bool> sleepingFlag{false};
std::atomic<bool> busy{false};  // the task is inside a make
std::atomic<uint32_t> lastInputMs{0};
TaskHandle_t task = nullptr;
// When the main loop first saw covers to make (holdsFullClock), 0 = none. A make starts only CLOCK_SETTLE_MS after it,
// so the CPU is at full clock before a decode runs: a clock switch under work on the other core corrupted the Plus's
// memory (2026-12-12), and at the idle 80 MHz a cover took several times as long.
std::atomic<uint32_t> clockSince{0};
constexpr uint32_t CLOCK_SETTLE_MS = 300;

uint32_t currentWish() {
  std::lock_guard<std::mutex> lock(queueMutex);
  return wish;
}

// Everything that puts covers behind something else. A running Library scan does not: it waits while the screen's
// few covers are made (wantsCard()), since its second pass (titles of books copied by the thousand) takes an hour.
bool mustWait() {
  if (!allowedFlag.load() || blockedFlag.load() || sleepingFlag.load()) return true;
  if (millis() < cover_cache::BOOT_SETTLE_MS) return true;
  const uint32_t input = lastInputMs.load();
  return input != 0 && millis() - input < QUIET_MS;
}

// Polled by the decoders during a make: stop for any of the above, or when the screen wants other covers now.
bool stopRequested(void*) { return mustWait() || currentWish() != wishSeen.load(); }

void workerLoop(void*) {
  while (true) {
    if (mustWait()) {
      delay(IDLE_POLL_MS);
      continue;
    }
    Job job;
    const char* jobPlace = nullptr;
    GfxRenderer* jobRenderer = nullptr;
    uint32_t jobWish = 0;
    {
      std::lock_guard<std::mutex> lock(queueMutex);
      if (!queue.empty()) {
        job = queue.front();
        jobPlace = place;
        jobRenderer = renderer;
        jobWish = wish;
      }
    }
    if (!jobRenderer) {
      delay(IDLE_POLL_MS);
      continue;
    }
    const uint32_t since = clockSince.load();
    if (since == 0 || millis() - since < CLOCK_SETTLE_MS) {
      delay(50);  // the main loop raises the clock first
      continue;
    }
    wishSeen = jobWish;
    busy = true;
    const auto result = cover_cache::make(job.bookPath, job.coverTemplate, *jobRenderer, jobPlace, nullptr,
                                          &stopRequested, nullptr);
    busy = false;
    if (result == cover_cache::Result::Cancelled || result == cover_cache::Result::Later) {
      delay(IDLE_POLL_MS);  // the same book again once nothing holds it back
      continue;
    }
    {
      std::lock_guard<std::mutex> lock(queueMutex);
      if (result == cover_cache::Result::NoRoom) {
        queue.clear();  // no block for a decode now: the next wish tries again
      } else if (wish == jobWish && !queue.empty()) {
        queue.erase(queue.begin());
      }
    }
    if (result == cover_cache::Result::Made) madeCount.fetch_add(1);
  }
}

bool ensureTask() {
  if (task) return true;
#ifdef SIMULATOR
  xTaskCreate(&workerLoop, "CoverWorker", 64 * 1024, nullptr, 0, &task);  // the idle priority
#else
  // The lowest priority, on core 0 beside the Library scan (the main loop has core 1); stack in PSRAM as the scan's.
  if (xTaskCreatePinnedToCoreWithCaps(&workerLoop, "CoverWorker", 16 * 1024, nullptr, tskIDLE_PRIORITY, &task, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    task = nullptr;
  }
#endif
  if (!task) LOG_ERR("CVR", "cannot start the cover task");
  return task != nullptr;
}

void waitIdle() {
  for (int i = 0; busy.load() && i < 150; i++) delay(20);
}
#endif

}  // namespace

bool enabled() { return COVER_WORKER_ENABLED != 0; }

void want(const char* screen, std::vector<Job> jobs, GfxRenderer& r) {
#if COVER_WORKER_ENABLED
  if (!ensureTask()) return;
  std::lock_guard<std::mutex> lock(queueMutex);
  queue = std::move(jobs);
  place = screen;
  renderer = &r;
  ++wish;
#else
  (void)screen;
  (void)jobs;
  (void)r;
#endif
}

bool holdsFullClock() {
#if COVER_WORKER_ENABLED
  bool hold = busy.load();
  if (!hold && !mustWait()) {
    std::lock_guard<std::mutex> lock(queueMutex);
    hold = !queue.empty();
  }
  if (!hold) {
    clockSince = 0;
  } else if (clockSince.load() == 0) {
    clockSince = millis() | 1;
  }
  return hold;
#else
  return false;
#endif
}

bool wantsCard() {
#if COVER_WORKER_ENABLED
  if (busy.load()) return true;
  if (mustWait()) return false;
  std::lock_guard<std::mutex> lock(queueMutex);
  return !queue.empty();
#else
  return false;
#endif
}

uint32_t made() {
#if COVER_WORKER_ENABLED
  return madeCount.load();
#else
  return 0;
#endif
}

void tick(const bool allowed, const bool blocked, const bool userInput) {
#if COVER_WORKER_ENABLED
  if (userInput) {
    lastInputMs = millis() | 1;
    sleepingFlag = false;
  }
  allowedFlag = allowed;
  blockedFlag = blocked;
  if (blocked) waitIdle();
#else
  (void)allowed;
  (void)blocked;
  (void)userInput;
#endif
}

void beforeScreen(const char* name) {
#if COVER_WORKER_ENABLED
  if (library_scan::screenAllowsScan(name)) return;
  allowedFlag = false;
  waitIdle();
#else
  (void)name;
#endif
}

void suspendForSleep() {
#if COVER_WORKER_ENABLED
  sleepingFlag = true;
  waitIdle();
#endif
}

}  // namespace cover_worker
