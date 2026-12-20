#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "lib/EpdFont/EpdFont.h"
#include "lib/EpdFont/EpdFontFamily.h"
#include "lib/EpdFont/LanguageFontFormat.h"

// The language packs' script fonts (PLAN 200): scripts/build_language_fonts.py writes them, the reader maps them
// (src/LanguageFontStore.cpp) and reads them through LanguageFontFormat.h as EpdFontData.

namespace {

std::vector<uint8_t> readAsset(const std::string& name) {
  std::ifstream stream(std::string(LANGUAGE_FONT_ASSETS) + "/" + name, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream), {}};
}

struct Loaded {
  std::vector<uint8_t> bytes;
  language_font::Header header;
  language_font::Face faces[language_font::MAX_FACES];
  bool ok = false;
};

Loaded load(const std::string& name) {
  Loaded l;
  l.bytes = readAsset(name);
  l.ok = !l.bytes.empty() && language_font::parseHeader(l.bytes.data(), l.bytes.size(), l.header) &&
         language_font::parseFaces(l.bytes.data(), l.bytes.size(), l.header, l.faces);
  return l;
}

const language_font::Face* face(const Loaded& l, uint8_t points, bool bold) {
  for (uint16_t i = 0; i < l.header.faceCount; ++i)
    if (l.faces[i].pointSize == points && l.faces[i].bold == bold) return &l.faces[i];
  return nullptr;
}

}  // namespace

TEST(LanguageFont, EveryShippedFontParsesAndMatchesItsCrc) {
  for (const char* script : {"cyrillic", "hebrew", "arabic"}) {
    for (const char* set : {"2bit", "1bit"}) {
      const std::string name = std::string(script) + "-" + set + ".cplf";
      const auto l = load(name);
      ASSERT_TRUE(l.ok) << name;
      EXPECT_STREQ(l.header.script, script);
      EXPECT_EQ(l.header.bits, set[0] == '2' ? 2 : 1);
      EXPECT_EQ(l.header.fileSize, l.bytes.size());
      EXPECT_EQ(language_font::fileCrc(l.bytes.data(), l.bytes.size()), l.header.crc) << name;
      // Fits the region LanguageFontStore copies it into.
      EXPECT_LE(l.bytes.size(), 384u * 1024u) << name;
    }
  }
}

TEST(LanguageFont, CarriesTheSizesEachDeviceAttaches) {
  const auto twoBit = load("cyrillic-2bit.cplf");
  ASSERT_TRUE(twoBit.ok);
  EXPECT_NE(face(twoBit, 8, false), nullptr);
  for (uint8_t points : {10, 12, 14, 16}) {
    EXPECT_NE(face(twoBit, points, false), nullptr) << int(points);
    EXPECT_NE(face(twoBit, points, true), nullptr) << int(points);
  }
  const auto oneBit = load("arabic-1bit.cplf");
  ASSERT_TRUE(oneBit.ok);
  for (uint8_t points : {10, 12, 14, 16}) EXPECT_NE(face(oneBit, points, false), nullptr) << int(points);
  EXPECT_NE(face(oneBit, 18, true), nullptr);
}

TEST(LanguageFont, DrawsItsLettersAsEpdFontData) {
  const auto l = load("cyrillic-2bit.cplf");
  ASSERT_TRUE(l.ok);
  const auto* f = face(l, 12, false);
  ASSERT_NE(f, nullptr);
  const EpdFontData data = language_font::fontData(l.bytes.data(), *f, true);
  const EpdFont font(&data);
  const EpdGlyph* zhe = font.findGlyph(0x0416);  // Ж
  ASSERT_NE(zhe, nullptr);
  EXPECT_GT(zhe->width, 0);
  EXPECT_GT(zhe->dataLength, 0);
  EXPECT_EQ(font.findGlyph('A'), nullptr);  // Latin stays in the built-in faces
}

TEST(LanguageFont, RefusesDamagedFiles) {
  auto l = load("hebrew-2bit.cplf");
  ASSERT_TRUE(l.ok);
  // A glyph pointing past the bitmap.
  auto glyphs = l.bytes;
  const auto& f = l.faces[0];
  auto* glyph = reinterpret_cast<EpdGlyph*>(glyphs.data() + f.glyphsOffset);
  glyph->dataOffset = f.bitmapSize;
  glyph->dataLength = 1;
  language_font::Header h;
  language_font::Face faces[language_font::MAX_FACES];
  ASSERT_TRUE(language_font::parseHeader(glyphs.data(), glyphs.size(), h));
  EXPECT_FALSE(language_font::parseFaces(glyphs.data(), glyphs.size(), h, faces));
  EXPECT_NE(language_font::fileCrc(glyphs.data(), glyphs.size()), h.crc);
  // A truncated copy.
  EXPECT_FALSE(language_font::parseFaces(l.bytes.data(), l.bytes.size() - 4, l.header, faces));
  // Another magic.
  auto magic = l.bytes;
  magic[0] = 'X';
  EXPECT_FALSE(language_font::parseHeader(magic.data(), magic.size(), h));
}

TEST(LanguageFont, FamilyFallsBackToTheLanguageFaceBeforeTheFilenameFace) {
  const auto cyr = load("cyrillic-2bit.cplf");
  const auto heb = load("hebrew-2bit.cplf");
  ASSERT_TRUE(cyr.ok && heb.ok);
  const EpdFontData primaryData = language_font::fontData(heb.bytes.data(), *face(heb, 12, false), true);
  const EpdFontData regularData = language_font::fontData(cyr.bytes.data(), *face(cyr, 12, false), true);
  const EpdFontData boldData = language_font::fontData(cyr.bytes.data(), *face(cyr, 12, true), true);
  const EpdFont primary(&primaryData), regular(&regularData), bold(&boldData);

  const EpdFontFamily plain(&primary);
  EXPECT_EQ(plain.findGlyphData(0x0416).glyph, nullptr);
  EXPECT_FALSE(plain.hasCodepoint(0x0416));

  const EpdFontFamily withLanguage = plain.withLanguageFonts(&regular, &bold);
  EXPECT_TRUE(withLanguage.hasLanguageFonts());
  EXPECT_EQ(withLanguage.findGlyphData(0x0416).fontData, &regularData);
  EXPECT_EQ(withLanguage.findGlyphData(0x0416, EpdFontFamily::BOLD).fontData, &boldData);
  EXPECT_TRUE(withLanguage.hasCodepoint(0x0416));
  // The family's own glyphs still win.
  EXPECT_EQ(withLanguage.findGlyphData(0x05D0).fontData, &primaryData);
  // The filename fallback comes after the language face.
  const EpdFontFamily both = withLanguage.withFallbackFonts(&bold);
  EXPECT_EQ(both.findGlyphData(0x0416).fontData, &regularData);
}
