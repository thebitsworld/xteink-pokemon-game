#include "ResidentFont.h"

#include <Arduino.h>
#include <InflateReader.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdlib>
#include <cstring>

namespace ResidentFont {
namespace {

Totals g_totals;

// PSRAM on the device; plain malloc in the simulator (no PSRAM there, but the whole-compressed fonts must still draw).
// Never freed: the fonts live for the whole run.
void* allocResident(const size_t bytes) {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  if (!psramHeapAvailable()) return nullptr;
  return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  return std::malloc(bytes);
#endif
}

bool residentAvailable(const bool twoBit) {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  (void)twoBit;
  return psramHeapAvailable();
#elif defined(SIMULATOR_DEVICE_X4_PRO)
  (void)twoBit;
  return true;  // the X4 Pro and Plus simulators stand for readers with PSRAM
#else
  return !twoBit;  // the X3 simulator keeps its 2-bit fonts on FontDecompressor, as the X3 does
#endif
}

uint32_t glyphCountOf(const EpdFontData* font) {
  uint32_t count = 0;
  for (uint32_t i = 0; i < font->intervalCount; ++i) {
    const uint32_t end = font->intervals[i].offset + (font->intervals[i].last - font->intervals[i].first + 1);
    if (end > count) count = end;
  }
  return count;
}

uint32_t packedLength2Bit(const EpdGlyph& g) {
  return g.width && g.height ? (static_cast<uint32_t>(g.width) * g.height + 3) / 4 : 0;
}

// Byte-aligned 2-bit rows -> the packed stream the renderer reads (FontDecompressor::compactSingleGlyph).
void compact2Bit(const uint8_t* aligned, uint8_t* packed, const uint8_t width, const uint8_t height) {
  if (width == 0 || height == 0) return;
  const uint32_t stride = (width + 3) / 4;
  if (width % 4 == 0) {
    std::memcpy(packed, aligned, stride * height);
    return;
  }
  uint8_t out = 0, bits = 0;
  uint32_t at = 0;
  for (uint8_t y = 0; y < height; ++y) {
    for (uint8_t x = 0; x < width; ++x) {
      out = static_cast<uint8_t>((out << 2) | ((aligned[y * stride + x / 4] >> ((3 - (x % 4)) * 2)) & 0x3));
      bits += 2;
      if (bits == 8) {
        packed[at++] = out;
        out = 0;
        bits = 0;
      }
    }
  }
  if (bits > 0) packed[at] = static_cast<uint8_t>(out << (8 - bits));
}

bool inflateInto(const EpdFontData* src, const EpdFontGroup& group, uint8_t* out) {
  static InflateReader reader;  // ~1.3 KB of trees: kept off the stack (boot only, one caller at a time)
  reader.init();
  reader.setSource(&src->bitmap[group.compressedOffset], group.compressedSize);
  return reader.read(out, group.uncompressedSize);
}

}  // namespace

const EpdFontData* inflate(const EpdFontData* src, const char* name) {
  if (!src || !src->groups || src->groupCount == 0) return src;
  if (!residentAvailable(src->is2Bit)) {
    if (!src->is2Bit) LOG_ERR("FONT", "%s: whole-compressed font needs PSRAM; it will not draw", name);
    return src;
  }
  const uint32_t start = millis();
  auto* data = static_cast<EpdFontData*>(allocResident(sizeof(EpdFontData)));
  if (!data) {
    LOG_ERR("FONT", "%s: no memory for the resident font", name);
    return src;
  }
  *data = *src;
  data->groups = nullptr;
  data->groupCount = 0;
  data->glyphToGroup = nullptr;
  uint32_t bytes = sizeof(EpdFontData);

  if (!src->is2Bit) {
    // compress_whole.py: one stream of the packed bitmaps, glyph offsets already final.
    const EpdFontGroup& group = src->groups[0];
    auto* bitmap = static_cast<uint8_t*>(allocResident(group.uncompressedSize ? group.uncompressedSize : 1));
    if (!bitmap || !inflateInto(src, group, bitmap)) {
      LOG_ERR("FONT", "%s: inflating %u bytes failed; it will not draw", name, unsigned(group.uncompressedSize));
      if (bitmap) std::free(bitmap);  // heap_caps_free and free are the same allocator on ESP-IDF
      std::free(data);
      return src;
    }
    data->bitmap = bitmap;
    bytes += group.uncompressedSize;
  } else {
    // Script groups of byte-aligned rows: inflate each, then pack every glyph at a new offset.
    const uint32_t glyphCount = glyphCountOf(src);
    uint32_t packedTotal = 0, largestGroup = 0;
    for (uint32_t i = 0; i < glyphCount; ++i) packedTotal += packedLength2Bit(src->glyph[i]);
    for (uint16_t g = 0; g < src->groupCount; ++g) {
      if (src->groups[g].uncompressedSize > largestGroup) largestGroup = src->groups[g].uncompressedSize;
    }
    auto* glyphs = static_cast<EpdGlyph*>(allocResident(sizeof(EpdGlyph) * (glyphCount ? glyphCount : 1)));
    auto* bitmap = static_cast<uint8_t*>(allocResident(packedTotal ? packedTotal : 1));
    auto* scratch = static_cast<uint8_t*>(std::malloc(largestGroup ? largestGroup : 1));  // freed below
    if (!glyphs || !bitmap || !scratch) {
      LOG_ERR("FONT", "%s: no memory to inflate %u glyphs (%u bytes)", name, unsigned(glyphCount), unsigned(packedTotal));
      std::free(glyphs);
      std::free(bitmap);
      std::free(scratch);
      std::free(data);
      return src;
    }
    std::memcpy(glyphs, src->glyph, sizeof(EpdGlyph) * glyphCount);
    uint32_t out = 0;
    for (uint16_t g = 0; g < src->groupCount; ++g) {
      const EpdFontGroup& group = src->groups[g];
      if (!inflateInto(src, group, scratch)) {
        LOG_ERR("FONT", "%s: group %u did not inflate", name, unsigned(g));
        std::free(glyphs);
        std::free(bitmap);
        std::free(scratch);
        std::free(data);
        return src;
      }
      uint32_t aligned = 0;
      const auto take = [&](const uint32_t index) {
        EpdGlyph& glyph = glyphs[index];
        compact2Bit(&scratch[aligned], &bitmap[out], glyph.width, glyph.height);
        if (glyph.width && glyph.height) aligned += ((glyph.width + 3) / 4) * glyph.height;
        glyph.dataOffset = out;
        out += packedLength2Bit(glyph);
      };
      if (src->glyphToGroup) {
        for (uint32_t i = 0; i < glyphCount; ++i) {
          if (src->glyphToGroup[i] == g) take(i);
        }
      } else {
        for (uint32_t i = group.firstGlyphIndex; i < group.firstGlyphIndex + group.glyphCount && i < glyphCount; ++i) {
          take(i);
        }
      }
    }
    std::free(scratch);
    data->glyph = glyphs;
    data->bitmap = bitmap;
    bytes += sizeof(EpdGlyph) * glyphCount + packedTotal;
  }
  const uint32_t took = millis() - start;
  ++g_totals.fonts;
  g_totals.bytes += bytes;
  g_totals.millis += took;
  LOG_DBG("FONT", "%s resident: %u bytes in %u ms", name, unsigned(bytes), unsigned(took));
  return data;
}

Totals totals() { return g_totals; }

}  // namespace ResidentFont
