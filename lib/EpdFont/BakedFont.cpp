#include "BakedFont.h"

#include <algorithm>
#include <cstring>

namespace baked_font {
namespace {

struct Range {
  uint16_t first;
  uint16_t last;
};
constexpr Range kLetters[] = {
    {0x0020, 0x007E}, {0x00A0, 0x00AC}, {0x00AE, 0x017F}, {0x01A0, 0x01A1}, {0x01AF, 0x01B0},
    {0x0218, 0x021B}, {0x1EA0, 0x1EF9}, {0x2010, 0x2015}, {0x2018, 0x201E}, {0x2020, 0x2022},
    {0x2026, 0x2026}, {0x2030, 0x2030}, {0x2039, 0x203A}, {0x20AB, 0x20AC}, {0x2122, 0x2122},
};
constexpr size_t letterCount() {
  size_t count = 0;
  for (const auto& range : kLetters) count += range.last - range.first + 1;
  return count;
}
static_assert(letterCount() <= MAX_GLYPHS);

// Letters whose pairs are kerned, ascending.
constexpr char kKerned[] = "',-.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr size_t kKernedCount = sizeof(kKerned) - 1;

uint32_t crc32(const uint8_t* data, size_t size) {
  uint32_t crc = 0xFFFFFFFFu;
  constexpr uint32_t kNibble[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
                                    0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
                                    0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  while (size--) {
    crc ^= *data++;
    crc = (crc >> 4) ^ kNibble[crc & 15];
    crc = (crc >> 4) ^ kNibble[crc & 15];
  }
  return ~crc;
}

// Ink of a source pixel. Menus are drawn in black and white, where a 2-bit face's lightest gray would thicken strokes.
bool ink(const uint8_t* bitmap, const bool twoBit, const size_t at) {
  return twoBit ? ((bitmap[at >> 2] >> (6 - (at & 3) * 2)) & 3) >= 2 : ((bitmap[at >> 3] >> (7 - (at & 7))) & 1) != 0;
}

size_t bitmapSize(const EpdGlyph& glyph) { return (static_cast<size_t>(glyph.width) * glyph.height + 7) / 8; }

}  // namespace

uint32_t codepointAt(size_t index) {
  for (const auto& range : kLetters) {
    const size_t count = range.last - range.first + 1;
    if (index < count) return range.first + static_cast<uint32_t>(index);
    index -= count;
  }
  return 0;
}

Writer::Writer(uint8_t* memory, const size_t capacity, const char* family)
    : memory_(memory), capacity_(std::min(capacity, MAX_BYTES)), used_(sizeof(Header)) {
  if (!memory || capacity_ < sizeof(Header) || std::strlen(family) >= sizeof(Header::family)) {
    failed_ = true;
    return;
  }
  Header header{};
  header.magic = MAGIC;
  std::strcpy(header.family, family);
  std::memcpy(memory_, &header, sizeof(header));
}

bool Writer::addFace(const EpdFont& font, const uint8_t points, const bool bold, const bool widen,
                     const BitmapSource bitmaps, const void* context) {
  Header header;
  if (failed_) return false;
  failed_ = true;  // until this face is complete
  std::memcpy(&header, memory_, sizeof(header));
  if (header.faceCount >= MAX_FACES) return false;

  // Room for the tables of a full face first; the bitmaps follow them, and the tables close up afterwards.
  EpdUnicodeInterval intervals[sizeof(kLetters) / sizeof(kLetters[0]) * 4];
  constexpr size_t kMaxIntervals = sizeof(intervals) / sizeof(intervals[0]);
  FaceHeader face{};
  face.points = points;
  face.bold = bold;
  const size_t start = used_;
  const size_t scratchBitmaps = start + sizeof(FaceHeader) + letterCount() * sizeof(EpdGlyph);
  if (scratchBitmaps > capacity_) return false;
  auto* glyphs = reinterpret_cast<EpdGlyph*>(memory_ + start + sizeof(FaceHeader));
  uint8_t* const pixels = memory_ + scratchBitmaps;
  const size_t pixelRoom = capacity_ - scratchBitmaps;
  bool basic = false;

  uint32_t cp;
  for (size_t i = 0; (cp = codepointAt(i)) != 0; ++i) {
    const EpdGlyph* found = font.findGlyph(cp);
    if (!found) continue;
    EpdGlyph glyph = *found;  // on-demand fonts reuse the slot
    const EpdGlyph source = glyph;
    const uint8_t* bitmap = source.width && source.height ? bitmaps(context, font.data, found) : nullptr;
    if (!bitmap) {
      if (source.width && source.height) return false;  // unreadable font data
      glyph.width = glyph.height = 0;
    }
    if (widen) {
      if (glyph.width && glyph.width < UINT8_MAX) ++glyph.width;
      glyph.advanceX = static_cast<uint16_t>(glyph.advanceX + (glyph.advanceX ? fp4::fromPixel(1) : 0));
    }
    const size_t bytes = bitmapSize(glyph);
    if (face.bitmapBytes + bytes > pixelRoom) return false;
    uint8_t* out = pixels + face.bitmapBytes;
    std::memset(out, 0, bytes);
    for (size_t y = 0, at = 0; y < glyph.height; ++y) {
      for (size_t x = 0; x < glyph.width; ++x, ++at) {
        const size_t row = y * source.width;
        const bool on = (x < source.width && ink(bitmap, font.data->is2Bit, row + x)) ||
                        (widen && x > 0 && ink(bitmap, font.data->is2Bit, row + x - 1));
        if (on) out[at >> 3] |= 0x80u >> (at & 7);
      }
    }
    glyph.dataOffset = face.bitmapBytes;
    glyph.dataLength = static_cast<uint16_t>(bytes);
    face.bitmapBytes += bytes;
    if (cp == 'a' && bytes) basic = true;
    if (face.intervalCount && intervals[face.intervalCount - 1].last + 1 == cp) {
      intervals[face.intervalCount - 1].last = cp;
    } else {
      if (face.intervalCount == kMaxIntervals) continue;  // a font full of holes: the built-in letters stay
      intervals[face.intervalCount++] = {cp, cp, face.glyphCount};
    }
    glyphs[face.glyphCount++] = glyph;
  }
  if (!basic) return false;

  // Order in the block: header, intervals, glyphs, bitmaps, kerning matrix, kerned letters.
  const size_t intervalBytes = face.intervalCount * sizeof(EpdUnicodeInterval);
  const size_t glyphBytes = face.glyphCount * sizeof(EpdGlyph);
  const size_t kernBytes = kKernedCount * kKernedCount + kKernedCount * sizeof(EpdKernClassEntry);
  const size_t bitmapStart = start + sizeof(FaceHeader) + intervalBytes + glyphBytes;
  const size_t faceEnd = (bitmapStart + face.bitmapBytes + kernBytes + 3) & ~size_t{3};
  if (std::max<size_t>(faceEnd, bitmapStart + face.bitmapBytes) > capacity_) return false;
  if (bitmapStart > scratchBitmaps) {
    std::memmove(memory_ + bitmapStart, pixels, face.bitmapBytes);
    std::memmove(memory_ + start + sizeof(FaceHeader) + intervalBytes, glyphs, glyphBytes);
  } else {
    std::memmove(memory_ + start + sizeof(FaceHeader) + intervalBytes, glyphs, glyphBytes);
    std::memmove(memory_ + bitmapStart, pixels, face.bitmapBytes);
  }
  std::memcpy(memory_ + start + sizeof(FaceHeader), intervals, intervalBytes);

  uint8_t* kern = memory_ + bitmapStart + face.bitmapBytes;
  std::memset(kern, 0, faceEnd - (bitmapStart + face.bitmapBytes));
  bool any = false;
  for (size_t left = 0; left < kKernedCount; ++left) {
    for (size_t right = 0; right < kKernedCount; ++right) {
      const int8_t value = font.getKerning(static_cast<uint8_t>(kKerned[left]), static_cast<uint8_t>(kKerned[right]));
      kern[left * kKernedCount + right] = static_cast<uint8_t>(value);
      any |= value != 0;
    }
  }
  if (any) {
    face.kernCount = kKernedCount;
    for (size_t i = 0; i < kKernedCount; ++i) {
      const EpdKernClassEntry entry{static_cast<uint8_t>(kKerned[i]), static_cast<uint8_t>(i + 1)};
      std::memcpy(kern + kKernedCount * kKernedCount + i * sizeof(entry), &entry, sizeof(entry));
    }
  }
  const size_t end = any ? faceEnd : (bitmapStart + face.bitmapBytes + 3) & ~size_t{3};
  face.bytes = static_cast<uint32_t>(end - start);
  std::memcpy(memory_ + start, &face, sizeof(face));
  ++header.faceCount;
  std::memcpy(memory_, &header, sizeof(header));
  used_ = end;
  failed_ = false;
  return true;
}

size_t Writer::finish() {
  if (failed_) return 0;
  Header header;
  std::memcpy(&header, memory_, sizeof(header));
  header.bytes = static_cast<uint32_t>(used_);
  header.crc = crc32(memory_ + sizeof(header), used_ - sizeof(header));
  std::memcpy(memory_, &header, sizeof(header));
  return used_;
}

size_t parse(const uint8_t* block, const size_t bytes, const char* family, Face (&faces)[MAX_FACES]) {
  Header header;
  if (!block || bytes < sizeof(header) || bytes > MAX_BYTES) return 0;
  std::memcpy(&header, block, sizeof(header));
  if (header.magic != MAGIC || header.bytes != bytes || header.faceCount == 0 || header.faceCount > MAX_FACES ||
      header.family[sizeof(header.family) - 1] != '\0' || std::strcmp(header.family, family) != 0 ||
      header.crc != crc32(block + sizeof(header), bytes - sizeof(header))) {
    return 0;
  }
  size_t at = sizeof(header);
  for (size_t i = 0; i < header.faceCount; ++i) {
    FaceHeader face;
    if (bytes - at < sizeof(face)) return 0;
    std::memcpy(&face, block + at, sizeof(face));
    const size_t intervalBytes = face.intervalCount * sizeof(EpdUnicodeInterval);
    const size_t glyphBytes = face.glyphCount * sizeof(EpdGlyph);
    const size_t kernBytes = face.kernCount * (static_cast<size_t>(face.kernCount) + sizeof(EpdKernClassEntry));
    if (face.bytes % 4 != 0 || face.bytes > bytes - at || face.bitmapBytes > face.bytes || face.kernCount > 255 ||
        sizeof(face) + intervalBytes + glyphBytes + face.bitmapBytes + kernBytes > face.bytes) {
      return 0;
    }
    const uint8_t* cursor = block + at + sizeof(face);
    const auto* intervals = reinterpret_cast<const EpdUnicodeInterval*>(cursor);
    const auto* glyphs = reinterpret_cast<const EpdGlyph*>(cursor + intervalBytes);
    for (size_t j = 0; j < face.intervalCount; ++j) {
      const auto& interval = intervals[j];
      if (interval.last < interval.first || (j && intervals[j - 1].last >= interval.first) ||
          interval.offset > face.glyphCount || interval.last - interval.first >= face.glyphCount - interval.offset) {
        return 0;
      }
    }
    for (size_t j = 0; j < face.glyphCount; ++j) {
      if (glyphs[j].dataOffset > face.bitmapBytes || bitmapSize(glyphs[j]) > face.bitmapBytes - glyphs[j].dataOffset) {
        return 0;
      }
    }
    auto& out = faces[i];
    out = {};
    out.points = face.points;
    out.bold = face.bold != 0;
    out.data.intervals = intervals;
    out.data.intervalCount = face.intervalCount;
    out.data.glyph = glyphs;
    out.data.bitmap = cursor + intervalBytes + glyphBytes;
    if (face.kernCount) {
      const uint8_t* matrix = out.data.bitmap + face.bitmapBytes;
      out.data.kernMatrix = reinterpret_cast<const int8_t*>(matrix);
      const auto* classes =
          reinterpret_cast<const EpdKernClassEntry*>(matrix + static_cast<size_t>(face.kernCount) * face.kernCount);
      out.data.kernLeftClasses = out.data.kernRightClasses = classes;
      out.data.kernLeftEntryCount = out.data.kernRightEntryCount = face.kernCount;
      out.data.kernLeftClassCount = out.data.kernRightClassCount = static_cast<uint8_t>(face.kernCount);
    }
    at += face.bytes;
  }
  return at == bytes ? header.faceCount : 0;
}

uint8_t sourceSize(const uint8_t* sizes, const size_t count, const uint8_t menuSize) {
  uint8_t best = 0;
  for (size_t i = 0; i < count; ++i) {
    if (sizes[i] <= menuSize && sizes[i] * 3 >= menuSize * 2) best = std::max(best, sizes[i]);
  }
  return best;
}

}  // namespace baked_font
