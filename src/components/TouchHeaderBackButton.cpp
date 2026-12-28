#include "TouchHeaderBackButton.h"

#include <FreeInkUIIcon.h>
#include <I18n.h>
#include <InkUi.h>

#include <algorithm>
#include <string>

#include "components/InkTheme.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"

extern GfxRenderer renderer;

namespace fui = freeink::ui;

namespace TouchHeaderBackButton {

// The new UI's sub-screen header, as ink::subScreenTitle draws it on the tab screens' sub-pages: the status line,
// then a framed "‹ Back" button and the title on one line, closed by an ink rule. Sizes come from the device's
// ink::Theme.

namespace {
int backButtonWidth() {
  const auto& t = inkUiTheme();
  return ink::textWidth(renderer, t.secondary, tr(STR_BACK)) + t.controlH * 3 / 4 + t.pad;
}

// The row under the status line: as tall as subScreenTitle's, then half a gap and the rule.
int rowHeight() {
  const auto& t = inkUiTheme();
  return t.controlH + ink::mm(t, 1.0f);
}
}  // namespace

Layout layout(const Rect& header) {
  const auto& t = inkUiTheme();
  const int size = t.controlH;
  const int x = header.x + t.margin;
  const int y = header.y + t.statusH + (rowHeight() - size) / 2;
  const int backW = backButtonWidth();
  return {Rect{x, y, size, size}, Rect{header.x, header.y + t.statusH, x + backW + t.gap / 2 - header.x, rowHeight()},
          x + backW + t.gap, Rect{x, y, backW, size}};
}

Rect standardHeaderRect(const GfxRenderer& renderer) {
  return UITheme::getHeaderRect(renderer, UITheme::getInstance().getMetrics().headerHeight);
}

int height(const ThemeMetrics& metrics, const MappedInputManager& input) {
  // Button readers draw GUI.drawHeader's title line (no back button): the theme's header, as tall as a Settings
  // page's title and rule (PLAN 134).
  if (!input.hasTouchHardware()) return metrics.headerHeight;
  const auto& t = inkUiTheme();
  return t.statusH + rowHeight() + t.gap / 2 + t.border;
}

// From the top of the screen, like the tab screens' status line and titles (they do not move with the bezel
// calibration either), so a sub-screen's title sits where a Settings page's does.
Rect headerRect(const GfxRenderer& renderer, const MappedInputManager& input) {
  auto header = UITheme::getHeaderRect(renderer, height(UITheme::getInstance().getMetrics(), input));
  header.y = 0;
  return header;
}

Rect headerRect(const GfxRenderer& renderer, const MappedInputManager& input, const Rect& area) {
  auto header = UITheme::getHeaderRect(renderer, height(UITheme::getInstance().getMetrics(), input), area);
  header.y = UITheme::getHeaderTop(renderer, std::max(0, area.y));
  return header;
}

Rect compactHeaderRect(const GfxRenderer& renderer) {
  const auto& t = inkUiTheme();
  auto header = UITheme::getHeaderRect(renderer, t.statusH + rowHeight() + t.gap / 2 + t.border);
  header.y = 0;
  return header;
}

int contentTop(const GfxRenderer& renderer, const MappedInputManager& input, const int areaTop) {
  const auto header = headerRect(renderer, input);
  return std::max(UITheme::getHeaderTop(renderer, areaTop), header.y) + header.height;
}

bool wasTapped(const MappedInputManager& input, const Rect& header) {
  if (!input.hasTouchHardware()) return false;
  const Rect touchRect = layout(header).touchRect;
  return input.wasTapInRect(touchRect.x, touchRect.y, touchRect.width, touchRect.height);
}

bool wasTapped(const MappedInputManager& input, const GfxRenderer& renderer) {
  return wasTapped(input, headerRect(renderer, input));
}

bool wasTapped(const MappedInputManager& input, const GfxRenderer& renderer, const char* title) {
  int x = 0;
  int y = 0;
  if (!input.hasTouchHardware() || !input.wasScreenTapped(x, y)) return false;
  const Rect header = headerRect(renderer, input);
  const Layout back = layout(header);
  const auto& t = inkUiTheme();
  const int titleWidth = ink::textWidth(renderer, t.title, title);
  const int touchWidth =
      std::min(header.width, std::max(back.touchRect.width, back.titleX - header.x + titleWidth + t.pad));
  return x >= back.touchRect.x && x < back.touchRect.x + touchWidth && y >= back.touchRect.y &&
         y < back.touchRect.y + back.touchRect.height;
}

void draw(GfxRenderer& renderer, const Rect& header, const char* title, const bool readerContext,
          const int rightReserve, const char* subtitle, const int verticalOffset, const bool showStatus) {
  auto target = makeUiTarget(renderer);
  draw(renderer, target, header, title, readerContext, rightReserve, subtitle, verticalOffset, showStatus);
}

void draw(GfxRenderer& renderer, fui::GfxRendererTarget&, const Rect& header, const char* title, const bool,
          const int rightReserve, const char* subtitle, const int, const bool showStatus) {
  const auto& t = inkTheme(renderer);
  if (showStatus) drawInkStatusBar(renderer);
  const Layout back = layout(header);
  const auto& b = back.backRect;
  renderer.drawRoundedRect(b.x, b.y, b.width, b.height, t.border, t.radius, true);
  const int cy = b.y + b.height / 2;
  ink::icon(renderer, ink::Icon::Back, b.x + t.controlH * 3 / 8 + t.pad / 4, cy, t.controlH / 2, t.border);
  ink::text(renderer, t.secondary, b.x + t.controlH * 3 / 4, ink::textTopForCentre(renderer, t.secondary, cy),
            tr(STR_BACK));
  bool hasSubtitle = subtitle && *subtitle;
  // A caller's right reserve keeps the title clear of a trailing action; a subtitle shares the title line instead.
  const int reservedRight = rightReserve > 0 && !hasSubtitle ? rightReserve : 0;
  int titleWidth = std::max(0, header.x + header.width - t.margin - reservedRight - back.titleX);
  // A subtitle (a count, a status) sits at the right end of the title line in the secondary face; the title keeps
  // the room it needs and the subtitle takes what is left (at least a third of the line).
  // The title's face: the card-title size when the title (and its subtitle) would not fit at full size.
  ink::Font titleFont = t.title;
  {
    const int fullSub = hasSubtitle ? ink::textWidth(renderer, t.secondary, subtitle) + t.gap : 0;
    if (ink::textWidth(renderer, t.title, title ? title : "") + fullSub > titleWidth) titleFont = t.cardTitle;
    // Still no room for both at the smaller size: the title wins and the subtitle (a count, a status) is left out.
    if (hasSubtitle && ink::textWidth(renderer, t.cardTitle, title ? title : "") + fullSub > titleWidth) {
      hasSubtitle = false;
    }
  }
  if (hasSubtitle) {
    const int right = header.x + header.width - t.margin;
    const int titleNeeds = ink::textWidth(renderer, titleFont, title ? title : "");
    const int subMax = std::max(titleWidth / 3, titleWidth - titleNeeds - t.gap);
    const std::string sub = renderer.truncatedText(t.secondary.id, subtitle, subMax, t.secondary.style);
    const int subW = ink::textWidth(renderer, t.secondary, sub.c_str());
    ink::text(renderer, t.secondary, right - subW, ink::textTopForCentre(renderer, t.secondary, cy), sub.c_str());
    titleWidth = std::max(0, std::min(titleWidth, right - subW - t.gap - back.titleX));
  }
  if (ink::textWidth(renderer, titleFont, title ? title : "") > titleWidth) {
    titleFont = ink::titleFont(renderer, t, title, titleWidth);
  }
  ink::textFit(renderer, titleFont, back.titleX, ink::textTopForCentre(renderer, titleFont, cy), title, titleWidth);
  renderer.fillRect(header.x + t.margin, header.y + header.height - t.border, header.width - 2 * t.margin, t.border,
                    true);
}

void drawCompact(GfxRenderer& renderer, const char* title, const bool readerContext, const bool,
                 const int verticalOffset, const int minRightReserve) {
  draw(renderer, compactHeaderRect(renderer), title, readerContext, minRightReserve, nullptr, verticalOffset);
}

// The back button's size plus the gap after it.
const int TRAILING_ACTION_RESERVE = 52 + 8;

void drawTrailingIcon(GfxRenderer& renderer, const Rect& header, const freeink::Icon& icon, const int) {
  // Mirrors the back button: same size, framed, at the right margin.
  const auto& t = inkUiTheme();
  const Layout back = layout(header);
  const int size = back.iconRect.width;
  const int x = header.x + header.width - t.margin - size;
  renderer.drawRoundedRect(x, back.iconRect.y, size, size, t.border, t.radius, true);
  auto target = makeUiTarget(renderer);
  target.bitmap(fui::Rect{static_cast<int16_t>(x + (size - icon.w) / 2),
                          static_cast<int16_t>(back.iconRect.y + (size - icon.h) / 2), static_cast<int16_t>(icon.w),
                          static_cast<int16_t>(icon.h)},
                fui::bitmapFromIcon(icon), fui::BitmapMode::Center);
}

Rect trailingTouchRect(const Rect& header) {
  const Rect touch = layout(header).touchRect;
  return Rect{header.x + header.width - (touch.x - header.x) - touch.width, touch.y, touch.width, touch.height};
}

}  // namespace TouchHeaderBackButton
