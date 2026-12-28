#include "DeskClockFaces.h"

#if CROSSINK_DESK

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

#include "ClockFaces.h"
#include "DeskFonts.h"
#include "fontIds.h"

namespace desk_faces {
namespace {

void fillDisc(const GfxRenderer& renderer, const int cx, const int cy, const int r, const Color color) {
  renderer.fillRoundedRect(cx - r, cy - r, 2 * r + 1, 2 * r + 1, r, color);
}

// A straight bar on the dial from `from` to `to` (distances from the centre), `width` wide.
void drawSpoke(const GfxRenderer& renderer, const int cx, const int cy, const float sixtieths, const float from,
               const float to, const float width) {
  const desk::ClockPoint a = desk::dialPoint(cx, cy, sixtieths, from);
  const desk::ClockPoint b = desk::dialPoint(cx, cy, sixtieths, to);
  const desk::ClockPoint side = desk::dialPoint(0, 0, sixtieths + 15.0f, width / 2.0f);
  const int xs[4] = {a.x - side.x, b.x - side.x, b.x + side.x, a.x + side.x};
  const int ys[4] = {a.y - side.y, b.y - side.y, b.y + side.y, a.y + side.y};
  renderer.fillPolygon(xs, ys, 4, true);
}

// One segment as a bar with pointed ends, along x (horizontal) or y.
void drawSegment(const GfxRenderer& renderer, const int x, const int y, const int length, const int thick,
                 const bool horizontal) {
  const int half = thick / 2;
  for (int i = -half; i <= half; ++i) {
    const int inset = std::abs(i);
    const int run = length - 2 * inset;
    if (run <= 0) continue;
    if (horizontal) {
      renderer.fillRect(x + inset, y + i, run, 1, true);
    } else {
      renderer.fillRect(x + i, y + inset, 1, run, true);
    }
  }
}

void drawSegmentDigit(const GfxRenderer& renderer, const int x, const int y, const int w, const int h,
                      const int thick, const int digit) {
  const uint8_t on = desk::digitSegments(digit);
  const int half = thick / 2;
  const int gap = std::max(1, thick / 8);  // between two segments' ends
  const int left = x + half;
  const int right = x + w - 1 - half;
  const int top = y + half;
  const int bottom = y + h - 1 - half;
  const int middle = (top + bottom) / 2;
  const int across = right - left - 2 * gap;
  const int down = middle - top - 2 * gap;
  if (on & 0x01) drawSegment(renderer, left + gap, top, across, thick, true);
  if (on & 0x02) drawSegment(renderer, right, top + gap, down, thick, false);
  if (on & 0x04) drawSegment(renderer, right, middle + gap, down, thick, false);
  if (on & 0x08) drawSegment(renderer, left + gap, bottom, across, thick, true);
  if (on & 0x10) drawSegment(renderer, left, middle + gap, down, thick, false);
  if (on & 0x20) drawSegment(renderer, left, top + gap, down, thick, false);
  if (on & 0x40) drawSegment(renderer, left + gap, middle, across, thick, true);
}

}  // namespace

void drawDial(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const int hour,
              const int minute) {
  const int rim = std::max(2, radius / 28);
  fillDisc(renderer, cx, cy, radius, Color::Black);
  fillDisc(renderer, cx, cy, radius - rim, Color::White);
  const float edge = static_cast<float>(radius - rim * 3);
  // Numbers at the quarters, bars at the other hours.
  const int lineH = renderer.getLineHeight(UI_12_FONT_ID);
  for (int h = 1; h <= 12; ++h) {
    const float at = static_cast<float>(h * 5);
    if (h % 3 != 0) {
      drawSpoke(renderer, cx, cy, at, edge - radius * 0.11f, edge, radius * 0.04f);
      continue;
    }
    char number[4];
    snprintf(number, sizeof(number), "%d", h);
    const int w = renderer.getTextWidth(UI_12_FONT_ID, number, EpdFontFamily::BOLD);
    const desk::ClockPoint p = desk::dialPoint(cx, cy, at, edge - lineH * 0.42f);
    renderer.drawText(UI_12_FONT_ID, p.x - w / 2, p.y - lineH / 2, number, true, EpdFontFamily::BOLD);
  }
  drawSpoke(renderer, cx, cy, desk::hourHandAt(hour, minute), -radius * 0.12f, radius * 0.5f, radius * 0.09f);
  drawSpoke(renderer, cx, cy, static_cast<float>(minute), -radius * 0.12f, radius * 0.78f, radius * 0.05f);
  fillDisc(renderer, cx, cy, std::max(4, radius / 14), Color::Black);
}

void drawCards(const GfxRenderer& renderer, const int x, const int y, const int w, const int h, const int hour,
               const int minute) {
  const int gap = w / 28;
  const int cardW = (w - gap) / 2;
  const int fontH = renderer.getLineHeight(DESK_CLOCK_FONT_ID);
  for (int i = 0; i < 2; ++i) {
    const int cardX = x + i * (cardW + gap);
    renderer.fillRoundedRect(cardX, y, cardW, h, h / 9, Color::Black);
    char digits[4];
    snprintf(digits, sizeof(digits), "%02d", (i == 0 ? hour : minute) % 100);
    const int textW = renderer.getTextWidth(DESK_CLOCK_FONT_ID, digits);
    renderer.drawText(DESK_CLOCK_FONT_ID, cardX + (cardW - textW) / 2, y + (h - fontH) / 2, digits, false);
    // The fold across the middle.
    const int fold = std::max(2, h / 60);
    renderer.fillRect(cardX, y + (h - fold) / 2, cardW, fold, false);
  }
}

void drawSegments(const GfxRenderer& renderer, const int x, const int y, const int w, const int h, const int hour,
                  const int minute) {
  // Four digits with the colon's column between them.
  const int gap = w / 28;
  const int colonW = w / 12;
  const int digitW = std::min((w - 4 * gap - colonW) / 4, h * 2 / 3);
  const int thick = std::max(5, digitW / 5) | 1;
  const int total = 4 * digitW + 4 * gap + colonW;
  const int digits[4] = {hour / 10, hour % 10, minute / 10, minute % 10};
  int at = x + (w - total) / 2;
  for (int i = 0; i < 4; ++i) {
    drawSegmentDigit(renderer, at, y, digitW, h, thick, digits[i]);
    at += digitW + gap;
    if (i == 1) {
      const int dot = thick + 2;
      renderer.fillRect(at + (colonW - dot) / 2, y + h / 3 - dot / 2, dot, dot, true);
      renderer.fillRect(at + (colonW - dot) / 2, y + h * 2 / 3 - dot / 2, dot, dot, true);
      at += colonW + gap;
    }
  }
}

}  // namespace desk_faces

#endif  // CROSSINK_DESK
