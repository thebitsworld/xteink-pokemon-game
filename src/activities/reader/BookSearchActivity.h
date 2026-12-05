#pragma once

#include <BookTextSearch.h>
#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

class Epub;

// xteink-pokemon: reader menu > More > Search in book. Streams the chapters from the one being read to the end, then
// from the start, through booksearch::ChapterScanner (accent- and case-insensitive: "tieng viet" finds "tiếng Việt"),
// one chapter per loop so Back stops it at once and the list grows as it goes. Choosing a hit returns a
// BookmarkResult (chapter + position); the reader then looks for the query on the pages around that position.
class BookSearchActivity final : public Activity {
 public:
  BookSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Epub> epub,
                     std::string query, int startSpine);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }

  static constexpr size_t MAX_HITS = 50;  // ~10 KB of snippets: the X3 has no PSRAM

 private:
  using UiApp = freeink::ui::FreeInkApp<20, 4>;

  void scanNextChapter();
  void selectHit();
  void cancel();
  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiApp::ScreenType& screen);

  std::shared_ptr<Epub> epub;
  std::string query;
  std::string foldedQuery;
  int startSpine = 0;
  int spineCount = 0;
  int chaptersScanned = 0;
  bool searching = true;
  uint32_t lastRenderMs = 0;
  std::vector<booksearch::Hit> hits;
  std::vector<std::string> hitChapters;  // chapter title per hit
  booksearch::ChapterScanner scanner;

  int selectedIndex = 0;
  int topIndex = 0;
  int visibleRows = 1;
  ButtonNavigator buttonNavigator;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  std::string statusText;
  bool ignoreInitialBackRelease = false;
  bool ignoreInitialConfirmRelease = false;
  bool ignoreInitialPowerRelease = false;
};
