#ifdef SIMULATOR
#include "ChargingLayoutSmokeTest.h"

#include <AppVersion.h>
#include <ArduinoJson.h>
#include <Epub/Section.h>
#include <HalStorage.h>
#include <Logging.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "activities/ActivityManager.h"
#include "activities/reader/EpubReaderActivity.h"
#include "util/ChargingLayout.h"
#include "util/ChargingLayoutPolicy.h"

extern ActivityManager activityManager;
extern GfxRenderer renderer;

// Books laid out while the reader sleeps on a charger (ChargingLayout.h, PLAN 212): a stop keeps the pages so far, a
// run finishes every chapter, a second one has nothing to do, the settings stay, and the reader takes the chapters as
// they are instead of laying them out again.
struct ChargingLayoutSmokeTest {
  using Files = std::map<std::string, std::filesystem::file_time_type>;

  static void require(const bool ok, const char* message) {
    if (ok) return;
    LOG_ERR("SMOKE", "Charging layout: %s", message);
    std::_Exit(2);
  }
  // The chapters on the card, and when each was written.
  static Files chapters() {
    Files files;
    const std::filesystem::path root = std::filesystem::path(std::getenv("CROSSPOINT_SIM_SD")) / ".crosspoint";
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
      if (entry.is_regular_file() && entry.path().string().find("/layout/") != std::string::npos)
        files[entry.path().string()] = entry.last_write_time();
    }
    return files;
  }
  static std::string settings() {
    JsonDocument doc;
    SETTINGS.toJson(doc);
    std::string text;
    serializeJson(doc, text);
    return text;
  }
  static charging_layout::End run() {
    return charging_layout::run(renderer, 24576);
  }

  // What the card holds after `times` crashes in a row while `book` was laid out.
  static void crashIn(const std::string& book, const int times) {
    charging_layout::Tries tries;
    HalFile file = Storage.open(book.c_str(), O_RDONLY);
    require(static_cast<bool>(file), "the book is missing");
    tries.book = charging_layout::bookKey(book.c_str(), file.fileSize64(), file.modificationTime(), AppVersion::gitSha());
    for (int i = 1; i < times; ++i) {
      const uint32_t key = tries.book;
      tries.settleBook();
      tries.book = key;
    }
    HalFile mark = Storage.open("/.crosspoint/charge-layout-tries.bin", O_WRONLY | O_CREAT | O_TRUNC);
    require(mark && mark.write(reinterpret_cast<const uint8_t*>(&tries), sizeof(tries)) == sizeof(tries) && mark.close(),
            "the mark was not written");
  }

  static void prepare(const std::string& book) {
    APP_STATE.openEpubPath = book;
    SETTINGS.layOutWhileCharging = 0;
    require(run() == charging_layout::End::NotRun && chapters().empty(), "it ran while switched off");
    SETTINGS.layOutWhileCharging = 1;
    const std::string before = settings();

    // Stopped a few pages into the first chapter.
    static int polls;
    polls = 0;
    SectionBuildOptions options;
    options.shouldCancel = [](void*) { return ++polls > 60; };
    EpubReaderActivity::BookLayoutCount count;
    {
      RenderLock lock;
      require(EpubReaderActivity::layOutBook(book, renderer, options, count), "a stop counted as a failure");
    }
    const Files partial = chapters();
    require(count.built < CHAPTERS && partial.size() == count.built + 1, "a stop did not keep the pages so far");
    for (const auto& file : partial)
      require(file.first.size() > 4 && file.first.substr(file.first.size() - 4) == ".bin", "a stop left a loose file");

    // One crash in this book and it is tried again; after two the next layouts pass it by, until the book changes.
    crashIn(book, 1);
    require(run() == charging_layout::End::Done && chapters().size() == CHAPTERS, "one crash left the book out");
    for (const auto& file : chapters()) std::filesystem::remove(file.first);
    // A mark that cannot be written is the card's fault, and the book is not touched.
    const std::filesystem::path marks =
        std::filesystem::path(std::getenv("CROSSPOINT_SIM_SD")) / ".crosspoint/charge-layout-tries.bin";
    std::filesystem::remove(marks);
    std::filesystem::create_directory(marks);
    require(run() == charging_layout::End::CardFailed && chapters().empty(), "a card failure was not reported");
    std::filesystem::remove(marks);
    crashIn(book, 2);
    for (int i = 0; i < 2; ++i) {
      charging_layout::forgetTries();  // as on the way to sleep
      require(run() == charging_layout::End::Done && chapters().empty(), "a book that crashed was laid out again");
    }
    const std::filesystem::path file = std::filesystem::path(std::getenv("CROSSPOINT_SIM_SD")) / book.substr(1);
    std::filesystem::last_write_time(file, std::filesystem::last_write_time(file) + std::chrono::hours(1));

    require(run() == charging_layout::End::Done, "it did not finish");
    const Files done = chapters();
    require(done.size() == CHAPTERS, "chapters are missing");
    require(run() == charging_layout::End::Done && chapters() == done, "a second run laid chapters out again");
    require(settings() == before, "the settings changed");
    require(renderer.hasFrameBuffer(), "the frame buffer was not given back");
  }

  static bool tick() {
    if (!std::getenv("CROSSINK_SIMULATOR_SMOKE_CHARGING_LAYOUT")) return false;
    static bool opened = false;
    static unsigned long started = 0;
    static Files before;
    static int spine = 0;
    const std::string book = std::getenv("CROSSINK_SIMULATOR_SMOKE_BOOK");
    if (!opened) {
      opened = true;
      prepare(book);
      before = chapters();
      activityManager.goToReader(book, true);
      started = millis();
      return true;
    }
    require(millis() - started < 20000, "the reader did not show the book");
    if (!activityManager.isCurrentActivityNamed("EpubReader")) return true;
    auto& reader = *static_cast<EpubReaderActivity*>(activityManager.simulatorCurrentActivity());
    if (reader.lastRenderCompleteMs == 0) return true;
    for (; spine < static_cast<int>(CHAPTERS); ++spine) {
      {
        RenderLock lock;
        reader.section.reset();
        reader.currentSpineIndex = spine;
        reader.nextPageNumber = 0;
      }
      require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "a chapter was not drawn");
      RenderLock lock;
      require(reader.section && !reader.section->isBuilding() && !reader.section->isPartial() &&
                  reader.section->pageCount > 1,
              "the reader laid a chapter out again");
    }
    require(chapters() == before, "the reader wrote chapters again");
    LOG_INF("SMOKE", "Simulator smoke test passed: charging layout");
    std::_Exit(0);
  }

  static constexpr size_t CHAPTERS = 4;
};

bool tickChargingLayoutSmokeTest() { return ChargingLayoutSmokeTest::tick(); }
#endif
