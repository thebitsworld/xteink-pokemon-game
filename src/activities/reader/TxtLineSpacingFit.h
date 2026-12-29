#pragma once

#include <algorithm>

// Auto-fit Line Spacing for a TXT page (PLAN 242): what a full page leaves below its last row goes between its rows.
// Only the rows' heights change, never which rows are on the page.
namespace txt_line_spacing {

// What to share out, 0 for a page to leave alone: a gap of a row or more is a short page.
constexpr int gap(const int viewport, const int contentBottom, const int rowHeight, const int rows) {
  const int spare = viewport - contentBottom;
  return rows > 1 && spare > 0 && spare < rowHeight ? spare : 0;
}

// The pixels added below row `row`; none below the last. They add up to `gap`.
constexpr int extraAfter(const int row, const int rows, const int gap) {
  if (rows <= 1 || row >= rows - 1) return 0;
  return ((row + 1) * gap) / (rows - 1) - (row * gap) / (rows - 1);
}

// Lines: a vector of {text, row{height, offset}}. inkBottom(text): where the text's ink ends below its top.
template <typename Lines, typename InkBottom>
void fitPage(Lines& lines, const int viewport, const bool ruled, const InkBottom& inkBottom) {
  const int rows = static_cast<int>(lines.size());
  if (rows < 2) return;
  int bottom = 0;
  for (const auto& line : lines) bottom += line.row.height;
  const int lastHeight = lines.back().row.height;
  if (gap(viewport, bottom, lastHeight, rows) == 0) return;
  // With tight spacing the last text's ink reaches below its row (a ruled row holds its ink).
  if (!ruled && !lines.back().text.empty()) {
    bottom = std::max(bottom, bottom - lastHeight + lines.back().row.offset + inkBottom(lines.back().text));
  }
  const int spare = gap(viewport, bottom, lastHeight, rows);
  for (int i = 0; i + 1 < rows; ++i) {
    const int extra = extraAfter(i, rows, spare);
    lines[i].row.height += extra;
    if (ruled) lines[i].row.offset += extra / 2;
  }
}
}  // namespace txt_line_spacing
