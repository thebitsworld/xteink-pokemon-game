#pragma once

#include <cstdint>

// xteink-pokemon: which part of a reader page turns back, turns on, or opens the menu when it is tapped (touch readers,
// PLAN 239). Coordinates are those of the page as it is read, so a rotated page keeps its layout. Pure: host tested.
namespace tap_zones {

// Stored in the settings (tapZoneLayout): append only.
enum class Layout : uint8_t {
  LeftThird = 0,   // left third back, the rest next (how it always was)
  LeftHalf = 1,    // left half back, right half next
  TopThird = 2,    // top third back, the rest next: the same for either hand
  MenuMiddle = 3,  // left third back, middle third the reader menu, right third next
  Count
};

enum class Zone : uint8_t { Previous, Next, Menu };

// mirrored: Inverted Tap swaps back and next. rtl: a right-to-left book does too, but only from side to side.
// hasMenu: false in a reader without a menu, whose middle third then turns on.
constexpr Zone zoneAt(const Layout layout, const int x, const int y, const int width, const int height,
                      const bool mirrored, const bool rtl, const bool hasMenu) {
  if (layout == Layout::TopThird) {
    const bool next = mirrored ? y < height * 2 / 3 : y >= height / 3;
    return next ? Zone::Next : Zone::Previous;
  }
  const bool swapped = mirrored != rtl;
  if (layout == Layout::LeftHalf) return (x >= width / 2) != swapped ? Zone::Next : Zone::Previous;
  if (layout == Layout::MenuMiddle && hasMenu && x >= width / 3 && x < width * 2 / 3) return Zone::Menu;
  const bool next = swapped ? x < width * 2 / 3 : x >= width / 3;
  return next ? Zone::Next : Zone::Previous;
}

}  // namespace tap_zones
