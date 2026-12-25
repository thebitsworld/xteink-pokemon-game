#include "ComicConversion.h"

#if defined(CROSSINK_COMIC)

#include <Comic.h>
#include <ComicConvert.h>
#include <Epub/converters/ImageDecoderFactory.h>
#include <Epub/converters/ImageToFramebufferDecoder.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <OwnedFileSwap.h>
#include <Xtc.h>
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#ifndef SIMULATOR
#include <esp_heap_caps.h>
#include <freertos/idf_additions.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#include "util/BookListFacts.h"

extern GfxRenderer renderer;

namespace comic_convert {
namespace {

namespace cv = comic::convert;

constexpr const char* QUEUE_PATH = "/.crosspoint/comic_convert.txt";
constexpr const char* JOB_DIR = "/convert";  // under the comic's cache
constexpr uint32_t JOB_MAGIC = 0x32564343;   // "CCV2"
constexpr size_t JOB_BYTES = 4 + 2 + 2 + 4 + 4 + 4 + 8 + 3;
constexpr const char* OPTIONS_NAME = "/options.bin";  // under the job folder: what start() was given
constexpr const char* LAST_OPTIONS_PATH = "/.crosspoint/comic_convert_options.bin";  // the last start()'s options
constexpr int MAX_PAGE_FAILURES = 3;  // the same page failing this often stops the comic (card full, unreadable)
constexpr size_t MAX_GRAY_PIXELS = 4u * 1024u * 1024u;
#ifdef SIMULATOR
constexpr uint32_t TASK_STACK_BYTES = 64 * 1024;
#else
constexpr uint32_t TASK_STACK_BYTES = 32 * 1024;
#endif
// Priority 1, above core 0's idle task: the idle priority left the conversion about half the core (decodes 3 s ->
// 8 s on the Plus). The idle task, which feeds the task watchdog, gets the core at every SD transfer and at
// letIdleRun() between the steps of a page, none of which runs near the watchdog's 5 s (one did, starving IDLE0 on
// the Plus, 2026-12-12: packing 16 levels bit by bit into PSRAM).
constexpr int WORKER_PRIORITY = 1;

void letIdleRun() { delay(1); }

// comic::convert's long loops call this: a tick for the idle task every 200 ms (the task watchdog wants it within 5 s).
void yieldNow() {
  static unsigned long last = 0;
  const unsigned long now = millis();
  if (now - last >= 200) {
    last = now;
    delay(1);
  }
}

std::mutex mutex;  // guards queue, paused, shown
std::vector<std::string> queue;
bool pausedFlag = false;
Status shown;

std::atomic<bool> stopPage{false};    // the page in progress stops (input)
std::atomic<bool> allowed{false};     // left alone long enough, nothing blocking
std::atomic<bool> busy{false};        // a page is being converted
std::atomic<bool> readerOpen{false};  // a comic reader is open
std::atomic<bool> sleeping{false};
TaskHandle_t task = nullptr;

bool stopPolled() { return stopPage.load(std::memory_order_relaxed); }

void put32(uint8_t* out, const uint32_t v) {
  for (int i = 0; i < 4; i++) out[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t get32(const uint8_t* in) {
  return in[0] | (in[1] << 8) | (in[2] << 16) | (static_cast<uint32_t>(in[3]) << 24);
}

std::string cacheOf(const std::string& path) { return Xtc(path, "/.crosspoint").getCachePath(); }

void saveQueueLocked() {
  std::string text = pausedFlag ? "paused=1\n" : "paused=0\n";
  for (const auto& path : queue) text += path + "\n";
  OwnedFileSwap::save("CCV", QUEUE_PATH, reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

// Writes `length` bytes at `offset` of a file (created when missing).
bool writeAt(const std::string& path, const uint64_t offset, const void* data, const size_t length) {
  HalFile file = Storage.open(path.c_str(), O_RDWR | O_CREAT);
  if (!file) return false;
  const bool ok = file.seek64(offset) && file.write(data, length) == length;
  file.close();
  return ok;
}

bool readAll(const std::string& path, std::vector<uint8_t>& out) {
  HalFile file;
  if (!Storage.openFileForRead("CCV", path, file)) return false;
  out.resize(file.size());
  const bool ok = out.empty() || file.read(out.data(), out.size()) == static_cast<int>(out.size());
  file.close();
  return ok;
}

struct Job {
  std::string path;
  std::unique_ptr<Xtc> xtc;
  std::string cache;
  std::string dir;
  int screenWidth = 0;
  int screenHeight = 0;
  uint32_t pageCount = 0;
  uint32_t next = 0;  // the next CBZ page to convert
  uint32_t screens = 0;
  uint64_t dataEnd = cv::FIRST_PAGE_OFFSET;
  int failures = 0;
  Options options;

  std::string data() const { return dir + "/book.part"; }
  std::string table() const { return dir + "/table.bin"; }
  std::string map() const { return dir + "/map.bin"; }
  std::string state() const { return dir + "/job.bin"; }

  bool saveState() const {
    uint8_t bytes[JOB_BYTES];
    put32(bytes, JOB_MAGIC);
    bytes[4] = static_cast<uint8_t>(screenWidth);
    bytes[5] = static_cast<uint8_t>(screenWidth >> 8);
    bytes[6] = static_cast<uint8_t>(screenHeight);
    bytes[7] = static_cast<uint8_t>(screenHeight >> 8);
    put32(bytes + 8, pageCount);
    put32(bytes + 12, next);
    put32(bytes + 16, screens);
    put32(bytes + 20, static_cast<uint32_t>(dataEnd));
    put32(bytes + 24, static_cast<uint32_t>(dataEnd >> 32));
    bytes[28] = options.levels16 ? 1 : 0;
    bytes[29] = options.rightToLeft ? 1 : 0;
    bytes[30] = static_cast<uint8_t>(options.layout);
    return OwnedFileSwap::save("CCV", state(), bytes, sizeof(bytes));
  }

  bool loadState() {
    std::vector<uint8_t> bytes;
    if (!OwnedFileSwap::recover(state()) || !readAll(state(), bytes) || bytes.size() < JOB_BYTES) return false;
    if (get32(bytes.data()) != JOB_MAGIC) return false;
    const int w = bytes[4] | (bytes[5] << 8), h = bytes[6] | (bytes[7] << 8);
    if (w != screenWidth || h != screenHeight || get32(bytes.data() + 8) != pageCount) return false;
    // Other options than the work so far was made with: it starts again.
    if (bytes[28] != (options.levels16 ? 1 : 0) || bytes[29] != (options.rightToLeft ? 1 : 0) ||
        bytes[30] != static_cast<uint8_t>(options.layout)) {
      return false;
    }
    next = get32(bytes.data() + 12);
    screens = get32(bytes.data() + 16);
    dataEnd = get32(bytes.data() + 20) | (static_cast<uint64_t>(get32(bytes.data() + 24)) << 32);
    return next <= pageCount && dataEnd >= cv::FIRST_PAGE_OFFSET && Storage.exists(data().c_str());
  }

  // A fresh book file: the header (written again at the end) and the title and author.
  bool startFresh() {
    Storage.remove(data().c_str());
    Storage.remove(table().c_str());
    Storage.remove(map().c_str());
    next = 0;
    screens = 0;
    dataEnd = cv::FIRST_PAGE_OFFSET;
    uint8_t head[cv::FIRST_PAGE_OFFSET];
    cv::header(head, 0, options.rightToLeft, 0, 0);
    cv::metadata(head + cv::HEADER_BYTES, xtc->getTitle(), xtc->getAuthor());
    return writeAt(data(), 0, head, sizeof(head)) && saveState();
  }
};

std::unique_ptr<Job> openJob(const std::string& path) {
  auto job = std::make_unique<Job>();
  job->path = path;
  job->xtc = std::make_unique<Xtc>(path, "/.crosspoint");
  job->xtc->setComicSourceOnly(true);
  if (!job->xtc->load() || !job->xtc->isComic()) {
    LOG_ERR("CCV", "Cannot open the comic: %s", path.c_str());
    return nullptr;
  }
  job->xtc->setupCacheDir();
  job->cache = job->xtc->getCachePath();
  job->dir = job->cache + JOB_DIR;
  Storage.mkdir(job->dir.c_str());
  // Screens are made for the reader held upright.
  const int w = renderer.getScreenWidth(), h = renderer.getScreenHeight();
  job->screenWidth = std::min(w, h);
  job->screenHeight = std::max(w, h);
  job->pageCount = job->xtc->getPageCount();
  {
    std::vector<uint8_t> bytes;
    if (readAll(job->dir + OPTIONS_NAME, bytes) && bytes.size() >= 3) {
      job->options.levels16 = bytes[0] != 0 && renderer.gray16Enabled();
      job->options.rightToLeft = bytes[1] != 0;
      job->options.layout = bytes[2] <= 2 ? static_cast<Layout>(bytes[2]) : Layout::Mix;
    }
  }
  if (job->loadState()) {
    LOG_INF("CCV", "Going on with %s at page %u of %u (%u screens)", path.c_str(), static_cast<unsigned>(job->next),
            static_cast<unsigned>(job->pageCount), static_cast<unsigned>(job->screens));
  } else if (!job->startFresh()) {
    LOG_ERR("CCV", "Cannot start the book file: %s", job->data().c_str());
    return nullptr;
  } else {
    LOG_INF("CCV", "Converting %s: %u pages, screens %dx%d, %d levels, %s, layout %u", path.c_str(),
            static_cast<unsigned>(job->pageCount), job->screenWidth, job->screenHeight, job->options.levels16 ? 16 : 4,
            job->options.rightToLeft ? "right to left" : "left to right", static_cast<unsigned>(job->options.layout));
  }
  return job;
}

enum class Result : uint8_t { Converted, Stopped, Failed };

// The page's gray at the size it is worked at: its own pixels, smaller when that is far past what a screen needs
// (twice the screen across, the screen turned for a double page) or more than MAX_GRAY_PIXELS. Null when the
// page cannot be decoded (*stopped when it gave way to input).
uint8_t* decodeGray(const Job& job, const uint32_t page, int& width, int& height, bool& stopped) {
  stopped = false;
  uint16_t sourceWidth = 0, sourceHeight = 0;
  if (!job.xtc->comicPageSize(page, sourceWidth, sourceHeight) || sourceWidth == 0 || sourceHeight == 0) {
    return nullptr;
  }
  const char* entry = job.xtc->comicPageEntry(page);
  std::string ext = entry ? std::string(entry) : std::string();
  ext = ext.substr(ext.find_last_of('.') == std::string::npos ? ext.size() : ext.find_last_of('.'));
  for (char& c : ext) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  if (ext != ".jpg" && ext != ".jpeg" && ext != ".png") return nullptr;  // only these decode without drawing

  const bool turned = job.options.layout == Layout::Landscape ||
                     (job.options.layout == Layout::Mix && comic::isDoublePage(sourceWidth, sourceHeight));
  const double across = 2.0 * (turned ? job.screenHeight : job.screenWidth);
  double scale = std::min(1.0, across / sourceWidth);
  const double pixels = static_cast<double>(sourceWidth) * sourceHeight * scale * scale;
  if (pixels > MAX_GRAY_PIXELS) scale *= std::sqrt(MAX_GRAY_PIXELS / pixels);
  width = std::max(1, static_cast<int>(sourceWidth * scale));
  height = std::max(1, static_cast<int>(sourceHeight * scale));

  size_t size = 0;
  uint8_t* source = job.xtc->readComicPage(page, &size);
  if (!source) return nullptr;
  auto* gray = static_cast<uint8_t*>(malloc(static_cast<size_t>(width) * height));
  if (!gray) {
    free(source);
    LOG_ERR("CCV", "page %u: no memory for %dx%d", static_cast<unsigned>(page), width, height);
    return nullptr;
  }
  memset(gray, 0xFF, static_cast<size_t>(width) * height);
  RenderConfig config;
  config.sourceData = source;
  config.sourceSize = size;
  config.x = 0;
  config.y = 0;
  config.maxWidth = width;
  config.maxHeight = height;
  config.useExactDimensions = true;
  config.useGrayscale = true;
  config.useDithering = true;
  config.cacheOnly = true;
  config.grayOnly = true;
  config.grayMap = gray;
  config.shouldStop = &stopPolled;
  const std::string name = "page" + ext;
  ImageToFramebufferDecoder* decoder = ImageDecoderFactory::getDecoder(name);
  const bool ok = decoder && decoder->decodeToFramebuffer(name, renderer, config);
  free(source);
  if (!ok) {
    stopped = stopPolled();
    free(gray);
    return nullptr;
  }
  return gray;
}

// A screen record (624 KB at 16 levels on the Plus) in 32 KB writes: each write holds the card's lock, and the
// conversion now runs while the reader is in use (its own reads wait one chunk, not the whole record).
bool writeChunked(HalFile& file, const uint8_t* bytes, const size_t size) {
  constexpr size_t CHUNK = 32 * 1024;
  for (size_t at = 0; at < size; at += CHUNK) {
    const size_t n = std::min(CHUNK, size - at);
    if (file.write(bytes + at, n) != n) return false;
    yieldNow();
  }
  return true;
}

Result convertPage(Job& job) {
  const uint32_t page = job.next;
  const unsigned long started = millis();
  int width = 0, height = 0;
  bool stopped = false;
  uint8_t* gray = decodeGray(job, page, width, height, stopped);
  letIdleRun();
  if (stopped) return Result::Stopped;
  std::vector<cv::Screen> screens;
  if (!gray) {
    // An unreadable or undrawable page: one white screen, so the pages after it stay in step.
    LOG_ERR("CCV", "page %u: not decoded, a blank screen instead", static_cast<unsigned>(page));
    width = job.screenWidth;
    height = job.screenHeight;
    gray = static_cast<uint8_t*>(malloc(static_cast<size_t>(width) * height));
    if (!gray) return Result::Failed;
    memset(gray, 0xFF, static_cast<size_t>(width) * height);
    screens.push_back(cv::Screen{comic::Rect{0, 0, width, height}, false});
  } else {
    std::vector<comic::Rect> panels;
    if (!comic::isDoublePage(width, height)) {
      // Panels are found at the size the CBZ reader finds them (the page fitted to the screen).
      const comic::Rect fit = comic::fitRect(width, height, job.screenWidth, job.screenHeight);
      std::vector<uint8_t> values(static_cast<size_t>(fit.width) * fit.height);
      cv::panelValues(gray, width, height, fit.width, fit.height, values.data());
      panels = comic::findPanels(values.data(), fit.width, fit.height, job.options.rightToLeft);
      const double k = static_cast<double>(width) / fit.width;
      for (comic::Rect& r : panels) {
        r = comic::Rect{static_cast<int>(r.x * k), static_cast<int>(r.y * k), static_cast<int>(r.width * k + 0.999),
                        static_cast<int>(r.height * k + 0.999)};
      }
    }
    screens = cv::planPage(width, height, panels, static_cast<cv::Layout>(job.options.layout), job.options.rightToLeft);
    letIdleRun();
  }
  const unsigned long decoded = millis();
  if (job.screens + screens.size() > cv::MAX_SCREENS) {
    free(gray);
    LOG_ERR("CCV", "More than %u screens: stopping", static_cast<unsigned>(cv::MAX_SCREENS));
    return Result::Failed;
  }

  const size_t bits = cv::xthBytes(job.screenWidth, job.screenHeight);
  const size_t levels = job.options.levels16 ? cv::levelBytes(job.screenWidth, job.screenHeight) : 0;
  std::vector<uint8_t> screen;
  std::vector<uint8_t> record;
  bool ok = true;
  HalFile data = Storage.open(job.data().c_str(), O_RDWR | O_CREAT);
  HalFile table = Storage.open(job.table().c_str(), O_RDWR | O_CREAT);
  ok = data && table && data.seek64(job.dataEnd) &&
       table.seek64(static_cast<uint64_t>(job.screens) * cv::TABLE_ENTRY_BYTES);
  uint64_t offset = job.dataEnd;
  uint32_t written = 0;
  if (ok) {
    screen.resize(static_cast<size_t>(job.screenWidth) * job.screenHeight);
    record.resize(cv::PAGE_HEADER_BYTES + bits + levels);
  }
  for (size_t i = 0; ok && i < screens.size(); i++) {
    if (stopPolled()) {
      stopped = true;
      break;
    }
    cv::drawScreen(gray, width, height, screens[i], job.screenWidth, job.screenHeight, screen.data());
    letIdleRun();
    cv::pageHeader(record.data(), job.screenWidth, job.screenHeight);
    if (levels > 0) {
      // The XTH bits, then the 16 levels (the reader reads them past the bits on a panel with 16 levels).
      cv::packLevels(screen.data(), job.screenWidth, job.screenHeight, record.data() + cv::PAGE_HEADER_BYTES,
                     record.data() + cv::PAGE_HEADER_BYTES + bits);
    } else {
      cv::packXth(screen.data(), job.screenWidth, job.screenHeight, record.data() + cv::PAGE_HEADER_BYTES);
    }
    uint8_t entry[cv::TABLE_ENTRY_BYTES];
    cv::tableEntry(entry, offset, static_cast<uint32_t>(record.size()), job.screenWidth, job.screenHeight);
    ok = writeChunked(data, record.data(), record.size()) && table.write(entry, sizeof(entry)) == sizeof(entry);
    offset += record.size();
    written++;
    letIdleRun();
  }
  if (data) data.close();
  if (table) table.close();
  free(gray);
  if (stopped) return Result::Stopped;
  uint8_t first[4];
  put32(first, job.screens);
  ok = ok && writeAt(job.map(), static_cast<uint64_t>(page) * 4, first, sizeof(first));
  if (!ok) {
    LOG_ERR("CCV", "page %u: writing failed", static_cast<unsigned>(page));
    return Result::Failed;
  }
  job.screens += written;
  job.dataEnd = offset;
  job.next = page + 1;
  if (!job.saveState()) return Result::Failed;
  LOG_INF("CCV", "page %u: %u screens, decoded in %lu ms, written in %lu ms", static_cast<unsigned>(page),
          static_cast<unsigned>(written), decoded - started, millis() - decoded);
  return Result::Converted;
}

// The chapters, the page table and the header; then the book takes its place in the cache.
bool finish(Job& job) {
  std::vector<uint8_t> mapBytes;
  if (!readAll(job.map(), mapBytes) || mapBytes.size() < static_cast<size_t>(job.pageCount) * 4) return false;
  const auto firstScreen = [&](const uint32_t page) {
    return page < job.pageCount ? get32(mapBytes.data() + static_cast<size_t>(page) * 4) : job.screens;
  };
  HalFile data = Storage.open(job.data().c_str(), O_RDWR);
  if (!data || !data.seek64(job.dataEnd)) return false;
  bool ok = true;
  uint64_t position = job.dataEnd;
  uint64_t chapterOffset = 0;
  const size_t chapters = job.xtc->getChapterCount();
  if (chapters > 0) {
    chapterOffset = position;
    uint8_t row[cv::CHAPTER_ROW_BYTES];
    for (size_t i = 0; ok && i < chapters; i++) {
      xtc::ChapterInfo chapter{};
      if (!job.xtc->getChapter(i, chapter)) continue;
      const uint32_t first = firstScreen(chapter.startPage);
      const uint32_t end = firstScreen(chapter.endPage + 1u);
      if (end <= first) continue;
      cv::chapterRow(row, chapter.name, first, end - 1);
      ok = data.write(row, sizeof(row)) == sizeof(row);
      position += sizeof(row);
    }
    memset(row, 0, sizeof(row));
    ok = ok && data.write(row, sizeof(row)) == sizeof(row);
    position += sizeof(row);
  }
  const uint64_t tableOffset = position;
  HalFile table;
  ok = ok && Storage.openFileForRead("CCV", job.table(), table);
  std::vector<uint8_t> chunk(4096);
  uint64_t left = static_cast<uint64_t>(job.screens) * cv::TABLE_ENTRY_BYTES;
  while (ok && left > 0) {
    const size_t n = static_cast<size_t>(std::min<uint64_t>(left, chunk.size()));
    ok = table.read(chunk.data(), n) == static_cast<int>(n) && data.write(chunk.data(), n) == n;
    left -= n;
  }
  if (table) table.close();
  uint8_t head[cv::HEADER_BYTES];
  cv::header(head, job.screens, job.options.rightToLeft, tableOffset, chapterOffset);
  ok = ok && data.seek64(0) && data.write(head, sizeof(head)) == sizeof(head);
  data.close();
  if (!ok) return false;
  const std::string book = job.xtc->convertedPath();
  const std::string map = job.cache + "/" + Xtc::CONVERTED_MAP_NAME;
  Storage.remove(map.c_str());
  Storage.remove(book.c_str());
  Storage.remove((job.cache + "/progress_panels.bin").c_str());
  tab_screens::bookChanged(job.cache);  // its progress is gone, even if a rename below fails
  if (!Storage.rename(job.map().c_str(), map.c_str()) || !Storage.rename(job.data().c_str(), book.c_str())) {
    return false;
  }
  tab_screens::bookChanged(job.cache);  // its progress counts the converted screens from now on
  Storage.remove(job.table().c_str());
  Storage.remove(job.state().c_str());
  Storage.remove((job.dir + OPTIONS_NAME).c_str());
  Storage.rmdir(job.dir.c_str());
  LOG_INF("CCV", "Done: %s, %u pages into %u screens", job.path.c_str(), static_cast<unsigned>(job.pageCount),
          static_cast<unsigned>(job.screens));
  return true;
}

void publish(const Job* job, const bool working) {
  std::lock_guard<std::mutex> lock(mutex);
  shown.active = !queue.empty();
  shown.paused = pausedFlag;
  shown.working = working;
  shown.queued = static_cast<uint8_t>(std::min<size_t>(255, queue.empty() ? 0 : queue.size() - 1));
  if (job) {
    shown.path = job->path;
    shown.title = job->xtc->getTitle();
    shown.pagesDone = job->next;
    shown.pageCount = job->pageCount;
    shown.screens = job->screens;
  } else if (queue.empty()) {
    shown.path.clear();
    shown.title.clear();
    shown.pagesDone = shown.pageCount = shown.screens = 0;
  }
}

void dropFromQueue(const std::string& path) {
  std::lock_guard<std::mutex> lock(mutex);
  queue.erase(std::remove(queue.begin(), queue.end(), path), queue.end());
  saveQueueLocked();
}

void workerMain(void*) {
  std::unique_ptr<Job> job;
  for (;;) {
    delay(250);
    std::string front;
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (!queue.empty()) front = queue.front();
    }
    if (front.empty()) {
      if (job) {
        job.reset();
        publish(nullptr, false);
      }
      continue;
    }
    if (job && job->path != front) job.reset();  // taken off the queue
    bool paused;
    {
      std::lock_guard<std::mutex> lock(mutex);
      paused = pausedFlag;
    }
    if (paused || !allowed.load() || sleeping.load()) continue;
    if (!job) {
      busy = true;
      job = openJob(front);
      busy = false;
      if (!job) {
        dropFromQueue(front);
        std::lock_guard<std::mutex> lock(mutex);
        shown.failed = true;
        continue;
      }
      publish(job.get(), false);
    }
    stopPage = false;
    if (!allowed.load()) continue;
    busy = true;
    publish(job.get(), true);
    Result result = Result::Converted;
    bool done = false;
    if (job->next < job->pageCount) {
      result = convertPage(*job);
    } else {
      done = finish(*job);
      if (!done) result = Result::Failed;
    }
    busy = false;
    if (result == Result::Failed && ++job->failures < MAX_PAGE_FAILURES) result = Result::Stopped;  // tried again
    if (result == Result::Converted) job->failures = 0;
    if (done || result == Result::Failed) {
      if (!done) LOG_ERR("CCV", "Stopped converting %s", job->path.c_str());
      dropFromQueue(job->path);
      {
        std::lock_guard<std::mutex> lock(mutex);
        shown.failed = !done;
      }
      job.reset();
      publish(nullptr, false);
      continue;
    }
    publish(job.get(), false);
  }
}

void ensureTask() {
  if (task) return;
  cv::setYieldHook(&yieldNow);
#ifdef SIMULATOR
  xTaskCreate(&workerMain, "ComicConvert", TASK_STACK_BYTES, nullptr, WORKER_PRIORITY, &task);
#else
  // PSRAM stack (the AI tasks do the same): internal RAM is short while a big comic is open.
  if (xTaskCreatePinnedToCoreWithCaps(&workerMain, "ComicConvert", TASK_STACK_BYTES, nullptr, WORKER_PRIORITY, &task, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    task = nullptr;
  }
#endif
  if (!task) LOG_ERR("CCV", "Cannot start the conversion task");
}

}  // namespace

void begin() {
  std::vector<uint8_t> bytes;
  OwnedFileSwap::recover(QUEUE_PATH);
  if (!Storage.exists(QUEUE_PATH) || !readAll(QUEUE_PATH, bytes)) return;  // never queued: nothing to log
  std::lock_guard<std::mutex> lock(mutex);
  size_t start = 0;
  const std::string text(bytes.begin(), bytes.end());
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(start, end - start);
    if (line == "paused=1") {
      pausedFlag = true;
    } else if (!line.empty() && line[0] == '/' && Storage.exists(line.c_str())) {
      queue.push_back(line);
    }
    start = end + 1;
  }
  shown.active = !queue.empty();
  shown.paused = pausedFlag;
  if (!queue.empty()) {
    shown.path = queue.front();
    ensureTask();
  }
}

bool levels16Available() { return renderer.gray16Enabled(); }

namespace {
bool readOptions(const std::string& file, Options& options) {
  std::vector<uint8_t> bytes;
  OwnedFileSwap::recover(file);
  if (!Storage.exists(file.c_str()) || !readAll(file, bytes) || bytes.size() < 3 || bytes[2] > 2) return false;
  options.levels16 = bytes[0] != 0 && levels16Available();
  options.rightToLeft = bytes[1] != 0;
  options.layout = static_cast<Layout>(bytes[2]);
  return true;
}
}  // namespace

Options savedOptions(const std::string& path) {
  Options options;
  // This comic's own (a conversion begun and stopped: the same options go on from where it was), else the last
  // ones chosen for any comic, else the defaults.
  if (readOptions(cacheOf(path) + JOB_DIR + OPTIONS_NAME, options)) return options;
  readOptions(LAST_OPTIONS_PATH, options);
  return options;
}

bool start(const std::string& path, const Options& options) {
  if (stateOf(path) == BookState::Done) return true;
  {
    // The options go beside the job; a job already begun with others starts again (Job::loadState).
    const std::string dir = cacheOf(path) + JOB_DIR;
    Storage.mkdir(cacheOf(path).c_str());
    Storage.mkdir(dir.c_str());
    const uint8_t bytes[3] = {static_cast<uint8_t>(options.levels16 && levels16Available() ? 1 : 0),
                              static_cast<uint8_t>(options.rightToLeft ? 1 : 0), static_cast<uint8_t>(options.layout)};
    if (!OwnedFileSwap::save("CCV", dir + OPTIONS_NAME, bytes, sizeof(bytes))) return false;
    OwnedFileSwap::save("CCV", LAST_OPTIONS_PATH, bytes, sizeof(bytes));
  }
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (std::find(queue.begin(), queue.end(), path) == queue.end()) queue.push_back(path);
    shown.failed = false;
    shown.active = true;
    if (shown.path.empty()) shown.path = path;
    saveQueueLocked();
  }
  ensureTask();
  return task != nullptr;
}

void stop(const std::string& path) {
  bool current = false;
  {
    std::lock_guard<std::mutex> lock(mutex);
    current = !queue.empty() && queue.front() == path;
  }
  if (current) stopPage = true;
  dropFromQueue(path);
  for (int i = 0; current && busy.load() && i < 100; i++) delay(20);
  publish(nullptr, false);
}

bool removeConverted(const std::string& path) {
  stop(path);
  const std::string cache = cacheOf(path);
  Storage.remove((cache + "/" + Xtc::CONVERTED_MAP_NAME).c_str());
  Storage.remove((cache + "/progress_panels.bin").c_str());
  const std::string book = cache + "/" + Xtc::CONVERTED_NAME;
  const bool removed = Storage.remove(book.c_str()) || !Storage.exists(book.c_str());
  tab_screens::bookChanged(cache);  // its progress counts the comic's own pages again
  return removed;
}

void setPaused(const bool paused) {
  std::lock_guard<std::mutex> lock(mutex);
  pausedFlag = paused;
  shown.paused = paused;
  if (paused) stopPage = true;
  saveQueueLocked();
}

BookState stateOf(const std::string& path) {
  {
    std::lock_guard<std::mutex> lock(mutex);
    const auto at = std::find(queue.begin(), queue.end(), path);
    if (at == queue.begin() && at != queue.end()) return BookState::Converting;
    if (at != queue.end()) return BookState::Queued;
  }
  const std::string book = cacheOf(path) + "/" + Xtc::CONVERTED_NAME;
  return Storage.exists(book.c_str()) ? BookState::Done : BookState::None;
}

Status status() {
  std::lock_guard<std::mutex> lock(mutex);
  Status s = shown;
  // Between two pages it is still at work: "waits" only while something holds it (a comic open, USB Drive).
  if (s.active && !s.paused && allowed.load()) s.working = true;
  return s;
}

void tick(const bool userInput, const bool blocked) {
  if (userInput) sleeping = false;  // awake again (the simulator's deep sleep returns)
  if (blocked && allowed.load()) {
    // USB Drive is taking the card: the page in progress stops and lets go of it first.
    allowed = false;
    stopPage = true;
    for (int i = 0; busy.load() && i < 150; i++) delay(20);
  }
  allowed = !blocked && !readerOpen.load() && !sleeping.load();
}

void setComicReaderOpen(const bool open) {
  readerOpen = open;
  if (open) stopPage = true;
}

bool working() { return busy.load(); }

bool holdsFullClock() {
  std::lock_guard<std::mutex> lock(mutex);
  return !queue.empty() && !pausedFlag;
}

bool keepsAwake(const bool usbConnected) {
  if (!usbConnected) return false;
  std::lock_guard<std::mutex> lock(mutex);
  return !queue.empty() && !pausedFlag;
}

void suspendForSleep() {
  sleeping = true;
  stopPage = true;
  for (int i = 0; busy.load() && i < 150; i++) delay(20);
}

}  // namespace comic_convert

#else  // !CROSSINK_COMIC

namespace comic_convert {
void begin() {}
bool start(const std::string&, const Options&) { return false; }
bool levels16Available() { return false; }
Options savedOptions(const std::string&) { return {}; }
bool holdsFullClock() { return false; }
void stop(const std::string&) {}
bool removeConverted(const std::string&) { return false; }
void setPaused(bool) {}
BookState stateOf(const std::string&) { return BookState::None; }
Status status() { return {}; }
void tick(bool, bool) {}
void setComicReaderOpen(bool) {}
bool working() { return false; }
bool keepsAwake(bool) { return false; }
void suspendForSleep() {}
}  // namespace comic_convert

#endif
