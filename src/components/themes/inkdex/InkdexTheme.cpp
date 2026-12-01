#include "InkdexTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <InkUi.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <memory>
#include <string>

#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"

namespace {

// Rows of a list page: height and how many fit.
int rowHeightFor(const ink::Theme& t, const bool hasSubtitle, const int rowHeightScale) {
  return (hasSubtitle ? t.bigRowH : t.rowH) * std::max(1, rowHeightScale);
}

// Grey text for dimmed rows: clear every other pixel of the drawn text (as the old themes did).
void dimText(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  for (int py = y; py < y + h; py++)
    for (int px = x; px < x + w; px++)
      if ((px + py) % 2 == 0) r.drawPixel(px, py, false);
}

// Page indicator for a list or menu taller than its area: a thin bar on the right edge, its thumb the page shown.
void drawPageBar(const GfxRenderer& r, const ink::Theme& t, const int x, const int y, const int h, const int page,
                 const int pages) {
  if (pages <= 1 || h <= 0) return;
  const int w = std::max(2, t.border);
  r.fillRect(x, y, 1, h, true);
  const int thumbH = std::max(t.pad, h / pages);
  const int thumbY = y + (h - thumbH) * page / std::max(1, pages - 1);
  r.fillRect(x - (w - 1) / 2, thumbY, w, thumbH, true);
}

}  // namespace

ThemeMetrics InkdexTheme::metricsFor(const ink::Theme& t, const GfxRenderer& renderer) {
  ThemeMetrics m = InkdexMetrics::defaults;
  m.contentSidePadding = t.margin;
  m.listRowHeight = t.rowH;
  m.listWithSubtitleRowHeight = t.bigRowH;
  m.listRowGap = 0;
  m.listRowRadius = 0;
  m.listInset = t.margin;
  m.listSidePadding = t.pad / 2;
  m.listTitleBold = false;
  // Header: the status line, then the title line and a little air above the content's rule.
  m.headerHeight = t.statusH + renderer.getLineHeight(t.title.id) + t.gap;
  m.headerSidePadding = t.margin;
  m.headerUnderlineSize = t.border;
  m.headerTitleAlign = 0;  // left
  m.menuRowHeight = t.rowH;
  m.menuSpacing = t.gap / 2;
  m.tabSpacing = t.gap;
  m.tabBarHeight = t.tabStripH;
  m.tabBarAppearance = ThemeTabBarAppearance::Pill;
  m.scrollBarWidth = t.border;
  m.buttonHintsHeight = t.touch ? 0 : t.hintBarH;
  m.popupMarginX = t.pad * 2;
  m.popupMarginY = t.pad;
  m.popupFrameThickness = t.border;
  m.popupCornerRadius = t.radius;
  m.popupTextBold = true;
  m.popupTextInverted = false;
  m.popupProgressBarHeight = std::max(4, t.border * 2);
  m.popupProgressDrawOutline = true;
  m.popupProgressFillInverted = true;
  m.popupProgressOutlineInverted = true;
  m.optionPopupSelectionRadius = t.radius;
  m.optionPopupInnerPadding = t.pad;
  m.optionPopupSelectionHPadding = t.pad / 2;
  m.optionPopupSelectionVPadding = t.pad / 3;
  m.optionPopupDialogSideMargin = t.margin;
  m.textFieldNormalThickness = t.hairline;
  m.textFieldCursorThickness = t.border + 1;
  return m;
}

void InkdexTheme::drawHeader(const GfxRenderer& renderer, const Rect rect, const char* title, const char* subtitle,
                             const bool readerContext, const bool showStatus, const bool filenameTitle) const {
  (void)readerContext;
  const auto& t = inkTheme(renderer);
  renderer.fillRect(rect.x, rect.y, rect.width, rect.height, false);
  const int left = std::max(rect.x, t.margin);
  const int right = std::min(rect.x + rect.width, renderer.getScreenWidth() - t.margin);
  if (showStatus) {
    char clock[48];
    char battery[8];
    formatInkStatus(clock, sizeof(clock), battery, sizeof(battery));
    const int y = ink::textTopForCentre(renderer, t.caption, rect.y + t.statusH / 2);
    ink::text(renderer, t.caption, left, y, clock);
    ink::text(renderer, t.caption, right - ink::textWidth(renderer, t.caption, battery), y, battery);
  }
  // Title and subtitle share the line under the status line, centred in what is left of the header.
  const int lineTop = rect.y + t.statusH;
  const int cy = lineTop + std::max(0, rect.y + rect.height - t.border - lineTop) / 2;
  int titleRight = right;
  if (subtitle != nullptr && subtitle[0] != '\0') {
    const std::string sub = renderer.truncatedText(t.secondary.id, subtitle, (right - left) / 2, t.secondary.style);
    const int sw = ink::textWidth(renderer, t.secondary, sub.c_str());
    ink::text(renderer, t.secondary, right - sw, ink::textTopForCentre(renderer, t.secondary, cy), sub.c_str());
    titleRight = right - sw - t.gap;
  }
  if (title != nullptr && title[0] != '\0') {
    const ink::Font font{filenameTitle ? renderer.filenameFontId(t.title.id) : t.title.id, t.title.style};
    ink::textFit(renderer, font, left, ink::textTopForCentre(renderer, font, cy), title, std::max(0, titleRight - left));
    // The new UI's rule under a title: a hairline across the content width.
    renderer.fillRect(left, rect.y + rect.height - t.hairline, right - left, t.hairline, true);
  }
}

void InkdexTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                  const char* btn4, const bool allowInvertedText) const {
  (void)allowInvertedText;
  if (gpio.hasTouch()) return;
  // The bar sits over the four front keys, which are below the portrait screen whatever the page's orientation.
  const GfxRenderer::Orientation orientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  const auto& t = inkTheme(renderer);
  const int sw = renderer.getScreenWidth();
  const int bottom = renderer.getScreenHeight() - UITheme::getButtonHintsBottomInset(renderer);
  const int top = bottom - t.hintBarH;
  const int cellW = sw / 4;
  const char* labels[4] = {btn1, btn2, btn3, btn4};
  bool any = false;
  for (const char* label : labels) any = any || label != nullptr;
  if (!any) {
    renderer.setOrientation(orientation);
    return;
  }
  // A nullptr label leaves that cell as it is (callers redraw single keys); an empty one clears it.
  for (int i = 0; i < 4; ++i) {
    if (labels[i] == nullptr) continue;
    renderer.fillRect(i * cellW, top, i == 3 ? sw - i * cellW : cellW, bottom - top, false);
    if (labels[i][0] != '\0') {
      TouchRegistry::getInstance().add(Rect{i * cellW, top, cellW, bottom - top}, i, TouchRegistry::Button);
    }
  }
  renderer.fillRect(0, top, sw, t.border, true);
  const int cy = top + t.border + (bottom - top - t.border) / 2;
  for (int i = 1; i < 4; ++i) {
    renderer.fillRect(i * cellW, top + t.border + t.pad / 2, t.hairline, bottom - top - t.border - t.pad, true);
  }
  for (int i = 0; i < 4; ++i) {
    const char* label = labels[i];
    if (label == nullptr || label[0] == '\0') continue;
    const ink::Font f{t.caption.id, i == 1 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
    const std::string fitted = renderer.truncatedText(f.id, label, cellW - t.pad, f.style);
    ink::textCentred(renderer, f, i * cellW, cellW, cy, fitted.c_str());
  }
  renderer.setOrientation(orientation);
}

int InkdexTheme::getMenuRowHeight(const GfxRenderer& renderer) const { return inkTheme(renderer).rowH; }

int InkdexTheme::getListRowStep(const bool hasSubtitle, const int rowHeightScale) const {
  const ink::Theme* t = inkThemeIfBuilt();
  if (!t) return BaseTheme::getListRowStep(hasSubtitle, rowHeightScale);
  return rowHeightFor(*t, hasSubtitle, rowHeightScale);
}

int InkdexTheme::getListPageItems(const int contentHeight, const bool hasSubtitle, const int rowHeightScale) const {
  const int step = getListRowStep(hasSubtitle, rowHeightScale);
  return step > 0 ? std::max(1, contentHeight / step) : 1;
}

void InkdexTheme::drawList(const GfxRenderer& renderer, Rect rect, const int itemCount, const int selectedIndex,
                           const std::function<std::string(int index)>& rowTitle,
                           const std::function<std::string(int index)>& rowSubtitle,
                           const std::function<UIIcon(int index)>& rowIcon,
                           const std::function<std::string(int index)>& rowValue, const bool highlightValue,
                           const std::function<bool(int index)>& rowDimmed,
                           const std::function<bool(int index)>& isHeader, const int rowHeightScale,
                           const bool showSelection) const {
  (void)rowIcon;
  (void)highlightValue;
  const auto& t = inkTheme(renderer);
  const int rowH = rowHeightFor(t, rowSubtitle != nullptr, rowHeightScale);
  const int pageItems = std::max(1, rect.height / rowH);
  const int pages = (itemCount + pageItems - 1) / pageItems;
  const int pageStart = std::max(0, selectedIndex) / pageItems * pageItems;
  // Touch lists have no cursor; a black row there would read as "pressed".
  const bool cursor = showSelection && !t.touch;
  const int barGutter = pages > 1 ? t.pad : 0;
  const int x = rect.x;
  const int w = rect.width - barGutter;
  const int textX = x + t.pad / 2;

  for (int i = pageStart; i < itemCount && i < pageStart + pageItems; ++i) {
    const int y = rect.y + (i - pageStart) * rowH;
    if (isHeader && isHeader(i)) {
      const std::string label = rowTitle(i);
      ink::overline(renderer, t, textX, y + rowH - renderer.getLineHeight(t.caption.id) - t.pad / 2, label.c_str());
      continue;
    }
    TouchRegistry::getInstance().add(Rect{x, y, w, rowH}, i, TouchRegistry::Item);
    const bool selected = cursor && i == selectedIndex;
    if (selected) renderer.fillRect(x, y, w, rowH, true);
    const bool black = !selected;

    std::string value = rowValue ? rowValue(i) : std::string();
    int valueW = 0;
    if (!value.empty()) {
      value = renderer.truncatedText(t.secondary.id, value.c_str(), w / 2, t.secondary.style);
      valueW = ink::textWidth(renderer, t.secondary, value.c_str());
    }
    const int titleMax = w - t.pad - (valueW > 0 ? valueW + t.gap : 0);
    const std::string title = rowTitle(i);
    const ink::Font titleFont{t.body.id, selected ? EpdFontFamily::BOLD : t.body.style};
    const std::string subtitle = rowSubtitle ? rowSubtitle(i) : std::string();
    const int bodyH = renderer.getLineHeight(t.body.id);
    int titleY;
    if (!subtitle.empty()) {
      const int subH = renderer.getLineHeight(t.secondary.id);
      titleY = y + (rowH - bodyH - subH) / 2;
      ink::textFit(renderer, t.secondary, textX, titleY + bodyH, subtitle.c_str(), titleMax, black);
    } else {
      titleY = ink::textTopForCentre(renderer, titleFont, y + rowH / 2);
    }
    const int drawn = ink::textFit(renderer, titleFont, textX, titleY, title.c_str(), titleMax, black);
    if (rowDimmed && rowDimmed(i) && !selected) dimText(renderer, textX, titleY, drawn, bodyH);
    if (valueW > 0) {
      ink::text(renderer, t.secondary, x + w - t.pad / 2 - valueW,
                ink::textTopForCentre(renderer, t.secondary, y + rowH / 2), value.c_str(), black);
    }
    if (!selected) renderer.fillRect(x, y + rowH - t.hairline, w, t.hairline, true);
  }
  drawPageBar(renderer, t, rect.x + rect.width - t.pad / 2, rect.y, pageItems * rowH, pageStart / pageItems, pages);
}

void InkdexTheme::drawSubHeader(const GfxRenderer& renderer, const Rect rect, const char* label,
                                const char* rightLabel) const {
  const auto& t = inkTheme(renderer);
  const int x = rect.x + t.margin;
  const int right = rect.x + rect.width - t.margin;
  int rightW = 0;
  if (rightLabel && *rightLabel) {
    const std::string fitted = renderer.truncatedText(t.secondary.id, rightLabel, rect.width / 2, t.secondary.style);
    rightW = ink::textWidth(renderer, t.secondary, fitted.c_str());
    ink::text(renderer, t.secondary, right - rightW, rect.y, fitted.c_str());
  }
  if (label && *label) {
    const ink::Font f{t.body.id, EpdFontFamily::BOLD};
    ink::textFit(renderer, f, x, rect.y, label, right - x - (rightW ? rightW + t.gap : 0));
  }
}

void InkdexTheme::drawTabBar(const GfxRenderer& renderer, const Rect rect, const std::vector<TabInfo>& tabs,
                             const bool selected) const {
  if (tabs.empty()) return;
  const auto& t = inkTheme(renderer);
  const int x = rect.x + t.margin;
  const int w = rect.width - 2 * t.margin;
  const int h = std::min(rect.height, t.controlH);
  const int y = rect.y + (rect.height - h) / 2;
  const int n = static_cast<int>(tabs.size());
  // A segmented strip: one cell per tab, the current one solid black (outlined when the strip has no focus).
  renderer.drawRoundedRect(x, y, w, h, t.border, t.radius, true);
  for (int i = 0; i < n; ++i) {
    const int cx = x + w * i / n;
    const int cw = x + w * (i + 1) / n - cx;
    TouchRegistry::getInstance().add(Rect{cx, rect.y, cw, rect.height}, i, TouchRegistry::Tab);
    const bool current = tabs[i].selected;
    if (current && selected) {
      renderer.fillRoundedRect(cx, y, cw, h, t.radius, Color::Black);
    } else if (current) {
      renderer.drawRoundedRect(cx + t.border, y + t.border, cw - 2 * t.border, h - 2 * t.border, t.border,
                               std::max(0, t.radius - t.border), true);
    } else if (i > 0) {
      renderer.fillRect(cx, y + t.pad / 2, t.hairline, h - t.pad, true);
    }
    const ink::Font f{t.secondary.id, current ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
    const std::string label = renderer.truncatedText(f.id, tabs[i].label, cw - t.pad, f.style);
    ink::textCentred(renderer, f, cx, cw, y + h / 2, label.c_str(), !(current && selected));
  }
}

bool InkdexTheme::tabIndexFromPoint(const GfxRenderer& renderer, const Rect rect, const std::vector<TabInfo>& tabs,
                                    const int px, const int py, int& index) const {
  if (tabs.empty() || py < rect.y || py >= rect.y + rect.height) return false;
  const auto& t = inkTheme(renderer);
  const int x = rect.x + t.margin;
  const int w = rect.width - 2 * t.margin;
  if (w <= 0) return false;
  const int n = static_cast<int>(tabs.size());
  index = std::clamp((px - x) * n / w, 0, n - 1);
  return true;
}

void InkdexTheme::drawButtonMenu(GfxRenderer& renderer, const Rect rect, const int buttonCount,
                                 const int selectedIndex, const std::function<const char*(int index)>& buttonLabel,
                                 const std::function<UIIcon(int index)>& rowIcon) const {
  (void)rowIcon;
  const auto& t = inkTheme(renderer);
  const int rowH = t.rowH;
  const int spacing = t.gap / 2;
  const int step = rowH + spacing;
  const int top = rect.y + t.gap / 2;
  const int pageItems = std::max(1, (rect.height - t.gap / 2 + spacing) / step);
  const int pages = (buttonCount + pageItems - 1) / pageItems;
  const int pageStart = std::max(0, selectedIndex) / pageItems * pageItems;
  const int gutter = pages > 1 ? t.pad : 0;
  const int x = rect.x + t.margin;
  const int w = rect.width - 2 * t.margin - gutter;
  for (int i = pageStart; i < buttonCount && i < pageStart + pageItems; ++i) {
    const int y = top + (i - pageStart) * step;
    const Rect tile{x, y, w, rowH};
    TouchRegistry::getInstance().add(buttonMenuTouchTarget(tile, rect, i == buttonCount - 1, spacing), i,
                                     TouchRegistry::Item);
    const bool selected = i == selectedIndex;
    if (selected) {
      renderer.fillRoundedRect(x, y, w, rowH, t.radius, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, w, rowH, t.border, t.radius, true);
    }
    const char* label = buttonLabel ? buttonLabel(i) : "";
    if (!label) label = "";
    const ink::Font f{t.body.id, selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
    const std::string fitted = renderer.truncatedText(f.id, label, w - 2 * t.pad, f.style);
    ink::textCentred(renderer, f, x, w, y + rowH / 2, fitted.c_str(), !selected);
  }
  drawPageBar(renderer, t, rect.x + rect.width - t.margin / 2, top, pageItems * step - spacing,
              pageStart / pageItems, pages);
}

Rect InkdexTheme::drawPopup(const GfxRenderer& renderer, const char* message, const bool preserveBackdrop) const {
  const auto& t = inkTheme(renderer);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const ink::Font f{t.body.id, EpdFontFamily::BOLD};
  const int padX = t.pad * 2;
  const int padY = t.pad;
  const std::string visible =
      renderer.truncatedText(f.id, message, std::max(0, safe.width - 2 * (t.margin + padX)), f.style);
  const int textW = ink::textWidth(renderer, f, visible.c_str());
  const int lineH = renderer.getLineHeight(f.id);
  const int w = textW + 2 * padX;
  const int h = lineH + 2 * padY;
  const int x = safe.x + (safe.width - w) / 2;
  const int y = std::clamp(safe.y + safe.height / 12, safe.y + t.border, safe.y + safe.height - h - t.border);

  std::unique_ptr<uint8_t[]> backdrop;
  if (preserveBackdrop) {
    const size_t bytes = renderer.getRegionByteSize(x, y, w, h);
    if (bytes != 0) backdrop = makeUniqueNoThrow<uint8_t[]>(bytes);
    if (!backdrop || !renderer.copyRegionToBuffer(x, y, w, h, backdrop.get(), bytes)) {
      LOG_ERR("GUI", "Unable to preserve popup backdrop");
      return Rect{};
    }
  }
  // A white card with an ink outline, as the new UI's sheets.
  renderer.fillRoundedRect(x, y, w, h, t.radius, Color::White);
  renderer.drawRoundedRect(x, y, w, h, t.border, t.radius, true);
  ink::textCentred(renderer, f, x, w, y + h / 2, visible.c_str());
  renderer.displayBuffer();
  if (backdrop) renderer.copyBufferToRegion(x, y, w, h, backdrop.get(), renderer.getRegionByteSize(x, y, w, h));
  // fillPopupProgress() draws its bar inside this rect, under the text.
  return Rect{x, y, w, h};
}

void InkdexTheme::drawHelpText(const GfxRenderer& renderer, const Rect rect, const char* label) const {
  const auto& t = inkTheme(renderer);
  const std::string fitted =
      renderer.truncatedText(t.caption.id, label, rect.width - 2 * t.margin, t.caption.style);
  ink::textCentred(renderer, t.caption, rect.x, rect.width, rect.y + renderer.getLineHeight(t.caption.id) / 2,
                   fitted.c_str());
}
