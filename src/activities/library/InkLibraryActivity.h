#pragma once

#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>

#include <string>
#include <vector>

#include "library/LibraryStateScan.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/InkTheme.h"

// The new UI's Library tab (design approved 2026-11-30): filter chips, a grid of covers with progress, long press for
// the book's actions. Or a list of titles with the same progress on the right (owner, 2026-12-13): the default on
// button readers, whose memory rarely holds a cover decode; SETTINGS.libraryView, switched from More or the title's
// view button. Reads the same index LibraryActivity builds; that screen stays reachable from the search button
// for search and the other sort orders. "More" (a title button on touch, the last chip on buttons) opens Folders,
// File Transfer, the OPDS browser, Bookmarks & Clippings and Reading Stats.
//
// Load safeguards: one page of books in memory; covers made one per loop() pass (a touch or key stops a decode
// midway), cached on the card at the cell size, with a marker for books that have none; no cover decode while the
// largest free block is small; filters that need every book's state are worked out in 20 ms slices.
class InkLibraryActivity final : public Activity {
 public:
  InkLibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

#ifdef SIMULATOR
  // Smoke-test hooks (SimulatorSmokeTest's Ink Library steps). Filter: 0 All, 1 Reading, 2 Unread, 3 Finished.
  bool simulatorScanning() const { return scanning; }
  // The index is open, the grid sized, any filter worked out and the current page loaded.
  bool simulatorSettled() const {
    return !scanning && indexReady && layoutDone && !checking && loadedPageStart == pageStart &&
           loadedFilter == filter;
  }
  int simulatorAllCount() const { return allCount; }
  int simulatorCount() const { return count(); }
  int simulatorReadingCount() const { return static_cast<int>(reading.size()); }
  bool simulatorReadingBook(const int i, RecentBook& book) const {
    if (i < 0 || i >= static_cast<int>(reading.size())) return false;
    book = reading[i];
    return true;
  }
  void simulatorSetFilter(const int next) { setFilter(static_cast<Filter>(next)); }
  int simulatorPageStart() const { return pageStart; }
  int simulatorPerPage() const { return perPage; }
  int simulatorColumns() const { return columns; }
  int simulatorPageSize() const { return static_cast<int>(page.size()); }
  bool simulatorPageBook(const int slot, RecentBook& book) const {
    if (slot < 0 || slot >= static_cast<int>(page.size())) return false;
    book = page[slot].book;
    return true;
  }
  void simulatorMovePage(const int delta) { movePage(delta); }
  bool simulatorListView() const { return listView; }
  void simulatorToggleView() { toggleView(); }
#endif

 private:
  enum class Filter : uint8_t { All, Reading, Unread, Finished };
  struct Item {
    RecentBook book;
    float percent = -1.0f;
    bool finished = false;
    bool opened = false;  // in the recent list
  };
  struct Cell {
    int x, y, w, h;
    int coverW, coverH;  // the cover, centred at the top of the cell
  };
  struct Layout {
    int chipY = 0;
    int gridTop = 0;
    int gridBottom = 0;
    int indicatorH = 0;
    int bottom = 0;
  };

  // Touch ids
  static constexpr int ID_CHIP = 900;  // + Filter
  static constexpr int ID_FOLDERS = 910, ID_SEARCH = 911, ID_PREV_PAGE = 912, ID_NEXT_PAGE = 913, ID_MORE = 914,
                       ID_VIEW = 915;

  library::LibraryIndexFile index;
  bool indexReady = false;
  bool scanning = false;
  Filter filter = Filter::All;
  int allCount = 0;
  std::vector<RecentBook> reading;  // recents still in progress, newest first

  // Unread / Finished, and All when Library settings hide a file type or finished books: answered from the read state
  // of every book, which one pass finds for all of them and tab_screens::libraryStates() keeps between visits.
  library_scan::LibraryStateScan states;
  bool checking = false;  // books still to look up before the filter's list can be shown
  int filterCount = 0;
  unsigned long lastFilterPaint = 0;

  int pageStart = 0;
  int perPage = 9;
  int columns = 3;
  int focus = 0;       // grid slot (button devices)
  int chipFocus = -1;  // >= 0: the chip row has the focus (button devices)
  uint8_t chipShown = 0x1F;  // bit i: chip i was drawn last frame (a narrow screen may leave one out)
  // The next drawn chip from `from` going `dir` (+1 / -1), or -1 past either end.
  int nextShownChip(int from, int dir) const;
  std::vector<Item> page;
  int loadedPageStart = -1;
  Filter loadedFilter = Filter::All;
  unsigned long pageLoadedAt = 0;
  bool pageShown = true;
  bool thumbsPending = false;
  size_t thumbCursor = 0;
  bool thumbsMade = false;
  uint32_t coversSeen = 0;  // cover_worker::made() at the last repaint (X4 Pro, Plus)
  unsigned long lastThumbPaint = 0;
  // A cover stopped by a key waits this long after it (the user is browsing; PLAN 158).
  unsigned long thumbQuietUntil = 0;
  // The index is scanned in the background (library_scan): this screen shows the one it has and opens the new one
  // when a scan installs it.
  bool holdingIndex = false;     // counted in library_scan's holders while the index is open
  bool reopenPending = false;    // closed for a finished scan's install; opens again once it is in place
  uint32_t indexGeneration = 0;  // library_scan::generation() when the index was opened
  bool shownUpdating = false;    // the "updating" note is on screen
  unsigned long lastScanPaint = 0;
  uint16_t shownScanBooks = 0;  // the background scan's count beside "Updating..." when last drawn
  static constexpr unsigned long UPDATING_COUNT_PAINT_MS = 10000;
  int coverW = 0, coverH = 0;
  bool listView = false;    // titles in rows instead of covers (wantsListView())
  bool roomLogged = false;  // one "no room" log line per visit
  bool layoutDone = false;  // the page size is known (layoutCells ran for this view)
  bool longPressHandled = false;
  InkSidePager sidePager;  // a held Up/Down turns a page (inkSidePageStep())
  bool confirmHeld = false;

  int count() const;
  // Library settings (the search screen's "Show files" and "Finished books") narrow this tab too.
  static bool allRestricted();
  static bool typeShown(const std::string& path);
  static bool scannedFilter(Filter f) {
    return f == Filter::Unread || f == Filter::Finished || (f == Filter::All && allRestricted());
  }
  static tab_screens::LibraryBookStates::Wanted wanted(Filter f);
  void ensureFilterRows();
  void filterReady();
  Layout layout() const;
  bool openIndex();
  void closeIndex();
  void reopenIndex();
  void loadReading();
  void loadPage();
  bool readIndexRow(int indexRow, RecentBook& book);
  bool readRow(int row, RecentBook& book);
  void stepFilterScan();
  void idleWork();
  void generateNextThumb();
  static bool inputPending(void* context);
  void setFilter(Filter next);
  void movePage(int delta);
  void moveFocus(int delta);
  void openBook(int slot);
  void showActions(int slot);
  void openTab(int tab);
  void openFolders();
  void openMore();
  bool wantsListView() const;
  void toggleView();
  void layoutCells(const Layout& l, std::vector<Cell>& cells);
  void drawCover(const Item& item, int x, int y, int w, int h) const;
  void drawPlaceholder(const Item& item, int x, int y, int w, int h) const;
  void invalidateFilters();
};
