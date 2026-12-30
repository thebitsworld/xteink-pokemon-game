#include "EpubReaderChapterSelectionActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <OwnedFileRead.h>
#include <OwnedFileSwap.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "FilenameFontSystem.h"
#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "components/icons/listIcons.h"
#include "util/InputReleaseGuard.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;
// The folded branches of a book, in its cache folder.
constexpr char FOLDS_FILE[] = "/toc-folds.bin";
}  // namespace

EpubReaderChapterSelectionActivity::EpubReaderChapterSelectionActivity(GfxRenderer& renderer,
                                                                       MappedInputManager& mappedInput,
                                                                       const std::shared_ptr<Epub>& epub,
                                                                       const std::string& epubPath,
                                                                       const int currentTocIndex)
    : Activity("EpubReaderChapterSelection", renderer, mappedInput),
      epub(epub),
      epubPath(epubPath),
      currentTocIndex(currentTocIndex),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

// The levels saved by an earlier opening. False: none for this table, or no memory.
bool EpubReaderChapterSelectionActivity::loadSavedLevels() {
  const std::string path = epub->getCachePath() + BookMetadataCache::TOC_LEVELS_FILE;
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("TOC", path, file)) return false;
  const int count = epub->getTocItemsCount();
  uint8_t header[TocFolding::LEVELS_HEADER_BYTES];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header))) return false;
  switch (TocFolding::readLevelsHeader(header, file.fileSize(), count, epub->metadataCacheBytes())) {
    case TocFolding::SavedLevels::Flat:
      return true;
    case TocFolding::SavedLevels::Nested:
      if (folding.begin(count) && file.read(folding.levelBytes(), count) == count) {
        folding.finish();
        return true;
      }
      folding.beginFlat(count);
      return false;
    case TocFolding::SavedLevels::Other:
      break;
  }
  return false;
}

// The levels from the book cache, which means the whole table there, once: they are then saved.
bool EpubReaderChapterSelectionActivity::readLevels() {
  const int count = epub->getTocItemsCount();
  if (!folding.begin(count)) {
    LOG_ERR("TOC", "OOM: contents levels, nothing can be folded");
    return false;
  }
  LOG_DBG("TOC", "Reading the levels of %d contents entries", count);
  const bool read = epub->visitTocLevels(
      [](void* context, const int index, const uint8_t level) {
        static_cast<TocFolding*>(context)->setLevel(index, level);
      },
      &folding);
  if (!read) {
    LOG_ERR("TOC", "Contents levels could not be read, nothing can be folded");
    folding.beginFlat(count);
    return false;
  }
  const bool nested = folding.finish();
  const size_t size = TocFolding::LEVELS_HEADER_BYTES + (nested ? static_cast<size_t>(count) : 0);
  if (const auto record = makeUniqueNoThrow<uint8_t[]>(size)) {
    TocFolding::writeLevelsHeader(record.get(), count, epub->metadataCacheBytes(), nested);
    if (nested) std::copy_n(folding.levelBytes(), count, record.get() + TocFolding::LEVELS_HEADER_BYTES);
    OwnedFileSwap::save("TOC", epub->getCachePath() + BookMetadataCache::TOC_LEVELS_FILE, record.get(), size);
  }
  return true;
}

void EpubReaderChapterSelectionActivity::loadFolding() {
  foldingChanged = false;
  folding.beginFlat(epub->getTocItemsCount());
  if (folding.rows() < 2 || (!loadSavedLevels() && !readLevels()) || !folding.foldable()) return;

  const size_t capacity = folding.stateBytes() + 1;  // one more, so that a longer file does not pass for ours
  if (const auto state = makeUniqueNoThrow<uint8_t[]>(capacity)) {
    size_t length = 0;
    if (OwnedFileSwap::read("TOC", epub->getCachePath() + FOLDS_FILE, state.get(), capacity, 1, length) ==
        OwnedFileSwap::ReadResult::Loaded) {
      folding.loadState(state.get(), length);
    }
  }
  folding.reveal(currentTocIndex);
}

void EpubReaderChapterSelectionActivity::saveFolding() {
  if (!foldingChanged) return;
  foldingChanged = false;
  const size_t size = folding.stateBytes();
  const auto state = makeUniqueNoThrow<uint8_t[]>(size);
  if (!state) {
    LOG_ERR("TOC", "OOM: folded contents not saved");
    return;
  }
  folding.saveState(state.get());
  OwnedFileSwap::save("TOC", epub->getCachePath() + FOLDS_FILE, state.get(), size);
}

void EpubReaderChapterSelectionActivity::toggleFold(const int tocIndex, const bool followSelection) {
  {
    RenderLock lock(*this);
    folding.toggle(tocIndex);
    foldingChanged = true;
    // A selection that is folded away goes to the branch it was in.
    selectorIndex = folding.entryAt(folding.rowOf(selectorIndex));
    topIndex = followSelection
                   ? followListSelection(folding.rowOf(selectorIndex), topIndex, visibleRows, folding.rows())
                   : scrollListBy(topIndex, 0, visibleRows, folding.rows());
  }
  requestUpdate();
}

void EpubReaderChapterSelectionActivity::foldSelected() {
  const int entry = folding.hasChildren(selectorIndex) ? selectorIndex : folding.parentOf(selectorIndex);
  if (entry >= 0) toggleFold(entry, true);
}

void EpubReaderChapterSelectionActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock(*this);
    filenameFontSystem.ensureLoaded(renderer);
    loadFolding();
  }
  ignoreInitialUpRelease = mappedInput.isPhysicalPressed(MappedInputManager::Button::Up);
  ignoreInitialDownRelease = mappedInput.isPhysicalPressed(MappedInputManager::Button::Down);
  ignoreInitialConfirmHold = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  confirmHoldHandled = false;
  mappedInput.setReaderTouchscreenOverride(true);

  // epub is a required collaborator: the caller dereferences it before constructing
  // this activity, and loop()/render() use it unguarded on every frame.
  selectorIndex = currentTocIndex;
  if (selectorIndex < 0) selectorIndex = 0;
  topIndex = 0;
  visibleRows = 1;
  initialViewportPending = true;
  uiReady = false;
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &EpubReaderChapterSelectionActivity::onRowEvent, this);
  app.setScreen(&EpubReaderChapterSelectionActivity::chapterScreen, this);
  requestUpdate();
}

void EpubReaderChapterSelectionActivity::onExit() {
  mappedInput.setReaderTouchscreenOverride(false);
  saveFolding();
  Activity::onExit();
}

void EpubReaderChapterSelectionActivity::selectChapter() {
  const auto tocItem = epub->getTocItem(selectorIndex);
  if (tocItem.spineIndex < 0) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
  } else {
    setResult(ChapterResult{tocItem.spineIndex, tocItem.anchor});
  }
  finish();
}

void EpubReaderChapterSelectionActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<EpubReaderChapterSelectionActivity*>(user);
  if (event.value < 0 || event.value >= self->epub->getTocItemsCount()) return;
  if (self->folding.hasChildren(event.value) && self->tapX >= self->foldTouchX) {
    self->app.clearTapFlash();
    self->toggleFold(event.value, false);
    return;
  }
  self->selectorIndex = event.value;
  self->app.clearTapFlash();
  self->selectChapter();
}

void EpubReaderChapterSelectionActivity::loop() {
  // A held side shortcut opens this list before its release. Keep that hold
  // from scrolling the new list or selecting a different chapter.
  if (InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Up, ignoreInitialUpRelease) ||
      InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Down,
                                               ignoreInitialDownRelease)) {
    return;
  }

  const int totalItems = folding.rows();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, safe);
  if (TouchHeaderBackButton::wasTapped(mappedInput, header) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }

  if (uiReady) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      tapX = snap.touchX;
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const int delta = swipe == MappedInputManager::SwipeDir::Up ? visibleRows : -visibleRows;
    const int next = scrollListBy(topIndex, delta, visibleRows, totalItems);
    if (next != topIndex) {
      topIndex = next;
      requestUpdate();
    }
    return;
  }

  if (ignoreInitialConfirmHold) {
    ignoreInitialConfirmHold = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  } else if (!confirmHoldHandled && folding.foldable() && mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
             mappedInput.getHeldTime() >= SETTINGS.getReaderButtonLongPressDuration()) {
    // Also where there is nothing to fold: in a list that folds, a hold never opens a chapter.
    foldSelected();
    confirmHoldHandled = true;
    return;
  }

  const auto moveSelection = [this, totalItems](const int row) {
    selectorIndex = folding.entryAt(row);
    topIndex = followListSelection(row, topIndex, visibleRows, totalItems);
    requestUpdate();
  };
  buttonNavigator.onNextRelease([this, totalItems, &moveSelection] {
    moveSelection(ButtonNavigator::nextIndex(folding.rowOf(selectorIndex), totalItems));
  });
  buttonNavigator.onPreviousRelease([this, totalItems, &moveSelection] {
    moveSelection(ButtonNavigator::previousIndex(folding.rowOf(selectorIndex), totalItems));
  });
  buttonNavigator.onNextContinuous([this, totalItems, &moveSelection] {
    moveSelection(ButtonNavigator::nextPageIndex(folding.rowOf(selectorIndex), totalItems, visibleRows));
  });
  buttonNavigator.onPreviousContinuous([this, totalItems, &moveSelection] {
    moveSelection(ButtonNavigator::previousPageIndex(folding.rowOf(selectorIndex), totalItems, visibleRows));
  });

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (confirmHoldHandled) {
      confirmHoldHandled = false;
    } else {
      selectChapter();
    }
  } else if (confirmHoldHandled && !mappedInput.isPressed(MappedInputManager::Button::Confirm)) {
    confirmHoldHandled = false;
  }
}

void EpubReaderChapterSelectionActivity::chapterScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<EpubReaderChapterSelectionActivity*>(user)->buildChapterScreen(screen);
}

void EpubReaderChapterSelectionActivity::buildChapterScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  setUiContentMargin(screen, renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput, safe.y)),
                                 static_cast<int16_t>(renderer.getScreenWidth() - safe.x - safe.width),
                                 static_cast<int16_t>(renderer.getScreenHeight() - safe.y - safe.height),
                                 static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  const int totalItems = folding.rows();
  const int selectedRow = folding.rowOf(selectorIndex);
  FilenameUiFontScope fonts(uiTarget, renderer);
  fui::ListProps props;
  props.labelText = screen.theme().bodyText;
  const auto rows = configureUiList(props, screen.theme(), screen.body());
  visibleRows = rows > 0 ? rows : 1;
  topIndex = initialViewportPending ? followListSelection(selectedRow, 0, visibleRows, totalItems)
                                    : scrollListBy(topIndex, 0, visibleRows, totalItems);
  initialViewportPending = false;

  const size_t drawCount =
      std::min({static_cast<size_t>(visibleRows), CHAPTER_WINDOW_SIZE, static_cast<size_t>(totalItems - topIndex)});
  // The fold mark stands at the end of the row, which leaves the titles where they are in a flat table.
  const bool largeMark = props.rowHeight >= 64;
  const fui::BitmapRef openMark = fui::bitmapFromIcon(largeMark ? icon_chevron_down_32 : icon_chevron_down_24);
  const fui::BitmapRef foldedMark = fui::bitmapFromIcon(largeMark ? icon_chevron_right_32 : icon_chevron_right_24);
  foldTouchX = screen.body().right() - screen.theme().listInset -
               std::max<int>(props.rowHeight, screen.theme().minTouchSize);
  int entry = folding.entryAt(topIndex);
  for (size_t i = 0; i < drawCount; ++i, entry = folding.entryAfter(entry)) {
    const auto item = epub->getTocItem(entry);
    const size_t indent = item.level > 0 ? static_cast<size_t>(item.level - 1) * 2 : 0;
    labelWindow[i].assign(indent, ' ');
    labelWindow[i] += item.title;
    itemWindow[i] = fui::ListItem{};
    itemWindow[i].label = labelWindow[i].c_str();
    itemWindow[i].actionValue = static_cast<int16_t>(entry);
    if (folding.hasChildren(entry)) itemWindow[i].valueIcon = folding.isOpen(entry) ? &openMark : &foldedMark;
  }

  props.items = itemWindow.data();
  props.count = static_cast<uint16_t>(drawCount);
  props.selectedIndex = static_cast<int16_t>(selectedRow - topIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.topIndex = 0;
  screen.list(props);
  fui::drawListScrollIndicator(screen.target(), screen.body(), static_cast<size_t>(totalItems), visibleRows, topIndex,
                               screen.theme().listScrollWidth, screen.theme().listScrollSide,
                               screen.theme().listScrollInset);
}

void EpubReaderChapterSelectionActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, safe);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_SELECT_CHAPTER), true);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_SELECT_CHAPTER),
                   folding.foldable() ? tr(STR_TOC_HOLD_TO_FOLD) : nullptr, true);
  }
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  renderer.displayBuffer();
}
