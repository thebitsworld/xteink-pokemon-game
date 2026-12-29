#pragma once

#include <algorithm>
#include <cstdint>

// xteink-pokemon: the arithmetic of the EPUB picture zoom (PLAN 238). A view of the screen looks at a picture drawn
// `level` times as large as the whole picture fits it. Offsets are the view's top left corner on the enlarged picture.
namespace image_zoom {

constexpr int WHOLE = 1;
constexpr int FIRST = 2;
constexpr int MAX = 4;

struct Size {
  int width = 0;
  int height = 0;
};

struct Point {
  int x = 0;
  int y = 0;
};

// The largest size of the picture's shape that fits the view.
inline Size fit(const Size image, const Size view) {
  if (image.width <= 0 || image.height <= 0 || view.width <= 0 || view.height <= 0) return {};
  const int64_t byWidth = static_cast<int64_t>(view.width) * image.height;
  const int64_t byHeight = static_cast<int64_t>(view.height) * image.width;
  if (byWidth <= byHeight) {
    return {view.width, std::max(1, static_cast<int>((byWidth + image.width / 2) / image.width))};
  }
  return {std::max(1, static_cast<int>((byHeight + image.height / 2) / image.height)), view.height};
}

inline Size scaled(const Size fitted, const int level) { return {fitted.width * level, fitted.height * level}; }

// Confirm or a tap: 2x, 3x, 4x, the whole picture, 2x again. `highest` is the largest level that could be made.
constexpr int nextLevel(const int level, const int highest) {
  if (level < highest) return level + 1;
  return level > WHOLE ? WHOLE : level;
}

// Keeps one axis on the picture; a picture smaller than the view sits in its middle (a negative offset).
inline int clampAxis(const int offset, const int size, const int view) {
  if (size <= view) return -((view - size) / 2);
  return std::clamp(offset, 0, size - view);
}

inline Point clampOffset(const Point offset, const Size size, const Size view) {
  return {clampAxis(offset.x, size.width, view.width), clampAxis(offset.y, size.height, view.height)};
}

// The offset after the picture went from size `from` to `to` with the spot under `anchor` (view coordinates) kept there.
inline Point zoomOffset(const Point offset, const Size from, const Size to, const Size view, const Point anchor) {
  const auto axis = [](const int at, const int oldSize, const int newSize, const int anchorAt) {
    if (oldSize <= 0) return 0;
    const int spot = std::clamp(at + anchorAt, 0, oldSize);
    return static_cast<int>(static_cast<int64_t>(spot) * newSize / oldSize) - anchorAt;
  };
  return clampOffset(
      {axis(offset.x, from.width, to.width, anchor.x), axis(offset.y, from.height, to.height, anchor.y)}, to, view);
}

// One press of a direction key: three fifths of the view, so the parts seen before and after overlap.
inline Point panOffset(const Point offset, const Size size, const Size view, const int dx, const int dy) {
  return clampOffset({offset.x + dx * view.width * 3 / 5, offset.y + dy * view.height * 3 / 5}, size, view);
}

}  // namespace image_zoom
