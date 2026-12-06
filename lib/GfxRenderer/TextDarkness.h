#pragma once

#include <cstdint>

namespace textDarkness {
// The Text Darkness setting: 0 Normal, 1 Dark, 2 Darker darken the gray edges only;
// 3 Bold and 4 Bolder also widen every stroke (see emboldenPixels).
constexpr uint8_t SETTING_COUNT = 5;

// The gray remap a setting uses: Bold shades as Dark, Bolder as Darker.
constexpr uint8_t grayLevel(uint8_t setting) { return setting >= 3 && setting < SETTING_COUNT ? setting - 2 : setting; }

// Coverage is 0=transparent, 1=light gray, 2=dark gray, 3=solid ink.
// Keep a gray edge at both stronger settings; never enlarge the glyph.
constexpr uint8_t coverage(uint8_t ink, uint8_t level) {
  if (level == 1 && ink == 1) return 2;
  if (level == 2 && ink != 0 && ink != 3) return ink + 1;
  return ink;
}

// Pixels a glyph's strokes are widened to the right (synthetic emboldening, as FreeType's
// FT_Bitmap_Embolden or a Kindle's bold setting): about a 48th of the line advance for Bold
// and a 26th for Bolder, at least one pixel. Advance widths stay as they are, so a page keeps
// its layout; the extra ink runs into the letter spacing.
constexpr uint8_t emboldenPixels(uint8_t setting, int advanceY) {
  if (setting != 3 && setting != 4) return 0;
  const int pixels = setting == 3 ? (advanceY + 24) / 48 : (advanceY + 13) / 26;
  const int cap = setting == 3 ? 3 : 4;
  return static_cast<uint8_t>(pixels < 1 ? 1 : pixels > cap ? cap : pixels);
}
}  // namespace textDarkness
