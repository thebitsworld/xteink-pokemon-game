#include <VanQuyenGame.h>
#include <gtest/gtest.h>

using namespace vanquyen;

TEST(VanQuyenGame, Crc32MatchesZlib) {
  const char* text = "123456789";
  EXPECT_EQ(crc32(0, reinterpret_cast<const uint8_t*>(text), 9), 0xCBF43926U);
}

TEST(VanQuyenGame, MinutesEarnFullRateWithoutClock) {
  State s{};
  EXPECT_EQ(creditMinutes(s, 30, Element::Moc, 0), 30U * LINH_KHI_PER_MINUTE);
  EXPECT_EQ(s.rootLinhKhi[static_cast<int>(Element::Moc)], 30U * LINH_KHI_PER_MINUTE);
  EXPECT_EQ(s.lifetimeMinutes, 30U);
  EXPECT_EQ(s.minutesToday, 0U);
}

TEST(VanQuyenGame, DailyCapSlowsLongDays) {
  State s{};
  // 2 h full, 2 h half, then a fifth.
  EXPECT_EQ(creditMinutes(s, 120, Element::Kim, 100), 120U * 22U);
  EXPECT_EQ(creditMinutes(s, 120, Element::Kim, 100), 120U * 11U);
  EXPECT_EQ(creditMinutes(s, 10, Element::Kim, 100), 44U);  // 10 * 22 / 5
  EXPECT_EQ(s.minutesToday, 250U);
  // A new day starts over at the full rate.
  EXPECT_EQ(creditMinutes(s, 10, Element::Kim, 101), 220U);
  EXPECT_EQ(s.minutesToday, 10U);
}

TEST(VanQuyenGame, CapSplitsInsideOneCredit) {
  State s{};
  creditMinutes(s, 115, Element::Thuy, 7);
  // 5 minutes at 100% + 5 at 50%.
  EXPECT_EQ(creditMinutes(s, 10, Element::Thuy, 7), 5U * 22U + 5U * 11U);
}

TEST(VanQuyenGame, SubStagesStopAtRealmEndUntilBreakthrough) {
  State s{};
  EXPECT_EQ(subStage(s), 0);
  s.linhKhi = subStageSize(0) * 3 + 5;
  EXPECT_EQ(subStage(s), 3);
  EXPECT_EQ(subStageProgress(s), 5U);
  s.linhKhi = 50000;  // past Trúc Cơ's and Kết Đan's thresholds
  EXPECT_EQ(subStage(s), 8);
  EXPECT_FALSE(canBreakthrough(s));  // no finished book yet
  s.booksFinished = 1;
  EXPECT_TRUE(breakthrough(s));
  EXPECT_EQ(s.realm, 1);
  EXPECT_EQ(subStage(s), 3);  // Trúc Cơ capped at Đại viên mãn
  EXPECT_FALSE(breakthrough(s));  // Kết Đan needs 3 books
  s.booksFinished = 3;
  EXPECT_TRUE(breakthrough(s));
  EXPECT_EQ(s.realm, 2);
  EXPECT_EQ(subStage(s), 0);
}

TEST(VanQuyenGame, LastRealmNeverBreaksThrough) {
  State s{};
  s.realm = LAST_REALM;
  s.linhKhi = 0xFFFFFFFFU;
  s.booksFinished = 999;
  EXPECT_FALSE(canBreakthrough(s));
  EXPECT_EQ(subStage(s), 0);
}

TEST(VanQuyenGame, FinishedBooksCountOnce) {
  State s{};
  EXPECT_FALSE(noteBookProgress(s, 42, 97));
  EXPECT_TRUE(noteBookProgress(s, 42, 98));
  EXPECT_FALSE(noteBookProgress(s, 42, 100));
  EXPECT_TRUE(noteBookProgress(s, 43, 100));
  EXPECT_EQ(s.booksFinished, 2);
  EXPECT_FALSE(noteBookProgress(s, 0, 100));
}

TEST(VanQuyenGame, BookHashDependsOnContentAndSize) {
  const uint8_t a[] = {1, 2, 3};
  const uint8_t b[] = {1, 2, 4};
  EXPECT_EQ(bookHash(a, 3, 100), bookHash(a, 3, 100));
  EXPECT_NE(bookHash(a, 3, 100), bookHash(b, 3, 100));
  EXPECT_NE(bookHash(a, 3, 100), bookHash(a, 3, 101));
  EXPECT_NE(bookHash(nullptr, 0, 0), 0U);
}

TEST(VanQuyenGame, NamesForRealmsAndStages) {
  char buf[32];
  subStageName(0, 2, buf, sizeof(buf));
  EXPECT_STREQ(buf, "Tầng 3");
  subStageName(1, 3, buf, sizeof(buf));
  EXPECT_STREQ(buf, "Đại viên mãn");
  EXPECT_STREQ(realmName(0), "Luyện Khí");
  EXPECT_STREQ(realmName(200), "Phi Thăng");
  EXPECT_STREQ(elementName(Element::Tho), "Thổ");
}

TEST(VanQuyenGame, SaveRoundTripsAndRejectsDamage) {
  State s{};
  creditMinutes(s, 77, Element::Hoa, 20000);
  noteBookProgress(s, 1234, 100);
  s.realm = 2;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);

  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.linhKhi, s.linhKhi);
  EXPECT_EQ(back.rootLinhKhi[static_cast<int>(Element::Hoa)], s.linhKhi);
  EXPECT_EQ(back.finishedBooks[0], 1234U);
  EXPECT_EQ(back.dayIndex, 20000U);
  EXPECT_EQ(back.realm, 2);
  EXPECT_EQ(back.booksFinished, 1);

  bytes[10] ^= 0x01;
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes) - 1, back));
}
