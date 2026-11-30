#pragma once

#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>

#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"

// The new UI's Library tab (design approved 2026-11-30): filter chips, a grid of covers with progress, long press for
// the book's actions. Reads the same index LibraryActivity builds; that screen stays reachable from the search button
// for search and the other sort orders.
class InkLibraryActivity final : public Activity {
 public:
  InkLibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Filter : uint8_t { All, Reading };
  struct Item {
    RecentBook book;
    float percent = -1.0f;
    bool finished = false;
    bool opened = false;  // in the recent list
  };
  struct Cell {
    int x, y, w, h;
    int coverH;
  };

  // Touch ids
  static constexpr int ID_CHIP_ALL = 900, ID_CHIP_READING = 901, ID_CHIP_FOLDERS = 902, ID_SEARCH = 903;
  static constexpr int ID_PREV_PAGE = 904, ID_NEXT_PAGE = 905;

  library::LibraryIndexFile index;
  bool indexReady = false;
  bool scanning = false;
  Filter filter = Filter::All;
  int allCount = 0;
  std::vector<RecentBook> reading;  // recents still in progress, newest first

  int pageStart = 0;
  int perPage = 9;
  int columns = 3;
  int focus = 0;  // index within the page (button devices)
  std::vector<Item> page;
  int loadedPageStart = -1;
  Filter loadedFilter = Filter::All;
  // Covers are made one per loop() pass so input stays live; the page repaints when they are done or every 2 s.
  bool thumbsPending = false;
  size_t thumbCursor = 0;
  bool thumbsMade = false;
  unsigned long lastThumbPaint = 0;
  std::vector<std::string> noCover;  // books whose cover could not be made this visit (not retried)
  bool scanBackHeldAtStart = false;
  int coverW = 0, coverH = 0;
  bool longPressHandled = false;
  bool confirmHeld = false;

  int count() const { return filter == Filter::All ? allCount : static_cast<int>(reading.size()); }
  void ensureIndex();
  void loadReading();
  void loadPage();
  bool readRow(int row, RecentBook& book);
  void generateNextThumb();
  void drawScanScreen(const char* message) const;
  static bool scanCancelRequested(void* context);
  static void onScanProgress(void* context, const library::BuildProgress& progress);
  void setFilter(Filter next);
  void movePage(int delta);
  void moveFocus(int delta);
  void openBook(int slot);
  void showActions(int slot);
  void openTab(int tab);
  void layoutCells(int top, int bottom, std::vector<Cell>& cells);
  void drawCover(const Item& item, int x, int y, int w, int h) const;
};
