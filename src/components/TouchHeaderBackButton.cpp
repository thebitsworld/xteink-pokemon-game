#include "TouchHeaderBackButton.h"

#include <FreeInkUIIcon.h>
#include <InkUi.h>

#include <algorithm>
#include <string>

#include "components/InkTheme.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

namespace TouchHeaderBackButton {

// The new UI's sub-screen header: the status line, then a framed back button and the title on one line, closed by an
// ink rule. Sizes come from the device's ink::Theme.

Layout layout(const Rect& header) {
  const auto& t = inkUiTheme();
  const int size = t.controlH;
  const int x = header.x + t.margin;
  const int y = header.y + t.statusH + std::max(0, (header.height - t.statusH - size) / 2);
  return {Rect{x, y, size, size},
          Rect{header.x, header.y + t.statusH, x + size + t.gap - header.x, header.height - t.statusH},
          x + size + t.gap};
}

Rect standardHeaderRect(const GfxRenderer& renderer) {
  return UITheme::getHeaderRect(renderer, UITheme::getInstance().getMetrics().headerHeight);
}

int height(const ThemeMetrics&, const MappedInputManager&) {
  const auto& t = inkUiTheme();
  return t.statusH + t.controlH + t.gap;
}

Rect headerRect(const GfxRenderer& renderer, const MappedInputManager& input) {
  return UITheme::getHeaderRect(renderer, height(UITheme::getInstance().getMetrics(), input));
}

Rect headerRect(const GfxRenderer& renderer, const MappedInputManager& input, const Rect& area) {
  return UITheme::getHeaderRect(renderer, height(UITheme::getInstance().getMetrics(), input), area);
}

Rect compactHeaderRect(const GfxRenderer& renderer) {
  const auto& t = inkUiTheme();
  return UITheme::getHeaderRect(renderer, t.statusH + t.controlH + t.gap);
}

int contentTop(const GfxRenderer& renderer, const MappedInputManager& input, const int areaTop) {
  const auto header = headerRect(renderer, input);
  return std::max(areaTop, header.y) + header.height;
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
  const auto& b = back.iconRect;
  renderer.drawRoundedRect(b.x, b.y, b.width, b.height, t.border, t.radius, true);
  ink::icon(renderer, ink::Icon::Back, b.x + b.width / 2, b.y + b.height / 2, b.height / 2, t.border);
  const bool hasSubtitle = subtitle && *subtitle;
  // A caller's right reserve keeps the title clear of a trailing action; a subtitle shares the title line instead.
  const int reservedRight = rightReserve > 0 && !hasSubtitle ? rightReserve : 0;
  int titleWidth = std::max(0, header.x + header.width - t.margin - reservedRight - back.titleX);
  const int cy = b.y + b.height / 2;
  // A subtitle (a count, a status) sits at the right end of the title line in the secondary face; the title keeps
  // the room it needs and the subtitle takes what is left (at least a third of the line).
  if (hasSubtitle) {
    const int right = header.x + header.width - t.margin;
    const int titleNeeds = ink::textWidth(renderer, t.title, title ? title : "");
    const int subMax = std::max(titleWidth / 3, titleWidth - titleNeeds - t.gap);
    const std::string sub = renderer.truncatedText(t.secondary.id, subtitle, subMax, t.secondary.style);
    const int subW = ink::textWidth(renderer, t.secondary, sub.c_str());
    ink::text(renderer, t.secondary, right - subW, ink::textTopForCentre(renderer, t.secondary, cy), sub.c_str());
    titleWidth = std::max(0, std::min(titleWidth, right - subW - t.gap - back.titleX));
  }
  ink::textFit(renderer, t.title, back.titleX, ink::textTopForCentre(renderer, t.title, cy), title, titleWidth);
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
