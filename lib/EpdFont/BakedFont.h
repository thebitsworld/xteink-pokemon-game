#pragma once

#include <cstddef>
#include <cstdint>

#include "EpdFont.h"

// Menu font faces copied out of an SD card font (Settings > Display > UI font, PLAN 173): a fixed set of letters as
// 1-bit bitmaps with their metrics and Latin kerning, in one block that is both the file on the card and the memory
// the glyphs are drawn from. After loading, nothing touches the card.
namespace baked_font {

constexpr uint32_t MAGIC = 0x31464955;  // "UIF1"
constexpr size_t MAX_FACES = 12;
constexpr size_t MAX_GLYPHS = 512;     // of one face
constexpr size_t MAX_BYTES = 768 * 1024;  // the whole block

struct Header {
  uint32_t magic;
  uint32_t bytes;  // the block, header included
  uint32_t crc;    // of everything after the header
  uint16_t faceCount;
  uint16_t reserved;
  char family[64];
};

struct FaceHeader {
  uint32_t bytes;  // this face, header included, a multiple of 4
  uint32_t bitmapBytes;
  uint16_t glyphCount;
  uint16_t intervalCount;
  uint16_t kernCount;  // letters with kerning; the matrix is kernCount x kernCount
  uint8_t points;      // the menu size it is drawn at, not always the size of the source file
  uint8_t bold;
};

static_assert(sizeof(Header) == 80 && sizeof(FaceHeader) == 16 && sizeof(EpdGlyph) == 16 &&
              sizeof(EpdUnicodeInterval) == 12 && sizeof(EpdKernClassEntry) == 3);

// The letters copied: Latin with Vietnamese and the punctuation of the menus. Everything else keeps coming from the
// built-in faces and the language pack. index counts from 0; returns 0 past the end. Ascending.
uint32_t codepointAt(size_t index);

// Writes a block into memory the caller owns.
class Writer {
 public:
  using BitmapSource = const uint8_t* (*)(const void* context, const EpdFontData* data, const EpdGlyph* glyph);

  Writer(uint8_t* memory, size_t capacity, const char* family);
  // widen draws a missing bold face: every stroke one pixel wider. False when the font has none of the basic letters
  // or the memory is full; the block is then unusable.
  bool addFace(const EpdFont& font, uint8_t points, bool bold, bool widen, BitmapSource bitmaps, const void* context);
  // Returns the block's size, 0 after a failure.
  size_t finish();

 private:
  uint8_t* memory_;
  size_t capacity_;
  size_t used_;
  bool failed_ = false;
};

struct Face {
  EpdFontData data{};
  uint8_t points = 0;
  bool bold = false;
};

// Checks the whole block and points the faces into it (4-byte aligned memory). Returns the number of faces, 0 when
// the block is damaged or belongs to another family.
size_t parse(const uint8_t* block, size_t bytes, const char* family, Face (&faces)[MAX_FACES]);

// The source size of a bitmap family for one menu size: the largest that fits, down to two thirds of it. 0 = none.
uint8_t sourceSize(const uint8_t* sizes, size_t count, uint8_t menuSize);

}  // namespace baked_font
