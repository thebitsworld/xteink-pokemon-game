#include <gtest/gtest.h>

#include "ReadingSpeed.h"

TEST(ReadingSpeed, NeedsThreePagesAndSixtyWords) {
  ReadingSpeed speed;
  EXPECT_EQ(speed.wordsPerMinute(), 0u);
  speed.record(200, 60);
  speed.record(200, 60);
  EXPECT_EQ(speed.wordsPerMinute(), 0u);
  speed.record(200, 60);
  EXPECT_EQ(speed.wordsPerMinute(), 200u);

  ReadingSpeed little;
  for (int i = 0; i < 3; ++i) little.record(15, 10);
  EXPECT_EQ(little.wordsPerMinute(), 0u);
}

TEST(ReadingSpeed, SkipsHeadingsAndPagesWithoutTime) {
  ReadingSpeed speed;
  speed.record(14, 60);
  speed.record(200, 0);
  EXPECT_EQ(speed.pages, 0);
  EXPECT_EQ(speed.words, 0u);
}

TEST(ReadingSpeed, SkipsPagesLeafedThrough) {
  ReadingSpeed speed;
  speed.record(250, 3);
  EXPECT_EQ(speed.pages, 0);
  speed.record(250, 10);  // 1500 a minute
  EXPECT_EQ(speed.pages, 1);
}

TEST(ReadingSpeed, WeighsPagesByTheirTime) {
  ReadingSpeed speed;
  speed.record(100, 60);
  speed.record(300, 60);
  speed.record(200, 120);
  EXPECT_EQ(speed.wordsPerMinute(), 150u);
}

TEST(ReadingSpeed, AddsWithoutOverflow) {
  ReadingSpeed speed{UINT32_MAX - 10, 100, UINT16_MAX};
  speed.add({11, 1, 1});
  EXPECT_EQ(speed.words, UINT32_MAX - 10);
  EXPECT_EQ(speed.seconds, 100u);
  speed.add({10, 1, 1});
  EXPECT_EQ(speed.words, UINT32_MAX);
  EXPECT_EQ(speed.pages, UINT16_MAX);
  EXPECT_GT(speed.wordsPerMinute(), 0u);
}

TEST(ReadingSpeed, CountsWordsNotPieces) {
  ReadingSpeedWordCounter counter;
  counter.beginLine();
  counter.addPiece(false, true, false);  // a word
  counter.addPiece(false, true, false);  // its second half in italics
  counter.addPiece(true, false, false);  // a dash
  counter.addPiece(true, true, true);    // cut at the end of the line
  counter.beginLine();
  counter.addPiece(false, true, false);  // the rest of it
  counter.addPiece(true, true, false);
  counter.beginLine();
  counter.addPiece(false, true, false);  // a new line starts a new word
  EXPECT_EQ(counter.words(), 4u);
}

TEST(ReadingSpeed, KnowsScriptsWithoutSpaces) {
  EXPECT_TRUE(readingSpeedUnspacedScript(0x4E00));
  EXPECT_TRUE(readingSpeedUnspacedScript(0x3042));
  EXPECT_TRUE(readingSpeedUnspacedScript(0x0E01));
  EXPECT_FALSE(readingSpeedUnspacedScript('a'));
  EXPECT_FALSE(readingSpeedUnspacedScript(0x1EA1));  // Vietnamese
  EXPECT_FALSE(readingSpeedUnspacedScript(0xAC00));  // Korean puts spaces between words
  EXPECT_FALSE(readingSpeedUnspacedScript(0x201C));
}

TEST(ReadingSpeed, FileRoundTripAndDamage) {
  const ReadingSpeed saved{0x01020304, 0x0A0B0C0D, 0x1122};
  uint8_t data[reading_speed_file::SIZE] = {};
  reading_speed_file::encode(saved, data);
  ReadingSpeed loaded;
  ASSERT_TRUE(reading_speed_file::decode(data, loaded));
  EXPECT_EQ(loaded.words, saved.words);
  EXPECT_EQ(loaded.seconds, saved.seconds);
  EXPECT_EQ(loaded.pages, saved.pages);
  data[3] ^= 1;
  EXPECT_FALSE(reading_speed_file::decode(data, loaded));
  const uint8_t empty[reading_speed_file::SIZE] = {};
  EXPECT_FALSE(reading_speed_file::decode(empty, loaded));
}
