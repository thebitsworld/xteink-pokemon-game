#pragma once

#include <Epub/Page.h>
#include <Epub/PageBackground.h>
#include <Epub/RuledLineLayout.h>
#include <GfxRenderer.h>

#include <algorithm>
#include <string>
#include <vector>

// Notebook rules are part of the monochrome page. Varying dot spacing keeps
// the three shades available on every display and with text AA turned off.
// The Page Background setting picks ruled lines, a grid (the rules plus columns
// one row apart) or dots (one per column on every rule); see PageBackground.h.
struct ReaderRuling {
  static constexpr int padding = RuledLineLayout::clearance;

  static RuledLineLayout textRow(const GfxRenderer& renderer, int fontId, const char* text, int requested,
                                 int8_t spacing) {
    const auto ink =
        renderer.getTextVerticalBounds(fontId, text, EpdFontFamily::REGULAR, BidiUtils::BidiBaseDir::AUTO, spacing);
    RuledLineLayout::Ink rowInk{ink.top, ink.bottom};
    rowInk.observeText(text);
    return RuledLineLayout::center(renderer, fontId, requested, rowInk);
  }

  uint8_t level = 0;  // The Page Background setting (CrossPointSettings::ruledLines).
  int left = 0;
  int width = 0;
  int bottom = 0;  // Exclusive, to keep the footer clear.
  uint8_t lineHeightPercent = 100;
  int pitch = 0;  // Grid column / dot spacing; drawPage takes the font's row height when 0.

  static void drawSelectionPage(const GfxRenderer& renderer, const Page& page, int fontId, int left, int top);

  bool enabled(const GfxRenderer& renderer) const {
    return pageBackground::enabled(level) && renderer.getRenderMode() == GfxRenderer::BW &&
           !renderer.isFontCacheScanning();
  }

  bool isGrid() const { return pageBackground::pattern(level) == pageBackground::Pattern::Grid; }

  bool isGridColumn(int x, int columnPitch) const {
    return isGrid() && columnPitch > 0 && x >= left && (x - left) % columnPitch == 0;
  }

  // One text row's rule (Lines, Grid) or row of dots (Dots). Draw a grid's columns first
  // (drawColumns): rules leave their pixels alone when they look for ink to keep clear of.
  void draw(const GfxRenderer& renderer, int rowBottom) const { drawRow(renderer, rowBottom, pitch); }

  void drawRow(const GfxRenderer& renderer, int rowBottom, int columnPitch) const {
    if (rowBottom <= 0 || rowBottom > bottom) return;
    if (pageBackground::pattern(level) == pageBackground::Pattern::Dots) {
      drawDots(renderer, rowBottom - 1, columnPitch);
    } else {
      drawRule(renderer, rowBottom - 1, columnPitch);
    }
  }

  // The grid's columns, one row height apart, from the first row's top to the last row's
  // bottom (exclusive). Call after the text and before the rules.
  void drawColumns(const GfxRenderer& renderer, int top, int rowsBottom, int columnPitch) const {
    if (!isGrid() || columnPitch <= 0) return;
    rowsBottom = std::min(rowsBottom, bottom);
    if (rowsBottom <= top) return;
    const int step = pageBackground::strokeStep(pageBackground::shade(level));
    const int right = left + width;
    const int firstY = top + (rowsBottom - 1 - top) % step;
    // Same breaks around ink as the rules, so a column never touches a letter. Decide the
    // whole column before drawing it, or its own dots would read as ink to keep clear of.
    std::vector<bool> clear(static_cast<size_t>((rowsBottom - firstY + step - 1) / step));
    for (int x = left; x < right; x += columnPitch) {
      for (size_t i = 0; i < clear.size(); ++i) {
        const int y = firstY + static_cast<int>(i) * step;
        clear[i] = !renderer.hasBlackPixels(x - padding, y - padding, 2 * padding + 1, 2 * padding + 1);
      }
      for (size_t i = 0; i < clear.size(); ++i) {
        if (clear[i]) renderer.drawPixel(x, firstY + static_cast<int>(i) * step);
      }
    }
  }

  void drawDots(const GfxRenderer& renderer, int y, int columnPitch) const {
    if (columnPitch <= 0) return;
    const int size = pageBackground::dotSize(pageBackground::shade(level));
    const int right = left + width;
    // Centre each dot on the row's rule line, at the grid's column positions.
    const int top = y - (size - 1) / 2;
    for (int x = left; x < right; x += columnPitch) {
      const int x0 = x - (size - 1) / 2;
      if (renderer.hasBlackPixels(x0 - padding, top - padding, size + 2 * padding, size + 2 * padding)) continue;
      for (int dy = 0; dy < size; ++dy)
        for (int dx = 0; dx < size; ++dx) renderer.drawPixel(x0 + dx, top + dy);
    }
  }

  void drawRule(const GfxRenderer& renderer, int y, int columnPitch) const {
    const int step = pageBackground::strokeStep(pageBackground::shade(level));
    const int right = left + width;
    // Descenders and accents can extend outside their font's nominal row.
    // Leave a small break around existing ink, keeping the dot pattern aligned.
    int nextDot = left;
    const auto fillUntil = [&](int end) {
      for (; nextDot < end; nextDot += step) renderer.drawPixel(nextDot, y);
    };
    constexpr int chunkWidth = 32;
    for (int start = left - padding; start < right + padding; start += chunkWidth) {
      const int end = std::min(start + chunkWidth, right + padding);
      if (!renderer.hasBlackPixels(start, y - padding, end - start, 2 * padding + 1)) continue;
      for (int x = start; x < end; ++x) {
        if (isGridColumn(x, columnPitch)) continue;  // The grid's own columns are not ink to avoid.
        for (int dy = -padding; dy <= padding; ++dy) {
          if (!renderer.isPixelBlack(x, y + dy)) continue;
          fillUntil(x - padding);
          const int firstClear = x + padding + 1;
          nextDot = left + ((firstClear - left + step - 1) / step) * step;
          break;
        }
      }
    }
    fillUntil(right);
  }

  int regularRowHeight(const GfxRenderer& renderer, int fontId) const {
    const float compression = lineHeightPercent / 100.0f;
    return std::max(1, static_cast<int>(renderer.getLineHeight(fontId) * compression + 0.5f));
  }

  // A text block's ruled row: its top and its bottom (exclusive). False for an empty block.
  bool blockRow(const GfxRenderer& renderer, const TextBlock& block, int fontId, int top, int& rowTop,
                int& rowBottom) const {
    if (!block.wordCount()) return false;
    // EPUB stores an explicit height when a row differs from the regular text layout.
    int height = block.getBlockStyle().lineHeight;
    if (!height) height = regularRowHeight(renderer, fontId);
    rowTop = top - block.getBlockStyle().ruledTextOffset;
    rowBottom = rowTop + height;
    return true;
  }

  // One block's rule or dots (no grid columns: drawPage draws those for a whole page).
  void drawBlock(const GfxRenderer& renderer, const TextBlock& block, int fontId, int top) const {
    int rowTop = 0;
    int rowBottom = 0;
    if (blockRow(renderer, block, fontId, top, rowTop, rowBottom))
      drawRow(renderer, rowBottom, pitch > 0 ? pitch : regularRowHeight(renderer, fontId));
  }

  void drawPage(const GfxRenderer& renderer, const Page& page, int fontId, int top) const {
    if (!enabled(renderer)) return;
    const int columnPitch = pitch > 0 ? pitch : regularRowHeight(renderer, fontId);
    const auto forEachRow = [&](auto&& visit) {
      for (const auto& element : page.elements) {
        if (!element || element->getTag() != TAG_PageLine) continue;
        const auto& line = static_cast<const PageLine&>(*element);
        int rowTop = 0;
        int rowBottom = 0;
        if (line.getBlock() && blockRow(renderer, *line.getBlock(), fontId, top + line.yPos, rowTop, rowBottom)) {
          visit(rowTop, rowBottom);
        }
      }
    };
    if (isGrid()) {
      int gridTop = 0;
      int gridBottom = 0;
      bool anyRow = false;
      forEachRow([&](int rowTop, int rowBottom) {
        gridTop = anyRow ? std::min(gridTop, rowTop) : rowTop;
        gridBottom = anyRow ? std::max(gridBottom, rowBottom) : rowBottom;
        anyRow = true;
      });
      if (anyRow) drawColumns(renderer, gridTop, gridBottom, columnPitch);
    }
    forEachRow([&](int, int rowBottom) { drawRow(renderer, rowBottom, columnPitch); });
  }
};
