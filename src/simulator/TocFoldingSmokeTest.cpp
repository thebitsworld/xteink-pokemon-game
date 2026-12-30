#ifdef SIMULATOR
#include "TocFoldingSmokeTest.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstdlib>
#include <iterator>
#include <string>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/reader/EpubReaderActivity.h"
#include "activities/reader/EpubReaderChapterSelectionActivity.h"

extern ActivityManager activityManager;
extern MappedInputManager mappedInputManager;

namespace {
using Button = MappedInputManager::Button;
enum class Do : uint8_t { Tap, Hold, List, Reader, ForgetLevels, LevelsSaved };
struct Step {
  Do what;
  Button button = Button::Back;  // Tap, Hold
  int entry = 0;                 // List: the selected entry; Reader: the chapter file
  int rows = 0;                  // List
};

constexpr Step tap(const Button button) { return {Do::Tap, button}; }
constexpr Step hold() { return {Do::Hold, Button::Confirm}; }
constexpr Step list(const int entry, const int rows) { return {Do::List, Button::Back, entry, rows}; }
constexpr Step reader(const int spine) { return {Do::Reader, Button::Back, spine}; }

constexpr Step STEPS[] = {
    reader(0), tap(Button::Power), list(0, 6), {Do::LevelsSaved},
    // Nothing under the Foreword: the hold does nothing, its release opens nothing.
    hold(), list(0, 6),
    // Part 1 folds, the next entry is Part 2, which opens.
    tap(Button::Down), hold(), list(1, 4), tap(Button::Down), list(4, 4), tap(Button::Confirm), reader(4),
    // Still folded the next time.
    tap(Button::Power), list(4, 4), tap(Button::Up), list(1, 4),
    // Unfolded; then folded from a chapter inside, which selects the part.
    hold(), list(1, 6), tap(Button::Down), list(2, 6), hold(), list(1, 4), hold(), list(1, 6), tap(Button::Down),
    tap(Button::Confirm), reader(2), tap(Button::Power), list(2, 6), hold(), list(1, 4), tap(Button::Back), reader(2),
    // The chapter being read shows although its part is folded, also when the levels are read again.
    tap(Button::Power), list(2, 6), tap(Button::Back), reader(2), {Do::ForgetLevels}, tap(Button::Power), list(2, 6),
    {Do::LevelsSaved}, tap(Button::Down), tap(Button::Down), tap(Button::Confirm), reader(4), tap(Button::Power),
    list(4, 4)};
}  // namespace

// Folding the table of contents with the keys (PLAN 254), on the book of write_nested_contents_book(): 0 Foreword,
// 1 Part 1 (2 Chapter 1.1, 3 Chapter 1.2), 4 Part 2 (5 Chapter 2.1), a chapter file for each.
struct TocFoldingSmokeTest {
  static inline size_t step = 0;

  static void require(const bool ok, const std::string& message) {
    if (ok) return;
    LOG_ERR("SMOKE", "Contents folding, step %u: %s", static_cast<unsigned>(step), message.c_str());
    std::_Exit(2);
  }
  static std::string levelsFile() {
    return Epub::cachePathForFilePath(std::getenv("CROSSINK_SIMULATOR_SMOKE_BOOK"), "/.crosspoint") +
           BookMetadataCache::TOC_LEVELS_FILE;
  }

  // Whether the screen the step waits for is there; `state` is what is there instead.
  static bool shown(const Step& expected, std::string& state) {
    if (expected.what == Do::Reader) {
      if (!activityManager.isCurrentActivityNamed("EpubReader")) return false;
      auto& reader = *static_cast<EpubReaderActivity*>(activityManager.simulatorCurrentActivity());
      RenderLock lock;
      state = "chapter file " + std::to_string(reader.currentSpineIndex);
      return reader.lastRenderCompleteMs != 0 && reader.section && reader.currentSpineIndex == expected.entry;
    }
    if (!activityManager.isCurrentActivityNamed("EpubReaderChapterSelection")) return false;
    auto& list = *static_cast<EpubReaderChapterSelectionActivity*>(activityManager.simulatorCurrentActivity());
    RenderLock lock;
    state = "entry " + std::to_string(list.selectorIndex) + " of " + std::to_string(list.folding.rows()) + " rows";
    return list.uiReady && list.selectorIndex == expected.entry && list.folding.rows() == expected.rows;
  }

  static bool tick() {
    if (!std::getenv("CROSSINK_SIMULATOR_SMOKE_TOC_FOLDING")) return false;
    static unsigned long since = 0;
    static bool opened = false;
    static bool pressed = false;
    if (!opened) {
      opened = true;
      SETTINGS.shortPwrBtn = CrossPointSettings::SELECT_CHAPTER;
      activityManager.goToReader(std::getenv("CROSSINK_SIMULATOR_SMOKE_BOOK"), true);
      since = millis();
      return true;
    }
    const Step& now = STEPS[step];
    const unsigned long waited = millis() - since;
    switch (now.what) {
      case Do::Tap:
      case Do::Hold:
        if (!pressed) {
          mappedInputManager.simulatorInjectPress(now.button);
          pressed = true;
          since = millis();
          return true;
        }
        if (waited < (now.what == Do::Hold ? SETTINGS.getReaderButtonLongPressDuration() + 300u : 30u)) return true;
        mappedInputManager.simulatorInjectRelease(now.button);
        pressed = false;
        break;
      case Do::List:
      case Do::Reader: {
        // Time for a wrong screen to come, too.
        if (waited < 250) return true;
        std::string state = "another screen";
        if (!shown(now, state)) {
          require(waited < 10000, "expected " + std::string(now.what == Do::Reader ? "chapter file " : "entry ") +
                                      std::to_string(now.entry) + ", " + std::to_string(now.rows) + " rows; found " +
                                      state);
          return true;
        }
        break;
      }
      case Do::ForgetLevels:
        require(Storage.remove(levelsFile().c_str()), "the levels were not saved");
        break;
      case Do::LevelsSaved:
        require(Storage.exists(levelsFile().c_str()), "the levels were not saved");
        break;
    }
    since = millis();
    if (++step < std::size(STEPS)) return true;
    LOG_INF("SMOKE", "Simulator smoke test passed: contents folding");
    std::_Exit(0);
  }
};

bool tickTocFoldingSmokeTest() { return TocFoldingSmokeTest::tick(); }
#endif
