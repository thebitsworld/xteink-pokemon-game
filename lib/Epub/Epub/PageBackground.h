#pragma once

#include <cstdint>

// The reader's "Page Background" setting (stored as ruledLines, the setting it grew from):
// 0 Off, then three shades (Light, Medium, Dark) of each pattern in turn: ruled lines (1-3),
// a grid (4-6) and dots (7-9). Old files hold 0-3, which keep their meaning (lines).
// Every non-zero value lays out text on ruled rows, so only Off <-> on reflows a book.
namespace pageBackground {

enum class Pattern : uint8_t { Lines = 0, Grid = 1, Dots = 2 };

constexpr uint8_t SETTING_COUNT = 10;
constexpr uint8_t SHADES = 3;

constexpr bool enabled(uint8_t setting) { return setting >= 1 && setting < SETTING_COUNT; }

// 1 Light, 2 Medium, 3 Dark; 0 when off or out of range.
constexpr uint8_t shade(uint8_t setting) {
  return enabled(setting) ? static_cast<uint8_t>((setting - 1) % SHADES + 1) : 0;
}

constexpr Pattern pattern(uint8_t setting) {
  return enabled(setting) ? static_cast<Pattern>((setting - 1) / SHADES) : Pattern::Lines;
}

constexpr uint8_t settingFor(Pattern p, uint8_t shadeLevel) {
  return shadeLevel == 0 || shadeLevel > SHADES ? 0
                                                : static_cast<uint8_t>(static_cast<uint8_t>(p) * SHADES + shadeLevel);
}

// Spacing of the dotted strokes (lines and the grid's columns): every 4th, 2nd or every pixel.
constexpr int strokeStep(uint8_t shadeLevel) {
  return shadeLevel >= 1 && shadeLevel <= 3 ? 1 << (3 - shadeLevel) : 0;
}

// Side of a square dot in the Dots pattern, in pixels.
constexpr int dotSize(uint8_t shadeLevel) { return shadeLevel; }

// First grid column or dot at or after `from` on a lattice anchored at `origin` with `pitch`.
constexpr int firstLatticeAtOrAfter(int origin, int pitch, int from) {
  return pitch <= 0 ? from : from <= origin ? origin : origin + ((from - origin + pitch - 1) / pitch) * pitch;
}

}  // namespace pageBackground
