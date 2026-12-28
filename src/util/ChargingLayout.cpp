#include "ChargingLayout.h"

#include <Arduino.h>
#include <Epub/Section.h>
#include <FsHelpers.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <Logging.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>

#include "ChargingLayoutPolicy.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "activities/RenderLock.h"
#include "activities/home/BookActions.h"
#include "activities/reader/EpubReaderActivity.h"

namespace charging_layout {
namespace {
constexpr char TAG[] = "CHG";
constexpr char LOG_PATH[] = "/.crosspoint/charge-layout-log.txt";
constexpr size_t MAX_LOG_BYTES = 16u * 1024u;
constexpr uint32_t CABLE_READ_MS = 1000;
// A stop waits for the page or picture in progress. Past this the card is given up on, not the owner.
constexpr uint32_t STOP_WAIT_MS = 30000;

// Outlives run(): a worker that did not stop in time still reads it.
struct Job {
  GfxRenderer* renderer = nullptr;
  std::atomic<bool> stop{false};
  std::atomic<bool> finished{false};
  uint32_t books = 0;    // looked at
  uint32_t skipped = 0;  // given up on
  EpubReaderActivity::BookLayoutCount count;
};
Job job;

void layOutBooks() {
  // Fonts and layout work under the render lock, which belongs to a task: this one's, never the caller's.
  RenderLock lock;
  const auto wanted = [](const std::string& path) {
    return !job.stop.load() && FsHelpers::hasEpubExtension(path) && Storage.exists(path.c_str()) &&
           !BookActions::isBookCompletedForList(path);
  };
  const auto books = booksInOrder(APP_STATE.openEpubPath, RECENT_BOOKS.getBooks(), wanted);
  SectionBuildOptions options;
  options.shouldCancel = [](void*) { return job.stop.load(std::memory_order_relaxed); };
  uint32_t failedInARow = 0;
  for (const auto& path : books) {
    if (job.stop.load()) return;
    ++job.books;
    LOG_INF(TAG, "Book %u of %u: %s", static_cast<unsigned>(job.books), static_cast<unsigned>(books.size()),
            path.c_str());
    if (EpubReaderActivity::layOutBook(path, *job.renderer, options, job.count)) {
      failedInARow = 0;
      continue;
    }
    ++job.skipped;
    // Two books that fail one after the other point to the card or the memory, not to the books.
    if (++failedInARow >= 2) return;
  }
}

void worker(void*) {
  layOutBooks();
  job.finished.store(true);
  vTaskDelete(nullptr);
}

const char* endName(const End end) {
  switch (end) {
    case End::Done:
      return "done";
    case End::Unplugged:
      return "unplugged";
    case End::Woken:
      return "woken";
    default:
      return "-";
  }
}

void logRun(const End end, const uint32_t ms, const uint32_t stopMs) {
  char line[200];
  snprintf(line, sizeof(line), "%s: %lus, books %u (gave up %u), chapters %u new %u ready %u failed, %u pages, stop %lums\n",
           endName(end), static_cast<unsigned long>(ms / 1000), static_cast<unsigned>(job.books),
           static_cast<unsigned>(job.skipped), static_cast<unsigned>(job.count.built),
           static_cast<unsigned>(job.count.ready), static_cast<unsigned>(job.count.failed),
           static_cast<unsigned>(job.count.pages), static_cast<unsigned long>(stopMs));
  LOG_INF(TAG, "%s", line);
  HalFile file = Storage.open(LOG_PATH, O_RDWR | O_CREAT | O_APPEND);
  if (!file) return;
  if (file.fileSize() > MAX_LOG_BYTES) {
    file.close();
    Storage.remove(LOG_PATH);
    file = Storage.open(LOG_PATH, O_RDWR | O_CREAT | O_APPEND);
    if (!file) return;
  }
  file.write(reinterpret_cast<const uint8_t*>(line), strlen(line));
  file.close();
}
}  // namespace

End run(GfxRenderer& renderer, const uint32_t stackBytes) {
  if (!SETTINGS.layOutWhileCharging || !Storage.ready() || !gpio.isUsbConnected()) return End::NotRun;

  job.renderer = &renderer;
  job.stop = false;
  job.finished = false;
  job.books = job.skipped = 0;
  job.count = {};
  const uint32_t startMs = millis();
  const auto orientation = renderer.getOrientation();
  // A task of its own: the main task's stack is too small for a chapter. Same priority, so the loop below keeps
  // reading Power between its pages.
  if (xTaskCreate(&worker, "ChargeLayout", stackBytes, nullptr, 1, nullptr) != pdPASS) {
    LOG_ERR(TAG, "No memory for the layout task");
    return End::NotRun;
  }

  End end = End::Done;
  CableWatch cable;
  PowerWatch power(SETTINGS.shortPowerPressWakes(), CrossPointSettings::POWER_BUTTON_LONG_PRESS_MS);
  uint32_t cableReadMs = startMs;
  uint32_t stopAtMs = 0;
  while (!job.finished.load()) {
    delay(20);
    gpio.update();
    const uint32_t now = millis();
    // Also after the cable went: the press still counts while the last page is finished.
    if (end != End::Woken && power.wake(gpio.isPressed(HalGPIO::BTN_POWER), now)) {
      end = End::Woken;
    } else if (end == End::Done && now - cableReadMs >= CABLE_READ_MS) {
      cableReadMs = now;
      if (cable.gone(gpio.isUsbConnected())) end = End::Unplugged;
    }
    if (end == End::Done) continue;
    if (!job.stop.exchange(true)) stopAtMs = now;
    if (now - stopAtMs >= STOP_WAIT_MS) {
      LOG_ERR(TAG, "The layout did not stop");
      return End::Stuck;
    }
  }
  renderer.setOrientation(orientation);
  const uint32_t endMs = millis();
  logRun(end, endMs - startMs, job.stop.load() ? endMs - stopAtMs : 0);
  return end;
}

}  // namespace charging_layout
