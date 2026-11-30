#include "InkLibraryActivity.h"

#include <Arduino.h>
#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <InkUi.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/home/BookActions.h"
#include "activities/home/FileBrowserActionActivity.h"
#include "activities/home/RecentBookProgress.h"
#include "activities/library/LibraryActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"
#include "sync/BookSyncFile.h"
#include "sync/SyncPending.h"

namespace {

constexpr int TAB_TODAY = 0, TAB_LIBRARY = 1, TAB_SETTINGS = 4;
constexpr unsigned long HOLD_MS = 600;

ink::Tabs tabs() {
  return {{tr(STR_INK_TODAY), tr(STR_LIBRARY), tr(STR_POKEMON), tr(STR_INK_APPS), tr(STR_SETTINGS_TITLE)}, TAB_LIBRARY};
}

float progressOf(const RecentBook& book) {
  return FsHelpers::hasEpubExtension(book.path) ? RecentBookProgress::loadCachedEpubPercent(book)
                                                : RecentBookProgress::loadPercent(book);
}

std::string thumbSourceFor(const std::string& path) {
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

}  // namespace

InkLibraryActivity::InkLibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Library", renderer, mappedInput), index(true) {}

void InkLibraryActivity::onEnter() {
  Activity::onEnter();
  RECENT_BOOKS.ensureLoaded();
  loadReading();
  // Paint the chrome first; the scan (if the card changed) runs from loop().
  scanning = library::libraryIndexNeedsRefresh() || !index.open(library::libraryIndexPath());
  if (!scanning) {
    indexReady = true;
    allCount = index.bookCount();
  }
  requestUpdate();
}

void InkLibraryActivity::onExit() {
  index.close();
  page.clear();
  Activity::onExit();
}

// Rebuilds the index with progress on screen; Back or a touch cancels and the previous index stays in use.
void InkLibraryActivity::ensureIndex() {
  index.close();
  library::BuildStats stats;
  library::BuildCallbacks callbacks;
  callbacks.context = this;
  callbacks.cancelRequested = &InkLibraryActivity::scanCancelRequested;
  callbacks.progress = &InkLibraryActivity::onScanProgress;
  scanBackHeldAtStart = mappedInput.isPressed(MappedInputManager::Button::Back);
  {
    RenderLock lock(*this);
    drawScanScreen(tr(STR_LIBRARY_SCANNING));
    if (!library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0, &callbacks)) {
      LOG_ERR("LIB", "Library scan stopped (%d); keeping the previous index", static_cast<int>(stats.failure));
    }
  }
  indexReady = index.open(library::libraryIndexPath()) || index.openForReconciliation(library::libraryIndexPath());
  allCount = indexReady ? index.bookCount() : 0;
  scanning = false;
  loadedPageStart = -1;
}

void InkLibraryActivity::loadReading() {
  reading.clear();
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book) || !Storage.exists(book.path.c_str())) continue;
    if (BookActions::isBookCompletedForList(book.path)) continue;
    reading.push_back(book);
  }
}

bool InkLibraryActivity::readRow(const int row, RecentBook& book) {
  if (filter == Filter::Reading) {
    if (row < 0 || row >= static_cast<int>(reading.size())) return false;
    book = reading[row];
    return true;
  }
  if (!indexReady) return false;
  const uint16_t ordinal = index.ordinalForRow(library::SortOrder::TitleAsc, static_cast<uint16_t>(row));
  library::ClixRecord record{};
  if (ordinal == UINT16_MAX || !index.readRecord(ordinal, record) ||
      !index.readDisplayText(record, book.title, book.author) || !index.readPath(record, book.path)) {
    return false;
  }
  book.coverBmpPath.clear();
  return true;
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
    if (item.book.coverBmpPath.empty()) item.book.coverBmpPath = thumbSourceFor(item.book.path);
    item.finished = BookActions::isBookCompletedForList(item.book.path);
    page.push_back(std::move(item));
  }
  loadedPageStart = pageStart;
  loadedFilter = filter;
  thumbsPending = true;
  thumbCursor = 0;
  thumbsMade = false;
  lastThumbPaint = millis();
  focus = std::clamp(focus, 0, std::max(0, static_cast<int>(page.size()) - 1));
}

// One cover per call. A cover decode needs a large contiguous block; without it (no PSRAM, a book just laid out)
// covers wait for a later visit rather than squeezing the reader.
void InkLibraryActivity::generateNextThumb() {
  constexpr uint32_t MIN_BLOCK_FOR_COVER = 64 * 1024;
  constexpr size_t MAX_NO_COVER = 128;
  constexpr unsigned long REPAINT_MS = 2000;
  if (ESP.getMaxAllocHeap() < MIN_BLOCK_FOR_COVER) {
    LOG_INF("LIB", "Covers skipped: largest free block %u", static_cast<unsigned>(ESP.getMaxAllocHeap()));
    thumbsPending = false;
    return;
  }
  while (thumbCursor < page.size()) {
    const Item& item = page[thumbCursor++];
    const std::string& path = item.book.path;
    if (item.book.coverBmpPath.empty()) continue;
    if (std::find(noCover.begin(), noCover.end(), path) != noCover.end()) continue;
    const std::string thumb = UITheme::getCoverThumbPath(item.book.coverBmpPath, coverW, coverH, false);
    if (thumb.empty() || Storage.exists(thumb.c_str())) continue;
    bool made = false;
    if (FsHelpers::hasEpubExtension(path)) {
      auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
      made = epub && epub->generateThumbBmpFromSource(coverW, coverH, &renderer, SETTINGS.getReaderFontId());
    } else if (FsHelpers::hasXtcExtension(path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
      made = xtc && xtc->load() && xtc->generateThumbBmp(static_cast<uint16_t>(coverW), static_cast<uint16_t>(coverH));
    }
    if (made) {
      thumbsMade = true;
    } else if (noCover.size() < MAX_NO_COVER) {
      noCover.push_back(path);
    }
    if (thumbsMade && millis() - lastThumbPaint >= REPAINT_MS) {
      lastThumbPaint = millis();
      requestUpdate();
    }
    return;  // one decode per pass
  }
  thumbsPending = false;
  if (thumbsMade) requestUpdate();
}

void InkLibraryActivity::drawScanScreen(const char* message) const {
  const auto& t = inkTheme(renderer);
  renderer.clearScreen();
  drawInkStatusBar(renderer);
  const int y = ink::screenTitle(renderer, t, t.statusH, tr(STR_LIBRARY));
  const int mid = (y + renderer.getScreenHeight()) / 2;
  ink::textCentred(renderer, t.body, 0, renderer.getScreenWidth(), mid, message);
  ink::textCentred(renderer, t.secondary, 0, renderer.getScreenWidth(), mid + renderer.getLineHeight(t.body.id) * 3 / 2,
                   tr(STR_INK_SCAN_CANCEL_HINT));
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

bool InkLibraryActivity::scanCancelRequested(void* context) {
  auto* self = static_cast<InkLibraryActivity*>(context);
  auto& input = self->mappedInput;
  input.update();  // the build blocks the main loop
  int x = 0, y = 0;
  if (input.wasScreenTouchDown(x, y)) {
    input.suppressCurrentTouchContact();
    return true;
  }
  const bool backHeld = input.isPressed(MappedInputManager::Button::Back);
  if (self->scanBackHeldAtStart) {
    if (!backHeld) self->scanBackHeldAtStart = false;
    return false;
  }
  return backHeld || input.wasPressed(MappedInputManager::Button::Back);
}

void InkLibraryActivity::onScanProgress(void* context, const library::BuildProgress& progress) {
  const auto* self = static_cast<const InkLibraryActivity*>(context);
  if (progress.phase == library::BuildPhase::Organizing) {
    self->drawScanScreen(tr(STR_LIBRARY_ORGANIZING));
    return;
  }
  char message[96];
  snprintf(message, sizeof(message), tr(STR_LIBRARY_SCAN_COUNT), static_cast<unsigned>(progress.books));
  self->drawScanScreen(message);
}

void InkLibraryActivity::setFilter(const Filter next) {
  if (filter == next) return;
  filter = next;
  pageStart = 0;
  focus = 0;
  requestUpdate();
}

void InkLibraryActivity::movePage(const int delta) {
  const int next = pageStart + delta * perPage;
  if (next < 0 || next >= count()) return;
  pageStart = next;
  focus = delta > 0 ? 0 : perPage - 1;
  requestUpdate();
}

void InkLibraryActivity::moveFocus(const int delta) {
  const int next = focus + delta;
  if (next < 0) {
    if (pageStart > 0) movePage(-1);
    return;
  }
  if (next >= static_cast<int>(page.size())) {
    if (pageStart + perPage < count()) movePage(1);
    return;
  }
  focus = next;
  requestUpdate();
}

void InkLibraryActivity::openBook(const int slot) {
  if (slot < 0 || slot >= static_cast<int>(page.size())) return;
  const std::string path = page[slot].book.path;
  index.close();
  onSelectBook(path);
}

void InkLibraryActivity::openTab(const int tab) {
  switch (tab) {
    case TAB_TODAY:
      onGoHome();
      break;
    case TAB_SETTINGS:
      activityManager.goToSettings();
      break;
    case TAB_LIBRARY:
      break;
    default:
      setInkPendingTab(tab);
      onGoHome();
      break;
  }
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
        loadedPageStart = -1;
        requestUpdate();
      });
    };
    switch (static_cast<FileBrowserAction>(action->action)) {
      case FileBrowserAction::ToggleCompleted: {
        bool completed = false;
        BookActions::toggleBookCompleted(book.path, book.title, completed);
        loadReading();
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
          library::invalidateLibraryIndex();
          scanning = true;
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
  if (scanning) {
    ensureIndex();
    requestUpdate();
    return;
  }
  if (loadedPageStart != pageStart || loadedFilter != filter) {
    RenderLock lock(*this);
    loadPage();
    requestUpdate();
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
    if (id == ID_CHIP_ALL) {
      setFilter(Filter::All);
    } else if (id == ID_CHIP_READING) {
      setFilter(Filter::Reading);
    } else if (id == ID_CHIP_FOLDERS) {
      activityManager.goToFileBrowser();
    } else if (id == ID_SEARCH) {
      index.close();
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

  using Button = MappedInputManager::Button;
  // Holding Left/Right changes tab; a short press moves the focus. Holding Confirm opens the book's actions.
  for (const Button button : {Button::Left, Button::Right}) {
    if (mappedInput.isPressed(button) && mappedInput.getHeldTime() >= HOLD_MS && !longPressHandled) {
      longPressHandled = true;
      openTab(button == Button::Left ? TAB_TODAY : 2);
      return;
    }
    if (mappedInput.wasReleased(button)) {
      if (longPressHandled) {
        longPressHandled = false;
      } else {
        moveFocus(button == Button::Left ? -1 : 1);
      }
      return;
    }
  }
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
  if (mappedInput.wasPressed(Button::Up) || mappedInput.wasPressed(Button::PageBack)) {
    moveFocus(-columns);
    return;
  }
  if (mappedInput.wasPressed(Button::Down) || mappedInput.wasPressed(Button::PageForward)) {
    moveFocus(columns);
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    onGoHome();
    return;
  }
  // Nothing to handle: make the next missing cover.
  if (thumbsPending && coverW > 0) generateNextThumb();
}

void InkLibraryActivity::layoutCells(const int top, const int bottom, std::vector<Cell>& cells) {
  const auto& t = inkTheme(renderer);
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  columns = 3;
  const int colW = (w - (columns - 1) * t.gap) / columns;
  const int textH = 2 * renderer.getLineHeight(t.caption.id) + ink::mm(t, 1.6f);
  const int coverHeight = colW * 3 / 2;
  const int cellH = coverHeight + t.pad / 2 + textH;
  const int rows = std::max(1, (bottom - top + t.gap) / (cellH + t.gap));
  if (rows * columns != perPage) {
    perPage = rows * columns;
    pageStart = (pageStart / perPage) * perPage;
    loadedPageStart = -1;  // loop() reloads the page at the new size
  }
  coverW = colW;
  coverH = coverHeight;
  cells.clear();
  for (int i = 0; i < perPage; ++i) {
    const int col = i % columns, row = i / columns;
    cells.push_back({t.margin + col * (colW + t.gap), top + row * (cellH + t.gap), colW, cellH, coverHeight});
  }
}

void InkLibraryActivity::drawCover(const Item& item, const int x, const int y, const int w, const int h) const {
  const auto& t = inkTheme(renderer);
  bool drawn = false;
  if (!item.book.coverBmpPath.empty()) {
    const std::string thumb = UITheme::getCoverThumbPath(item.book.coverBmpPath, w, h, false);
    FsFile file;
    if (!thumb.empty() && Storage.exists(thumb.c_str()) && Storage.openFileForRead("LIB", thumb, file)) {
      Bitmap bitmap(file);
      if (bitmap.parseHeaders() == BmpReaderError::Ok) drawn = renderer.drawBitmap(bitmap, x, y, w, h);
      file.close();
    }
  }
  if (!drawn) {
    // No cover yet: the title on a light page.
    renderer.fillRectDither(x, y, w, h, Color::LightGray);
    const int lh = renderer.getLineHeight(t.caption.id);
    const auto lines = renderer.wrappedText(t.caption.id, item.book.title.c_str(), w - t.pad, 4);
    const int band = lh * static_cast<int>(lines.size()) + t.pad / 2;
    renderer.fillRect(x, y + (h - band) / 2, w, band, false);
    int ty = y + (h - band) / 2 + t.pad / 4;
    for (const auto& line : lines) {
      ink::textCentred(renderer, t.caption, x, w, ty + lh / 2, line.c_str());
      ty += lh;
    }
  }
  renderer.drawRect(x, y, w, h, 1, true);
}

void InkLibraryActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();
  drawInkStatusBar(renderer);

  int top = t.statusH;
  int bottom;
  if (t.touch) {
    bottom = ink::tabBar(renderer, t, tabs());
    for (int i = 0; i < ink::TAB_COUNT; ++i) {
      int x, y, w, h;
      ink::tabBarCell(renderer, t, i, x, y, w, h);
      touch.add(Rect{x, y, w, h}, i, TouchRegistry::Tab);
    }
    // Title with the search button on the right.
    const int titleTop = top;
    top = ink::screenTitle(renderer, t, top, tr(STR_LIBRARY));
    const int b = t.controlH;
    const int bx = renderer.getScreenWidth() - t.margin - b, by = titleTop + (top - titleTop - b) / 2;
    renderer.drawRoundedRect(bx, by, b, b, t.border, t.radius, true);
    ink::icon(renderer, ink::Icon::Search, bx + b / 2, by + b / 2, b * 2 / 3, t.border);
    touch.add(Rect{bx - t.gap, titleTop, b + 2 * t.gap, top - titleTop}, ID_SEARCH, TouchRegistry::Item);
  } else {
    top = ink::tabStrip(renderer, t, top, tabs()) + t.gap;
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), "<", ">"};
    bottom = ink::keyHints(renderer, t, hints);
  }

  // Filter chips.
  char allLabel[32], readingLabel[32];
  snprintf(allLabel, sizeof(allLabel), "%s %d", tr(STR_INK_ALL), allCount);
  snprintf(readingLabel, sizeof(readingLabel), "%s %d", tr(STR_INK_READING), static_cast<int>(reading.size()));
  int cx = t.margin;
  const int chipY = top;
  int w = ink::chip(renderer, t, cx, chipY, allLabel, filter == Filter::All);
  touch.add(Rect{cx, chipY, w, ink::chipHeight(t)}, ID_CHIP_ALL, TouchRegistry::Item);
  cx += w + t.gap / 2;
  w = ink::chip(renderer, t, cx, chipY, readingLabel, filter == Filter::Reading);
  touch.add(Rect{cx, chipY, w, ink::chipHeight(t)}, ID_CHIP_READING, TouchRegistry::Item);
  cx += w + t.gap / 2;
  w = ink::chip(renderer, t, cx, chipY, tr(STR_INK_FOLDERS), false);
  touch.add(Rect{cx, chipY, w, ink::chipHeight(t)}, ID_CHIP_FOLDERS, TouchRegistry::Item);
  top = chipY + ink::chipHeight(t) + t.gap;

  // Page indicator along the bottom of the grid.
  const int indicatorH = renderer.getLineHeight(t.caption.id) + t.gap / 2;
  const int gridBottom = bottom - indicatorH;
  std::vector<Cell> cells;
  layoutCells(top, gridBottom, cells);

  if (scanning) {
    ink::textCentred(renderer, t.body, 0, renderer.getScreenWidth(), (top + gridBottom) / 2, tr(STR_LIBRARY_SCANNING));
  } else if (count() == 0) {
    ink::textCentred(renderer, t.body, 0, renderer.getScreenWidth(), (top + gridBottom) / 2, tr(STR_INK_NO_BOOKS));
  } else if (loadedPageStart == pageStart && loadedFilter == filter) {
    for (int i = 0; i < static_cast<int>(page.size()) && i < static_cast<int>(cells.size()); ++i) {
      const Item& item = page[i];
      const Cell& c = cells[i];
      drawCover(item, c.x, c.y, c.w, c.coverH);
      if (!t.touch && i == focus) {
        const int o = t.focusGap + t.focus;
        renderer.drawRoundedRect(c.x - o, c.y - o, c.w + 2 * o, c.coverH + 2 * o, t.focus, t.radius, true);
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
  if (pages > 1) {
    char label[24];
    snprintf(label, sizeof(label), "%d / %d", pageStart / perPage + 1, pages);
    const int iy = gridBottom + indicatorH / 2;
    ink::textCentred(renderer, t.secondary, 0, renderer.getScreenWidth(), iy, label);
    const int half = renderer.getScreenWidth() / 2;
    touch.add(Rect{0, gridBottom, half, indicatorH}, ID_PREV_PAGE, TouchRegistry::Item);
    touch.add(Rect{half, gridBottom, half, indicatorH}, ID_NEXT_PAGE, TouchRegistry::Item);
  }
  renderer.displayBuffer();
}
