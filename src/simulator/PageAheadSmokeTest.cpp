#ifdef SIMULATOR
#include "PageAheadSmokeTest.h"

#include <Epub/Page.h>
#include <Logging.h>
#include <esp_heap_caps.h>

#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>

#include "ClippingStore.h"
#include "CrossPointSettings.h"
#include "activities/ActivityManager.h"
#include "activities/reader/EpubReaderActivity.h"
#include "activities/reader/PageAhead.h"

#if CROSSINK_PAGE_AHEAD
extern ActivityManager activityManager;
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;

// The next page's text drawn while the reader reads (PageAhead.h, PLAN 214): turns use it, every plane is the one the
// turn would have drawn, the whole page is the one a plain repaint draws, and changes in between drop it.
struct PageAheadSmokeTest {
  using Step = std::function<bool()>;  // true once done

  static void require(const bool ok, const char* message) {
    if (ok) return;
    LOG_ERR("SMOKE", "Page ahead: %s", message);
    std::_Exit(2);
  }
  static EpubReaderActivity& reader() {
    require(activityManager.isCurrentActivityNamed("EpubReader"), "not in the reader");
    return *static_cast<EpubReaderActivity*>(activityManager.simulatorCurrentActivity());
  }
  static bool ready(EpubReaderActivity& r) {
    return r.section && !r.sectionBuildWantsTick() && !r.pendingBookmarkFeedback &&
           r.pageAhead.holds(r.pageAheadKey(r.section->currentPage + 1), false);
  }
  static std::vector<uint8_t> frame() {
    const auto* bytes = renderer.getFrameBuffer();
    return {bytes, bytes + renderer.getBufferSize()};
  }
  static void repaint() {
    require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "repaint failed");
  }

  static Step waitReady(const char* what) {
    return [what] {
      RenderLock lock(RenderLock::Mode::Try);
      if (!lock.ownsLock()) return false;
      reader().pagesUntilFullRefresh = 10;  // a cleanup turn draws its own gray planes
      if (!ready(reader())) return false;
      LOG_INF("SMOKE", "Page ahead ready: %s", what);
      return true;
    };
  }
  static Step act(std::function<void(EpubReaderActivity&)> action) {
    return [action] {
      action(reader());
      return true;
    };
  }
  // A forward turn; `served` tells whether it must use the page drawn ahead, `gray` whether that has gray planes.
  static void addTurn(std::vector<Step>& steps, const char* what, const bool served, const bool gray) {
    static int page;
    static unsigned long rendered;
    static unsigned turns, same;
    steps.push_back([=] {
      auto& r = reader();
      RenderLock lock;
      page = r.section->currentPage;
      rendered = r.lastRenderCompleteMs;
      turns = PageAhead::turnsServed;
      same = PageAhead::samePlanes;
      require(!served || (r.pageAhead.lsb() != nullptr) == gray, "wrong planes for the next page");
      lock.unlock();
      r.requestManualPageTurn(true, "front");
      return true;
    });
    steps.push_back([=] {
      std::vector<uint8_t> turned;
      {
        RenderLock lock(RenderLock::Mode::Try);
        auto& r = reader();
        if (!lock.ownsLock() || r.lastRenderCompleteMs == rendered || r.section->currentPage != page + 1) return false;
        require(PageAhead::turnsServed == turns + (served ? 1 : 0),
                served ? "the turn did not use the page drawn ahead" : "the turn used a page drawn for other settings");
        require(PageAhead::samePlanes == same + (served ? (gray ? 3 : 1) : 0) && PageAhead::differentPlanes == 0,
                "a plane drawn ahead differs");
        turned = frame();
      }
      repaint();
      RenderLock lock;
      require(PageAhead::turnsServed == turns + (served ? 1 : 0), "a repaint used a page drawn ahead");
      require(turned == frame(), "the turned page differs from its repaint");
      LOG_INF("SMOKE", "Page ahead turn: %s, %s, page same", what, served ? "served" : "drawn at the turn");
      return true;
    });
  }
  static Step repaintDrops(const char* what) {
    return [what] {
      repaint();
      RenderLock lock;
      if (reader().section && !reader().section->isBuilding())
        require(!reader().pageAhead.holds(reader().pageAheadKey(reader().section->currentPage + 1), false), what);
      return true;
    };
  }

  // Saves the first words of the page after the shown one as a clipping, without a repaint.
  static void highlightNextPage(EpubReaderActivity& r) {
    RenderLock lock;
    const int next = r.section->currentPage + 1;
    const auto page = r.section->loadPage(next);
    require(page != nullptr, "no next page");
    std::string text;
    int words = 0;
    for (const auto& element : page->elements) {
      if (element->getTag() != TAG_PageLine) continue;
      const auto& block = *static_cast<const PageLine&>(*element).getBlock();
      for (uint16_t i = 0; i < block.wordCount() && words < 6; ++i, ++words) {
        if (!text.empty()) text += ' ';
        text += block.wordText(i);
      }
    }
    require(words == 6, "no words to save");
    require(CLIPPINGS.addClipping(r.currentSpineIndex, next, next, r.section->pageCount, 0, 5, 6, "Chapter", UINT16_MAX,
                                  text, UINT16_MAX, clippingWordLayoutSignature(r.section->layoutSignature())) ==
                ClippingStore::AddResult::Added,
            "cannot save the clipping");
  }

  static std::vector<Step> script() {
    std::vector<Step> steps;
    // Too little RAM to lay out from the first page on: the rest of the chapter is unpacked all the same, or leaving
    // the book would keep nothing.
    static void* ballast;
    static int laidOut;
    steps.push_back([] {
      RenderLock lock(RenderLock::Mode::Try);
      if (!lock.ownsLock()) return false;
      require(reader().section && reader().section->stagedRestPending(), "the chapter was not opened in parts");
      laidOut = reader().section->pageCount;
      ballast = heap_caps_malloc(ESP.getFreeHeap() - 40 * 1024, MALLOC_CAP_INTERNAL);
      require(ballast && !BackgroundBuildMemoryGuard::hasHeap(MemoryBudget::snapshot()), "the RAM is not low");
      return true;
    });
    steps.push_back([] {
      RenderLock lock(RenderLock::Mode::Try);
      if (!lock.ownsLock() || reader().section->stagedRestPending()) return false;
      require(reader().section->isBuilding() && reader().section->pageCount == laidOut, "laid out in low RAM");
      heap_caps_free(ballast);
      LOG_INF("SMOKE", "Page ahead: chapter unpacked in low RAM, %d pages laid out", laidOut);
      return true;
    });
    steps.push_back(act([](EpubReaderActivity&) {
      RenderLock lock;
      SETTINGS.textAntiAliasing = 1;
      SETTINGS.ruledLines = 0;
    }));
    steps.push_back(repaintDrops("a repaint kept the page"));
    steps.push_back(waitReady("light, gray edges"));
    addTurn(steps, "light, gray edges", true, true);

    // Nothing is left to do on a settled page: the reader idles and may sleep.
    static unsigned planes;
    static unsigned long since;
    steps.push_back(waitReady("idle"));
    // The rest of the chapter is laid out while the reader stays on a page (finishesChapterWhileIdle()): let it end.
    steps.push_back([] {
      if (millis() - reader().lastRenderCompleteMs < 1700) return false;
      RenderLock lock(RenderLock::Mode::Try);
      return lock.ownsLock() && !reader().sectionBuildWantsTick();
    });
    steps.push_back(act([](EpubReaderActivity&) {
      planes = PageAhead::planesDrawn;
      since = millis();
    }));
    steps.push_back([] {
      if (millis() - since < 2000) return false;
      RenderLock lock;
      require(PageAhead::planesDrawn == planes, "a settled page is drawn again");
      require(!reader().skipLoopDelay() && !reader().preventAutoSleep(), "the page ahead keeps the reader awake");
      LOG_INF("SMOKE", "Page ahead idle: 0 planes in 2 s");
      return true;
    });

    // A key in the middle of a plane.
    steps.push_back(repaintDrops("a repaint kept the page"));
    steps.push_back([] {
      if (millis() - reader().lastRenderCompleteMs < 600) return false;
      RenderLock lock;
      auto& r = reader();
      const auto step = [&] {
        return r.pageAhead.nextStep(r.pageAheadKey(r.section->currentPage + 1),
                                    r.shownPageLayout.gray && r.pagesUntilFullRefresh > 1);
      };
      r.pageAhead.drop();
      r.drawNextPageAhead();
      require(step() == PageAhead::Step::Glyphs, "the next page was not taken on");
      // Every check of the glyph step and of a plane, one after the other, is the moment of a key.
      for (const auto worked : {PageAhead::Step::Glyphs, PageAhead::Step::Text, PageAhead::Step::Gray}) {
        const auto planes = PageAhead::planesDrawn;
        int checks = 0;
        for (;; ++checks) {
          PageAhead::keyAfterChecks = checks;
          PageAhead::checksAfterKey = 0;
          r.drawNextPageAhead();
          require(renderer.getRenderMode() == GfxRenderer::BW && !renderer.isStripTargetActive(),
                  "a stopped plane left the renderer on it");
          if (step() != worked) break;  // no check was left for the key: the step is done
          require(PageAhead::checksAfterKey == 1, "drawing went on after a key");
          require(PageAhead::planesDrawn == planes && !ready(r), "a plane was finished in spite of a key");
          require(checks < 100000, "a step does not end");
        }
        require(checks > 20, "too few checks for keys");
        LOG_INF("SMOKE", "Page ahead key: %d checks in step %u, each stops it", checks, static_cast<unsigned>(worked));
      }
      PageAhead::keyAfterChecks = -1;
      return true;
    });
    steps.push_back(waitReady("after stopped planes"));
    addTurn(steps, "after stopped planes", true, true);

    // Turns that land before one render: neither the finished page nor one still being drawn is the page asked for.
    for (const int moved : {2, 0}) {
      for (const bool finished : {true, false}) {
        steps.push_back(waitReady("before two turns"));
        steps.push_back(act([moved, finished](EpubReaderActivity& r) {
          std::vector<uint8_t> turned;
          const auto served = PageAhead::turnsServed;
          {
            RenderLock lock;
            if (!finished) {
              r.pageAhead.drop();
              r.drawNextPageAhead();
              require(r.pageAheadPage != nullptr, "the next page was not taken on");
            }
            r.section->currentPage += moved;
            r.pendingForwardTurn = true;
          }
          repaint();
          {
            RenderLock lock;
            turned = frame();
          }
          repaint();
          RenderLock lock;
          require(PageAhead::turnsServed == served, "two turns used the page of one");
          require(turned == frame(), "two turns show the page of one");
          LOG_INF("SMOKE", "Page ahead: %d pages on in one render, page same", moved);
        }));
      }
    }

    steps.push_back(act([](EpubReaderActivity&) {
      RenderLock lock;
      SETTINGS.textAntiAliasing = 0;
    }));
    steps.push_back(repaintDrops("a changed setting kept the page"));
    steps.push_back(waitReady("light, no gray"));
    addTurn(steps, "light, no gray", true, false);

    steps.push_back(waitReady("before text darkness"));
    steps.push_back(act([](EpubReaderActivity&) {
      RenderLock lock;
      SETTINGS.textAntiAliasing = 1;
      SETTINGS.textDarkness = 2;
    }));
    addTurn(steps, "text darkness changed in between", false, false);
    steps.push_back(waitReady("dark text, gray"));
    addTurn(steps, "dark text, gray edges", true, true);

    steps.push_back(waitReady("before Dark Mode"));
    steps.push_back(act([](EpubReaderActivity& r) {
      r.handleShortcutAction(CrossPointSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE);
    }));
    steps.push_back(repaintDrops("Dark Mode kept the page"));
    steps.push_back(waitReady("Dark Mode"));
    addTurn(steps, "Dark Mode", true, false);
    steps.push_back(waitReady("before light"));
    steps.push_back(act([](EpubReaderActivity& r) {
      r.handleShortcutAction(CrossPointSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE);
    }));
    steps.push_back(repaintDrops("leaving Dark Mode kept the page"));

    steps.push_back(waitReady("before the bookmark"));
    steps.push_back(act([](EpubReaderActivity& r) { r.onReaderMenuConfirm(EpubReaderMenuAction::BOOKMARK_TOGGLE); }));
    steps.push_back(repaintDrops("a bookmark kept the page"));
    steps.push_back([] { return !reader().pendingBookmarkFeedback; });
    steps.push_back(repaintDrops("the end of a message kept the page"));
    steps.push_back(waitReady("bookmarked page"));
    addTurn(steps, "from a bookmarked page", true, true);

    // A highlight is no part of the page drawn ahead: it is drawn at the turn.
    static std::vector<uint8_t> plain;
    steps.push_back(waitReady("before the highlight"));
    steps.push_back(act([](EpubReaderActivity& r) { highlightNextPage(r); }));
    addTurn(steps, "highlight on the next page", true, true);
    steps.push_back(act([](EpubReaderActivity& r) {
      {
        RenderLock lock;
        plain = frame();
        CLIPPINGS.clearAll();
      }
      repaint();
      RenderLock lock;
      require(plain != frame(), "the highlight was not drawn");
      require(!ready(r), "a removed highlight kept the page");
    }));

    for (const uint8_t orientation : {CrossPointSettings::LANDSCAPE_CW, CrossPointSettings::PORTRAIT}) {
      steps.push_back(waitReady("before turning the reader"));
      steps.push_back(act([orientation](EpubReaderActivity& r) { r.applyOrientation(orientation); }));
      steps.push_back(repaintDrops("a turned reader kept the page"));
      steps.push_back(waitReady("turned reader"));
      addTurn(steps, "turned reader", true, true);
    }
    return steps;
  }

  static bool tick() {
    if (!std::getenv("CROSSINK_SIMULATOR_SMOKE_PAGE_AHEAD")) return false;
    static bool opened = false;
    static size_t at = 0;
    static unsigned long started = 0;
    if (!opened) {
      opened = true;
      activityManager.goToReader(std::getenv("CROSSINK_SIMULATOR_SMOKE_BOOK"), true);
      started = millis();
      return true;
    }
    if (!activityManager.isCurrentActivityNamed("EpubReader") || reader().lastRenderCompleteMs == 0) {
      require(millis() - started < 20000, "the book did not open");
      return true;
    }
    static const std::vector<Step> steps = script();
    if (steps[at]()) {
      ++at;
      started = millis();
    } else {
      if (millis() - started > 20000) LOG_ERR("SMOKE", "Page ahead: step %u", static_cast<unsigned>(at));
      require(millis() - started <= 20000, "a step did not finish");
    }
    if (at < steps.size()) return true;
    LOG_INF("SMOKE", "Simulator smoke test passed: page ahead, %u turns served, %u planes same, %u different",
            PageAhead::turnsServed, PageAhead::samePlanes, PageAhead::differentPlanes);
    std::_Exit(0);
  }
};

bool tickPageAheadSmokeTest() { return PageAheadSmokeTest::tick(); }
#else
bool tickPageAheadSmokeTest() { return false; }
#endif
#endif
