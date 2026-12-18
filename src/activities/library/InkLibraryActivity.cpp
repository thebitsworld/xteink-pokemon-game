#include "InkLibraryActivity.h"

#include <Arduino.h>
#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <InkUi.h>
#include <JpegToBmpConverter.h>
#include <LibraryBuilder.h>
#include <LibraryFileTypes.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "OpdsServerStore.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "library/LibraryScan.h"
#include "activities/home/BookActions.h"
#include "activities/home/FileBrowserActionActivity.h"
#include "activities/home/RecentBookProgress.h"
#include "activities/home/SavedItemsHomeActivity.h"
#include "activities/library/LibraryActivity.h"
#include "activities/reader/BookStatsActivity.h"
#include "activities/reader/GlobalReadingStats.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/OptionSelectionActivity.h"
#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"
#include "sync/BookSyncFile.h"
#include "sync/SyncPending.h"
#include "util/CoverCache.h"
#include "util/TabScreensEpoch.h"
#include "util/CoverWorker.h"

namespace {

constexpr unsigned long HOLD_MS = 600;
// A page waits this long for missing covers before it is drawn with placeholders, so a page whose covers are quick
// to make appears once, finished.
constexpr unsigned long REPAINT_MS = 2000;
// After a key stopped a cover, the next waits this long (the user is browsing; PLAN 158).
constexpr unsigned long COVER_QUIET_MS = 1500;
constexpr unsigned long FILTER_SLICE_MS = 20;

float progressOf(const RecentBook& book) {
  return FsHelpers::hasEpubExtension(book.path) ? RecentBookProgress::loadCachedEpubPercent(book)
                                                : RecentBookProgress::loadPercent(book);
}

std::string thumbSourceOnCard(const std::string& path);

// The thumbnail path depends on the book's path only (its cache folder); kept for the visit's pages and the next
// visits instead of building an Epub for every cell each time (2026-12-17).
std::string thumbSourceFor(const std::string& path) {
  static std::vector<std::pair<std::string, std::string>> known;
  constexpr size_t MAX_KNOWN = tab_screens::cacheEntries(96);
  for (const auto& k : known) {
    if (k.first == path) return k.second;
  }
  std::string thumb = thumbSourceOnCard(path);
  if (known.size() >= MAX_KNOWN) known.erase(known.begin());
  known.emplace_back(path, thumb);
  return thumb;
}

std::string thumbSourceOnCard(const std::string& path) {
  if (FsHelpers::hasEpubExtension(path)) {
    auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
    return epub ? epub->getThumbBmpPath() : std::string();
  }
  if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    return xtc ? xtc->getThumbBmpPath() : std::string();
  }
  return {};
}

std::string formatLabel(const std::string& path) {
  const auto dot = path.find_last_of('.');
  if (dot == std::string::npos) return {};
  std::string ext = path.substr(dot + 1);
  for (auto& c : ext) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
  return ext;
}

struct ChipSpec {
  int id;
  const char* label;
  bool selected;
};

}  // namespace

InkLibraryActivity::InkLibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Library", renderer, mappedInput), index(true) {}

void InkLibraryActivity::onEnter() {
  Activity::onEnter();
  longPressHandled = inkTabKeyStillHeld(mappedInput);
  listView = wantsListView();
  layoutDone = false;
  roomLogged = false;
  cover_cache::logRam("library", listView ? "enter_list" : "enter_grid");
  const uint32_t startedAt = millis();
  RECENT_BOOKS.ensureLoaded();
  const uint32_t recentsAt = millis();
  loadReading();
  const uint32_t readingAt = millis();
  // The index the card has, at once: when the card may have changed, the scan runs in the background
  // (library_scan) and this screen opens the new index when it is ready. With no index yet, it waits for the first.
  reopenIndex();
  const uint32_t indexAt = millis();
  // The first frame shows the page's books (2026-12-17): it used to paint an empty grid, then loop() loaded the page
  // and idleWork() painted again, a second e-ink refresh ~1.3 s later on the X4 Pro and the Plus.
  if (!layoutDone) {
    std::vector<Cell> cells;
    layoutCells(layout(), cells);
  }
  bool pagePaintedByIdle = false;
  if (filterScanRow < 0 && (loadedPageStart != pageStart || loadedFilter != filter)) {
    loadPage();
    if (cover_worker::enabled()) {
      pageShown = true;  // this render is the page's paint; the background task makes the covers meanwhile
    } else {
      // X3 / X4: idleWork() paints the page and waits for it before decoding a cover on this task (RAM).
      pagePaintedByIdle = true;
    }
  }
  LOG_INF("LIB", "Enter ms: recents %lu, reading %lu (%u books), index %lu, page %lu",
          static_cast<unsigned long>(recentsAt - startedAt), static_cast<unsigned long>(readingAt - recentsAt),
          static_cast<unsigned>(reading.size()), static_cast<unsigned long>(indexAt - readingAt),
          static_cast<unsigned long>(millis() - indexAt));
  if (!pagePaintedByIdle) requestUpdate();
}

void InkLibraryActivity::onExit() {
  cover_cache::setCancelCheck(nullptr, nullptr);
  closeIndex();
  page.clear();
  filterRows.clear();
  Activity::onExit();
}

bool InkLibraryActivity::typeShown(const std::string& path) {
  const uint8_t type = library::fileTypeFor(path);
  const uint8_t shown = (SETTINGS.libraryShowEpub ? library::FileEpub : 0) |
                        (SETTINGS.libraryShowXtc ? library::FileXtc : 0) |
                        (SETTINGS.libraryShowTxt ? library::FileTxt : 0) |
                        (SETTINGS.libraryShowMarkdown ? library::FileMarkdown : 0);
  return type == 0 || (type & shown) != 0;
}

bool InkLibraryActivity::allRestricted() {
  return !SETTINGS.libraryShowEpub || !SETTINGS.libraryShowXtc || !SETTINGS.libraryShowTxt ||
         !SETTINGS.libraryShowMarkdown || SETTINGS.libraryHideFinishedBooks;
}

void InkLibraryActivity::ensureFilterRows() {
  if (!scannedFilter(filter) || filterRowsFor == filter) return;
  filterRows.clear();
  filterRowsFor = filter;
  filterScanRow = 0;
  lastFilterPaint = millis();
}

int InkLibraryActivity::count() const {
  switch (filter) {
    case Filter::All:
      if (allRestricted()) {
        return filterRowsFor == filter && filterScanRow < 0 ? static_cast<int>(filterRows.size()) : 0;
      }
      return allCount;
    case Filter::Reading:
      return static_cast<int>(reading.size());
    default:
      return filterRowsFor == filter && filterScanRow < 0 ? static_cast<int>(filterRows.size()) : 0;
  }
}

void InkLibraryActivity::invalidateFilters() {
  filterRowsFor = Filter::Reading;
  filterScanRow = -1;
  filterRows.clear();
  loadedPageStart = -1;
  if (indexReady) ensureFilterRows();
}

// Opens the live index (an older format too, until a scan replaces it) and counts this screen as holding it.
bool InkLibraryActivity::openIndex() {
  if (!holdingIndex) {
    library_scan::holdIndex();
    holdingIndex = true;
  }
  if (index.isOpen() || index.open(library::libraryIndexPath()) ||
      index.openForReconciliation(library::libraryIndexPath())) {
    return true;
  }
  closeIndex();
  return false;
}

void InkLibraryActivity::closeIndex() {
  index.close();
  if (holdingIndex) {
    library_scan::releaseIndex();
    holdingIndex = false;
  }
}

void InkLibraryActivity::reopenIndex() {
  closeIndex();
  indexGeneration = library_scan::generation();
  indexReady = openIndex();
  allCount = indexReady ? index.bookCount() : 0;
  scanning = !indexReady;
  if (pageStart >= allCount) {
    pageStart = 0;
    focus = 0;
  }
  invalidateFilters();
}

void InkLibraryActivity::loadReading() {
  reading.clear();
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    if (BookActions::isBookCompletedForList(book.path)) continue;
    // Files under hidden folders (logs in /.crosspoint opened from Folders) are not in the library index, so they
    // would make "Reading" count more books than "All".
    if (book.path.find("/.") != std::string::npos) continue;
    if (!typeShown(book.path)) continue;  // Library settings > Show files
    reading.push_back(book);
  }
}

bool InkLibraryActivity::readIndexRow(const int indexRow, RecentBook& book) {
  if (!indexReady) return false;
  const uint16_t ordinal = index.ordinalForRow(library::SortOrder::TitleAsc, static_cast<uint16_t>(indexRow));
  library::ClixRecord record{};
  if (ordinal == UINT16_MAX || !index.readRecord(ordinal, record) ||
      !index.readDisplayText(record, book.title, book.author) || !index.readPath(record, book.path)) {
    return false;
  }
  book.coverBmpPath.clear();
  return true;
}

bool InkLibraryActivity::readRow(const int row, RecentBook& book) {
  switch (filter) {
    case Filter::All:
      if (!allRestricted()) return readIndexRow(row, book);
      if (row < 0 || row >= static_cast<int>(filterRows.size())) return false;
      return readIndexRow(filterRows[row], book);
    case Filter::Reading:
      if (row < 0 || row >= static_cast<int>(reading.size())) return false;
      book = reading[row];
      return true;
    default:
      if (row < 0 || row >= static_cast<int>(filterRows.size())) return false;
      return readIndexRow(filterRows[row], book);
  }
}

// Classifies index rows for Unread / Finished for at most FILTER_SLICE_MS, so a large library keeps the screen
// responsive; the result stays for the visit.
void InkLibraryActivity::stepFilterScan() {
  const unsigned long start = millis();
  RecentBook book;
  while (filterScanRow >= 0 && filterScanRow < allCount && millis() - start < FILTER_SLICE_MS) {
    const int row = filterScanRow++;
    if (!readIndexRow(row, book) || !typeShown(book.path)) continue;
    bool match = true;
    if (filterRowsFor != Filter::All || SETTINGS.libraryHideFinishedBooks) {
      const auto state = BookActions::readStateForList(book.path);
      match = filterRowsFor == Filter::Unread  ? state == BookActions::ListReadState::Unread
              : filterRowsFor == Filter::All   ? state != BookActions::ListReadState::Finished
                                               : state == BookActions::ListReadState::Finished;
    }
    if (match) filterRows.push_back(static_cast<uint16_t>(row));
  }
  if (filterScanRow >= allCount) {
    filterScanRow = -1;
    loadedPageStart = -1;
    requestUpdate();
  } else if (millis() - lastFilterPaint >= 1000) {
    lastFilterPaint = millis();
    requestUpdate();
  }
}

// One page of books with what each cell shows. Recent entries carry their cover path and progress.
void InkLibraryActivity::loadPage() {
  page.clear();
  const auto& recents = RECENT_BOOKS.getBooks();
  for (int row = pageStart; row < count() && row < pageStart + perPage; ++row) {
    Item item;
    if (!readRow(row, item.book)) continue;
    const auto recent = std::find_if(recents.begin(), recents.end(),
                                     [&item](const RecentBook& r) { return r.path == item.book.path; });
    if (recent != recents.end()) {
      item.opened = true;
      if (item.book.title.empty()) item.book.title = recent->title;
      item.book.coverBmpPath = recent->coverBmpPath;
      item.percent = progressOf(*recent);
    }
    // The list shows no covers: no cover path to look up (an Epub built per row, and a cache entry, for nothing).
    if (item.book.coverBmpPath.empty() && !listView) item.book.coverBmpPath = thumbSourceFor(item.book.path);
    item.finished = BookActions::isBookCompletedForList(item.book.path);
    page.push_back(std::move(item));
  }
  loadedPageStart = pageStart;
  loadedFilter = filter;
  thumbsPending = !listView;  // the list shows no covers
  thumbCursor = 0;
  thumbsMade = false;
  pageLoadedAt = lastThumbPaint = millis();
  pageShown = false;
  focus = std::clamp(focus, 0, std::max(0, static_cast<int>(page.size()) - 1));
}

// Polled by the JPEG decoder between MCU rows. It reads the input fresh, so a press or touch seen here stops the
// decode; the screen then acts on the release, which arrives in a later pass.
bool InkLibraryActivity::inputPending(void* context) {
  auto& input = static_cast<InkLibraryActivity*>(context)->mappedInput;
  input.update();
  int x = 0, y = 0;
  if (input.isScreenTouchHeld(x, y)) return true;
  using Button = MappedInputManager::Button;
  for (const Button b : {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down,
                         Button::PageBack, Button::PageForward}) {
    if (input.isPressed(b)) return true;
  }
  return false;
}

// One cover per call. A decode needs a large contiguous block; without it (no PSRAM, a book just laid out) covers
// wait for a later visit rather than squeezing the reader. A touch or key stops the decode midway; the book is then
// tried again on the next pass.
void InkLibraryActivity::generateNextThumb() {
  // X4 Pro, Plus: the page's missing covers go to the background task in their order on the page (PLAN 153); this
  // screen only repaints as they come (loop()).
  if (cover_worker::enabled()) {
    std::vector<cover_worker::Job> jobs;
    for (const Item& item : page) {
      if (item.book.coverBmpPath.empty()) continue;
      const std::string thumb = cover_cache::storedPath(item.book.coverBmpPath, renderer);
      if (thumb.empty() || Storage.exists(thumb.c_str()) || cover_cache::knownWithoutCover(thumb) ||
          Storage.exists(UITheme::getCoverThumbPath(item.book.coverBmpPath, coverW, coverH, false).c_str())) {
        continue;
      }
      jobs.push_back({item.book.path, item.book.coverBmpPath});
    }
    coversSeen = cover_worker::made();
    cover_worker::want("library", std::move(jobs), renderer);
    thumbsPending = false;
    return;
  }
  if (!cover_cache::roomForDecode()) {
    if (!roomLogged) cover_cache::logRam("library", "no_room");
    roomLogged = true;
    thumbsPending = false;
    return;
  }
  while (thumbCursor < page.size()) {
    const Item& item = page[thumbCursor];
    const std::string& path = item.book.path;
    if (item.book.coverBmpPath.empty()) {
      ++thumbCursor;
      continue;
    }
    const std::string thumb = cover_cache::storedPath(item.book.coverBmpPath, renderer);
    if (thumb.empty() || Storage.exists(thumb.c_str()) || cover_cache::knownWithoutCover(thumb) ||
        Storage.exists(UITheme::getCoverThumbPath(item.book.coverBmpPath, coverW, coverH, false).c_str())) {
      ++thumbCursor;
      continue;
    }
    // A cover was just stopped by a key: the user is still browsing.
    if (static_cast<long>(millis() - thumbQuietUntil) < 0) return;
    // The user is touching or holding a key (this pass's input state): try again next pass.
    {
      int hx = 0, hy = 0;
      if (mappedInput.isScreenTouchHeld(hx, hy) || mappedInput.isPressed(MappedInputManager::Button::Confirm) ||
          mappedInput.isPressed(MappedInputManager::Button::Left) ||
          mappedInput.isPressed(MappedInputManager::Button::Right) ||
          mappedInput.isPressed(MappedInputManager::Button::Up) ||
          mappedInput.isPressed(MappedInputManager::Button::Down)) {
        return;
      }
    }

    cover_cache::setCancelCheck(&InkLibraryActivity::inputPending, this);
    const auto result = cover_cache::make(path, item.book.coverBmpPath, renderer, "library");
    cover_cache::setCancelCheck(nullptr, nullptr);
    // Interrupted, or not yet (just booted, the scan running): same book on a later pass. A stopped cover keeps where
    // its picture lies in the book (Epub cover_at.bin), so the next try starts at the decode.
    if (result == cover_cache::Result::Cancelled) thumbQuietUntil = millis() + COVER_QUIET_MS;
    if (result == cover_cache::Result::Cancelled || result == cover_cache::Result::Later) return;
    if (result == cover_cache::Result::NoRoom) {
      thumbsPending = false;
      return;
    }
    const bool made = result == cover_cache::Result::Made || result == cover_cache::Result::AlreadyThere;

    ++thumbCursor;
    if (made) thumbsMade = true;
    if (pageShown && thumbsMade && millis() - lastThumbPaint >= REPAINT_MS) {
      lastThumbPaint = millis();
      requestUpdate();
    }
    return;  // one decode per pass
  }
  thumbsPending = false;
  if (pageShown && thumbsMade) requestUpdate();
}

void InkLibraryActivity::setFilter(const Filter next) {
  if (filter == next) return;
  filter = next;
  pageStart = 0;
  focus = 0;
  ensureFilterRows();
  requestUpdate();
}

void InkLibraryActivity::movePage(const int delta) {
  const int next = pageStart + delta * perPage;
  if (next < 0 || next >= count()) return;
  pageStart = next;
  focus = delta > 0 ? 0 : perPage - 1;
  requestUpdate();
}

int InkLibraryActivity::nextShownChip(const int from, const int dir) const {
  const int chips = inkTheme(renderer).touch ? 4 : 5;
  for (int i = from + dir; i >= 0 && i < chips; i += dir) {
    if (chipShown & (1u << i)) return i;
  }
  return -1;
}

void InkLibraryActivity::moveFocus(const int delta) {
  const int next = focus + delta;
  if (next < 0) {
    if (pageStart > 0) {
      movePage(-1);
    } else {
      // up from the first cover: the last chip drawn
      chipFocus = std::max(0, nextShownChip(inkTheme(renderer).touch ? 4 : 5, -1));
      requestUpdate();
    }
    return;
  }
  if (next >= static_cast<int>(page.size())) {
    if (pageStart + perPage < count()) {
      movePage(1);
    } else {
      // Down from the last book wraps to the first filter chip (Up from the first chip comes back here).
      pageStart = 0;
      focus = 0;
      chipFocus = 0;
      requestUpdate();
    }
    return;
  }
  focus = next;
  requestUpdate();
}

void InkLibraryActivity::openBook(const int slot) {
  if (slot < 0 || slot >= static_cast<int>(page.size())) return;
  const std::string path = page[slot].book.path;
  closeIndex();
  onSelectBook(path);
}

void InkLibraryActivity::openFolders() {
  closeIndex();
  activityManager.goToFileBrowser();
}

// The library's other ways in: folders, getting books onto the reader, saved passages and the reading stats.
bool InkLibraryActivity::wantsListView() const {
  if (SETTINGS.libraryView == 1) return false;
  if (SETTINGS.libraryView == 2) return true;
  return !inkTheme(renderer).touch;
}

// Grid <-> list, kept in the settings; the page is laid out again at the new size (first book kept in view).
void InkLibraryActivity::toggleView() {
  {
    RenderLock lock(*this);
    listView = !listView;
    SETTINGS.libraryView = listView ? 2 : 1;
    layoutDone = false;
    coverW = coverH = 0;
    loadedPageStart = -1;
    thumbsPending = false;
  }
  if (!SETTINGS.saveToFile()) LOG_ERR("LIB", "Cannot save the library view");
  requestUpdate();
}

void InkLibraryActivity::openMore() {
  enum class More : uint8_t { View, Folders, Transfer, Opds, Saved, Stats, Rescan, Metadata, StartupScan };
  std::vector<More> actions = {More::View, More::Folders, More::Transfer};
  if (OPDS_STORE.hasServers()) actions.push_back(More::Opds);
  actions.push_back(More::Saved);
  if (SETTINGS.shouldTrackReadingStats()) actions.push_back(More::Stats);
  actions.push_back(More::Rescan);
  actions.push_back(More::Metadata);
  actions.push_back(More::StartupScan);
  std::vector<std::string> labels;
  for (const More action : actions) {
    switch (action) {
      case More::View:
        labels.emplace_back(std::string(tr(STR_LIBRARY_VIEW)) + ": " +
                            (listView ? tr(STR_LIBRARY_VIEW_LIST) : tr(STR_LIBRARY_VIEW_GRID)));
        break;
      case More::Folders: labels.emplace_back(tr(STR_INK_FOLDERS)); break;
      case More::Transfer: labels.emplace_back(tr(STR_FILE_TRANSFER)); break;
      case More::Opds: labels.emplace_back(tr(STR_OPDS_BROWSER)); break;
      case More::Saved: labels.emplace_back(tr(STR_BOOKMARKS_AND_CLIPPINGS)); break;
      case More::Stats: labels.emplace_back(tr(STR_READING_STATS)); break;
      case More::Rescan: labels.emplace_back(tr(STR_INK_RESCAN_BOOKS)); break;
      case More::Metadata:
        labels.emplace_back(std::string(tr(STR_LIBRARY_USE_METADATA)) + ": " +
                            (SETTINGS.libraryUseMetadata ? tr(STR_STATE_ON) : tr(STR_STATE_OFF)));
        break;
      case More::StartupScan:
        labels.emplace_back(std::string(tr(STR_LIBRARY_RESCAN_AT_STARTUP)) + ": " +
                            (SETTINGS.libraryRescanAtStartup ? tr(STR_STATE_ON) : tr(STR_STATE_OFF)));
        break;
    }
  }
  auto menu = makeUniqueNoThrow<OptionSelectionActivity>(renderer, mappedInput, "LibraryMore", StrId::STR_MORE,
                                                         std::move(labels), 0xFF, false, true);
  if (!menu) return;
  startActivityForResult(std::move(menu), [this, actions](const ActivityResult& result) {
    const auto* picked = std::get_if<OptionSelectionResult>(&result.data);
    if (result.isCancelled || !picked || picked->index >= actions.size()) {
      requestUpdate();
      return;
    }
    switch (actions[picked->index]) {
      case More::View:
        toggleView();
        openMore();  // the menu again, showing the new value
        return;
      case More::Folders:
        openFolders();
        return;
      case More::Rescan:
        library::invalidateLibraryIndex("rescan_menu");  // the background scan picks it up
        requestUpdate();
        return;
      case More::Metadata:
        // Off: titles are the file names and no book is opened to read them, as CrossInk's "Use Book Metadata".
        // Either way the index is built again with the new setting.
        SETTINGS.libraryUseMetadata = SETTINGS.libraryUseMetadata ? 0 : 1;
        if (!SETTINGS.saveToFile()) LOG_ERR("LIB", "Cannot save the metadata setting");
        library::invalidateLibraryIndex("metadata_setting");
        library_scan::restart();  // a scan reading titles stops now instead of in hours
        openMore();  // the menu again, showing the new value
        return;
      case More::StartupScan:
        SETTINGS.libraryRescanAtStartup = SETTINGS.libraryRescanAtStartup ? 0 : 1;
        if (!SETTINGS.saveToFile()) LOG_ERR("LIB", "Cannot save the startup scan setting");
        openMore();  // the menu again, showing the new value
        return;
      case More::Transfer:
        closeIndex();
        activityManager.goToFileTransfer();
        return;
      case More::Opds:
        closeIndex();
        activityManager.goToBrowser();
        return;
      case More::Saved: {
        auto saved = makeUniqueNoThrow<SavedItemsHomeActivity>(renderer, mappedInput);
        if (saved) startActivityForResult(std::move(saved), [this](const ActivityResult&) { requestUpdate(); });
        return;
      }
      case More::Stats: {
        const GlobalReadingStats global = GlobalReadingStats::load();
        auto stats = GlobalReadingStats::hasSyncedStats()
                         ? makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, tr(STR_READING_STATS), "",
                                                                BookReadingStats{}, -1.0f, false, 0, global,
                                                                GlobalReadingStats::loadAggregated(global))
                         : makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, tr(STR_READING_STATS), "",
                                                                BookReadingStats{}, -1.0f, false, 0, global);
        if (stats) startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
        return;
      }
    }
  });
}

void InkLibraryActivity::openTab(const int tab) {
  if (tab == static_cast<int>(InkTab::Library)) return;
  closeIndex();
  openInkTab(static_cast<InkTab>(tab));
}

void InkLibraryActivity::showActions(const int slot) {
  if (slot < 0 || slot >= static_cast<int>(page.size())) return;
  const RecentBook book = page[slot].book;
  auto items = BookActions::buildBookActionItems(book.path, page[slot].opened);
  if (BookActions::canSendNearby(book.path)) items.push_back({FileBrowserAction::SendNearby, StrId::STR_SEND_NEARBY_BOOK});
  auto menu = makeUniqueNoThrow<FileBrowserActionActivity>(renderer, mappedInput, book.title, std::move(items), false);
  if (!menu) return;
  startActivityForResult(std::move(menu), [this, book](const ActivityResult& result) {
    loadedPageStart = -1;
    if (result.isCancelled) return;
    const auto* action = std::get_if<FileBrowserActionResult>(&result.data);
    if (!action) return;
    const auto confirm = [this](const std::string& heading, const std::string& title,
                                std::function<void()> onYes) {
      auto dialog = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, heading, title);
      if (!dialog) return;
      startActivityForResult(std::move(dialog), [this, onYes = std::move(onYes)](const ActivityResult& answer) {
        if (!answer.isCancelled) onYes();
        loadReading();
        invalidateFilters();
        requestUpdate();
      });
    };
    if (static_cast<FileBrowserAction>(action->action) == FileBrowserAction::ComicConvertStart) {
      BookActions::chooseComicConversionOptions(*this, renderer, mappedInput, book.path, book.title,
                                                [this](const char* message) {
                                                  if (message) {
                                                    {
                                                      RenderLock lock(*this);
                                                      BookActions::drawToast(renderer, message);
                                                    }
                                                    delay(1000);
                                                  }
                                                  requestUpdate();
                                                });
      return;
    }
    const char* comicMessage = nullptr;
    if (BookActions::runComicConversionAction(static_cast<FileBrowserAction>(action->action), book.path,
                                              comicMessage)) {
      {
        RenderLock lock(*this);
        BookActions::drawToast(renderer, comicMessage);
      }
      delay(1000);
      requestUpdate();
      return;
    }
    switch (static_cast<FileBrowserAction>(action->action)) {
      case FileBrowserAction::ToggleCompleted: {
        bool completed = false;
        BookActions::toggleBookCompleted(book.path, book.title, completed);
        loadReading();
        invalidateFilters();
        return;
      }
      case FileBrowserAction::ToggleBookStatsTracking: {
        bool enabled = false;
        BookActions::toggleBookStatsTracking(book.path, enabled);
        return;
      }
      case FileBrowserAction::ReadingStats: {
        auto stats = BookActions::createReadingStatsActivity(renderer, mappedInput, book.path, book.title);
        if (stats) startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
        return;
      }
      case FileBrowserAction::SyncProgress: {
        PendingOverlayResume resume;
        resume.origin = PendingOverlayOrigin::Library;
        BookActions::syncProgress(renderer, mappedInput, book.path, std::move(resume));
        return;
      }
      case FileBrowserAction::DeleteCache:
        confirm(BookActions::confirmationHeading(StrId::STR_DELETE_CACHE), book.title,
                [book] { BookActions::clearBookCache(book.path); });
        return;
      case FileBrowserAction::DeleteStats:
        confirm(BookActions::confirmationHeading(StrId::STR_DELETE_BOOK_STATS), book.title,
                [book] { BookActions::deleteBookStats(book.path); });
        return;
      case FileBrowserAction::ResetReaderSettings:
        confirm(BookActions::confirmationHeading(StrId::STR_RESET_BOOK_READER_SETTINGS), book.title,
                [book] { BookActions::resetBookReaderSettings(book.path); });
        return;
      case FileBrowserAction::RemoveFromRecents:
        confirm(std::string(tr(STR_REMOVE_FROM_RECENTS_ACTION)) + "?", book.title,
                [book] { RECENT_BOOKS.removeByPath(book.path); });
        return;
      case FileBrowserAction::Delete:
        confirm(tr(STR_DELETE_ITEM_CONFIRM), book.title, [this, book] {
          BookActions::clearFileMetadata(book.path);
          if (!Storage.remove(book.path.c_str())) {
            LOG_ERR("LIB", "Failed to delete file: %s", book.path.c_str());
            return;
          }
          SyncPending::removePath(book.path);
          BookSyncFile::onDeleted(book.path);
          RECENT_BOOKS.removeByPath(book.path);
          library_scan::bookRemoved(book.path);  // its row leaves the index without a scan
          loadReading();
          requestUpdate();
        });
        return;
      case FileBrowserAction::SendNearby:
        activityManager.goToNearbyBookSend(book.path, false);
        return;
      default:
        // Rarer actions (render mode, bookmarks, ...) stay in the full Library screen.
        return;
    }
  });
}

void InkLibraryActivity::loop() {
  // A finished background scan waits for this screen to let go of the old index; the new one opens once in place.
  if (holdingIndex && library_scan::installPending()) {
    RenderLock lock(*this);
    closeIndex();
    indexReady = false;
    reopenPending = true;
    return;
  }
  if (reopenPending ? !library_scan::installPending() : indexGeneration != library_scan::generation()) {
    reopenPending = false;
    {
      RenderLock lock(*this);
      reopenIndex();
    }
    requestUpdate();
    return;
  }
  if (reopenPending) return;
  const library_scan::Status scan = library_scan::status();
  if (scanning) {
    // No index yet: the first scan's progress, a few times a minute (each is an e-ink refresh).
    if (scan.scanning && millis() - lastScanPaint >= 5000) {
      lastScanPaint = millis();
      requestUpdate();
    }
    int id = 0;
    if (mappedInput.wasTabTapped(id)) {
      openTab(id);
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      onGoHome();  // the scan goes on in the background
    }
    return;
  }
  if (scan.scanning != shownUpdating) {
    shownUpdating = scan.scanning;
    requestUpdate();
  } else if (scan.scanning && scan.books != shownScanBooks && millis() - lastScanPaint >= UPDATING_COUNT_PAINT_MS) {
    // The books found so far, beside "Updating...", now and then (each is an e-ink refresh).
    lastScanPaint = millis();
    requestUpdate();
  }
  if (!layoutDone) {  // first pass: the grid's (or list's) size decides how many books a page holds
    std::vector<Cell> cells;
    layoutCells(layout(), cells);
  }
  if (filterScanRow < 0 && (loadedPageStart != pageStart || loadedFilter != filter)) {
    RenderLock lock(*this);
    loadPage();
    return;
  }

  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    openTab(id);
    return;
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenLongPress(tx, ty)) {
    if (TouchRegistry::getInstance().hitTest(tx, ty, TouchRegistry::Item, id) && id >= 0 && id < perPage) {
      showActions(id);
    }
    return;
  }
  if (mappedInput.wasItemTapped(id)) {
    if (id >= ID_CHIP && id <= ID_CHIP + static_cast<int>(Filter::Finished)) {
      setFilter(static_cast<Filter>(id - ID_CHIP));
    } else if (id == ID_FOLDERS) {
      openFolders();
    } else if (id == ID_MORE) {
      openMore();
    } else if (id == ID_VIEW) {
      toggleView();
    } else if (id == ID_SEARCH) {
      closeIndex();
      auto full = makeUniqueNoThrow<LibraryActivity>(renderer, mappedInput);
      if (full) activityManager.replaceActivity(std::move(full));
    } else if (id == ID_PREV_PAGE) {
      movePage(-1);
    } else if (id == ID_NEXT_PAGE) {
      movePage(1);
    } else if (id >= 0 && id < perPage) {
      openBook(id);
    }
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    movePage(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    movePage(-1);
    return;
  }

  // Buttons act on release: a cover decode polls the keys and may have taken the press edge.
  using Button = MappedInputManager::Button;
  // inkKeys(): a tab change, a move through the chips then the books one at a time, a page.
  const InkKeys keys = inkKeys(mappedInput, longPressHandled, sidePager);
  if (keys.tab) {
    openTab(static_cast<int>(inkTabNeighbour(InkTab::Library, keys.tab)));
    return;
  }
  if (keys.swallowed) return;
  if (chipFocus >= 0) {
    // Chip row: a move picks (past the last one goes to the covers, before the first wraps to the last book),
    // Confirm applies.
    const int chips = inkTheme(renderer).touch ? 4 : 5;
    const int chipStep = keys.move ? keys.move : (keys.side ? keys.side : keys.page);
    if (chipStep < 0) {
      const int prev = nextShownChip(chipFocus, -1);
      if (prev >= 0) {
        chipFocus = prev;
      } else if (count() > 0) {
        chipFocus = -1;
        pageStart = ((count() - 1) / perPage) * perPage;
        focus = count() - 1 - pageStart;
      } else {
        chipFocus = std::max(0, nextShownChip(chips, -1));
      }
      requestUpdate();
    } else if (chipStep > 0) {
      const int nextChip = nextShownChip(chipFocus, 1);
      if (nextChip >= 0) {
        chipFocus = nextChip;
      } else {
        chipFocus = -1;
        focus = 0;
      }
      requestUpdate();
    } else if (mappedInput.wasReleased(Button::Confirm)) {
      if (chipFocus == 4) {
        openMore();
      } else {
        setFilter(static_cast<Filter>(chipFocus));
      }
    } else if (mappedInput.wasReleased(Button::Back)) {
      onGoHome();
    } else {
      idleWork();  // the page still loads, filters and paints while a chip has the focus
    }
    return;
  }
  // Holding Confirm opens the book's actions.
  if (mappedInput.isPressed(Button::Confirm) && mappedInput.getHeldTime() >= HOLD_MS && !confirmHeld) {
    confirmHeld = true;
    showActions(focus);
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    if (confirmHeld) {
      confirmHeld = false;
    } else {
      openBook(focus);
    }
    return;
  }
  // A page (a held key, or a side key on button readers) turns the grid or list; a move goes one book.
  if (const int step = keys.page ? keys.page : keys.side) {
    if (count() > 0) {
      // Pages wrap: past the last page comes the first, before the first the last.
      const int pages = (count() + perPage - 1) / perPage;
      const int nextPage = (pageStart / perPage + step + pages) % pages;
      pageStart = nextPage * perPage;
      focus = 0;
      requestUpdate();
    }
    return;
  }
  if (keys.move) {
    moveFocus(keys.move);
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    onGoHome();
    return;
  }

  idleWork();
}

// No input this pass: work through the filter, paint the page, then make its missing covers one by one.
// xteink-pokemon: the page (titles, covers already made) is painted first and the covers fill in after (owner). It
// used to wait for covers up to 0.4 s, but that was checked only after a decode, which on the X3 takes seconds: a
// page turn left the grid empty until the first cover was done. The paint finishes before a decode starts, so the two
// never compete for the RAM.
void InkLibraryActivity::idleWork() {
  if (filterScanRow >= 0) {
    stepFilterScan();
    return;
  }
  if (!pageShown) {
    pageShown = true;
    lastThumbPaint = millis();
    requestUpdateAndWait();
    return;
  }
  if (thumbsPending && coverW > 0) generateNextThumb();
  if (cover_worker::enabled() && cover_worker::made() != coversSeen && millis() - lastThumbPaint >= REPAINT_MS) {
    coversSeen = cover_worker::made();
    lastThumbPaint = millis();
    requestUpdate();
  }
}

InkLibraryActivity::Layout InkLibraryActivity::layout() const {
  const auto& t = inkTheme(renderer);
  Layout l;
  int top = inkContentTop(renderer);
  // Title row (touch): the title or the folder/search buttons, whichever is taller, then a gap before the chips.
  if (t.touch) top += std::max(renderer.getLineHeight(t.title.id), t.controlH) + t.gap;
  l.bottom = inkContentBottom(renderer);
  l.chipY = top;
  l.gridTop = top + ink::chipHeight(t) + t.gap + (t.touch ? 0 : t.focusGap + t.focus);
  l.indicatorH = renderer.getLineHeight(t.caption.id) + t.gap / 2;
  l.gridBottom = l.bottom - l.indicatorH;
  return l;
}

void InkLibraryActivity::layoutCells(const Layout& l, std::vector<Cell>& cells) {
  const auto& t = inkTheme(renderer);
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  layoutDone = true;
  if (listView) {
    // One title per row, as many rows as the space holds; on touch readers tall enough to tap.
    columns = 1;
    const int rowHeight =
        std::max(renderer.getLineHeight(t.body.id) + t.pad / 2, t.touch ? ink::mm(t, 6.5f) : 0);
    const int rows = std::max(1, (l.gridBottom - l.gridTop) / rowHeight);
    if (rows != perPage) {
      perPage = rows;
      pageStart = (pageStart / perPage) * perPage;
      loadedPageStart = -1;
    }
    coverW = coverH = 0;
    cells.clear();
    for (int i = 0; i < perPage; ++i) cells.push_back({t.margin, l.gridTop + i * rowHeight, w, rowHeight, 0, 0});
    return;
  }
  columns = 3;
  const int colW = (w - (columns - 1) * t.gap) / columns;
  const int textH = 2 * renderer.getLineHeight(t.caption.id) + ink::mm(t, 1.6f);
  int coverHeight = colW * 3 / 2;
  int cellH = coverHeight + t.pad / 2 + textH;
  const int room = l.gridBottom - l.gridTop + t.gap;
  int rows = std::max(1, room / (cellH + t.gap));
  // One more row when the covers need to shrink by at most a third for it: a page that ends half empty under one
  // row wastes the screen (the X3, with its tab strip and key hints, needs about that much).
  const int tighter = room / (rows + 1) - t.gap - t.pad / 2 - textH;
  if (tighter >= coverHeight * 2 / 3) {
    coverHeight = tighter;
    cellH = coverHeight + t.pad / 2 + textH;
    ++rows;
  }
  const int coverWidth = std::min(colW, coverHeight * 2 / 3);
  if (rows * columns != perPage) {
    perPage = rows * columns;
    pageStart = (pageStart / perPage) * perPage;
    loadedPageStart = -1;  // loop() reloads the page at the new size
  }
  coverW = coverWidth;
  coverH = coverHeight;
  cells.clear();
  for (int i = 0; i < perPage; ++i) {
    const int col = i % columns, row = i / columns;
    cells.push_back(
        {t.margin + col * (colW + t.gap), l.gridTop + row * (cellH + t.gap), colW, cellH, coverWidth, coverHeight});
  }
}

// A typeset cover for books without one (or while it is being made): framed page, title, rule, author, format.
void InkLibraryActivity::drawPlaceholder(const Item& item, const int x, const int y, const int w, const int h) const {
  const auto& t = inkTheme(renderer);
  renderer.fillRect(x, y, w, h, false);
  renderer.drawRect(x, y, w, h, t.border, true);
  const int inset = std::max(4, w / 14);
  renderer.drawRect(x + inset, y + inset, w - 2 * inset, h - 2 * inset, 1, true);
  const int innerW = w - 4 * inset;
  const ink::Font titleFont{t.secondary.id, EpdFontFamily::BOLD};
  const int tlh = renderer.getLineHeight(titleFont.id);
  const int alh = renderer.getLineHeight(t.caption.id);
  // The format label sits at the foot of the frame; title, rule and author share what is above it, and a line
  // that would not fit is left out rather than drawn across the frame.
  const std::string format = formatLabel(item.book.path);
  const int formatCy = y + h - inset - t.pad / 2 - alh / 2;
  const int textBottom = format.empty() ? y + h - inset - t.pad / 2 : formatCy - alh / 2 - t.pad / 2;
  int ty = y + inset + t.pad;
  const int titleRoom = std::max(1, (textBottom - ty - (item.book.author.empty() ? 0 : t.pad + alh)) / tlh);
  for (const auto& line :
       renderer.wrappedText(titleFont.id, item.book.title.c_str(), innerW, std::min(4, titleRoom), titleFont.style)) {
    if (ty + tlh > textBottom) break;
    ink::textCentred(renderer, titleFont, x, w, ty + tlh / 2, line.c_str());
    ty += tlh;
  }
  if (!item.book.author.empty() && ty + t.pad + alh <= textBottom) {
    const int ruleW = w / 4;
    renderer.fillRect(x + (w - ruleW) / 2, ty + t.pad / 2, ruleW, 1, true);
    ty += t.pad;
    for (const auto& line : renderer.wrappedText(t.caption.id, item.book.author.c_str(), innerW, 2)) {
      if (ty + alh > textBottom) break;
      ink::textCentred(renderer, t.caption, x, w, ty + alh / 2, line.c_str());
      ty += alh;
    }
  }
  if (!format.empty()) ink::textCentred(renderer, t.caption, x, w, formatCy, format.c_str());
}

void InkLibraryActivity::drawCover(const Item& item, const int x, const int y, const int w, const int h) const {
  if (!cover_cache::draw(renderer, item.book.coverBmpPath, x, y, w, h)) drawPlaceholder(item, x, y, w, h);
}

void InkLibraryActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();
  drawInkStatusBar(renderer);
  const Layout l = layout();

  if (t.touch) {
    drawInkTabs(renderer, InkTab::Library);
    // Title with the folder and search buttons on the right.
    const int titleTop = t.statusH;
    const int rowH = l.chipY - titleTop - t.gap;  // title row, without the gap above the chips
    const int b = t.controlH;
    const int by = titleTop + (rowH - b) / 2;
    ink::text(renderer, t.title, t.margin, ink::textTopForCentre(renderer, t.title, titleTop + rowH / 2), tr(STR_LIBRARY));
    const int mx = renderer.getScreenWidth() - t.margin - b;
    const int sx = mx - t.gap - b;
    const int fx = sx - t.gap - b;
    const int vx = fx - t.gap - b;  // grid / list: shows the view it switches to
    // More: three dots in a framed button, like its neighbours.
    renderer.drawRoundedRect(mx, by, b, b, t.border, t.radius, true);
    for (int d = -1; d <= 1; ++d) {
      const int dot = std::max(3, t.border * 2);
      renderer.fillRoundedRect(mx + b / 2 + d * b / 5 - dot / 2, by + b / 2 - dot / 2, dot, dot, dot / 2, Color::Black);
    }
    touch.add(Rect{mx - t.gap / 2, titleTop, b + t.gap, l.chipY - titleTop}, ID_MORE, TouchRegistry::Item);
    renderer.drawRoundedRect(sx, by, b, b, t.border, t.radius, true);
    ink::icon(renderer, ink::Icon::Search, sx + b / 2, by + b / 2, b * 2 / 3, t.border);
    renderer.drawRoundedRect(fx, by, b, b, t.border, t.radius, true);
    ink::icon(renderer, ink::Icon::Folder, fx + b / 2, by + b / 2, b * 2 / 3, t.border);
    touch.add(Rect{sx - t.gap / 2, titleTop, b + t.gap, l.chipY - titleTop}, ID_SEARCH, TouchRegistry::Item);
    touch.add(Rect{fx - t.gap / 2, titleTop, b + t.gap, l.chipY - titleTop}, ID_FOLDERS, TouchRegistry::Item);
    renderer.drawRoundedRect(vx, by, b, b, t.border, t.radius, true);
    ink::icon(renderer, listView ? ink::Icon::Apps : ink::Icon::List, vx + b / 2, by + b / 2, b * 2 / 3, t.border);
    touch.add(Rect{vx - t.gap / 2, titleTop, b + t.gap, l.chipY - titleTop}, ID_VIEW, TouchRegistry::Item);
  } else {
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
    ink::keyHints(renderer, t, hints);
    drawInkTabs(renderer, InkTab::Library);
  }

  // Filter chips (button devices add More at the end; touch has it in the title).
  char allLabel[32], readingLabel[32], unreadLabel[40], finishedLabel[40];
  if (!allRestricted()) {
    snprintf(allLabel, sizeof(allLabel), "%s %d", tr(STR_INK_ALL), allCount);
  } else if (filterRowsFor == Filter::All && filterScanRow < 0) {
    snprintf(allLabel, sizeof(allLabel), "%s %d", tr(STR_INK_ALL), static_cast<int>(filterRows.size()));
  } else {
    snprintf(allLabel, sizeof(allLabel), "%s", tr(STR_INK_ALL));
  }
  snprintf(readingLabel, sizeof(readingLabel), "%s %d", tr(STR_INK_READING), static_cast<int>(reading.size()));
  const bool unreadKnown = filterRowsFor == Filter::Unread && filterScanRow < 0;
  const bool finishedKnown = filterRowsFor == Filter::Finished && filterScanRow < 0;
  if (unreadKnown) {
    snprintf(unreadLabel, sizeof(unreadLabel), "%s %d", tr(STR_INK_UNREAD), static_cast<int>(filterRows.size()));
  } else {
    snprintf(unreadLabel, sizeof(unreadLabel), "%s", tr(STR_INK_UNREAD));
  }
  if (finishedKnown) {
    snprintf(finishedLabel, sizeof(finishedLabel), "%s %d", tr(STR_INK_DONE), static_cast<int>(filterRows.size()));
  } else {
    snprintf(finishedLabel, sizeof(finishedLabel), "%s", tr(STR_INK_DONE));
  }
  // Counts go before a chip does: on narrow screens (X3 in Vietnamese) the four filters fit without them; if they
  // still do not, the chips get less padding and a smaller gap (149: "Đã xong" was left out, yet the keys stopped on
  // it).
  const char* labels[] = {allLabel, readingLabel, unreadLabel, finishedLabel, tr(STR_MORE)};
  bool compact = false;
  int compactPad = 0;  // inner padding of a compact chip: what the row has left, shared out
  auto chipW = [&](const char* label) {
    return compact ? ink::textWidth(renderer, t.secondary, label) + compactPad : ink::chipWidth(renderer, t, label);
  };
  auto rowNeed = [&]() {
    int need = 0;
    for (int i = 0; i < (t.touch ? 4 : 5); ++i) need += chipW(labels[i]) + (compact ? t.gap / 4 : t.gap / 2);
    return need;
  };
  const int room = renderer.getScreenWidth() - 2 * t.margin + (compact ? t.gap / 4 : t.gap / 2);
  if (rowNeed() > room) {
    snprintf(allLabel, sizeof(allLabel), "%s", tr(STR_INK_ALL));
    snprintf(readingLabel, sizeof(readingLabel), "%s", tr(STR_INK_READING));
    snprintf(unreadLabel, sizeof(unreadLabel), "%s", tr(STR_INK_UNREAD));
    snprintf(finishedLabel, sizeof(finishedLabel), "%s", tr(STR_INK_DONE));
    if (rowNeed() > room) {
      compact = true;
      const int n = t.touch ? 4 : 5;
      int text = 0;
      for (int i = 0; i < n; ++i) text += ink::textWidth(renderer, t.secondary, labels[i]);
      const int spare = room - t.gap / 2 - text - n * std::max(2, t.gap / 4);
      compactPad = std::clamp(spare / n, 4, t.pad * 3 / 2);
    }
  }
  const int chipGap = compact ? std::max(2, t.gap / 4) : t.gap / 2;
  const ChipSpec chips[] = {
      {ID_CHIP + static_cast<int>(Filter::All), allLabel, filter == Filter::All},
      {ID_CHIP + static_cast<int>(Filter::Reading), readingLabel, filter == Filter::Reading},
      {ID_CHIP + static_cast<int>(Filter::Unread), unreadLabel, filter == Filter::Unread},
      {ID_CHIP + static_cast<int>(Filter::Finished), finishedLabel, filter == Filter::Finished},
      {ID_MORE, tr(STR_MORE), false},
  };
  const int chipCount = t.touch ? 4 : 5;
  int cx = t.margin;
  const int right = renderer.getScreenWidth() - t.margin;
  // Button devices: More always fits at the end; the filter chips share what is left.
  const int moreW = t.touch ? 0 : chipW(chips[4].label) + chipGap;
  uint8_t shown = 0;
  for (int i = 0; i < chipCount; ++i) {
    const int cw = chipW(chips[i].label);
    const bool more = i == 4;
    if (more) cx = std::max(cx, right - cw);
    if (!more && cx + cw > right - moreW) continue;  // no room left (the keys skip it: chipShown)
    shown |= static_cast<uint8_t>(1u << i);
    ink::chip(renderer, t, cx, l.chipY, chips[i].label, chips[i].selected, cw);
    if (!t.touch && chipFocus == i) {
      const int o = t.focusGap + t.focus;
      renderer.drawRoundedRect(cx - o, l.chipY - o, cw + 2 * o, ink::chipHeight(t) + 2 * o, t.focus, t.radius + o,
                               true);
    }
    touch.add(Rect{cx, l.chipY, cw, ink::chipHeight(t)}, chips[i].id, TouchRegistry::Item);
    cx += cw + chipGap;
  }
  chipShown = shown;

  std::vector<Cell> cells;
  layoutCells(l, cells);
  const int mid = (l.gridTop + l.gridBottom) / 2;

  if (scanning) {
    const library_scan::Status scan = library_scan::status();
    char message[96];
    if (scan.scanning && scan.organizing) {
      snprintf(message, sizeof(message), "%s", tr(STR_LIBRARY_ORGANIZING));
    } else if (scan.scanning && scan.books > 0) {
      snprintf(message, sizeof(message), tr(STR_LIBRARY_SCAN_COUNT), static_cast<unsigned>(scan.books));
    } else {
      snprintf(message, sizeof(message), "%s", tr(STR_LIBRARY_SCANNING));
    }
    ink::textCentred(renderer, t.body, 0, renderer.getScreenWidth(), mid, message);
    ink::textCentred(renderer, t.secondary, 0, renderer.getScreenWidth(),
                     mid + renderer.getLineHeight(t.body.id) * 3 / 2, tr(STR_INK_SCAN_BACKGROUND_HINT));
  } else if (filterScanRow >= 0) {
    char progress[64];
    snprintf(progress, sizeof(progress), tr(STR_INK_FILTERING), filterScanRow, allCount);
    ink::textCentred(renderer, t.body, 0, renderer.getScreenWidth(), mid, progress);
  } else if (count() == 0) {
    ink::textCentred(renderer, t.body, 0, renderer.getScreenWidth(), mid,
                     filter == Filter::All ? tr(STR_INK_NO_BOOKS) : tr(STR_INK_EMPTY_FILTER));
  } else if (loadedPageStart == pageStart && loadedFilter == filter && listView) {
    // Rows: the title on the left (cut with an ellipsis), the state on the right; the focused row inverted.
    if (!cells.empty()) renderer.fillRect(cells[0].x, cells[0].y, cells[0].w, 1, true);
    for (int i = 0; i < static_cast<int>(page.size()) && i < static_cast<int>(cells.size()); ++i) {
      const Item& item = page[i];
      const Cell& c = cells[i];
      const bool selected = !t.touch && chipFocus < 0 && i == focus;
      if (selected) {
        renderer.fillRoundedRect(c.x, c.y + 1, c.w, c.h - 1, t.radius, Color::Black);
      } else {
        renderer.fillRect(c.x, c.y + c.h - 1, c.w, 1, true);
      }
      char info[16] = "";
      const char* state = info;
      if (item.finished) {
        state = tr(STR_INK_DONE);
      } else if (RecentBookProgress::hasPercent(item.percent)) {
        snprintf(info, sizeof(info), "%d%%", static_cast<int>(item.percent + 0.5f));
      } else if (!item.opened) {
        state = tr(STR_INK_NEW);
      }
      const int cy = c.y + c.h / 2;
      const int stateW = *state ? ink::textWidth(renderer, t.secondary, state) : 0;
      if (stateW > 0) {
        ink::text(renderer, t.secondary, c.x + c.w - t.pad - stateW, ink::textTopForCentre(renderer, t.secondary, cy),
                  state, !selected);
      }
      const ink::Font titleFont{t.body.id, selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
      const int titleW = c.w - 2 * t.pad - (stateW > 0 ? stateW + t.gap : 0);
      ink::textFit(renderer, titleFont, c.x + t.pad, ink::textTopForCentre(renderer, titleFont, cy),
                   item.book.title.c_str(), titleW, !selected);
      touch.add(Rect{c.x, c.y, c.w, c.h}, i, TouchRegistry::Item);
    }
  } else if (loadedPageStart == pageStart && loadedFilter == filter) {
    for (int i = 0; i < static_cast<int>(page.size()) && i < static_cast<int>(cells.size()); ++i) {
      const Item& item = page[i];
      const Cell& c = cells[i];
      const int coverX = c.x + (c.w - c.coverW) / 2;
      drawCover(item, coverX, c.y, c.coverW, c.coverH);
      if (!t.touch && chipFocus < 0 && i == focus) {
        const int o = t.focusGap + t.focus;
        renderer.drawRoundedRect(coverX - o, c.y - o, c.coverW + 2 * o, c.coverH + 2 * o, t.focus, t.radius, true);
      }
      int ty = c.y + c.coverH + t.pad / 2;
      const int lh = renderer.getLineHeight(t.caption.id);
      const auto lines = renderer.wrappedText(t.caption.id, item.book.title.c_str(), c.w, 1);
      if (!lines.empty()) ink::text(renderer, t.caption, c.x, ty, lines[0].c_str());
      ty += lh;
      // Second line: a progress bar with the percentage, or "New" / "Finished".
      const int cy = ty + lh / 2;
      if (item.finished) {
        ink::text(renderer, ink::Font{t.caption.id, EpdFontFamily::BOLD}, c.x, ty, tr(STR_INK_FINISHED));
      } else if (RecentBookProgress::hasPercent(item.percent)) {
        char pct[8];
        snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(item.percent + 0.5f));
        const int pw = ink::textWidth(renderer, t.caption, pct);
        const int barH = ink::mm(t, 1.0f);
        ink::progressBar(renderer, t, c.x, cy - barH / 2, c.w - pw - t.pad / 2, barH,
                         static_cast<int>(item.percent * 10.0f));
        ink::text(renderer, t.caption, c.x + c.w - pw, ty, pct);
      } else if (!item.opened) {
        ink::text(renderer, ink::Font{t.caption.id, EpdFontFamily::BOLD}, c.x, ty, tr(STR_INK_NEW));
      }
      touch.add(Rect{c.x, c.y, c.w, c.h}, i, TouchRegistry::Item);
    }
  }

  const int pages = std::max(1, (count() + perPage - 1) / perPage);
  // A background scan is under way: said beside the page number (the list changes when it is done).
  const library_scan::Status scanNow = library_scan::status();
  const bool updating = !scanning && scanNow.scanning;
  shownScanBooks = updating ? scanNow.books : 0;
  if ((pages > 1 || updating) && filterScanRow < 0) {
    char note[64];
    if (updating && scanNow.books > 0) {
      snprintf(note, sizeof(note), tr(STR_INK_LIBRARY_UPDATING_COUNT), static_cast<unsigned>(scanNow.books));
    } else {
      snprintf(note, sizeof(note), "%s", tr(STR_INK_LIBRARY_UPDATING));
    }
    char label[96];
    if (pages > 1 && updating) {
      snprintf(label, sizeof(label), "%d / %d   %s", pageStart / perPage + 1, pages, note);
    } else if (updating) {
      snprintf(label, sizeof(label), "%s", note);
    } else {
      snprintf(label, sizeof(label), "%d / %d", pageStart / perPage + 1, pages);
    }
    const int iy = l.gridBottom + l.indicatorH / 2;
    ink::textCentred(renderer, t.secondary, 0, renderer.getScreenWidth(), iy, label);
    const int half = renderer.getScreenWidth() / 2;
    touch.add(Rect{0, l.gridBottom, half, l.indicatorH}, ID_PREV_PAGE, TouchRegistry::Item);
    touch.add(Rect{half, l.gridBottom, half, l.indicatorH}, ID_NEXT_PAGE, TouchRegistry::Item);
  }
  renderer.displayBuffer();
}
