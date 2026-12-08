#include "FootnoteSheetActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <InkUi.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "components/InkTheme.h"
#include "components/UITheme.h"
#include "util/InputReleaseGuard.h"

namespace {
// The sheet takes at most this share of the screen height (the page stays readable above it) and at least the
// smaller one, so a one-line note still reads as a sheet, not a toast.
constexpr int SHEET_MAX_PERCENT = 55;
constexpr int SHEET_MIN_PERCENT = 28;
constexpr int MAX_WRAPPED_LINES = 400;
}  // namespace

FootnoteSheetActivity::FootnoteSheetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             std::string label, std::string text, std::string href)
    : Activity("FootnoteSheet", renderer, mappedInput),
      label(std::move(label)),
      text(std::move(text)),
      href(std::move(href)) {}

void FootnoteSheetActivity::onEnter() {
  Activity::onEnter();
  ignoreInitialBackRelease = mappedInput.isPressed(MappedInputManager::Button::Back);
  ignoreInitialConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  ignoreInitialPowerRelease = mappedInput.isPressed(MappedInputManager::Button::Power);
  page = 0;
  wrappedWidth = -1;
  requestUpdate();
}

void FootnoteSheetActivity::wrapText(const int width, const int fontId) {
  if (width == wrappedWidth) return;
  wrappedWidth = width;
  lines.clear();
  const auto& t = inkTheme(renderer);
  size_t start = 0;
  while (start <= text.size() && lines.size() < MAX_WRAPPED_LINES) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string paragraph = text.substr(start, end - start);
    if (!paragraph.empty()) {
      auto wrapped = renderer.wrappedText(fontId, paragraph.c_str(), width,
                                          static_cast<int>(MAX_WRAPPED_LINES - lines.size()), t.body.style);
      for (auto& line : wrapped) lines.push_back(std::move(line));
    }
    start = end + 1;
  }
  if (lines.empty()) lines.push_back(tr(STR_FOOTNOTE_SHEET_EMPTY));
}

FootnoteSheetActivity::Layout FootnoteSheetActivity::computeLayout() {
  const auto& t = inkTheme(renderer);
  const bool touch = mappedInput.hasTouchHardware();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, !touch, false);
  Layout l;
  l.left = safe.x + t.margin;
  l.right = safe.x + safe.width - t.margin;
  l.bottom = safe.y + safe.height;
  l.lineHeight = std::max(1, renderer.getLineHeight(t.body.id));
  wrapText(std::max(1, l.right - l.left), t.body.id);

  const int headerH = touch ? ink::chipHeight(t) : renderer.getLineHeight(t.caption.id);
  const int screenH = renderer.getScreenHeight();
  const int chrome = t.border + t.pad + headerH + t.gap + t.pad;
  const int wanted = chrome + static_cast<int>(lines.size()) * l.lineHeight;
  const int height = std::clamp(wanted, screenH * SHEET_MIN_PERCENT / 100, screenH * SHEET_MAX_PERCENT / 100);
  l.top = std::max(safe.y, l.bottom - height);
  const int headerTop = l.top + t.border + t.pad;
  if (touch) {
    l.buttonW = ink::chipWidth(renderer, t, tr(STR_FOOTNOTE_OPEN_FULL));
    l.buttonH = ink::chipHeight(t);
    l.buttonX = l.right - l.buttonW;
    l.buttonY = headerTop;
  }
  l.bodyTop = headerTop + headerH + t.gap;
  l.bodyBottom = l.bottom - t.pad;
  l.linesPerPage = std::max(1, (l.bodyBottom - l.bodyTop) / l.lineHeight);
  return l;
}

void FootnoteSheetActivity::render(RenderLock&&) {
  // Only the sheet is drawn: the reader's page stays in the framebuffer above it.
  layout = computeLayout();
  const auto& t = inkTheme(renderer);
  const int screenW = renderer.getScreenWidth();
  const int screenH = renderer.getScreenHeight();
  pageCount = std::max(1, static_cast<int>((lines.size() + layout.linesPerPage - 1) / layout.linesPerPage));
  page = std::clamp(page, 0, pageCount - 1);

  renderer.fillRect(0, layout.top, screenW, screenH - layout.top, false);
  renderer.fillRect(0, layout.top, screenW, t.border, true);

  const int headerTop = layout.top + t.border + t.pad;
  const int headerH = layout.buttonH > 0 ? layout.buttonH : renderer.getLineHeight(t.caption.id);
  const int headerCentre = headerTop + headerH / 2;
  char pageText[16] = {};
  if (pageCount > 1) snprintf(pageText, sizeof(pageText), "%d/%d", page + 1, pageCount);
  int headerRight = layout.right;
  if (layout.buttonW > 0) {
    ink::chip(renderer, t, layout.buttonX, layout.buttonY, tr(STR_FOOTNOTE_OPEN_FULL), false);
    headerRight = layout.buttonX - t.gap;
  }
  if (pageText[0] != '\0') {
    const int w = ink::textWidth(renderer, t.caption, pageText);
    ink::text(renderer, t.caption, headerRight - w, ink::textTopForCentre(renderer, t.caption, headerCentre), pageText);
    headerRight -= w + t.gap;
  }
  ink::textFit(renderer, t.caption, layout.left, ink::textTopForCentre(renderer, t.caption, headerCentre),
               label.c_str(), std::max(1, headerRight - layout.left));

  int y = layout.bodyTop;
  const size_t first = static_cast<size_t>(page) * static_cast<size_t>(layout.linesPerPage);
  for (size_t i = first; i < lines.size() && i < first + static_cast<size_t>(layout.linesPerPage); ++i) {
    ink::text(renderer, t.body, layout.left, y, lines[i].c_str());
    y += layout.lineHeight;
  }

  if (!mappedInput.hasTouchHardware()) {
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_FOOTNOTE_OPEN_FULL),
                                              pageCount > 1 ? tr(STR_DIR_UP) : "",
                                              pageCount > 1 ? tr(STR_DIR_DOWN) : "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  }
  renderer.displayBuffer();
}

void FootnoteSheetActivity::openFull() {
  setResult(FootnoteResult{href});
  finish();
}

void FootnoteSheetActivity::dismiss() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void FootnoteSheetActivity::turn(const int delta) {
  if (pageCount <= 1) return;
  const int next = std::clamp(page + delta, 0, pageCount - 1);
  if (next == page) return;
  page = next;
  requestUpdate();
}

void FootnoteSheetActivity::loop() {
  if (InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Back,
                                               ignoreInitialBackRelease) ||
      InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Power,
                                               ignoreInitialPowerRelease) ||
      InputReleaseGuard::consumeInitialRelease(mappedInput, MappedInputManager::Button::Confirm,
                                               ignoreInitialConfirmRelease)) {
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    dismiss();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      mappedInput.wasReleased(MappedInputManager::Button::Power)) {
    openFull();
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (y < layout.top) {
      dismiss();
    } else if (layout.buttonW > 0 && x >= layout.buttonX && x < layout.buttonX + layout.buttonW &&
               y >= layout.buttonY && y < layout.buttonY + layout.buttonH) {
      openFull();
    } else if (pageCount > 1) {
      // Right half forward, left half back, like a page.
      turn(x >= renderer.getScreenWidth() / 2 ? 1 : -1);
    }
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) {
    turn(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) {
    turn(-1);
    return;
  }
  buttonNavigator.onNext([this] { turn(1); });
  buttonNavigator.onPrevious([this] { turn(-1); });
}
