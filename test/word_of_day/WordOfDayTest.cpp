#include <gtest/gtest.h>

#include "WordOfDay/WordOfDay.h"

using namespace word_of_day;

TEST(WordOfDay, DayNumber) {
  EXPECT_EQ(dayNumber(1970, 1, 1), 0u);
  EXPECT_EQ(dayNumber(1970, 1, 2), 1u);
  EXPECT_EQ(dayNumber(2000, 3, 1), 11017u);
  EXPECT_EQ(dayNumber(2026, 12, 6), 20793u);
  EXPECT_EQ(dayNumber(2024, 2, 29) + 1, dayNumber(2024, 3, 1));
  EXPECT_EQ(dayNumber(1969, 12, 31), 0u);
  EXPECT_EQ(dayNumber(2026, 13, 1), 0u);
}

TEST(WordOfDay, PickIndexStaysInRangeAndMoves) {
  EXPECT_EQ(pickIndex(100, 0), -1);
  EXPECT_EQ(pickIndex(100, 1), 0);
  int changes = 0;
  int last = pickIndex(20000, 7);
  for (uint32_t d = 20001; d < 20031; ++d) {
    const int i = pickIndex(d, 7);
    ASSERT_GE(i, 0);
    ASSERT_LT(i, 7);
    if (i != last) ++changes;
    last = i;
  }
  EXPECT_GE(changes, 20);  // most days show another word
  EXPECT_EQ(pickIndex(20793, 7), pickIndex(20793, 7));
}

TEST(WordOfDay, UniqueWords) {
  const auto out = uniqueWords({"Serendipity", "", "ephemeral", "serendipity", "Ephemeral", "ngh\xC4\xA9"});
  ASSERT_EQ(out.size(), 3u);
  EXPECT_EQ(out[0], "Serendipity");
  EXPECT_EQ(out[1], "ephemeral");
  EXPECT_EQ(out[2], "ngh\xC4\xA9");
}

TEST(WordOfDay, ShortDefinitionStripsHtmlAndHeadword) {
  EXPECT_EQ(shortDefinition("<b>ephemeral</b><br>lasting for a very short time &amp; then gone", "ephemeral", 200),
            "lasting for a very short time & then gone");
  EXPECT_EQ(shortDefinition("Serendipity: luck\n\n  in   finding", "serendipity", 200), "luck in finding");
  EXPECT_EQ(shortDefinition("   ", "x", 50), "");
  EXPECT_EQ(shortDefinition("plain", "", 50), "plain");
}

TEST(WordOfDay, ShortDefinitionCutsAtWordAndUtf8) {
  const std::string def = "one two three four five six seven eight nine ten";
  const std::string cut = shortDefinition(def, "", 20);
  EXPECT_LE(cut.size(), 20u);
  EXPECT_EQ(cut, "one two three...");
  // No spaces: cut inside, never through a multi-byte character.
  std::string vi;
  for (int i = 0; i < 20; ++i) vi += "\xE1\xBB\x87";  // U+1EC7, 3 bytes
  const std::string c = shortDefinition(vi, "", 16);
  EXPECT_LE(c.size(), 16u);
  EXPECT_EQ(c, "\xE1\xBB\x87\xE1\xBB\x87\xE1\xBB\x87\xE1\xBB\x87...");
}
