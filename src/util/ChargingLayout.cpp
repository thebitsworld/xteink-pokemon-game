#include "ChargingLayout.h"

#include <AppVersion.h>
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
constexpr char TRIES_PATH[] = "/.crosspoint/charge-layout-tries.bin";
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
  uint32_t leftOut = 0;  // crashed earlier
  bool cardFailed = false;
  EpubReaderActivity::BookLayoutCount count;
};
Job job;

bool writeTries(const Tries& tries) {
  HalFile file = Storage.open(TRIES_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const bool written = file.write(reinterpret_cast<const uint8_t*>(&tries), sizeof(tries)) == sizeof(tries);
  const bool synced = file.sync();
  return file.close() && written && synced;
}

Tries readTries() {
  Tries tries;
  if (!Storage.exists(TRIES_PATH)) return tries;
  HalFile file = Storage.open(TRIES_PATH, O_RDONLY);
  if (!file || file.read(&tries, sizeof(tries)) != static_cast<int>(sizeof(tries)) || !tries.valid()) {
    tries = {};
    tries.running = 1;  // cut short while it was written: as a try that never ended
  }
  return tries;
}

uint32_t keyOf(const std::string& path) {
  HalFile file = Storage.open(path.c_str(), O_RDONLY);
  return bookKey(path.c_str(), file ? file.fileSize64() : 0, file ? file.modificationTime() : 0, AppVersion::gitSha());
}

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
  Tries tries = readTries();
  tries.settleBook();
  uint32_t failedInARow = 0;
  for (const auto& path : books) {
    if (job.stop.load()) break;
    const uint32_t key = keyOf(path);
    if (tries.leavesOut(key)) {
      LOG_INF(TAG, "Left out, it crashed or hung twice: %s", path.c_str());
      ++job.leftOut;
      continue;
    }
    // On the card before the book is touched: a crash leaves it there.
    tries.book = key;
    if (!writeTries(tries)) {
      job.cardFailed = true;
      return;
    }
    ++job.books;
    LOG_INF(TAG, "Book %u of %u: %s", static_cast<unsigned>(job.books), static_cast<unsigned>(books.size()),
            path.c_str());
    if (EpubReaderActivity::layOutBook(path, *job.renderer, options, job.count)) {
      failedInARow = 0;
      if (!job.stop.load()) tries.finished(key);
      continue;
    }
    ++job.skipped;
    // Two books that fail one after the other point to the card or the memory, not to the books.
    if (++failedInARow >= 2) break;
  }
  if (tries.book != 0) {
    tries.book = 0;
    job.cardFailed = !writeTries(tries);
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
    case End::TimedOut:
      return "time limit or reminder";
    case End::CardFailed:
      return "card failure";
    default:
      return "-";
  }
}

void logRun(const Trigger trigger, const End end, const uint32_t ms, const uint32_t stopMs) {
  char line[220];
  snprintf(line, sizeof(line), "%s%s: %lus, books %u (gave up %u, left out %u), chapters %u new %u ready %u failed, %u pages, stop %lums",
           trigger == Trigger::PluggedInAsleep ? "plugged in asleep, " : "", endName(end), static_cast<unsigned long>(ms / 1000), static_cast<unsigned>(job.books),
           static_cast<unsigned>(job.skipped), static_cast<unsigned>(job.leftOut), static_cast<unsigned>(job.count.built),
           static_cast<unsigned>(job.count.ready), static_cast<unsigned>(job.count.failed),
           static_cast<unsigned>(job.count.pages), static_cast<unsigned long>(stopMs));
  note(line);
}
}  // namespace

void note(const char* text) {
  LOG_INF(TAG, "%s", text);
  HalFile file = Storage.open(LOG_PATH, O_RDWR | O_CREAT | O_APPEND);
  if (!file) return;
  if (file.fileSize() > MAX_LOG_BYTES) {
    file.close();
    Storage.remove(LOG_PATH);
    file = Storage.open(LOG_PATH, O_RDWR | O_CREAT | O_APPEND);
    if (!file) return;
  }
  file.write(reinterpret_cast<const uint8_t*>(text), strlen(text));
  file.write(reinterpret_cast<const uint8_t*>("\n"), 1);
  file.close();
}

bool startTry() {
  Tries tries = readTries();
  if (!tries.another()) {
    LOG_INF(TAG, "No other try before the reader is used (%u so far, running %u)", tries.count, tries.running);
    return false;
  }
  ++tries.count;
  tries.running = 1;
  return writeTries(tries);
}

void endTry() {
  Tries tries = readTries();
  tries.running = 0;
  writeTries(tries);
}

void forgetTries() {
  if (!Storage.ready() || !Storage.exists(TRIES_PATH)) return;
  Tries tries = readTries();
  if (tries.count == 0 && tries.running == 0) return;
  tries.count = tries.running = 0;
  writeTries(tries);
}

// When the press was made: the button capture hands it over later (after the card started, say).
static uint32_t pressTimeMs() {
#ifdef SIMULATOR
  return millis();
#else
  return gpio.buttonSampleTime();
#endif
}

bool powerWakes(const bool shortPressWakes) {
  PowerWatch power(shortPressWakes, CrossPointSettings::POWER_BUTTON_LONG_PRESS_MS, true);
  for (int up = 0; up < 3;) {
    gpio.update();
    const bool pressed = gpio.isPressed(HalGPIO::BTN_POWER);
    if (power.wake(pressed, pressTimeMs())) return true;
    up = pressed ? 0 : up + 1;
    delay(10);
  }
  return false;
}

End run(GfxRenderer& renderer, const uint32_t stackBytes, const Trigger trigger, const uint64_t reminderMs) {
  if (!SETTINGS.layOutWhileCharging || !Storage.ready() || !gpio.isUsbConnected()) return End::NotRun;

  job.renderer = &renderer;
  job.stop = false;
  job.finished = false;
  job.books = job.skipped = job.leftOut = 0;
  job.cardFailed = false;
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
  PowerWatch power(SETTINGS.shortPowerPressWakes(), CrossPointSettings::POWER_BUTTON_LONG_PRESS_MS,
                   trigger == Trigger::PluggedInAsleep);
  uint32_t cableReadMs = startMs;
  uint32_t stopAtMs = 0;
  const uint32_t limitMs = runLimitMs(trigger == Trigger::PluggedInAsleep, reminderMs);
  while (!job.finished.load()) {
    delay(20);
    gpio.update();
    const uint32_t now = millis();
    // Also after the cable went: the press still counts while the last page is finished.
    if (end != End::Woken && power.wake(gpio.isPressed(HalGPIO::BTN_POWER), pressTimeMs())) {
      end = End::Woken;
    } else if (end == End::Done && now - cableReadMs >= CABLE_READ_MS) {
      cableReadMs = now;
      if (cable.gone(gpio.isUsbConnected())) end = End::Unplugged;
      else if (limitMs != 0 && now - startMs >= limitMs) end = End::TimedOut;
    }
    if (end == End::Done) continue;
    if (!job.stop.exchange(true)) stopAtMs = now;
    if (now - stopAtMs >= STOP_WAIT_MS) {
      LOG_ERR(TAG, "The layout did not stop");
      return end == End::Woken ? End::StuckWoken : End::Stuck;
    }
  }
  if (end == End::Done && job.cardFailed) end = End::CardFailed;
  renderer.setOrientation(orientation);
  const uint32_t endMs = millis();
  logRun(trigger, end, endMs - startMs, job.stop.load() ? endMs - stopAtMs : 0);
  return end;
}

}  // namespace charging_layout
