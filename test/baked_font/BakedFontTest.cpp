#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "BakedFont.h"
#include "EpdFontFamily.h"

namespace {
// A 2-bit font of 'A'..'Z' and 'a'..'z', every letter 3x2: black, light gray, dark gray / white, black, white.
struct SourceFont {
  uint8_t bitmap[2] = {0b11011000, 0b11000000};
  EpdGlyph glyphs[52]{};
  EpdUnicodeInterval intervals[2] = {{'A', 'Z', 0}, {'a', 'z', 26}};
  EpdKernClassEntry left[1] = {{'A', 1}};
  EpdKernClassEntry right[1] = {{'V', 1}};
  int8_t matrix[1] = {-12};
  EpdFontData data{};
  EpdFont font{&data};
  explicit SourceFont(const uint16_t advance = 64) {
    for (auto& glyph : glyphs) glyph = {3, 2, advance, 1, 2, 2, 0};
    data.bitmap = bitmap;
    data.glyph = glyphs;
    data.intervals = intervals;
    data.intervalCount = 2;
    data.is2Bit = true;
    data.advanceY = 20;
    data.kernLeftClasses = left;
    data.kernRightClasses = right;
    data.kernMatrix = matrix;
    data.kernLeftEntryCount = data.kernRightEntryCount = 1;
    data.kernLeftClassCount = data.kernRightClassCount = 1;
  }
};

const uint8_t* bitmapOf(const void*, const EpdFontData* data, const EpdGlyph* glyph) {
  return data->bitmap + glyph->dataOffset;
}

struct Block {
  std::vector<uint32_t> words = std::vector<uint32_t>(baked_font::MAX_BYTES / 4);
  size_t bytes = 0;
  uint8_t* data() { return reinterpret_cast<uint8_t*>(words.data()); }
};

void bake(Block& block, const SourceFont& source) {
  baked_font::Writer writer(block.data(), baked_font::MAX_BYTES, "Test Font");
  ASSERT_TRUE(writer.addFace(source.font, 12, false, false, bitmapOf, nullptr));
  ASSERT_TRUE(writer.addFace(source.font, 12, true, true, bitmapOf, nullptr));
  block.bytes = writer.finish();
  ASSERT_GT(block.bytes, sizeof(baked_font::Header));
}

int pixel(const EpdFontData& data, const EpdGlyph& glyph, const int x, const int y) {
  const int at = y * glyph.width + x;
  return (data.bitmap[glyph.dataOffset + at / 8] >> (7 - at % 8)) & 1;
}
}  // namespace

TEST(BakedFont, LettersAreAscendingAndHoldVietnamese) {
  uint32_t previous = 0, cp = 0;
  bool wide = false, hook = false, softHyphen = false;
  size_t count = 0;
  for (; (cp = baked_font::codepointAt(count)) != 0; ++count) {
    EXPECT_GT(cp, previous);
    previous = cp;
    wide |= cp == 0x1EC7;  // e circumflex dot below
    hook |= cp == 0x01B0;  // u horn
    softHyphen |= cp == 0xAD;
  }
  EXPECT_TRUE(wide && hook);
  EXPECT_FALSE(softHyphen);
  EXPECT_LE(count, baked_font::MAX_GLYPHS);
}

TEST(BakedFont, KeepsShapesMetricsAndKerning) {
  const SourceFont source;
  Block block;
  bake(block, source);
  baked_font::Face faces[baked_font::MAX_FACES];
  ASSERT_EQ(baked_font::parse(block.data(), block.bytes, "Test Font", faces), 2u);

  const EpdFont regular(&faces[0].data);
  const EpdGlyph* a = regular.findGlyph('a');
  ASSERT_NE(a, nullptr);
  EXPECT_EQ(a->width, 3);
  EXPECT_EQ(a->advanceX, 64);
  // Light gray is dropped, dark gray and black are ink.
  EXPECT_EQ(pixel(faces[0].data, *a, 0, 0), 1);
  EXPECT_EQ(pixel(faces[0].data, *a, 1, 0), 0);
  EXPECT_EQ(pixel(faces[0].data, *a, 2, 0), 1);
  EXPECT_EQ(pixel(faces[0].data, *a, 0, 1), 0);
  EXPECT_EQ(pixel(faces[0].data, *a, 1, 1), 1);
  EXPECT_EQ(regular.findGlyph('1'), nullptr);
  EXPECT_FALSE(regular.hasCodepoint(0x1EC7));
  EXPECT_EQ(regular.getKerning('A', 'V'), -12);
  EXPECT_EQ(regular.getKerning('V', 'A'), 0);

  // The family had no bold face: strokes one pixel wider, and a pixel more to the next letter.
  EXPECT_TRUE(faces[1].bold);
  const EpdFont bold(&faces[1].data);
  const EpdGlyph* wide = bold.findGlyph('a');
  ASSERT_NE(wide, nullptr);
  EXPECT_EQ(wide->width, 4);
  EXPECT_EQ(wide->advanceX, 80);
  EXPECT_EQ(pixel(faces[1].data, *wide, 1, 0), 1);
  EXPECT_EQ(pixel(faces[1].data, *wide, 3, 0), 1);
  EXPECT_EQ(pixel(faces[1].data, *wide, 0, 1), 0);
  EXPECT_EQ(pixel(faces[1].data, *wide, 2, 1), 1);
}

TEST(BakedFont, RefusesDamageAndOtherFamilies) {
  const SourceFont source;
  Block block;
  bake(block, source);
  baked_font::Face faces[baked_font::MAX_FACES];
  EXPECT_EQ(baked_font::parse(block.data(), block.bytes, "Other", faces), 0u);
  EXPECT_EQ(baked_font::parse(block.data(), block.bytes - 4, "Test Font", faces), 0u);
  EXPECT_EQ(baked_font::parse(block.data(), 10, "Test Font", faces), 0u);
  for (size_t at = 0; at < block.bytes; at += 7) {
    if (at >= offsetof(baked_font::Header, reserved) && at < offsetof(baked_font::Header, family)) continue;
    if (at >= offsetof(baked_font::Header, family) + 10 && at < sizeof(baked_font::Header) - 1) continue;
    block.data()[at] ^= 0x41;
    EXPECT_EQ(baked_font::parse(block.data(), block.bytes, "Test Font", faces), 0u) << at;
    block.data()[at] ^= 0x41;
  }
  EXPECT_EQ(baked_font::parse(block.data(), block.bytes, "Test Font", faces), 2u);
}

TEST(BakedFont, FailsWithoutRoomOrLetters) {
  const SourceFont source;
  std::vector<uint32_t> small(3000);
  baked_font::Writer cramped(reinterpret_cast<uint8_t*>(small.data()), small.size() * 4, "Test Font");
  while (cramped.addFace(source.font, 12, false, false, bitmapOf, nullptr)) {
  }
  EXPECT_EQ(cramped.finish(), 0u);

  SourceFont capitals;
  capitals.data.intervalCount = 1;
  Block block;
  baked_font::Writer writer(block.data(), baked_font::MAX_BYTES, "Test Font");
  EXPECT_FALSE(writer.addFace(capitals.font, 12, false, false, bitmapOf, nullptr));
  EXPECT_EQ(writer.finish(), 0u);
}

TEST(BakedFont, PicksTheLargestSizeThatFits) {
  const uint8_t full[] = {8, 10, 12, 14, 16, 18};
  EXPECT_EQ(baked_font::sourceSize(full, 6, 14), 14);
  const uint8_t three[] = {8, 10, 12};
  EXPECT_EQ(baked_font::sourceSize(three, 3, 14), 12);
  EXPECT_EQ(baked_font::sourceSize(three, 3, 16), 12);
  const uint8_t large[] = {16, 18};
  EXPECT_EQ(baked_font::sourceSize(large, 2, 12), 0);
  const uint8_t tiny[] = {8};
  EXPECT_EQ(baked_font::sourceSize(tiny, 1, 16), 0);
}

TEST(UiFontFamily, ChosenFontFirstThenTheBuiltIn) {
  const SourceFont chosen(64);
  SourceFont builtIn(96);
  EpdUnicodeInterval all[] = {{'0', '9', 0}, {'A', 'Z', 0}, {'a', 'z', 26}};
  const EpdLigaturePair ligature[] = {{(uint32_t{'f'} << 16) | 'i', 'z'}};
  builtIn.data.intervals = all;
  builtIn.data.intervalCount = 3;
  builtIn.data.ligaturePairs = ligature;
  builtIn.data.ligaturePairCount = 1;
  const EpdFontFamily plain(&builtIn.font);
  const EpdFontFamily family = plain.withUiFonts(&chosen.font);

  EXPECT_EQ(family.getGlyph('a')->advanceX, 64);
  EXPECT_EQ(family.getGlyph('a', EpdFontFamily::BOLD)->advanceX, 64);
  EXPECT_EQ(family.getGlyph('5')->advanceX, 96);
  EXPECT_TRUE(family.hasCodepoint('5'));
  EXPECT_EQ(family.getData(), &builtIn.data);  // line height unchanged
  EXPECT_EQ(family.getKerning('A', 'V'), -12);
  EXPECT_EQ(family.getKerning('5', 'V'), 0);
  const char* text = "i";
  EXPECT_EQ(plain.applyLigatures('f', text), uint32_t{'z'});
  text = "i";
  EXPECT_EQ(family.applyLigatures('f', text), uint32_t{'f'});
  EXPECT_EQ(family.withUiFonts(nullptr).getGlyph('a')->advanceX, 96);
}
