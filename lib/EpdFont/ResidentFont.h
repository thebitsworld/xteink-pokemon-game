#pragma once

#include "EpdFontData.h"

// xteink-pokemon: built-in fonts inflated once into RAM (PSRAM on the device) so glyphs draw straight from memory, as
// from an uncompressed font, without FontDecompressor's per-group work (PLAN 185).
//
// Two compressed forms exist in flash:
// - 2-bit fonts with script groups (fontconvert --compress): DEFLATE groups of byte-aligned rows; glyph dataOffset is
//   the packed offset within its group. Inflated only where PSRAM exists (X4 Classic, X4 Pro; the X4 Pro and Plus
//   simulators); elsewhere (X3 and its simulator) FontDecompressor keeps drawing them from flash.
// - 1-bit fonts compressed whole (scripts/compress_whole.py, the Metalio Plus's notoui_* set): one group holding a
//   single DEFLATE stream of the packed bitmaps; glyph dataOffset is already the packed offset. These cannot draw
//   from flash at all (FontDecompressor refuses 1-bit groups) and must go through inflate() before use.
namespace ResidentFont {

// Returns an uncompressed copy of `src` that lives for the rest of the run, or `src` itself when it is not compressed,
// when a 2-bit font has no PSRAM to go to, or on failure (logged; a whole-compressed 1-bit font then draws nothing).
const EpdFontData* inflate(const EpdFontData* src, const char* name);

// Totals of every inflate() so far, for the boot log.
struct Totals {
  uint32_t fonts = 0;
  uint32_t bytes = 0;
  uint32_t millis = 0;
};
Totals totals();

}  // namespace ResidentFont
