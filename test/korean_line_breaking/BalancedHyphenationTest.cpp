#include <Epub/ParsedText.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <vector>

// The stub renderer draws every glyph 8 px wide and a space 4 px.
namespace {
constexpr size_t LINE_BY_LINE = 100000;  // a line limit keeps the lines filled one by one
constexpr int GLYPH = 8;

using Lines = std::vector<std::shared_ptr<TextBlock>>;

BlockStyle justified(const int indent = 0) {
  BlockStyle style;
  style.alignment = CssTextAlign::Justify;
  style.textIndentDefined = true;
  style.textIndent = static_cast<int16_t>(indent);
  return style;
}

Lines layOut(ParsedText& text, const uint16_t width, const size_t limit = SIZE_MAX) {
  GfxRenderer renderer;
  Lines lines;
  EXPECT_TRUE(text.layoutAndExtractLines(
      renderer, 0, width, [&](std::shared_ptr<TextBlock> line, uint32_t, uint32_t) { lines.push_back(line); }, true,
      limit));
  return lines;
}

Lines layOut(const std::vector<std::string>& words, const uint16_t width, const size_t limit = SIZE_MAX) {
  ParsedText text(false, false, true, false, false, 0, justified());
  uint32_t offset = 0;
  for (const auto& word : words) {
    text.addWord(word, EpdFontFamily::REGULAR, false, false, false, 0, offset, offset);
    offset += word.size() + 1;
  }
  return layOut(text, width, limit);
}

std::vector<std::string> written(const Lines& lines) {
  std::vector<std::string> result;
  for (const auto& line : lines) {
    std::string row;
    for (uint16_t i = 0; i < line->wordCount(); ++i) row += (i ? " " : "") + std::string(line->wordText(i));
    result.push_back(row);
  }
  return result;
}

size_t hyphens(const Lines& lines) {
  size_t count = 0;
  for (const auto& line : lines) count += line->wordEndsWithInsertedHyphen(line->wordCount() - 1);
  return count;
}

// Squares of the space added to each gap, the last line left out.
double unevenness(const Lines& lines) {
  double sum = 0;
  for (size_t i = 0; i + 1 < lines.size(); ++i) {
    const auto& line = *lines[i];
    if (line.wordCount() < 2) continue;
    const double gap = line.wordXpos(1) - line.wordXpos(0) - GfxRenderer::characters(line.wordText(0)) * GLYPH - 4;
    sum += gap * gap;
  }
  return sum;
}

const std::vector<std::string> PROSE = {
    "It",        "was",           "a",         "remarkable",    "afternoon",  "and",           "everybody",
    "in",        "the",           "neighbourhood", "had",       "come",       "to",            "consider",
    "the",       "extraordinary", "invention", "of",            "an",         "impoverished",  "but",
    "most",      "admirably",     "determined", "gentleman",    "whose",      "understanding", "of",
    "machinery", "exceeded",      "that",      "of",            "any",        "professional",  "engineer",
    "between",   "the",           "river",     "and",           "the",        "mountains",     "."};

uint64_t hashOf(uint64_t hash, const void* data, const size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 1099511628211ULL;
  return hash;
}

const char* const VOCABULARY[] = {
    "a", "of", "the", "question", "understanding", "(notwithstanding)", "machinery", "neither", "well-known", "it's",
    "extra\xC2\xADordi\xC2\xADnary", "\xE2\x80\x9Cperhaps,", "incomprehensibility", "1984",
    "Verd\xC3\xA4" "chtigung", "x", "and", "undertaking.", "father-in-law", "responsibilities;"};

struct Options {
  bool hyphenate, focus, guide, justify, rtl;
  int indent;
  uint8_t wordSpacing;
};

// The same words on every platform for a seed: mt19937's raw numbers only.
void fill(ParsedText& text, std::mt19937& random, const size_t count) {
  uint32_t offset = 0;
  for (size_t i = 0; i < count; ++i) {
    if (random() % 60 == 0) {
      text.addInlineImage(static_cast<uint16_t>(i), 30, 20, false, offset, offset);
      continue;
    }
    const std::string word = VOCABULARY[random() % std::size(VOCABULARY)];
    const bool attached = i > 0 && random() % 12 == 0;
    text.addWord(word, random() % 9 == 0 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR, false, attached, false, 0,
                 offset, offset, random() % 40 == 0 ? 6 : 0);
    offset += GfxRenderer::characters(word.c_str()) + (attached ? 0 : 1);
  }
}

ParsedText makeText(const Options& o) {
  BlockStyle style = justified(o.indent);
  if (!o.justify) style.alignment = CssTextAlign::Left;
  style.isRtl = o.rtl;
  style.directionDefined = o.rtl;
  return ParsedText(false, false, o.hyphenate, o.focus, o.guide, o.wordSpacing, style, true);
}

Options optionsFor(const uint32_t seed) {
  return {true, seed % 5 == 1, seed % 5 == 2, seed % 4 != 3, seed % 11 == 10, seed % 3 == 0 ? 24 : 0,
          static_cast<uint8_t>(seed % 7 == 6 ? 6 : 0)};
}
}  // namespace

TEST(BalancedHyphenation, EvensOutTheGapsOfAParagraph) {
  Hyphenator::setPreferredLanguage("en");
  double before = 0, after = 0;
  size_t hyphensBefore = 0, hyphensAfter = 0, linesBefore = 0, linesAfter = 0;
  for (uint16_t width = 200; width <= 480; width += 4) {
    const auto filled = layOut(PROSE, width, LINE_BY_LINE);
    const auto balanced = layOut(PROSE, width);
    before += unevenness(filled);
    after += unevenness(balanced);
    hyphensBefore += hyphens(filled);
    hyphensAfter += hyphens(balanced);
    linesBefore += filled.size();
    linesAfter += balanced.size();
  }
  EXPECT_LT(after, before * 0.9);
  EXPECT_LE(hyphensAfter, hyphensBefore);
  EXPECT_LE(linesAfter, linesBefore + linesBefore / 50);
}

TEST(BalancedHyphenation, FewerLastLinesHoldOnlyTheRestOfAWord) {
  Hyphenator::setPreferredLanguage("en");
  size_t before = 0, after = 0;
  const auto loneRest = [](const Lines& lines) {
    if (lines.size() < 2 || lines.back()->wordCount() > 1) return 0;
    const auto& line = *lines[lines.size() - 2];
    return line.wordEndsWithInsertedHyphen(line.wordCount() - 1) ? 1 : 0;
  };
  for (uint16_t width = 120; width <= 480; width += 2) {
    for (size_t count = 6; count <= 30; ++count) {
      const std::vector<std::string> words(PROSE.begin(), PROSE.begin() + count);
      before += loneRest(layOut(words, width, LINE_BY_LINE));
      after += loneRest(layOut(words, width));
    }
  }
  EXPECT_LT(after, before);
}

TEST(BalancedHyphenation, AShortWordGoesDownToFillTheNextLine) {
  Hyphenator::setPreferredLanguage("en");
  const std::vector<std::string> words = {"consider", "the", "extraordinary", "invention", "of",        "an",
                                          "impoverished", "but", "most", "admirably", "determined"};
  // "of" fits the first line exactly and leaves 10 px more in each gap of the second; below it both share the room.
  EXPECT_EQ(written(layOut(words, 296, LINE_BY_LINE)),
            (std::vector<std::string>{"consider the extraordinary invention of", "an impoverished but most admirably",
                                      "determined"}));
  EXPECT_EQ(written(layOut(words, 296)),
            (std::vector<std::string>{"consider the extraordinary invention", "of an impoverished but most admirably",
                                      "determined"}));
}

TEST(BalancedHyphenation, AFittingParagraphIsOneLine) {
  Hyphenator::setPreferredLanguage("en");
  EXPECT_EQ(written(layOut({"understanding", "machinery"}, 400)), (std::vector<std::string>{"understanding machinery"}));
  EXPECT_EQ(written(layOut({"understanding"}, 400)), (std::vector<std::string>{"understanding"}));
}

TEST(BalancedHyphenation, AWordWiderThanTheLineIsDivided) {
  Hyphenator::setPreferredLanguage("en");
  for (const uint16_t width : {64, 96, 128}) {
    const auto lines = layOut({"a", "incomprehensibility", "of", "understanding"}, width);
    std::string all;
    for (const auto& line : lines) {
      for (uint16_t i = 0; i < line->wordCount(); ++i) {
        std::string word = line->wordText(i);
        EXPECT_LE(line->wordXpos(i) + GfxRenderer::characters(word.c_str()) * GLYPH, width);
        if (line->wordEndsWithInsertedHyphen(i)) word.pop_back();
        all += word;
      }
    }
    EXPECT_EQ(all, "aincomprehensibilityofunderstanding");
  }
}

TEST(BalancedHyphenation, KeepsEveryCharacterItsPlaceAndTheMargins) {
  Hyphenator::setPreferredLanguage("en");
  size_t divided = 0;
  for (uint32_t seed = 0; seed < 600; ++seed) {
    SCOPED_TRACE(seed);
    const Options options = optionsFor(seed);
    std::mt19937 random(seed);
    ParsedText text = makeText(options);
    fill(text, random, 1 + random() % 120);
    const uint16_t width = static_cast<uint16_t>(170 + random() % 400);
    std::mt19937 again(seed);
    ParsedText reference = makeText(options);
    fill(reference, again, 1 + again() % 120);

    struct Piece {
      std::string text;
      uint32_t start, end;
      bool operator==(const Piece&) const = default;
    };
    // The words put together again: what the source ranges, highlights and read-aloud go by.
    const auto collect = [&](ParsedText& from, const size_t limit, const bool check) {
      GfxRenderer renderer;
      std::vector<Piece> pieces;
      bool joins = false;
      const size_t added = from.addedWords();
      uint32_t lastVisible = 0;
      EXPECT_TRUE(from.layoutAndExtractLines(
          renderer, 0, width,
          [&](std::shared_ptr<TextBlock> line, const uint32_t visible, const uint32_t reference) {
            EXPECT_EQ(visible, reference);
            EXPECT_GE(visible, lastVisible);
            lastVisible = visible;
            for (uint16_t i = 0; i < line->wordCount(); ++i) {
              std::string word = line->wordText(i);
              const auto source = line->wordSourceRange(i);
              if (check) {
                EXPECT_LE(line->wordXpos(i) + GfxRenderer::characters(word.c_str()) * GLYPH, width);
                EXPECT_GE(line->wordXpos(i), 0);
              }
              const bool hyphen = line->wordEndsWithInsertedHyphen(i);
              if (hyphen) {
                EXPECT_EQ(i + 1, line->wordCount());
                word.pop_back();
                divided += check;
              }
              if (joins && i == 0 && !pieces.empty()) {
                EXPECT_EQ(pieces.back().end, source.start);
                pieces.back().text += word;
                pieces.back().end = source.end;
              } else {
                pieces.push_back({word, source.start, source.end});
              }
              joins = hyphen;
            }
          },
          true, limit));
      EXPECT_TRUE(from.isEmpty());
      EXPECT_EQ(from.addedWordsLaidOut(), added);
      return pieces;
    };
    if (options.rtl) continue;  // drawn in another order than written: see ReordersRightToLeftLines
    EXPECT_EQ(collect(text, SIZE_MAX, true), collect(reference, LINE_BY_LINE, false));
  }
  EXPECT_GT(divided, 100U);
}

TEST(BalancedHyphenation, ReordersRightToLeftLines) {
  Hyphenator::setPreferredLanguage("he");
  BlockStyle style = justified();
  style.isRtl = style.directionDefined = true;
  ParsedText text(false, false, true, false, false, 0, style);
  for (int i = 0; i < 40; ++i)
    text.addWord(i % 5 == 4 ? "123" : "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", EpdFontFamily::REGULAR);
  size_t words = 0;
  for (const auto& line : layOut(text, 200)) {
    words += line->wordCount();
    for (uint16_t i = 0; i < line->wordCount(); ++i) {
      EXPECT_GE(line->wordXpos(i), 0);
      EXPECT_LE(line->wordXpos(i) + GfxRenderer::characters(line->wordText(i)) * GLYPH, 200);
    }
  }
  EXPECT_EQ(words, 40U);
}

TEST(BalancedHyphenation, ALongRunIsFilledLineByLine) {
  Hyphenator::setPreferredLanguage("en");
  std::vector<std::string> words;
  while (words.size() <= 512) words.insert(words.end(), PROSE.begin(), PROSE.end());
  EXPECT_EQ(written(layOut(words, 300)), written(layOut(words, 300, LINE_BY_LINE)));
}

TEST(BalancedHyphenation, APartFlushedEarlyGoesOnWithTheRestOfAWord) {
  Hyphenator::setPreferredLanguage("en");
  for (uint16_t width = 150; width < 400; width += 10) {
    GfxRenderer renderer;
    ParsedText text(false, false, true, false, false, 0, justified(20));
    std::string all, expected;
    bool joins = false;
    const auto take = [&](std::shared_ptr<TextBlock> line, uint32_t, uint32_t) {
      for (uint16_t i = 0; i < line->wordCount(); ++i) {
        std::string word = line->wordText(i);
        if (!joins && !all.empty()) all += ' ';
        joins = line->wordEndsWithInsertedHyphen(i);
        if (joins) word.pop_back();
        all += word;
      }
    };
    for (int round = 0; round < 6; ++round) {
      for (const auto& word : PROSE) {
        text.addWord(word, EpdFontFamily::REGULAR);
        expected += (expected.empty() ? "" : " ") + word;
      }
      ASSERT_TRUE(text.layoutAndExtractLines(renderer, 0, width, take, false));
      EXPECT_FALSE(text.isEmpty());
    }
    ASSERT_TRUE(text.layoutAndExtractLines(renderer, 0, width, take));
    EXPECT_EQ(all, expected);
  }
}

// Taken from the layout before PLAN 264: neither text without hyphenation nor bounded lines (beside a drop cap) moved.
TEST(BalancedHyphenation, OtherLayoutsAreUnchanged) {
  Hyphenator::setPreferredLanguage("en");
  const auto hashAll = [](const bool hyphenate, const size_t limit) {
    uint64_t hash = 1469598103934665603ULL;
    for (uint32_t seed = 0; seed < 400; ++seed) {
      Options options = optionsFor(seed);
      options.hyphenate = hyphenate;
      std::mt19937 random(seed);
      ParsedText text = makeText(options);
      fill(text, random, 1 + random() % 120);
      GfxRenderer renderer;
      EXPECT_TRUE(text.layoutAndExtractLines(
          renderer, 0, static_cast<uint16_t>(60 + random() % 500),
          [&](std::shared_ptr<TextBlock> line, const uint32_t visible, const uint32_t reference) {
            hash = hashOf(hash, &visible, sizeof(visible));
            hash = hashOf(hash, &reference, sizeof(reference));
            for (uint16_t i = 0; i < line->wordCount(); ++i) {
              const int values[] = {line->wordXpos(i),       line->wordStyle(i),      line->focusBoundary(i),
                                    line->focusRunOffset(i), line->guideDotXOffset(i), line->wordFlags(i),
                                    line->wordHasSpaceBefore(i), static_cast<int>(line->wordSourceRange(i).start),
                                    static_cast<int>(line->wordSourceRange(i).end)};
              hash = hashOf(hash, values, sizeof(values));
              hash = hashOf(hash, line->wordText(i), line->wordTextLen(i) + 1);
            }
          },
          true, limit));
    }
    return hash;
  };
  EXPECT_EQ(hashAll(false, SIZE_MAX), 6638610792059472616ULL);
  EXPECT_EQ(hashAll(true, LINE_BY_LINE), 3457748906529226013ULL);
}
