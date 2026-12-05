#include "BookSearchActivity.h"

#include <Arduino.h>
#include <Epub.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Print.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "util/InputReleaseGuard.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId ACTION_ROW = 1;
// While searching, the list is redrawn at most this often (each redraw is a panel refresh).
constexpr uint32_t SEARCH_REDRAW_MS = 2500;
constexpr size_t CHAPTER_TITLE_MAX = 48;

// Feeds the chapter's bytes to the scanner as the ZIP reader inflates them.
class ScannerSink final : public Print {
 public:
  explicit ScannerSink(booksearch::ChapterScanner& scanner) : scanner(scanner) {}
  size_t write(const uint8_t b) override {
    scanner.feed(&b, 1);
    return 1;
  }
  size_t write(const uint8_t* buffer, const size_t size) override {
    scanner.feed(buffer, size);
    return size;
  }

 private:
  booksearch::ChapterScanner& scanner;
};
}  // namespace

BookSearchActivity::BookSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                       std::shared_ptr<Epub> epub, std::string query, const int startSpine)
    : Activity("BookSearch", renderer, mappedInput),
      epub(std::move(epub)),
      query(std::move(query)),
      foldedQuery(booksearch::foldQuery(this->query)),
      startSpine(startSpine),
      scanner(foldedQuery, hits, MAX_HITS),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

void BookSearchActivity::onEnter() {
  Activity::onEnter();
  ignoreInitialBackRelease = mappedInput.isPressed(MappedInputManager::Button::Back);
  ignoreInitialConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  ignoreInitialPowerRelease = mappedInput.isPressed(MappedInputManager::Button::Power);
  spineCount = epub ? epub->getSpineItemsCount() : 0;
  if (startSpine < 0 || startSpine >= spineCount) startSpine = 0;
  searching = spineCount > 0 && foldedQuery.size() >= booksearch::MIN_QUERY_BYTES;
  hits.reserve(16);
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &BookSearchActivity::onRowEvent, this);
  app.setScreen(&BookSearchActivity::listScreen, this);
  lastRenderMs = millis();
  requestUpdate();
}

void BookSearchActivity::onExit() {
  hits.clear();
  hits.shrink_to_fit();
  hitChapters.clear();
  hitChapters.shrink_to_fit();
  Activity::onExit();
}

void BookSearchActivity::scanNextChapter() {
  const int spine = (startSpine + chaptersScanned) % spineCount;
  const size_t before = hits.size();
  {
    RenderLock lock(*this);
    scanner.begin(static_cast<uint16_t>(spine));
  }
  ScannerSink sink(scanner);
  const auto href = epub->getSpineItem(spine).href;
  bool ok = false;
  {
    // The list is drawn from `hits` by the render task: hold the lock while hits may grow.
    RenderLock lock(*this);
    {
      // ZIP inflation borrows the framebuffer's storage, as the reader's section builder does (the X3 has no
      // PSRAM); every render here redraws the whole screen, so the blank frame it leaves is never shown.
      GfxRenderer::FrameBufferLoan loan(renderer);
      ok = epub->readItemContentsToStream(href, sink, 1024);
    }
    scanner.finish();
    if (hits.size() > before) {
      std::string title;
      const int tocIndex = epub->getTocIndexForSpineIndex(spine);
      if (tocIndex >= 0) title = epub->getTocItem(tocIndex).title;
      if (title.size() > CHAPTER_TITLE_MAX) {
        size_t cut = CHAPTER_TITLE_MAX;
        while (cut > 0 && (static_cast<uint8_t>(title[cut]) & 0xC0) == 0x80) --cut;
        title.resize(cut);
        title += "...";
      }
      hitChapters.resize(hits.size(), title);
    }
  }
  if (!ok) LOG_ERR("BSRCH", "Could not read spine %d (%s)", spine, href.c_str());
  ++chaptersScanned;
  if (chaptersScanned >= spineCount || scanner.full()) searching = false;
}

void BookSearchActivity::selectHit() {
  if (selectedIndex < 0 || selectedIndex >= static_cast<int>(hits.size())) return;
  const auto& hit = hits[selectedIndex];
  setResult(BookmarkResult{hit.spineIndex, hit.progress, UINT16_MAX});
  finish();
}

void BookSearchActivity::cancel() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void BookSearchActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<BookSearchActivity*>(user);
  if (event.value < 0 || event.value >= static_cast<int16_t>(self->hits.size())) return;
  self->selectedIndex = event.value;
  self->app.clearTapFlash();
  self->selectHit();
}

void BookSearchActivity::loop() {
  if (InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Back,
                                               ignoreInitialBackRelease) ||
      InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Power,
                                               ignoreInitialPowerRelease) ||
      InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Confirm,
                                               ignoreInitialConfirmRelease)) {
    return;
  }

  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, safe);
  if (TouchHeaderBackButton::wasTapped(mappedInput, header) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (searching && !hits.empty()) {
      // First Back stops the search and keeps what was found.
      searching = false;
      requestUpdate();
      return;
    }
    cancel();
    return;
  }
  if (uiReady) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      mappedInput.wasReleased(MappedInputManager::Button::Power)) {
    selectHit();
    return;
  }
  const int count = static_cast<int>(hits.size());
  const auto swipe = mappedInput.wasSwipe();
  if (count > 0 && (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down)) {
    const int next = scrollListBy(topIndex, swipe == MappedInputManager::SwipeDir::Up ? visibleRows : -visibleRows,
                                  visibleRows, count);
    if (next != topIndex) {
      topIndex = next;
      requestUpdate();
    }
    return;
  }
  if (count > 0) {
    const auto move = [this, count](const int next) {
      selectedIndex = next;
      topIndex = followListSelection(selectedIndex, topIndex, visibleRows, count);
      requestUpdate();
    };
    buttonNavigator.onNext([this, count, &move] { move(ButtonNavigator::nextIndex(selectedIndex, count)); });
    buttonNavigator.onPrevious([this, count, &move] { move(ButtonNavigator::previousIndex(selectedIndex, count)); });
  }

  if (searching) {
    scanNextChapter();
    const uint32_t now = millis();
    if (!searching || now - lastRenderMs >= SEARCH_REDRAW_MS) {
      lastRenderMs = now;
      requestUpdate();
    }
  }
}

void BookSearchActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<BookSearchActivity*>(user)->buildListScreen(screen);
}

void BookSearchActivity::buildListScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  setUiContentMargin(screen, renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput, safe.y)),
                                 static_cast<int16_t>(renderer.getScreenWidth() - safe.x - safe.width),
                                 static_cast<int16_t>(renderer.getScreenHeight() - safe.y - safe.height),
                                 static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  char status[96];
  if (foldedQuery.size() < booksearch::MIN_QUERY_BYTES) {
    snprintf(status, sizeof(status), "%s", tr(STR_SEARCH_TOO_SHORT));
  } else if (searching) {
    snprintf(status, sizeof(status), tr(STR_SEARCH_PROGRESS), chaptersScanned, spineCount,
             static_cast<int>(hits.size()));
  } else if (hits.empty()) {
    snprintf(status, sizeof(status), "%s", tr(STR_SEARCH_NO_RESULTS));
  } else if (hits.size() >= MAX_HITS) {
    snprintf(status, sizeof(status), tr(STR_SEARCH_FIRST_RESULTS), static_cast<int>(hits.size()));
  } else {
    snprintf(status, sizeof(status), tr(STR_SEARCH_RESULT_COUNT), static_cast<int>(hits.size()));
  }
  statusText = status;
  screen.centeredText(statusText.c_str(), screen.theme().bodyText);
  if (hits.empty()) return;
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  std::vector<fui::ListItem> items;
  items.reserve(hits.size());
  for (size_t i = 0; i < hits.size(); ++i) {
    fui::ListItem item;
    item.label = hits[i].snippet.c_str();
    item.subtitle = i < hitChapters.size() && !hitChapters[i].empty() ? hitChapters[i].c_str() : nullptr;
    item.actionValue = static_cast<int16_t>(i);
    items.push_back(item);
  }
  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.selectedIndex = static_cast<int16_t>(selectedIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  const auto rows = configureUiList(props, screen.theme(), screen.body());
  visibleRows = rows > 0 ? rows : 1;
  topIndex = scrollListBy(topIndex, 0, visibleRows, static_cast<int>(hits.size()));
  props.topIndex = static_cast<uint16_t>(topIndex);
  screen.list(props);
}

void BookSearchActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, safe);
  std::string title = std::string(tr(STR_SEARCH)) + ": " + query;
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, title.c_str(), true);
  } else {
    GUI.drawHeader(renderer, header, title.c_str(), nullptr, true);
  }
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)),
                                            hits.empty() ? "" : tr(STR_SELECT), "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  renderer.displayBuffer();
}
