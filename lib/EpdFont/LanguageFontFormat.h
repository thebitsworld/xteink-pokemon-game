#pragma once
// A language pack's script font (.cplf, PLAN 200): the built-in Noto Sans sizes for one script (Cyrillic, Hebrew,
// Arabic), uncompressed, laid out so a mapped copy serves as EpdFontData without copying. Written by
// scripts/build_language_fonts.py; installed and mapped by src/LanguageFontStore.cpp.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "EpdFontData.h"

namespace language_font {

constexpr char MAGIC[8] = {'C', 'P', 'L', 'F', 'O', 'N', 'T', '1'};
constexpr uint16_t VERSION = 1;
constexpr size_t HEADER_SIZE = 48;
constexpr size_t FACE_SIZE = 32;
constexpr size_t MAX_FACES = 12;
constexpr size_t SCRIPT_SIZE = 16;
// The file's CRC-32 sits here; it is computed with these four bytes zero.
constexpr size_t CRC_OFFSET = 12;

static_assert(sizeof(EpdGlyph) == 16, "the .cplf glyph record is the in-memory EpdGlyph");
static_assert(sizeof(EpdUnicodeInterval) == 12, "the .cplf interval record is the in-memory EpdUnicodeInterval");

struct Face {
  uint8_t pointSize = 0;
  bool bold = false;
  uint8_t advanceY = 0;
  int16_t ascender = 0;
  int16_t descender = 0;
  uint32_t intervalCount = 0;
  uint32_t glyphCount = 0;
  uint32_t intervalsOffset = 0;
  uint32_t glyphsOffset = 0;
  uint32_t bitmapOffset = 0;
  uint32_t bitmapSize = 0;
};

struct Header {
  uint32_t fileSize = 0;
  uint32_t crc = 0;
  uint16_t faceCount = 0;
  uint8_t bits = 0;
  char script[SCRIPT_SIZE + 1] = {};
};

inline uint16_t rd16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline uint32_t rd32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

// The fixed header alone (what an installer reads before deciding to copy a file).
inline bool parseHeader(const uint8_t* data, size_t size, Header& out) {
  if (!data || size < HEADER_SIZE || std::memcmp(data, MAGIC, sizeof(MAGIC)) != 0) return false;
  out.fileSize = rd32(data + 8);
  out.crc = rd32(data + CRC_OFFSET);
  if (rd16(data + 16) != VERSION) return false;
  out.faceCount = rd16(data + 18);
  out.bits = data[20];
  std::memcpy(out.script, data + 24, SCRIPT_SIZE);
  out.script[SCRIPT_SIZE] = '\0';
  if (out.faceCount == 0 || out.faceCount > MAX_FACES || (out.bits != 1 && out.bits != 2) || !out.script[0])
    return false;
  return out.fileSize >= HEADER_SIZE + out.faceCount * FACE_SIZE;
}

struct Crc32Table {
  uint32_t entries[256];
  constexpr Crc32Table() : entries() {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
      entries[i] = c;
    }
  }
};

// zlib's CRC-32 (what build_language_fonts.py writes), a byte at a time: the whole file is checked at every boot.
inline uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t size) {
  static constexpr Crc32Table table;
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) crc = table.entries[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
  return ~crc;
}

// CRC-32 of a whole file held in memory, its CRC field counted as zero.
inline uint32_t fileCrc(const uint8_t* data, size_t size) {
  static constexpr uint8_t zero[4] = {0, 0, 0, 0};
  uint32_t crc = crc32Update(0, data, CRC_OFFSET);
  crc = crc32Update(crc, zero, sizeof(zero));
  return crc32Update(crc, data + CRC_OFFSET + 4, size - CRC_OFFSET - 4);
}

// Every face's tables lie inside the file, are aligned for in-place use and agree with each other: what a mapped
// copy must satisfy before its pointers are handed to the renderer. The CRC is checked separately (installer).
inline bool parseFaces(const uint8_t* data, size_t size, const Header& header, Face* faces) {
  if (header.fileSize != size) return false;
  for (uint16_t i = 0; i < header.faceCount; ++i) {
    const uint8_t* p = data + HEADER_SIZE + i * FACE_SIZE;
    Face& f = faces[i];
    f.pointSize = p[0];
    f.bold = p[1] != 0;
    f.advanceY = p[2];
    f.ascender = static_cast<int16_t>(rd16(p + 4));
    f.descender = static_cast<int16_t>(rd16(p + 6));
    f.intervalCount = rd32(p + 8);
    f.glyphCount = rd32(p + 12);
    f.intervalsOffset = rd32(p + 16);
    f.glyphsOffset = rd32(p + 20);
    f.bitmapOffset = rd32(p + 24);
    f.bitmapSize = rd32(p + 28);
    const uint64_t intervalsEnd = uint64_t(f.intervalsOffset) + uint64_t(f.intervalCount) * 12u;
    const uint64_t glyphsEnd = uint64_t(f.glyphsOffset) + uint64_t(f.glyphCount) * 16u;
    const uint64_t bitmapEnd = uint64_t(f.bitmapOffset) + f.bitmapSize;
    if (!f.pointSize || !f.intervalCount || !f.glyphCount || f.intervalsOffset % 4 || f.glyphsOffset % 4 ||
        f.intervalsOffset < HEADER_SIZE + header.faceCount * FACE_SIZE || intervalsEnd > size || glyphsEnd > size ||
        bitmapEnd > size)
      return false;
    const auto* intervals = reinterpret_cast<const EpdUnicodeInterval*>(data + f.intervalsOffset);
    uint32_t previousLast = 0;
    for (uint32_t k = 0; k < f.intervalCount; ++k) {
      const auto& iv = intervals[k];
      if (iv.last < iv.first || (k && iv.first <= previousLast) ||
          uint64_t(iv.offset) + (iv.last - iv.first) >= f.glyphCount)
        return false;
      previousLast = iv.last;
    }
    const auto* glyphs = reinterpret_cast<const EpdGlyph*>(data + f.glyphsOffset);
    for (uint32_t k = 0; k < f.glyphCount; ++k) {
      if (uint64_t(glyphs[k].dataOffset) + glyphs[k].dataLength > f.bitmapSize) return false;
    }
  }
  return true;
}

// A face as the renderer reads it, pointing into the mapped file.
inline EpdFontData fontData(const uint8_t* data, const Face& face, bool is2Bit) {
  EpdFontData out{};
  out.bitmap = data + face.bitmapOffset;
  out.glyph = reinterpret_cast<const EpdGlyph*>(data + face.glyphsOffset);
  out.intervals = reinterpret_cast<const EpdUnicodeInterval*>(data + face.intervalsOffset);
  out.intervalCount = face.intervalCount;
  out.advanceY = face.advanceY;
  out.ascender = face.ascender;
  out.descender = face.descender;
  out.is2Bit = is2Bit;
  return out;
}

// The CRC of the script font attached to the UI and reading faces, 0 when none: word wrapping depends on it, so
// section caches carry it in their layout identity (Section.cpp wordLayoutIdentity).
inline uint32_t& activeIdentityRef() {
  static uint32_t identity = 0;
  return identity;
}
inline uint32_t activeIdentity() { return activeIdentityRef(); }
inline void setActiveIdentity(uint32_t identity) { activeIdentityRef() = identity; }

}  // namespace language_font
