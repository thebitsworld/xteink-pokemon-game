#include <VanQuyenGame.h>
#include <gtest/gtest.h>

#include <cstring>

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
  s.linhKhi = subStageSize(s) * 3 + 5;
  EXPECT_EQ(subStage(s), 3);
  EXPECT_EQ(subStageProgress(s), 5U);
  s.linhKhi = realmInfo(2).threshold + 5;  // past Trúc Cơ's and Kết Đan's thresholds
  EXPECT_EQ(subStage(s), 8);
  EXPECT_FALSE(trialOpen(s));  // no finished book yet
  s.booksFinished = 1;
  EXPECT_TRUE(trialOpen(s));
  EXPECT_FALSE(breakthrough(s));  // the thiên kiếp trial is still ahead
  s.trialDays = trialFor(1).days;
  EXPECT_TRUE(breakthrough(s));
  EXPECT_EQ(s.realm, 1);
  EXPECT_EQ(s.trialDays, 0);  // each realm has its own trial
  EXPECT_EQ(subStage(s), 3);  // Trúc Cơ capped at Đại viên mãn
  s.trialDays = trialFor(2).days;
  EXPECT_FALSE(breakthrough(s));  // Kết Đan needs 2 quyển
  s.booksFinished = 2;
  EXPECT_TRUE(breakthrough(s));
  EXPECT_EQ(s.realm, 2);
  EXPECT_EQ(subStage(s), 0);
}

// --- Reading rhythm (phase 2a) ---

namespace {
constexpr uint32_t MONDAY = 20430;  // 2025-12-08 is a Monday
}

TEST(VanQuyenRhythm, WeekStartsOnMonday) {
  EXPECT_EQ(weekOf(MONDAY), weekOf(MONDAY + 6));
  EXPECT_NE(weekOf(MONDAY - 1), weekOf(MONDAY));
}

TEST(VanQuyenRhythm, ReadingDaysBuildAStreak) {
  State s{};
  CreditEvents ev{};
  creditMinutes(s, 19, Element::Kim, MONDAY, 100, &ev);
  EXPECT_FALSE(ev.readingDay);
  creditMinutes(s, 1, Element::Kim, MONDAY, 100, &ev);
  EXPECT_TRUE(ev.readingDay);
  EXPECT_EQ(s.streak, 1);
  creditMinutes(s, 30, Element::Kim, MONDAY, 100, &ev);  // same day: counted once
  EXPECT_FALSE(ev.readingDay);
  creditMinutes(s, 20, Element::Kim, MONDAY + 1);
  EXPECT_EQ(s.streak, 2);
  creditMinutes(s, 20, Element::Kim, MONDAY + 3, 100, &ev);  // missed a day, no bùa
  EXPECT_TRUE(ev.streakReset);
  EXPECT_EQ(s.streak, 1);
}

TEST(VanQuyenRhythm, BuaCoversAMissedDay) {
  State s{};
  s.bua = 1;
  creditMinutes(s, 20, Element::Kim, MONDAY);
  CreditEvents ev{};
  creditMinutes(s, 20, Element::Kim, MONDAY + 2, 100, &ev);
  EXPECT_EQ(ev.buaUsed, 1);
  EXPECT_FALSE(ev.streakReset);
  EXPECT_EQ(s.streak, 2);
  EXPECT_EQ(s.bua, 0);
  // Two missed days with one bùa: not enough, and none is spent.
  s.bua = 1;
  creditMinutes(s, 20, Element::Kim, MONDAY + 5, 100, &ev);
  EXPECT_TRUE(ev.streakReset);
  EXPECT_EQ(s.bua, 1);
}

TEST(VanQuyenRhythm, FiveReadingDaysInAWeekGiveARewardOnce) {
  State s{};
  CreditEvents ev{};
  for (uint32_t d = 0; d < 4; ++d) creditMinutes(s, 20, Element::Kim, MONDAY + d);
  EXPECT_EQ(s.bua, 0);
  const uint32_t before = s.linhKhi;
  const uint32_t gained = creditMinutes(s, 20, Element::Kim, MONDAY + 4, 100, &ev);
  EXPECT_TRUE(ev.weeklyReward);
  EXPECT_EQ(ev.bonusLinhKhi, WEEKLY_LINH_KHI);
  EXPECT_EQ(gained, 20U * 22U + WEEKLY_LINH_KHI);
  EXPECT_EQ(s.linhKhi, before + gained);
  EXPECT_EQ(s.bua, 1);
  creditMinutes(s, 20, Element::Kim, MONDAY + 5, 100, &ev);  // a sixth day: no second reward
  EXPECT_FALSE(ev.weeklyReward);
  creditMinutes(s, 20, Element::Kim, MONDAY + 7);  // next week starts over
  EXPECT_EQ(s.weekDays, 1);
}

TEST(VanQuyenRhythm, BuaAreCappedAtThree) {
  State s{};
  s.bua = MAX_BUA;
  for (uint32_t d = 0; d < 5; ++d) creditMinutes(s, 20, Element::Kim, MONDAY + d);
  EXPECT_EQ(s.bua, MAX_BUA);
}

TEST(VanQuyenRhythm, TrialNeedsItsMinutesOnConsecutiveDays) {
  State s{};
  s.realm = 2;
  s.linhKhi = realmInfo(3).threshold;
  s.booksFinished = realmInfo(3).booksNeeded;  // trial into Nguyên Anh: 30 min x 3 days
  ASSERT_EQ(trialFor(3).minutesPerDay, 30);
  ASSERT_EQ(trialFor(3).days, 3);
  CreditEvents ev{};
  creditMinutes(s, 29, Element::Kim, MONDAY, 100, &ev);
  EXPECT_FALSE(ev.trialDay);  // short of the trial's 30 minutes
  creditMinutes(s, 1, Element::Kim, MONDAY, 100, &ev);
  EXPECT_TRUE(ev.trialDay);
  creditMinutes(s, 30, Element::Kim, MONDAY + 1);
  EXPECT_EQ(s.trialDays, 2);
  EXPECT_FALSE(canBreakthrough(s));
  creditMinutes(s, 30, Element::Kim, MONDAY + 3, 100, &ev);  // missed a day
  EXPECT_TRUE(ev.trialReset);
  EXPECT_EQ(s.trialDays, 1);
  creditMinutes(s, 30, Element::Kim, MONDAY + 4);
  creditMinutes(s, 30, Element::Kim, MONDAY + 5);
  EXPECT_TRUE(canBreakthrough(s));
}

TEST(VanQuyenRhythm, TrialStartsTheDayItOpens) {
  State s{};
  s.linhKhi = realmInfo(1).threshold - 22 * 10;  // ten more minutes open the trial
  s.booksFinished = 1;
  creditMinutes(s, 15, Element::Kim, MONDAY);
  EXPECT_EQ(s.trialDays, 0);
  CreditEvents ev{};
  creditMinutes(s, 5, Element::Kim, MONDAY, 100, &ev);  // 20 today, trial open since minute 10
  EXPECT_TRUE(ev.trialDay);
  EXPECT_EQ(s.trialDays, 1);
}

TEST(VanQuyenRhythm, OneBuaCoversTheStreakAndTheTrialTogether) {
  State s{};
  s.linhKhi = realmInfo(1).threshold;
  s.booksFinished = 1;
  s.bua = 1;
  creditMinutes(s, 30, Element::Kim, MONDAY);
  CreditEvents ev{};
  creditMinutes(s, 30, Element::Kim, MONDAY + 2, 100, &ev);
  EXPECT_EQ(ev.buaUsed, 1);
  EXPECT_FALSE(ev.trialReset);
  EXPECT_EQ(s.trialDays, 2);
  EXPECT_EQ(s.streak, 2);
}

TEST(VanQuyenRhythm, NoClockNoRhythm) {
  State s{};
  creditMinutes(s, 60, Element::Kim, 0);
  EXPECT_EQ(s.streak, 0);
  EXPECT_EQ(s.weekDays, 0);
}

TEST(VanQuyenRhythm, LunarBonusScalesMinutes) {
  State s{};
  EXPECT_EQ(creditMinutes(s, 10, Element::Kim, 0, LUNAR_BONUS_PERCENT), 330U);
}

TEST(VanQuyenRhythm, CongPhapRisesOneTangPerCall) {
  State s{};
  s.realm = 1;                            // the reward is flat: the same in every realm
  EXPECT_EQ(noteCongPhap(s, 77, 5), 0U);  // under a ninth: tầng 0
  EXPECT_EQ(congPhapTang(s, 77), 0);
  EXPECT_EQ(noteCongPhap(s, 77, 50), TANG_LINH_KHI);  // aims at tầng 4, rises one
  EXPECT_EQ(congPhapTang(s, 77), 1);
  for (int i = 0; i < 10; ++i) noteCongPhap(s, 77, 50);
  EXPECT_EQ(congPhapTang(s, 77), 4);
  for (int i = 0; i < 10; ++i) noteCongPhap(s, 77, 100);
  EXPECT_EQ(congPhapTang(s, 77), CONG_PHAP_TANG);
  EXPECT_EQ(s.linhKhi, TANG_LINH_KHI * CONG_PHAP_TANG);
}

TEST(VanQuyenRhythm, CongPhapKeepsTheEightLatestBooks) {
  State s{};
  for (uint32_t book = 1; book <= CONG_PHAP_SLOTS + 1; ++book) noteCongPhap(s, book, 20);
  EXPECT_EQ(congPhapTang(s, 1), 0);  // the oldest was replaced
  EXPECT_EQ(congPhapTang(s, CONG_PHAP_SLOTS + 1), 1);
  EXPECT_EQ(congPhapTang(s, 2), 1);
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

TEST(VanQuyenGame, LongBooksGiveAQuyenEveryFiveHours) {
  State s{};
  EXPECT_EQ(noteBookMinutes(s, 7, QUYEN_MINUTES - 1), 0);
  EXPECT_EQ(noteBookMinutes(s, 7, 1), 1);
  EXPECT_EQ(s.linhKhi, 0U);  // the first quyển of a book: its công pháp tầng are the reward
  EXPECT_EQ(noteBookMinutes(s, 7, 2 * QUYEN_MINUTES), 2);  // one credit can give two
  EXPECT_EQ(s.booksFinished, 3);
  EXPECT_EQ(s.linhKhi, 2 * QUYEN_LINH_KHI);   // later ones stand in for the books not opened
  EXPECT_FALSE(noteBookProgress(s, 7, 100));  // its minutes already gave quyển
  EXPECT_EQ(s.booksFinished, 3);
  EXPECT_EQ(noteBookMinutes(s, 8, 120), 0);  // a short book: one quyển when finished
  EXPECT_TRUE(noteBookProgress(s, 8, 100));
  EXPECT_EQ(s.booksFinished, 4);
  EXPECT_EQ(noteBookMinutes(s, 0, 999), 0);  // unknown book
}

TEST(VanQuyenGame, BooksBecomeKnownWhenReadOrFinished) {
  State s{};
  EXPECT_FALSE(bookKnown(s, 5));
  noteBookMinutes(s, 5, 10);
  EXPECT_TRUE(bookKnown(s, 5));
  EXPECT_FALSE(bookKnown(s, 6));
  noteBookProgress(s, 6, 100);
  EXPECT_TRUE(bookKnown(s, 6));
  EXPECT_FALSE(bookKnown(s, 0));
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

TEST(VanQuyenGame, SaveV2KeepsTheRhythm) {
  State s{};
  s.streak = 12;
  s.bua = 2;
  s.trialDays = 3;
  s.lastReadingDay = MONDAY;
  s.week = weekOf(MONDAY);
  s.weekDays = 4;
  noteCongPhap(s, 99, 30);
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.streak, 12);
  EXPECT_EQ(back.bua, 2);
  EXPECT_EQ(back.trialDays, 3);
  EXPECT_EQ(back.lastReadingDay, MONDAY);
  EXPECT_EQ(back.weekDays, 4);
  EXPECT_EQ(congPhapTang(back, 99), 1);
}

TEST(VanQuyenGame, SaveV3KeepsBookMinutesAndV2StillLoads) {
  State s{};
  s.streak = 5;
  noteBookMinutes(s, 99, 250);
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.congPhap[0].minutes, 250);

  // The same state as a v2 save: no minutes, version 2, CRC over the shorter bytes.
  uint8_t v2[SAVE_V2_BYTES];
  std::memcpy(v2, bytes, SAVE_V2_BYTES - 4);
  v2[4] = 2;
  v2[6] = static_cast<uint8_t>(SAVE_PAYLOAD_V2_BYTES);
  v2[7] = static_cast<uint8_t>(SAVE_PAYLOAD_V2_BYTES >> 8);
  const uint32_t crc = crc32(0, v2, SAVE_V2_BYTES - 4);
  for (int i = 0; i < 4; ++i) v2[SAVE_V2_BYTES - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  ASSERT_TRUE(decodeState(v2, sizeof(v2), back));
  EXPECT_EQ(back.streak, 5);
  EXPECT_EQ(back.congPhap[0].bookHash, 99U);
  EXPECT_EQ(back.congPhap[0].minutes, 0);
}

TEST(VanQuyenGame, SaveV1FromPhaseOneStillLoads) {
  // A phase-1 save: the v1 header and payload, CRC over both.
  uint8_t v1[SAVE_V1_BYTES] = {'V', 'Q', 'S', '1', 1, 0, static_cast<uint8_t>(SAVE_PAYLOAD_V1_BYTES), 0};
  v1[8] = 0x10;  // linhKhi = 10000 (0x2710)
  v1[9] = 0x27;
  v1[8 + SAVE_PAYLOAD_V1_BYTES - 2] = 1;  // realm
  const uint32_t crc = crc32(0, v1, SAVE_V1_BYTES - 4);
  for (int i = 0; i < 4; ++i) v1[SAVE_V1_BYTES - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  State back{};
  ASSERT_TRUE(decodeState(v1, sizeof(v1), back));
  EXPECT_EQ(back.linhKhi, 10000U);
  EXPECT_EQ(back.realm, 1);
  EXPECT_EQ(back.streak, 0);
  EXPECT_EQ(back.bua, 0);
}

TEST(VanQuyenGame, ChuyenTheStartsAQuickerLifeAndKeepsTheBooks) {
  State s{};
  s.realm = LAST_REALM - 1;
  EXPECT_FALSE(chuyenThe(s));  // only from Phi Thăng
  s.realm = LAST_REALM;
  s.linhKhi = 140000;
  s.booksFinished = 16;
  s.streak = 30;
  s.bua = 2;
  s.trialDays = 4;
  s.rootLinhKhi[static_cast<uint8_t>(Element::Thuy)] = 50000;
  s.rootLinhKhi[static_cast<uint8_t>(Element::Hoa)] = 20000;
  noteBookProgress(s, 77, 100);
  noteBookMinutes(s, 88, 250);
  ASSERT_TRUE(chuyenThe(s));
  EXPECT_EQ(s.lives, 1);
  EXPECT_EQ(s.realm, 0);
  EXPECT_EQ(s.linhKhi, 0U);
  EXPECT_EQ(s.pastLinhKhi, 140000U);
  EXPECT_EQ(s.booksFinished, 0);
  EXPECT_EQ(s.trialDays, 0);
  EXPECT_EQ(s.thienLinhCan, static_cast<uint8_t>(Element::Thuy) + 1);
  EXPECT_EQ(s.rootLinhKhi[static_cast<uint8_t>(Element::Thuy)], 0U);
  EXPECT_EQ(s.streak, 30);
  EXPECT_EQ(s.bua, 2);
  EXPECT_TRUE(bookKnown(s, 77));
  EXPECT_FALSE(noteBookProgress(s, 77, 100));  // a finished book gives no quyển again
  EXPECT_EQ(noteBookMinutes(s, 88, 50), 1);     // the book's minutes carry on toward its quyển
  EXPECT_STREQ(lifeTitle(s.lives), "Tán Tiên");
}

TEST(VanQuyenGame, EachLifeNeedsLessDownToTheFloor) {
  State s{};
  EXPECT_EQ(lifePercent(s), 100);
  EXPECT_EQ(realmThreshold(s, 2), realmInfo(2).threshold);
  s.lives = 1;
  EXPECT_EQ(lifePercent(s), 85);
  EXPECT_EQ(realmThreshold(s, 2), realmInfo(2).threshold * 85 / 100);
  EXPECT_EQ(quyenNeeded(s, 1), 1);  // rounded up: still one book
  EXPECT_EQ(quyenNeeded(s, LAST_REALM), (realmInfo(LAST_REALM).booksNeeded * 85 + 99) / 100);
  s.lives = 2;
  EXPECT_EQ(lifePercent(s), 70);
  s.lives = 3;
  EXPECT_EQ(lifePercent(s), LIFE_FLOOR_PERCENT);
  s.lives = 200;
  EXPECT_EQ(lifePercent(s), LIFE_FLOOR_PERCENT);
  EXPECT_STREQ(lifeTitle(200), "Kim Tiên");
  EXPECT_STREQ(lifeTitle(0), "");

  s.lives = 1;
  s.linhKhi = realmThreshold(s, 1);
  s.booksFinished = 1;
  EXPECT_TRUE(trialOpen(s));
  s.linhKhi -= 1;
  EXPECT_FALSE(trialOpen(s));
}

TEST(VanQuyenGame, SaveV4KeepsLivesAndV3StillLoads) {
  State s{};
  s.lives = 2;
  s.pastLinhKhi = 270000;
  s.thienLinhCan = 3;
  noteBookMinutes(s, 99, 120);
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.lives, 2);
  EXPECT_EQ(back.pastLinhKhi, 270000U);
  EXPECT_EQ(back.thienLinhCan, 3);

  uint8_t v3[SAVE_V3_BYTES];
  std::memcpy(v3, bytes, SAVE_V3_BYTES - 4);
  v3[4] = 3;
  v3[6] = static_cast<uint8_t>(SAVE_PAYLOAD_V3_BYTES);
  v3[7] = static_cast<uint8_t>(SAVE_PAYLOAD_V3_BYTES >> 8);
  const uint32_t crc = crc32(0, v3, SAVE_V3_BYTES - 4);
  for (int i = 0; i < 4; ++i) v3[SAVE_V3_BYTES - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  ASSERT_TRUE(decodeState(v3, sizeof(v3), back));
  EXPECT_EQ(back.congPhap[0].minutes, 120);
  EXPECT_EQ(back.lives, 0);
  EXPECT_EQ(back.thienLinhCan, 0);

  bytes[SAVE_BYTES - 5] = ELEMENT_COUNT + 1;  // thiên linh căn out of range
  const uint32_t bad = crc32(0, bytes, SAVE_BYTES - 4);
  for (int i = 0; i < 4; ++i) bytes[SAVE_BYTES - 4 + i] = static_cast<uint8_t>(bad >> (8 * i));
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}
