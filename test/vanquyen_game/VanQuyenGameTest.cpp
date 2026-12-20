#include <VanQuyenBattle.h>
#include <VanQuyenBiCanh.h>
#include <VanQuyenDisciple.h>
#include <VanQuyenField.h>
#include <VanQuyenFormation.h>
#include <VanQuyenGame.h>
#include <VanQuyenSect.h>
#include <VanQuyenTower.h>
#include <gtest/gtest.h>

#include <algorithm>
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
  EXPECT_EQ(noteBookMinutes(s, 88, 50), 1);    // the book's minutes carry on toward its quyển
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

  bytes[8 + SAVE_PAYLOAD_V4_BYTES - 1] = ELEMENT_COUNT + 1;  // thiên linh căn out of range
  const uint32_t bad = crc32(0, bytes, SAVE_BYTES - 4);
  for (int i = 0; i < 4; ++i) bytes[SAVE_BYTES - 4 + i] = static_cast<uint8_t>(bad >> (8 * i));
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// --- Spirit beasts (phase 3) ---

namespace {

// A state with one hatched beast of `species` and `grade`, contracted and hộ pháp.
State withBeast(uint8_t species, Grade grade) {
  State s{};
  s.eggBag[static_cast<int>(grade)] = 1;
  EXPECT_TRUE(placeEgg(s, grade));
  CreditEvents events{};
  incubate(s, hatchMinutes(grade), static_cast<Element>(species), events);
  EXPECT_EQ(events.hatched, 1);
  return s;
}

void rewriteVersion(uint8_t* bytes, size_t total, uint16_t version, size_t payload) {
  bytes[4] = static_cast<uint8_t>(version);
  bytes[5] = static_cast<uint8_t>(version >> 8);
  bytes[6] = static_cast<uint8_t>(payload);
  bytes[7] = static_cast<uint8_t>(payload >> 8);
  const uint32_t crc = crc32(0, bytes, total - 4);
  for (int i = 0; i < 4; ++i) bytes[total - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
}

}  // namespace

TEST(VanQuyenBeasts, EggRollsEveryHourAndIsSureAfterSevenMisses) {
  State s{};
  CreditEvents events{};
  rollEggs(s, 59, events);
  EXPECT_EQ(events.eggsFound, 0);
  EXPECT_EQ(s.eggRollMinutes, 59);
  // Force misses: the guarantee fires on the 8th roll at the latest.
  s.eggMisses = EGG_MISSES_BEFORE_GUARANTEE;
  rollEggs(s, 1, events);
  EXPECT_EQ(events.eggsFound, 1);
  EXPECT_EQ(s.eggMisses, 0);
  EXPECT_EQ(s.eggRollMinutes, 0);
  // Luyện Khí only gives Phàm and Linh eggs.
  EXPECT_EQ(s.eggBag[0] + s.eggBag[1], 1);
}

TEST(VanQuyenBeasts, EggRateIsAboutOneInFourHours) {
  State s{};
  s.rng = 12345;
  CreditEvents events{};
  int eggs = 0;
  for (int hour = 0; hour < 4000; ++hour) {
    rollEggs(s, 60, events);
    eggs += events.eggsFound;
    events = CreditEvents{};
    for (uint8_t& n : s.eggBag) n = 0;
  }
  // Expected 1 in ~4.16 hours: ~960 in 4000.
  EXPECT_GT(eggs, 860);
  EXPECT_LT(eggs, 1060);
}

TEST(VanQuyenBeasts, AFullGradeSkipsTheEggAndKeepsTheMisses) {
  State s{};
  s.eggBag[0] = EGG_BAG_MAX;
  s.eggBag[1] = EGG_BAG_MAX;
  s.eggMisses = EGG_MISSES_BEFORE_GUARANTEE;
  CreditEvents events{};
  rollEggs(s, 60, events);
  EXPECT_EQ(events.eggsFound, 0);
  EXPECT_EQ(events.eggsSkipped, 1);
  EXPECT_EQ(s.eggMisses, EGG_MISSES_BEFORE_GUARANTEE);
}

TEST(VanQuyenBeasts, CreditMinutesRollsAndIncubates) {
  State s{};
  s.eggMisses = EGG_MISSES_BEFORE_GUARANTEE;
  s.eggBag[0] = 1;
  ASSERT_TRUE(placeEgg(s, Grade::Pham));
  CreditEvents events{};
  creditMinutes(s, 60, Element::Hoa, 0, 100, &events);
  EXPECT_EQ(events.eggsFound, 1);
  EXPECT_EQ(events.hatched, 1);
  ASSERT_EQ(s.beastCount, 1);
  EXPECT_EQ(s.beasts[0].species, static_cast<uint8_t>(Element::Hoa));
  EXPECT_STREQ(speciesName(s.beasts[0].species), "Xích Diễm Điểu");
}

TEST(VanQuyenBeasts, FirstBeastIsContractedAndHoPhapButNotBound) {
  State s = withBeast(2, Grade::Linh);
  ASSERT_EQ(s.beastCount, 1);
  const Beast& b = s.beasts[0];
  EXPECT_EQ(b.flags, BEAST_CONTRACTED | BEAST_NEW);
  EXPECT_EQ(b.grade, static_cast<uint8_t>(Grade::Linh));
  EXPECT_EQ(s.hoPhap, 1);
  EXPECT_EQ(s.incubators[0].grade, 0);
  clearNewBeasts(s);
  EXPECT_EQ(s.beasts[0].flags & BEAST_NEW, 0);
  // No bản mệnh: the first beast can go to the viện or be released like any other.
  State v = s;
  EXPECT_TRUE(sendToVien(v, 0));
  EXPECT_EQ(v.hoPhap, 0);
  EXPECT_TRUE(releaseBeast(s, 0));
  EXPECT_EQ(s.beastCount, 0);
}

TEST(VanQuyenBeasts, RareEggsHatchTheThuQuyMoreOftenFromBetterEggs) {
  uint32_t rare[GRADE_COUNT] = {};
  constexpr uint32_t TRIES = 2000;
  for (uint8_t g = 0; g < GRADE_COUNT; ++g) {
    for (uint32_t k = 0; k < TRIES; ++k) {
      State s{};
      s.rng = 0x9E3779B9U * (k + 1) + g;
      s.eggBag[g] = 1;
      ASSERT_TRUE(placeEgg(s, static_cast<Grade>(g)));
      CreditEvents events{};
      incubate(s, hatchMinutes(static_cast<Grade>(g)), Element::Thuy, events);
      ASSERT_EQ(s.beastCount, 1);
      const uint8_t species = s.beasts[0].species;
      ASSERT_TRUE(species == BANG_GIAO || species == HUYEN_VU);
      rare[g] += isRareSpecies(species);
    }
  }
  for (uint8_t g = 0; g < GRADE_COUNT; ++g) {
    const double percent = 100.0 * rare[g] / TRIES;
    EXPECT_NEAR(percent, RARE_HATCH_PERCENT[g], 3.0) << "grade " << int(g);
  }
  EXPECT_STREQ(speciesName(BACH_HO), "Bạch Hổ");
  EXPECT_STREQ(speciesName(THANH_LONG), "Thanh Long");
  EXPECT_STREQ(speciesName(HUYEN_VU), "Huyền Vũ");
  EXPECT_STREQ(speciesName(PHUONG_HOANG), "Phượng Hoàng");
  EXPECT_STREQ(speciesName(KY_LAN), "Kỳ Lân");
  for (uint8_t sp = BACH_HO; sp <= KY_LAN; ++sp) {
    EXPECT_EQ(speciesElement(sp), static_cast<Element>(sp - BACH_HO));
  }
  EXPECT_FALSE(isRareSpecies(HUYEN_QUY));
  EXPECT_FALSE(isRareSpecies(YEU_THU_FIRST));
}

TEST(VanQuyenBeasts, AnOldBanMenhFlagIsClearedOnLoad) {
  State s = withBeast(0, Grade::Pham);
  s.beasts[0].flags |= BEAST_OLD_BAN_MENH;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.beasts[0].flags & BEAST_OLD_BAN_MENH, 0);
  EXPECT_NE(back.beasts[0].flags & BEAST_CONTRACTED, 0);
  EXPECT_TRUE(releaseBeast(back, 0));
}

TEST(VanQuyenBeasts, EggsIncubateOnlyInFreeSlotsAndCanGoBack) {
  State s{};
  s.eggBag[0] = 3;
  EXPECT_TRUE(placeEgg(s, Grade::Pham));
  EXPECT_FALSE(placeEgg(s, Grade::Pham));  // one incubator before Kết Đan
  s.realm = 2;
  EXPECT_TRUE(placeEgg(s, Grade::Pham));
  EXPECT_EQ(s.eggBag[0], 1);
  s.incubators[0].minutes = 10;
  EXPECT_TRUE(takeEggBack(s, 0));
  EXPECT_EQ(s.eggBag[0], 2);
  EXPECT_EQ(s.incubators[0].grade, 0);
  EXPECT_FALSE(takeEggBack(s, 0));
  EXPECT_FALSE(placeEgg(s, Grade::Than));  // none in the bag
}

TEST(VanQuyenBeasts, FuseThreeAndRefineOne) {
  State s{};
  s.eggBag[0] = 7;
  EXPECT_TRUE(fuseEggs(s, Grade::Pham));
  EXPECT_TRUE(fuseEggs(s, Grade::Pham));
  EXPECT_FALSE(fuseEggs(s, Grade::Pham));  // one left
  EXPECT_EQ(s.eggBag[0], 1);
  EXPECT_EQ(s.eggBag[1], 2);
  s.eggBag[4] = 3;
  EXPECT_FALSE(fuseEggs(s, Grade::Than));  // nothing above Thần
  EXPECT_TRUE(refineEgg(s, Grade::Linh));
  EXPECT_EQ(s.linhKhi, refineLinhKhi(Grade::Linh));
  EXPECT_EQ(s.eggBag[1], 1);
  EXPECT_FALSE(refineEgg(s, Grade::Thanh));
}

TEST(VanQuyenBeasts, HoPhapDrawsTwentyPercentDoubleForItsElement) {
  State s = withBeast(static_cast<uint8_t>(Element::Hoa), Grade::Than);
  s.eggMisses = 0;
  s.rng = 1;
  CreditEvents events{};
  const uint32_t other = creditMinutes(s, 10, Element::Kim, 0, 100, &events);
  EXPECT_EQ(events.hoPhapLinhKhi, 44U);  // 220 × 20%
  EXPECT_EQ(other, 176U);
  const uint32_t same = creditMinutes(s, 10, Element::Hoa, 0, 100, &events);
  EXPECT_EQ(events.hoPhapLinhKhi, 88U);  // 220 × 40%
  EXPECT_EQ(same, 132U);
  EXPECT_EQ(s.linhKhi, 308U);
  EXPECT_EQ(s.rootLinhKhi[static_cast<int>(Element::Kim)], 176U);
  // 132 exp: level 1 -> 2 (40), 2 -> 3 (80), 12 left.
  EXPECT_EQ(s.beasts[0].level, 3);
  EXPECT_EQ(s.beasts[0].exp, 12U);
}

TEST(VanQuyenBeasts, ABeastAtItsCapDrawsNothing) {
  State s = withBeast(0, Grade::Pham);
  s.beasts[0].level = levelCap(Grade::Pham);
  CreditEvents events{};
  EXPECT_EQ(creditMinutes(s, 10, Element::Kim, 0, 100, &events), 220U);
  EXPECT_EQ(events.hoPhapLinhKhi, 0U);
}

TEST(VanQuyenBeasts, LevelsStopAtTheGradeCap) {
  State s = withBeast(0, Grade::Pham);
  CreditEvents events{};
  creditMinutes(s, 600, Element::Kim, 0, 100, &events);
  EXPECT_EQ(s.beasts[0].level, 10);
  EXPECT_EQ(s.beasts[0].exp, 0U);
  EXPECT_EQ(beastForm(10), 0);
  EXPECT_EQ(beastForm(11), 1);
  EXPECT_EQ(beastForm(26), 2);
}

TEST(VanQuyenBeasts, ContractSlotsFollowTheRealmAndVienHoldsTheRest) {
  State s = withBeast(0, Grade::Pham);
  s.eggBag[0] = 1;
  ASSERT_TRUE(placeEgg(s, Grade::Pham));
  CreditEvents events{};
  incubate(s, 25, Element::Moc, events);
  ASSERT_EQ(s.beastCount, 2);
  EXPECT_EQ(s.beasts[1].flags & BEAST_CONTRACTED, 0);  // Luyện Khí: one slot, taken
  EXPECT_FALSE(contractBeast(s, 1));
  EXPECT_FALSE(setHoPhap(s, 1));
  s.realm = 1;
  EXPECT_TRUE(contractBeast(s, 1));
  EXPECT_TRUE(setHoPhap(s, 1));
  EXPECT_EQ(contractedCount(s), 2);
  EXPECT_TRUE(sendToVien(s, 1));
  EXPECT_EQ(s.hoPhap, 0);
  EXPECT_EQ(vienCount(s), 1);
}

TEST(VanQuyenBeasts, AnEggWaitsWhenThereIsNoRoom) {
  State s = withBeast(0, Grade::Pham);
  for (uint8_t i = 1; i <= VIEN_MAX; ++i) s.beasts[s.beastCount++] = Beast{1, 0, 1, 0, 0};
  EXPECT_FALSE(roomForBeast(s));
  s.eggBag[0] = 1;
  ASSERT_TRUE(placeEgg(s, Grade::Pham));
  CreditEvents events{};
  incubate(s, 100, Element::Kim, events);
  EXPECT_EQ(events.hatched, 0);
  EXPECT_EQ(s.incubators[0].minutes, hatchMinutes(Grade::Pham));
  ASSERT_TRUE(releaseBeast(s, 5));
  incubate(s, 1, Element::Kim, events);
  EXPECT_EQ(events.hatched, 1);
}

TEST(VanQuyenBeasts, ReleaseGivesSureYeuDanAndLinhKhi) {
  State s = withBeast(0, Grade::Pham);
  s.beasts[s.beastCount++] = Beast{1, static_cast<uint8_t>(Grade::Thanh), 12, 0, 0};
  s.beasts[s.beastCount++] = Beast{2, static_cast<uint8_t>(Grade::Pham), 10, 0, 0};
  s.hoPhap = 3;
  ASSERT_TRUE(releaseBeast(s, 1));
  EXPECT_EQ(s.yeuDan, 4);
  EXPECT_EQ(s.linhKhi, 600U);
  EXPECT_EQ(s.hoPhap, 2);  // moved down with its beast
  ASSERT_TRUE(releaseBeast(s, 1));
  EXPECT_EQ(s.yeuDan, 5);  // Phàm at its cap: 1
  EXPECT_EQ(s.hoPhap, 0);
  EXPECT_EQ(s.beastCount, 1);
}

TEST(VanQuyenBeasts, ChuyenTheKeepsBeastsAndTheHoPhapAtHand) {
  State s = withBeast(0, Grade::Pham);
  s.realm = LAST_REALM;
  for (uint8_t i = 0; i < 4; ++i) s.beasts[s.beastCount++] = Beast{1, 1, 5, BEAST_CONTRACTED, 0};
  s.hoPhap = 3;
  ASSERT_TRUE(chuyenThe(s));
  EXPECT_EQ(s.beastCount, 5);
  EXPECT_EQ(contractedCount(s), 1);  // Luyện Khí: one slot, the hộ pháp's
  EXPECT_NE(s.beasts[2].flags & BEAST_CONTRACTED, 0);
  EXPECT_EQ(s.beasts[0].flags & BEAST_CONTRACTED, 0);
  EXPECT_EQ(s.hoPhap, 3);
  EXPECT_EQ(s.beasts[2].level, 5);
}

TEST(VanQuyenBeasts, BeastsSleepAfterAWeekWithoutReading) {
  State s = withBeast(0, Grade::Pham);
  s.lastReadingDay = 100;
  EXPECT_FALSE(beastsAsleep(s, 106));
  EXPECT_TRUE(beastsAsleep(s, 107));
  EXPECT_FALSE(beastsAsleep(s, 0));
}

TEST(VanQuyenBeasts, SaveV5KeepsBeastsAndV4StillLoads) {
  State s = withBeast(3, Grade::Yeu);
  s.eggBag[2] = 4;
  s.eggMisses = 3;
  s.eggRollMinutes = 42;
  s.yeuDan = 9;
  s.rng = 777;
  s.lives = 1;
  ASSERT_TRUE(placeEgg(s, Grade::Yeu));
  s.incubators[0].minutes = 17;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.beastCount, 1);
  EXPECT_EQ(back.beasts[0].species, 3);
  EXPECT_EQ(back.beasts[0].grade, static_cast<uint8_t>(Grade::Yeu));
  EXPECT_EQ(back.beasts[0].flags, s.beasts[0].flags);
  EXPECT_EQ(back.eggBag[2], 3);
  EXPECT_EQ(back.incubators[0].grade, 3);
  EXPECT_EQ(back.incubators[0].minutes, 17);
  EXPECT_EQ(back.eggMisses, 3);
  EXPECT_EQ(back.eggRollMinutes, 42);
  EXPECT_EQ(back.yeuDan, 9);
  EXPECT_EQ(back.rng, 777U);
  EXPECT_EQ(back.hoPhap, 1);

  uint8_t v4[SAVE_V4_BYTES];
  std::memcpy(v4, bytes, SAVE_V4_BYTES - 4);
  rewriteVersion(v4, SAVE_V4_BYTES, 4, SAVE_PAYLOAD_V4_BYTES);
  ASSERT_TRUE(decodeState(v4, sizeof(v4), back));
  EXPECT_EQ(back.lives, 1);
  EXPECT_EQ(back.beastCount, 0);
  EXPECT_EQ(back.eggBag[2], 0);

  // A beast above its grade's level cap is a damaged save.
  s.beasts[0].level = 31;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

TEST(VanQuyenBeasts, SaveV6KeepsNewEggsAndV5StillLoads) {
  State s = withBeast(1, Grade::Linh);
  s.newEggs = 4;
  s.eggBag[0] = 2;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.newEggs, 4);

  uint8_t v5[SAVE_V5_BYTES];
  std::memcpy(v5, bytes, SAVE_V5_BYTES - 4);
  rewriteVersion(v5, SAVE_V5_BYTES, 5, SAVE_PAYLOAD_V5_BYTES);
  ASSERT_TRUE(decodeState(v5, sizeof(v5), back));
  EXPECT_EQ(back.newEggs, 0);
  EXPECT_EQ(back.beastCount, 1);
  EXPECT_EQ(back.eggBag[0], 2);
}

TEST(VanQuyenBeasts, AttentionForTheHomeCard) {
  State s{};
  EXPECT_FALSE(attention(s).any());

  // A found egg counts until the game is opened; it can also go in a free incubator.
  s.eggMisses = EGG_MISSES_BEFORE_GUARANTEE;
  CreditEvents events{};
  rollEggs(s, EGG_ROLL_MINUTES, events);
  ASSERT_EQ(events.eggsFound, 1);
  Attention a = attention(s);
  EXPECT_EQ(a.newEggs, 1);
  EXPECT_TRUE(a.eggWaits);
  clearNewEggs(s);
  a = attention(s);
  EXPECT_EQ(a.newEggs, 0);
  EXPECT_TRUE(a.eggWaits);

  // Every incubator busy: the egg in the bag no longer waits.
  for (uint8_t g = 0; g < GRADE_COUNT; ++g) s.eggBag[g] = 0;
  s.eggBag[0] = 2;
  for (uint8_t i = 0; i < incubatorSlots(s); ++i) ASSERT_TRUE(placeEgg(s, Grade::Pham));
  s.eggBag[0] = 1;
  EXPECT_FALSE(attention(s).eggWaits);

  // A hatched beast not seen yet.
  s = withBeast(2, Grade::Pham);
  s.beasts[0].flags |= BEAST_NEW;
  EXPECT_EQ(attention(s).hatched, 1);
  clearNewBeasts(s);
  EXPECT_FALSE(attention(s).any());
}

// --- Đan dược and pháp bảo (phase 4) ---

TEST(VanQuyenAlchemy, HerbsDropInTheBookElementAndAreSureAfterMisses) {
  State s{};
  s.herbMisses = HERB_MISSES_BEFORE_GUARANTEE;
  CreditEvents events{};
  rollHerbs(s, HERB_ROLL_MINUTES, Element::Hoa, events);
  EXPECT_EQ(events.herbsFound, 1);
  EXPECT_EQ(s.herbs[static_cast<int>(Element::Hoa)], 1);
  EXPECT_EQ(s.herbMisses, 0);

  // About 35% of the rolls over a long read; every run of misses ends by the guarantee.
  State t{};
  t.rng = 12345;
  CreditEvents many{};
  rollHerbs(t, HERB_ROLL_MINUTES * 1000, Element::Kim, many);
  EXPECT_EQ(many.herbsFound, HERB_MAX);  // the store fills long before the end
  EXPECT_EQ(t.herbs[0], HERB_MAX);

  // creditMinutes rolls too, minutes carry over.
  State u{};
  creditMinutes(u, 20, Element::Moc, 0);
  EXPECT_EQ(u.herbRollMinutes, 20);
}

TEST(VanQuyenAlchemy, CraftUsesTheRecipeAndAFailureLosesHalfTheHerbs) {
  State s{};
  s.herbs[0] = 3;
  EXPECT_FALSE(canCraft(s, Pill::TuKhi, Element::Moc));
  ASSERT_TRUE(canCraft(s, Pill::TuKhi, Element::Kim));
  int made = 0;
  int failed = 0;
  for (int i = 0; i < 200; ++i) {
    State t = s;
    t.rng = static_cast<uint32_t>(i * 7919 + 1);
    const CraftResult r = craftPill(t, Pill::TuKhi, Element::Kim);
    if (r == CraftResult::Made) {
      ++made;
      EXPECT_EQ(t.herbs[0], 0);
      EXPECT_EQ(t.pills[0], 1);
    } else {
      ASSERT_EQ(r, CraftResult::Failed);
      ++failed;
      EXPECT_EQ(t.herbs[0], 1);  // 2 of 3 lost
      EXPECT_EQ(t.pills[0], 0);
    }
  }
  EXPECT_GT(made, 100);  // Thô Thiết Lò: 60%
  EXPECT_GT(failed, 50);

  // Linh Thú Đan needs a yêu đan, kept on a failure; Hộ Mạch one herb of each element.
  State l{};
  l.herbs[2] = 3;
  EXPECT_FALSE(canCraft(l, Pill::LinhThu, Element::Thuy));
  l.yeuDan = 1;
  EXPECT_TRUE(canCraft(l, Pill::LinhThu, Element::Thuy));
  EXPECT_FALSE(canCraft(l, Pill::HoMach, Element::Kim));
  for (uint8_t& n : l.herbs) n = 1;
  EXPECT_TRUE(canCraft(l, Pill::HoMach, Element::Kim));

  // Bồi Nguyên takes 5 herbs from the largest stocks.
  State b{};
  b.herbs[1] = 4;
  b.herbs[3] = 1;
  b.yeuDan = 2;
  b.rng = 1;
  ASSERT_TRUE(canCraft(b, Pill::BoiNguyen, Element::Kim));
  CraftResult r = CraftResult::Failed;
  while (r == CraftResult::Failed) {
    b.herbs[1] = 4;
    b.herbs[3] = 1;
    r = craftPill(b, Pill::BoiNguyen, Element::Kim);
  }
  ASSERT_EQ(r, CraftResult::Made);
  EXPECT_EQ(b.herbs[1], 0);
  EXPECT_EQ(b.herbs[3], 0);
  EXPECT_EQ(b.yeuDan, 0);
  EXPECT_EQ(b.pills[static_cast<int>(Pill::BoiNguyen)], 1);
}

TEST(VanQuyenAlchemy, LoDanAndXichDiemDieuSetTheSuccess) {
  State s{};
  EXPECT_EQ(pillSuccessPercent(s), 60);
  s.loDan = 1;
  EXPECT_EQ(pillSuccessPercent(s), 75);
  s = withBeast(3, Grade::Pham);  // Xích Diễm Điểu, contracted
  EXPECT_EQ(pillSuccessPercent(s), 70);
  EXPECT_EQ(pillSuccessPercent(s, 1), 85);
  s.loDan = 2;
  EXPECT_EQ(pillSuccessPercent(s), PILL_SUCCESS_MAX_PERCENT);
}

TEST(VanQuyenAlchemy, ShopSellsBetterLoDanByRealm) {
  State s{};
  s.linhThach = 1000;
  EXPECT_FALSE(buyLoDan(s, 1));  // Luyện Khí: Thanh Đồng waits for Trúc Cơ
  s.realm = 1;
  EXPECT_FALSE(buyLoDan(s, 2));  // Tử Kim waits for Kết Đan
  EXPECT_FALSE(buyLoDan(s, 0));
  ASSERT_TRUE(buyLoDan(s, 1));
  EXPECT_EQ(s.loDan, 1);
  EXPECT_EQ(s.linhThach, 1000u - LO_DAN_PRICE[1]);
  EXPECT_FALSE(buyLoDan(s, 1));  // already held
  s.realm = 2;
  s.linhThach = LO_DAN_PRICE[2] - 1;
  EXPECT_FALSE(buyLoDan(s, 2));
  s.linhThach = LO_DAN_PRICE[2];
  ASSERT_TRUE(buyLoDan(s, 2));
  EXPECT_EQ(s.loDan, 2);
  EXPECT_EQ(s.linhThach, 0u);
  EXPECT_FALSE(buyLoDan(s, 1));  // never back down
  EXPECT_FALSE(buyLoDan(s, LO_DAN_COUNT));
}

TEST(VanQuyenAlchemy, PillsDoWhatTheySay) {
  constexpr uint32_t DAY = 20500;
  State s{};
  s.pills[static_cast<int>(Pill::TuKhi)] = 5;
  for (int i = 0; i < TU_KHI_PER_DAY; ++i) ASSERT_TRUE(useTuKhi(s, DAY));
  EXPECT_FALSE(useTuKhi(s, DAY));
  EXPECT_EQ(s.linhKhi, TU_KHI_LINH_KHI * TU_KHI_PER_DAY);
  EXPECT_EQ(tuKhiLeftToday(s, DAY + 1), TU_KHI_PER_DAY);
  EXPECT_TRUE(useTuKhi(s, DAY + 1));

  // Hộ Mạch: hours 3-4 of the day earn the full rate.
  State h{};
  h.pills[static_cast<int>(Pill::HoMach)] = 1;
  creditMinutes(h, 120, Element::Kim, DAY);
  const uint32_t before = h.linhKhi;
  State capped = h;
  ASSERT_TRUE(useHoMach(h, DAY));
  EXPECT_FALSE(useHoMach(h, DAY));
  creditMinutes(h, 60, Element::Kim, DAY);
  creditMinutes(capped, 60, Element::Kim, DAY);
  EXPECT_EQ(h.linhKhi - before, 60 * LINH_KHI_PER_MINUTE);
  EXPECT_EQ(capped.linhKhi - before, 60 * LINH_KHI_PER_MINUTE / 2);

  // Bồi Nguyên: a bùa, never past the cap.
  State b{};
  b.pills[static_cast<int>(Pill::BoiNguyen)] = 2;
  b.bua = MAX_BUA - 1;
  EXPECT_TRUE(useBoiNguyen(b));
  EXPECT_FALSE(useBoiNguyen(b));
  EXPECT_EQ(b.bua, MAX_BUA);

  // Tẩy Tủy: a quarter of the strongest root to the weakest.
  State t{};
  t.pills[static_cast<int>(Pill::TayTuy)] = 1;
  t.rootLinhKhi[0] = 1000;
  t.rootLinhKhi[1] = 500;
  t.rootLinhKhi[2] = 300;
  t.rootLinhKhi[3] = 400;
  t.rootLinhKhi[4] = 600;
  ASSERT_TRUE(useTayTuy(t));
  EXPECT_EQ(t.rootLinhKhi[0], 750);
  EXPECT_EQ(t.rootLinhKhi[2], 550);

  // Linh Thú Đan of the beast's element: one level, not past the cap.
  State l = withBeast(2, Grade::Pham);
  l.linhThuDan[1] = 1;
  EXPECT_FALSE(useLinhThuDan(l, 0));  // a Mộc pill on a Thủy beast
  l.linhThuDan[2] = 20;
  ASSERT_TRUE(useLinhThuDan(l, 0));
  EXPECT_EQ(l.beasts[0].level, 2);
  while (useLinhThuDan(l, 0)) {
  }
  EXPECT_EQ(l.beasts[0].level, levelCap(Grade::Pham));
}

TEST(VanQuyenPhapBao, ABookForgesAt90MinutesAndWhenFinished) {
  State s{};
  const uint32_t book = 1003;  // element 3 (Hỏa)
  noteBookMinutes(s, book, 60);
  EXPECT_EQ(s.newPhapBao, 0);
  noteBookMinutes(s, book, 30);
  EXPECT_EQ(s.newPhapBao, 1);
  noteBookMinutes(s, book, 200);
  EXPECT_EQ(s.newPhapBao, 1);  // once per book by minutes
  ASSERT_NE(s.lastForged, 0);
  const uint8_t item = static_cast<uint8_t>(s.lastForged - 1);
  EXPECT_EQ(phapBaoElement(item), Element::Hoa);
  EXPECT_EQ(phapBaoKind(item), kindForHash(book));
  EXPECT_EQ(phapBaoSeenCount(s), 1);
  noteBookProgress(s, book, 100);
  EXPECT_EQ(s.newPhapBao, 2);
  noteBookProgress(s, book, 100);
  EXPECT_EQ(s.newPhapBao, 2);
  EXPECT_EQ(attention(s).newPhapBao, 2);
  clearNewPhapBao(s);
  EXPECT_FALSE(attention(s).any());
  char name[48];
  phapBaoName(phapBaoItem(phapBaoType(Element::Hoa, PhapBaoKind::Kiem), 0), name, sizeof(name));
  EXPECT_STREQ(name, "Liệt Hỏa Kiếm");
}

TEST(VanQuyenPhapBao, EquipFuseAndTheBonus) {
  State s{};
  const uint8_t type = phapBaoType(Element::Thuy, PhapBaoKind::Chau);
  const uint8_t ha = phapBaoItem(type, 0);
  s.phapBao[ha] = 4;
  EXPECT_EQ(phapBaoSlots(s), 1);
  ASSERT_TRUE(equipPhapBao(s, ha));
  EXPECT_FALSE(equipPhapBao(s, ha));  // one slot in Luyện Khí
  EXPECT_EQ(equippedBonusPercent(s, Element::Thuy), 4);
  EXPECT_EQ(equippedBonusPercent(s, Element::Kim), 0);

  // +4% on a book of its element.
  State plain{};
  State with = s;
  creditMinutes(plain, 100, Element::Thuy, 0);
  creditMinutes(with, 100, Element::Thuy, 0);
  EXPECT_EQ(with.linhKhi, plain.linhKhi + plain.linhKhi * 4 / 100);

  ASSERT_TRUE(fusePhapBao(s, ha));
  EXPECT_EQ(s.phapBao[ha], 0);
  EXPECT_EQ(s.phapBao[ha + 1], 1);
  EXPECT_FALSE(fusePhapBao(s, phapBaoItem(type, PHAP_BAO_GRADES - 1)));

  // Kết Đan opens a second slot; chuyển thế puts the extra one back in the bag.
  s.realm = 2;
  ASSERT_TRUE(equipPhapBao(s, ha + 1));
  EXPECT_EQ(equippedBonusPercent(s, Element::Thuy), 4 + 6);
  s.realm = LAST_REALM;
  ASSERT_TRUE(chuyenThe(s));
  EXPECT_EQ(s.equipped[0], ha + 1);
  EXPECT_EQ(s.equipped[1], 0);
  EXPECT_EQ(s.phapBao[ha + 1], 1);
  ASSERT_TRUE(unequipPhapBao(s, 0));
  EXPECT_EQ(s.phapBao[ha], 1);
}

TEST(VanQuyenPhapBao, SaveV7KeepsItAllAndV6StillLoads) {
  State s = withBeast(1, Grade::Linh);
  s.herbs[4] = 7;
  s.pills[static_cast<int>(Pill::TayTuy)] = 2;
  s.linhThuDan[1] = 3;
  s.hoMachDay = 20500;
  s.phapBao[17] = 5;
  s.equipped[0] = 9;
  s.phapBaoSeen = 0x5;
  s.newPhapBao = 1;
  s.lastForged = 9;
  s.congPhap[0] = CongPhap{42, 3, 120, CONG_PHAP_FORGED};
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.herbs[4], 7);
  EXPECT_EQ(back.pills[static_cast<int>(Pill::TayTuy)], 2);
  EXPECT_EQ(back.linhThuDan[1], 3);
  EXPECT_EQ(back.hoMachDay, 20500u);
  EXPECT_EQ(back.phapBao[17], 5);
  EXPECT_EQ(back.equipped[0], 9);
  EXPECT_EQ(back.phapBaoSeen, 0x5u);
  EXPECT_EQ(back.lastForged, 9);
  EXPECT_EQ(back.congPhap[0].flags, CONG_PHAP_FORGED);

  // v6: no herbs or pháp bảo, and books past 90 minutes count as forged.
  s.congPhap[0].flags = 0;
  encodeState(s, bytes);
  uint8_t v6[SAVE_V6_BYTES];
  std::memcpy(v6, bytes, SAVE_V6_BYTES - 4);
  rewriteVersion(v6, SAVE_V6_BYTES, 6, SAVE_PAYLOAD_V6_BYTES);
  ASSERT_TRUE(decodeState(v6, sizeof(v6), back));
  EXPECT_EQ(back.herbs[4], 0);
  EXPECT_EQ(back.phapBao[17], 0);
  EXPECT_EQ(back.beastCount, 1);
  EXPECT_EQ(back.congPhap[0].flags, CONG_PHAP_FORGED);
  noteBookMinutes(back, 42, 10);
  EXPECT_EQ(back.newPhapBao, 0);
}

// --- Combat (phase 4b) ---

TEST(VanQuyenCombat, StatsFollowTheRealmTableAndPhapBao) {
  State s{};
  const Stats lk = cultivatorStats(s);
  EXPECT_EQ(lk.hp, 120u);
  EXPECT_EQ(lk.cong, 20u);
  s.realm = 8;
  const Stats dk = realmStats(8, 0);
  EXPECT_EQ(dk.hp, 3998u);
  EXPECT_EQ(realmStats(9, 0).cong, 1032u);
  // Halfway through Luyện Khí's nine layers sits between Luyện Khí and Trúc Cơ.
  const Stats mid = realmStats(0, 4);
  EXPECT_GT(mid.hp, 120u);
  EXPECT_LT(mid.hp, 186u);
  State p{};
  p.phapBao[0] = 1;
  p.equipped[0] = 1;  // item 0: Kim, first kind, Phàm grade
  const CombatBonus bonus = phapBaoCombat(0);
  const Stats with = cultivatorStats(p);
  EXPECT_EQ(with.hp, 120u * (100 + bonus.hp) / 100);
  EXPECT_EQ(with.cong, 20u * (100 + bonus.cong) / 100);
}

TEST(VanQuyenCombat, NguHanhOvercomesAndFeeds) {
  EXPECT_EQ(elementPercent(Element::Kim, true, Element::Moc, true), 200);
  EXPECT_EQ(elementPercent(Element::Moc, true, Element::Kim, true), 50);
  EXPECT_EQ(elementPercent(Element::Thuy, true, Element::Hoa, true), 200);
  EXPECT_EQ(elementPercent(Element::Hoa, true, Element::Kim, true), 200);
  EXPECT_EQ(elementPercent(Element::Tho, true, Element::Thuy, true), 200);
  EXPECT_EQ(elementPercent(Element::Moc, true, Element::Tho, true), 200);
  EXPECT_EQ(elementPercent(Element::Kim, true, Element::Thuy, true), 100);
  EXPECT_EQ(elementPercent(Element::Kim, false, Element::Moc, true), 100);
  EXPECT_TRUE(elementsAllied(Element::Kim, Element::Kim));
  EXPECT_TRUE(elementsAllied(Element::Kim, Element::Thuy));  // Kim sinh Thủy
  EXPECT_TRUE(elementsAllied(Element::Thuy, Element::Kim));
  EXPECT_FALSE(elementsAllied(Element::Kim, Element::Moc));
}

TEST(VanQuyenCombat, WoundsHealTwoPercentAMinuteAndFaintedBeastsWaitForFull) {
  State s = withBeast(0, Grade::Pham);
  s.wound = 50;
  s.beasts[0].wound = 100;
  s.beasts[0].flags |= BEAST_FAINTED;
  EXPECT_FALSE(beastCanFight(s.beasts[0]));
  heal(s, 10);
  EXPECT_EQ(s.wound, 30);
  EXPECT_EQ(s.beasts[0].wound, 80);
  EXPECT_FALSE(beastCanFight(s.beasts[0]));
  EXPECT_EQ(battleBeast(s), -1);
  heal(s, 40);
  EXPECT_EQ(s.wound, 0);
  EXPECT_EQ(s.beasts[0].wound, 0);
  EXPECT_TRUE(beastCanFight(s.beasts[0]));
  EXPECT_EQ(battleBeast(s), 0);
}

// What Động phủ and Linh thú show (PLAN 198): HP now and the reading minutes to full health, as heal() counts them.
TEST(VanQuyenCombat, HpNowAndMinutesToHealMatchHeal) {
  State s = withBeast(0, Grade::Pham);
  EXPECT_EQ(cultivatorHp(s), cultivatorStats(s).hp);
  EXPECT_EQ(beastHp(s, s.beasts[0]), beastStats(s, s.beasts[0]).hp);
  EXPECT_EQ(minutesToHeal(s, 0), 0U);
  s.wound = 50;
  s.beasts[0].wound = 100;
  EXPECT_EQ(cultivatorHp(s), cultivatorStats(s).hp / 2);
  EXPECT_EQ(beastHp(s, s.beasts[0]), 0U);
  EXPECT_EQ(minutesToHeal(s, 50), 25U);
  EXPECT_EQ(minutesToHeal(s, 51), 26U);
  for (uint8_t wound = 1; wound <= 100; ++wound) {
    const uint32_t minutes = minutesToHeal(s, wound);
    State a = s;
    a.wound = wound;
    heal(a, static_cast<uint16_t>(minutes));
    EXPECT_EQ(a.wound, 0) << "wound " << unsigned(wound);
    State b = s;
    b.wound = wound;
    heal(b, static_cast<uint16_t>(minutes - 1));
    EXPECT_GT(b.wound, 0) << "wound " << unsigned(wound);
  }
}

TEST(VanQuyenCombat, YeuThuComeEveryHalfHourInTheBookElement) {
  State s{};
  s.rng = 12345;
  CreditEvents events{};
  for (int i = 0; i < 40 && encounterCount(s) < ENCOUNTER_MAX; ++i) rollEncounters(s, 30, Element::Hoa, events);
  ASSERT_EQ(encounterCount(s), ENCOUNTER_MAX);
  for (const Encounter& e : s.encounters) {
    ASSERT_NE(e.species, 0);
    const uint8_t species = static_cast<uint8_t>(e.species - 1);
    EXPECT_GE(species, YEU_THU_FIRST);
    EXPECT_EQ(speciesElement(species), Element::Hoa);
  }
  removeEncounter(s, 0);
  EXPECT_EQ(encounterCount(s), ENCOUNTER_MAX - 1);
  EXPECT_EQ(attention(s).encounters, ENCOUNTER_MAX - 1);
}

TEST(VanQuyenCombat, MovesAreTheBestCongPhapThenQuyenCuoc) {
  State s{};
  s.congPhap[0] = CongPhap{11, 2, 0, 0};
  s.congPhap[1] = CongPhap{22, 7, 0, 0};
  s.congPhap[2] = CongPhap{33, 0, 0, 0};  // tầng 0: not a move yet
  s.congPhap[3] = CongPhap{44, 5, 0, 0};
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  for (uint32_t& root : s.rootLinhKhi) root = CONG_PHAP_ROOT_HIGH;  // every root enough (phase 3)
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  ASSERT_EQ(b.moveCount, 4);
  EXPECT_EQ(b.moves[0].tang, 7);
  EXPECT_EQ(b.moves[0].power, 40 + 6 * 7);
  EXPECT_EQ(b.moves[1].tang, 5);
  EXPECT_EQ(b.moves[2].tang, 2);
  EXPECT_EQ(b.moves[3].bookHash, 0u);
  EXPECT_EQ(b.moves[3].power, QUYEN_CUOC_POWER);
  char name[32];
  moveName(b.moves[3], name, sizeof(name));
  EXPECT_STREQ(name, "Quyền cước");
  moveName(b.moves[0], name, sizeof(name));
  EXPECT_GT(std::strlen(name), 4u);
  EXPECT_FALSE(b.hasBeast);
}

TEST(VanQuyenCombat, AnEncounterWonGivesExpAndLinhThach) {
  State s = withBeast(0, Grade::Pham);
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  s.encounters[1] = Encounter{YEU_THU_FIRST + 2, 1};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  ASSERT_TRUE(b.hasBeast);
  for (int i = 0; i < 100 && b.outcome == Outcome::Ongoing; ++i) playTurn(b, s, 0, Command::TroCong);
  ASSERT_EQ(b.outcome, Outcome::Won);
  const uint32_t exp = s.beasts[0].exp;
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(reward.linhThach, winLinhThach(0));
  EXPECT_EQ(s.linhThach, winLinhThach(0));
  EXPECT_EQ(s.battlesWon, 1);
  EXPECT_EQ(reward.beastExp, winExp(0));
  EXPECT_TRUE(s.beasts[0].exp != exp || s.beasts[0].level > 1);
  EXPECT_EQ(encounterCount(s), 1);
  EXPECT_EQ(s.encounters[0].species, YEU_THU_FIRST + 2);  // the next one moved up
}

TEST(VanQuyenCombat, FleeingLetsItGoAndLosingKeepsTheWounds) {
  State s{};
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 4};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  playTurn(b, s, 0, Command::TroCong);
  flee(b);
  EXPECT_EQ(b.outcome, Outcome::Fled);
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(encounterCount(s), 0);
  EXPECT_EQ(s.linhThach, 0u);
  EXPECT_GT(s.wound, 0);

  // Lost: wound 100, can't fight until reading heals some.
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 4};
  ASSERT_TRUE(startEncounter(s, 0, b));
  b.cultivator.hp = 1;
  for (int i = 0; i < 100 && b.outcome == Outcome::Ongoing; ++i) playTurn(b, s, 0, Command::TroCong);
  if (b.outcome == Outcome::Lost) {
    ASSERT_TRUE(finishBattle(s, b, reward));
    EXPECT_EQ(s.wound, 100);
    EXPECT_FALSE(cultivatorCanFight(s));
    s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
    EXPECT_FALSE(startEncounter(s, 0, b));
    heal(s, 1);
    EXPECT_TRUE(startEncounter(s, 0, b));
  }
}

TEST(VanQuyenCombat, HoTheTakesTheHitAndHopKichNeedsAnAlliedElement) {
  State s = withBeast(static_cast<uint8_t>(Element::Kim), Grade::Pham);
  s.congPhap[0] = CongPhap{1, 3, 0, 0};
  s.encounters[0] = Encounter{YEU_THU_FIRST, 0};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  b.enemy.hp = b.enemy.stats.hp = 1000000;  // keep it going
  const uint32_t cultivatorHp = b.cultivator.hp;
  playTurn(b, s, 0, Command::HoThe);
  EXPECT_TRUE(b.log.blocked);
  EXPECT_TRUE(b.log.enemyHitBeast);
  EXPECT_EQ(b.cultivator.hp, cultivatorHp);
  const Element moveElement = b.moves[0].element;
  const bool allied = elementsAllied(Element::Kim, moveElement);
  EXPECT_EQ(hopKichReady(b, 0), allied);
  EXPECT_FALSE(hopKichReady(b, b.moveCount - 1));  // Quyền cước has no element
  // Find a book whose element is allied with Kim, then hợp kích and wait.
  Battle k = b;
  k.moves[0].element = Element::Thuy;
  ASSERT_TRUE(hopKichReady(k, 0));
  playTurn(k, s, 0, Command::HopKich);
  EXPECT_TRUE(k.log.hopKich);
  EXPECT_EQ(k.hopKichWait, HOP_KICH_WAIT);
  EXPECT_FALSE(hopKichReady(k, 0));
  for (int i = 0; i < HOP_KICH_WAIT && k.beast.hp > 0; ++i) playTurn(k, s, 0, Command::TroCong);
  if (k.beast.hp > 0) EXPECT_TRUE(hopKichReady(k, 0));
}

TEST(VanQuyenCombat, ThuPhucOnlyBelowAQuarterAndAddsTheBeast) {
  State s = withBeast(0, Grade::Pham);
  s.encounters[0] = Encounter{YEU_THU_FIRST + 5, 0};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  EXPECT_FALSE(captureAllowed(s, b));
  EXPECT_EQ(captureChance(b), CAPTURE_BASE_PERCENT);
  b.enemy.hp = b.enemy.stats.hp / 5;
  EXPECT_TRUE(captureAllowed(s, b));
  for (int i = 0; i < 50 && b.outcome == Outcome::Ongoing; ++i) {
    b.enemy.hp = std::max<uint32_t>(1, b.enemy.stats.hp / 5);
    b.cultivator.hp = b.cultivator.stats.hp;
    playTurn(b, s, 0, Command::ThuPhuc);
    EXPECT_TRUE(b.log.captureTried);
  }
  ASSERT_EQ(b.outcome, Outcome::Captured);
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_TRUE(reward.captured);
  ASSERT_EQ(s.beastCount, 2);
  EXPECT_EQ(s.beasts[1].species, YEU_THU_FIRST + 4);
  EXPECT_EQ(s.beasts[1].level, 1);
  EXPECT_EQ(encounterCount(s), 0);
}

TEST(VanQuyenCombat, TheTrialBossBreaksThroughOrSetsTheTrialBack) {
  State s{};
  s.linhKhi = realmInfo(1).threshold;
  s.booksFinished = realmInfo(1).booksNeeded;
  s.trialDays = trialFor(1).days;
  ASSERT_TRUE(canBreakthrough(s));
  Battle b;
  ASSERT_TRUE(startTribulation(s, b));
  EXPECT_EQ(b.enemy.stats.hp, realmStats(1, 0).hp * BOSS_PERCENT[1] / 100);
  for (uint8_t r = 1; r < REALM_COUNT; ++r) EXPECT_GE(BOSS_PERCENT[r], 120);
  EXPECT_LT(BOSS_PERCENT[2], BOSS_PERCENT[1]);
  flee(b);
  EXPECT_EQ(b.outcome, Outcome::Lost);
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_TRUE(reward.trialSetBack);
  EXPECT_EQ(s.trialDays, trialFor(1).days - 1);
  EXPECT_EQ(s.realm, 0);

  s.trialDays = trialFor(1).days;
  ASSERT_TRUE(startTribulation(s, b));
  b.enemy.hp = 1;
  playTurn(b, s, 0, Command::TroCong);
  if (b.outcome == Outcome::Ongoing) playTurn(b, s, 0, Command::TroCong);
  ASSERT_EQ(b.outcome, Outcome::Won);
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_TRUE(reward.brokeThrough);
  EXPECT_EQ(s.realm, 1);
}

TEST(VanQuyenCombat, ShopSellsYeuDanAndEggs) {
  State s{};
  EXPECT_FALSE(buyYeuDan(s));
  s.linhThach = SHOP_YEU_DAN_PRICE + SHOP_EGG_PRICE;
  const uint16_t dan = s.yeuDan;
  EXPECT_TRUE(buyYeuDan(s));
  EXPECT_EQ(s.yeuDan, dan + 1);
  EXPECT_TRUE(buyEgg(s));
  EXPECT_EQ(s.eggBag[0], 1);
  EXPECT_EQ(s.linhThach, 0u);
}

TEST(VanQuyenCombat, SaveV8KeepsCombatAndV7StillLoads) {
  State s = withBeast(1, Grade::Linh);
  s.wound = 37;
  s.beasts[0].wound = 100;
  s.beasts[0].flags |= BEAST_FAINTED;
  s.encounters[0] = Encounter{YEU_THU_FIRST + 3, 2};
  s.encounters[1] = Encounter{YEU_THU_FIRST + 9, 0};
  s.encounterRollMinutes = 25;
  s.linhThach = 123456;
  s.battlesWon = 77;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.wound, 37);
  EXPECT_EQ(back.beasts[0].wound, 100);
  EXPECT_NE(back.beasts[0].flags & BEAST_FAINTED, 0);
  EXPECT_EQ(back.encounters[0].species, YEU_THU_FIRST + 3);
  EXPECT_EQ(back.encounters[0].grade, 2);
  EXPECT_EQ(back.encounters[1].species, YEU_THU_FIRST + 9);
  EXPECT_EQ(back.encounterRollMinutes, 25);
  EXPECT_EQ(back.linhThach, 123456u);
  EXPECT_EQ(back.battlesWon, 77);

  uint8_t v7[SAVE_V7_BYTES];
  std::memcpy(v7, bytes, SAVE_V7_BYTES - 4);
  rewriteVersion(v7, SAVE_V7_BYTES, 7, SAVE_PAYLOAD_V7_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v7, sizeof(v7), old));
  EXPECT_EQ(old.wound, 0);
  EXPECT_EQ(old.linhThach, 0u);
  EXPECT_EQ(old.encounters[0].species, 0);
  EXPECT_EQ(old.beastCount, 1);

  // A wound over 100 or an unknown species is damage.
  s.wound = 101;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// --- Bí cảnh, nghề, cơ duyên (phase 4c) ---

namespace {

// A Trúc Cơ cultivator with a contracted beast of each species given.
State withJobs(std::initializer_list<uint8_t> species) {
  State s{};
  s.realm = 5;  // enough contract slots
  s.rng = 777;
  for (const uint8_t sp : species) {
    EXPECT_TRUE(addBeast(s, sp, Grade::Pham));
    Beast& b = s.beasts[s.beastCount - 1];
    if ((b.flags & BEAST_CONTRACTED) == 0) EXPECT_TRUE(contractBeast(s, static_cast<uint8_t>(s.beastCount - 1)));
  }
  return s;
}

int findTile(const State& s, const Tile tile) {
  for (uint8_t i = 1; i < BI_CANH_TILES; ++i) {
    if (biCanhTile(s, i) == tile) return i;
  }
  return -1;
}

// Puts the cultivator next to `tile` (left of it, or above when in the first column).
Direction standNextTo(State& s, const uint8_t tile) {
  const bool firstColumn = tile % BI_CANH_COLS == 0;
  const uint8_t from = static_cast<uint8_t>(firstColumn ? tile - BI_CANH_COLS : tile - 1);
  s.biCanhPos = from;
  s.biCanhVisited[from / 8] |= static_cast<uint8_t>(1U << (from % 8));
  return firstColumn ? Direction::Down : Direction::Right;
}

}  // namespace

TEST(VanQuyenJobs, LinhTuyenThuPhuThanhLocHoaKyLanThachVien) {
  State plain{};
  CreditEvents events{};
  const uint32_t base = creditMinutes(plain, 10, Element::Kim, 0, 100, &events);
  State s = withJobs({BANG_GIAO});
  s.hoPhap = 0;
  const uint32_t more = creditMinutes(s, 10, Element::Kim, 0, 100, &events);
  EXPECT_EQ(events.linhTuyenLinhKhi, base * LINH_TUYEN_PERCENT / 100);
  EXPECT_EQ(more, base + events.linhTuyenLinhKhi);

  State q = withJobs({HUYEN_QUY});
  creditMinutes(q, 25, Element::Hoa, 20000, 100, &events);
  EXPECT_TRUE(events.readingDay);
  EXPECT_EQ(q.herbs[static_cast<int>(Element::Hoa)], 1);

  State l = withJobs({PHUONG_HOANG});
  l.wound = 50;
  heal(l, 10);
  EXPECT_EQ(l.wound, 20);
  EXPECT_EQ(forgeMinutes(l), FORGE_MINUTES);
  EXPECT_EQ(forgeMinutes(withJobs({BACH_HO})), BACH_HO_FORGE_MINUTES);
  EXPECT_EQ(theLucMax(l), THE_LUC_MAX);
  EXPECT_EQ(theLucMax(withJobs({KY_LAN})), THE_LUC_MAX + THE_LUC_KY_LAN);
  // A beast in the Linh Thú Viên has no job.
  State v{};
  ASSERT_TRUE(addBeast(v, BANG_GIAO, Grade::Pham));
  EXPECT_TRUE(hasJob(v, BANG_GIAO));
  v.beasts[0].flags &= static_cast<uint8_t>(~BEAST_CONTRACTED);
  EXPECT_FALSE(hasJob(v, BANG_GIAO));
}

TEST(VanQuyenJobs, TuyetHoAndNganGiapTeInAFight) {
  State s = withJobs({THANH_LONG, HUYEN_VU});
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  EXPECT_EQ(captureChance(b), CAPTURE_BASE_PERCENT + THANH_LONG_CAPTURE_PERCENT);
  EXPECT_TRUE(b.guardQuarter);
}

TEST(VanQuyenCoDuyen, EachReadingDayAndABigOneEverySeventh) {
  State s{};
  s.rng = 99;
  constexpr uint32_t MONDAY = 20454;
  for (uint32_t d = 0; d < 6; ++d) {
    creditMinutes(s, 25, Element::Kim, MONDAY + d);
    EXPECT_EQ(s.coDuyen, CO_DUYEN_SMALL);
    EXPECT_TRUE(attention(s).coDuyen);
    CoDuyenReward r;
    ASSERT_TRUE(claimCoDuyen(s, r));
    EXPECT_FALSE(r.big);
    EXPECT_FALSE(claimCoDuyen(s, r));
  }
  CreditEvents events{};
  creditMinutes(s, 25, Element::Kim, MONDAY + 6, 100, &events);
  EXPECT_TRUE(events.coDuyen);
  EXPECT_EQ(s.streak, 7);
  EXPECT_EQ(s.coDuyen, CO_DUYEN_BIG);
  // Only once a day, and a waiting big one is not lowered.
  creditMinutes(s, 25, Element::Kim, MONDAY + 6);
  EXPECT_EQ(s.coDuyen, CO_DUYEN_BIG);
  CoDuyenReward r;
  ASSERT_TRUE(claimCoDuyen(s, r));
  EXPECT_TRUE(r.big);
}

TEST(VanQuyenCoDuyen, RewardsComeInTheirShares) {
  State s{};
  s.rng = 4242;
  s.realm = 2;
  int kinds[4] = {};
  for (int i = 0; i < 400; ++i) {
    s.coDuyen = CO_DUYEN_SMALL;
    CoDuyenReward r;
    ASSERT_TRUE(claimCoDuyen(s, r));
    ++kinds[static_cast<int>(r.kind)];
    s.herbs[0] = s.herbs[1] = s.herbs[2] = s.herbs[3] = s.herbs[4] = 0;
    for (uint8_t& n : s.eggBag) n = 0;
    for (uint8_t& n : s.phapBao) n = 0;
  }
  EXPECT_NEAR(kinds[0], 200, 40);
  EXPECT_NEAR(kinds[1], 80, 30);
  EXPECT_NEAR(kinds[2], 60, 25);
  EXPECT_NEAR(kinds[3], 60, 25);
  EXPECT_GT(s.linhThach, 0u);
}

TEST(VanQuyenBiCanh, OpensAtTrucCoWithAFixedLayout) {
  State s{};
  s.rng = 5;
  EXPECT_FALSE(enterBiCanh(s, Element::Kim));
  s.realm = BI_CANH_MIN_REALM;
  ASSERT_TRUE(enterBiCanh(s, Element::Thuy));
  EXPECT_FALSE(enterBiCanh(s, Element::Kim));  // one at a time
  EXPECT_EQ(biCanhElement(s), Element::Thuy);
  int counts[7] = {};
  for (uint8_t i = 0; i < BI_CANH_TILES; ++i) ++counts[static_cast<int>(biCanhTile(s, i))];
  EXPECT_EQ(counts[static_cast<int>(Tile::Start)], 1);
  EXPECT_EQ(counts[static_cast<int>(Tile::Boss)], 1);
  EXPECT_EQ(counts[static_cast<int>(Tile::YeuThu)], BI_CANH_YEU_THU_TILES);
  EXPECT_EQ(counts[static_cast<int>(Tile::Herb)], BI_CANH_HERB_TILES);
  EXPECT_EQ(counts[static_cast<int>(Tile::Chest)], BI_CANH_CHEST_TILES);
  EXPECT_EQ(counts[static_cast<int>(Tile::Spring)], BI_CANH_SPRING_TILES);
  EXPECT_EQ(biCanhTile(s, 0), Tile::Start);
  EXPECT_EQ(biCanhTile(s, BI_CANH_TILES - 1), Tile::Boss);
  // The fog: the start, its neighbours and the yêu vương's gate.
  EXPECT_TRUE(tileVisible(s, 0));
  EXPECT_TRUE(tileVisible(s, 1));
  EXPECT_TRUE(tileVisible(s, BI_CANH_COLS));
  EXPECT_FALSE(tileVisible(s, 2 * BI_CANH_COLS + 2));
  EXPECT_TRUE(tileVisible(s, BI_CANH_TILES - 1));
  // The same seed gives the same map; a yêu thú tile keeps its beast.
  uint8_t sp1 = 0, sp2 = 0;
  Grade g1, g2;
  const int yt = findTile(s, Tile::YeuThu);
  tileYeuThu(s, static_cast<uint8_t>(yt), sp1, g1);
  tileYeuThu(s, static_cast<uint8_t>(yt), sp2, g2);
  EXPECT_EQ(sp1, sp2);
  EXPECT_EQ(speciesElement(sp1), Element::Thuy);
  EXPECT_TRUE(abandonBiCanh(s));
  EXPECT_FALSE(inBiCanh(s));
}

TEST(VanQuyenBiCanh, StepsCostTheLucAndTilesGiveOnce) {
  State s = withJobs({});
  ASSERT_TRUE(enterBiCanh(s, Element::Moc));
  s.theLuc = 10;
  EXPECT_EQ(stepBiCanh(s, Direction::Up).result, StepResult::Blocked);
  EXPECT_EQ(s.theLuc, 10);
  const int herb = findTile(s, Tile::Herb);
  ASSERT_GE(herb, 0);
  const Direction d = standNextTo(s, static_cast<uint8_t>(herb));
  const StepOutcome o = stepBiCanh(s, d);
  ASSERT_EQ(o.result, StepResult::Moved);
  EXPECT_TRUE(o.firstVisit);
  EXPECT_GE(o.herbs, 1);
  EXPECT_EQ(s.herbs[static_cast<int>(Element::Moc)], o.herbs);
  EXPECT_EQ(s.theLuc, 10 - BI_CANH_STEP_COST);
  EXPECT_EQ(s.biCanhPos, herb);
  EXPECT_TRUE(tileVisited(s, static_cast<uint8_t>(herb)));
  s.theLuc = 1;
  const StepOutcome tired = stepBiCanh(s, Direction::Up);
  if (herb >= BI_CANH_COLS) EXPECT_EQ(tired.result, StepResult::NoTheLuc);
  // Phong Lang: a step costs 1.
  State p = withJobs({PHONG_LANG});
  EXPECT_EQ(stepCost(p), 1);
}

TEST(VanQuyenBiCanh, ChestsShowWithKimThuAndSpringsHeal) {
  State s = withJobs({KIM_THU});
  ASSERT_TRUE(enterBiCanh(s, Element::Kim));
  const int chest = findTile(s, Tile::Chest);
  ASSERT_GE(chest, 0);
  EXPECT_TRUE(tileVisible(s, static_cast<uint8_t>(chest)));
  s.theLuc = 50;
  State spring = s;  // a copy: standing next to one tile can visit the other
  const StepOutcome o = stepBiCanh(s, standNextTo(s, static_cast<uint8_t>(chest)));
  ASSERT_EQ(o.result, StepResult::Moved);
  EXPECT_TRUE(o.linhThach > 0 || o.phapBao > 0 || o.egg > 0);

  const int at = findTile(spring, Tile::Spring);
  ASSERT_GE(at, 0);
  spring.wound = 50;
  spring.beasts[0].wound = 100;
  spring.beasts[0].flags |= BEAST_FAINTED;
  const StepOutcome h = stepBiCanh(spring, standNextTo(spring, static_cast<uint8_t>(at)));
  ASSERT_EQ(h.result, StepResult::Moved);
  EXPECT_TRUE(h.healed);
  EXPECT_EQ(spring.wound, 20);
  EXPECT_EQ(spring.beasts[0].wound, 70);
}

TEST(VanQuyenBiCanh, AYeuThuTileIsFoughtForAndTheYeuVuongClosesTheMap) {
  State s = withJobs({KIM_THU});
  ASSERT_TRUE(enterBiCanh(s, Element::Hoa));
  s.theLuc = 50;
  const int yt = findTile(s, Tile::YeuThu);
  const Direction d = standNextTo(s, static_cast<uint8_t>(yt));
  const uint8_t from = s.biCanhPos;
  const StepOutcome o = stepBiCanh(s, d);
  ASSERT_EQ(o.result, StepResult::Fight);
  EXPECT_EQ(s.biCanhPos, from);  // the fight decides
  Battle b;
  ASSERT_TRUE(startBiCanhFight(s, o.target, b));
  EXPECT_EQ(b.kind, BattleKind::BiCanh);
  flee(b);
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(s.biCanhPos, from);
  EXPECT_FALSE(tileVisited(s, o.target));
  ASSERT_TRUE(startBiCanhFight(s, o.target, b));
  b.enemy.hp = 1;
  b.cultivator.hp = b.cultivator.stats.hp;
  for (int i = 0; i < 3 && b.outcome == Outcome::Ongoing; ++i) playTurn(b, s, 0, Command::TroCong);
  ASSERT_EQ(b.outcome, Outcome::Won);
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(s.biCanhPos, o.target);
  EXPECT_TRUE(tileVisited(s, o.target));
  EXPECT_GT(reward.linhThach, 0u);

  // The yêu vương.
  const StepOutcome gate = stepBiCanh(s, standNextTo(s, BI_CANH_TILES - 1));
  ASSERT_EQ(gate.result, StepResult::Boss);
  ASSERT_TRUE(startYeuVuong(s, b));
  EXPECT_EQ(b.kind, BattleKind::YeuVuong);
  EXPECT_EQ(b.enemy.element, Element::Hoa);
  EXPECT_EQ(b.enemy.stats.hp, realmStats(s.realm + 1, 0).hp * YEU_VUONG_PERCENT / 100);
  EXPECT_FALSE(captureAllowed(s, b));
  const uint32_t stones = s.linhThach;
  const uint16_t dan = s.yeuDan;
  b.enemy.hp = 1;
  for (int i = 0; i < 3 && b.outcome == Outcome::Ongoing; ++i) playTurn(b, s, 0, Command::TroCong);
  ASSERT_EQ(b.outcome, Outcome::Won);
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_TRUE(reward.biCanhDone);
  EXPECT_EQ(s.linhThach, stones + YEU_VUONG_LINH_THACH);
  EXPECT_EQ(s.yeuDan, dan + YEU_VUONG_YEU_DAN);
  ASSERT_NE(reward.phapBao, 0);
  EXPECT_EQ(phapBaoElement(reward.phapBao - 1), Element::Hoa);
  EXPECT_EQ(phapBaoGrade(reward.phapBao - 1), YEU_VUONG_PHAP_BAO_GRADE);
  EXPECT_EQ(s.biCanhWins, 1);
  EXPECT_FALSE(inBiCanh(s));
}

TEST(VanQuyenBiCanh, SaveV9KeepsItAndV8StillLoads) {
  State s = withJobs({KIM_THU});
  ASSERT_TRUE(enterBiCanh(s, Element::Tho));
  s.theLuc = 77;
  s.biCanhPos = 13;
  s.biCanhVisited[1] = 0xA5;
  s.biCanhWins = 4;
  s.coDuyen = CO_DUYEN_BIG;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.theLuc, 77);
  EXPECT_EQ(back.biCanh, s.biCanh);
  EXPECT_EQ(back.biCanhSeed, s.biCanhSeed);
  EXPECT_EQ(back.biCanhPos, 13);
  EXPECT_EQ(back.biCanhVisited[1], 0xA5);
  EXPECT_EQ(back.biCanhWins, 4);
  EXPECT_EQ(back.coDuyen, CO_DUYEN_BIG);

  uint8_t v8[SAVE_V8_BYTES];
  std::memcpy(v8, bytes, SAVE_V8_BYTES - 4);
  rewriteVersion(v8, SAVE_V8_BYTES, 8, SAVE_PAYLOAD_V8_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v8, sizeof(v8), old));
  EXPECT_EQ(old.theLuc, THE_LUC_MAX);
  EXPECT_EQ(old.biCanh, 0);
  EXPECT_EQ(old.coDuyen, CO_DUYEN_NONE);

  s.biCanhPos = BI_CANH_TILES;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

TEST(VanQuyenAlchemy, SaveV10KeepsTheLoDanAndOlderSavesGetThanhDong) {
  State s{};
  s.loDan = 2;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.loDan, 2);

  // A v9 save crafted at 80%: it keeps the Thanh Đồng Lò rather than drop to the new game's 60%.
  s.loDan = 0;
  encodeState(s, bytes);
  uint8_t v9[SAVE_V9_BYTES];
  std::memcpy(v9, bytes, SAVE_V9_BYTES - 4);
  rewriteVersion(v9, SAVE_V9_BYTES, 9, SAVE_PAYLOAD_V9_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v9, sizeof(v9), old));
  EXPECT_EQ(old.loDan, LO_DAN_OLD_SAVES);

  s.loDan = LO_DAN_COUNT;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

TEST(VanQuyenDaoTam, DonNgoRaisesTheRateAfterFortyFiveMinutes) {
  constexpr uint32_t DAY = 20500;
  State plain{};
  State s{};
  uint16_t session = 0;
  CreditEvents ev{};
  const uint32_t a = creditMinutes(plain, 40, Element::Kim, DAY, 100);
  const uint32_t b = creditMinutes(s, 40, Element::Kim, DAY, 100, &ev, &session);
  EXPECT_EQ(a, b);  // under DON_NGO_MINUTES: the same
  EXPECT_EQ(session, 40);
  EXPECT_FALSE(ev.donNgo);
  const uint8_t dao = s.daoTam;
  const uint32_t c = creditMinutes(plain, 10, Element::Kim, DAY, 100);
  const uint32_t d = creditMinutes(s, 10, Element::Kim, DAY, 100, &ev, &session);
  EXPECT_TRUE(ev.donNgo);
  EXPECT_EQ(ev.donNgoLinhKhi, c * (DON_NGO_PERCENT - 100) / 100 / 2);  // 5 of the 10 minutes past 45
  EXPECT_GT(d, c);
  EXPECT_EQ(s.daoTam, dao + DAO_TAM_DON_NGO);
  EXPECT_EQ(s.donNgoDay, DAY);
  // A second đốn ngộ the same day raises the rate but not the đạo tâm again.
  session = 0;
  creditMinutes(s, 50, Element::Kim, DAY, 100, &ev, &session);
  EXPECT_TRUE(ev.donNgo);
  EXPECT_EQ(s.daoTam, dao + DAO_TAM_DON_NGO);
}

TEST(VanQuyenDaoTam, ReadingDaysRaiseItAndABrokenStreakLowersIt) {
  constexpr uint32_t DAY = 20500;
  State s{};
  EXPECT_EQ(s.daoTam, DAO_TAM_START);
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY);
  EXPECT_EQ(s.daoTam, DAO_TAM_START + DAO_TAM_READING_DAY);
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY + 1);
  EXPECT_EQ(s.daoTam, DAO_TAM_START + 2 * DAO_TAM_READING_DAY);
  // Two days missed, no bùa: -10, then the reading day's +2.
  s.bua = 0;
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY + 4);
  EXPECT_EQ(s.daoTam, DAO_TAM_START + 3 * DAO_TAM_READING_DAY - 2 * DAO_TAM_MISSED_DAY);
  // A bùa covers the missed day: nothing lost.
  const uint8_t before = s.daoTam;
  s.bua = 1;
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY + 6);
  EXPECT_EQ(s.daoTam, before + DAO_TAM_READING_DAY);
  // A long break costs at most DAO_TAM_MISSED_MAX.
  s.daoTam = 60;
  s.bua = 0;
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY + 60);
  EXPECT_EQ(s.daoTam, 60 - DAO_TAM_MISSED_MAX + DAO_TAM_READING_DAY);
}

TEST(VanQuyenDaoTam, TamMaComesBeforeEveryThirdRealm) {
  State s{};
  s.realm = 2;  // Kết Đan: Nguyên Anh is next
  s.linhKhi = realmThreshold(s, 3);
  s.booksFinished = quyenNeeded(s, 3);
  s.trialDays = trialFor(3).days;
  ASSERT_TRUE(canBreakthrough(s));
  ASSERT_TRUE(tamMaDue(s));
  EXPECT_FALSE(breakthrough(s));  // the tâm ma first

  s.daoTam = 100;
  EXPECT_EQ(tamMaPercent(s), TAM_MA_BASE_PERCENT - TAM_MA_DAO_TAM_STEP);
  s.daoTam = 50;
  EXPECT_EQ(tamMaPercent(s), TAM_MA_BASE_PERCENT - TAM_MA_DAO_TAM_STEP / 2);
  s.daoTam = 0;
  EXPECT_EQ(tamMaPercent(s), TAM_MA_BASE_PERCENT);

  Battle b;
  ASSERT_TRUE(startTribulation(s, b));
  EXPECT_EQ(b.kind, BattleKind::TamMa);
  EXPECT_EQ(b.enemy.stats.hp, cultivatorStats(s).hp * TAM_MA_BASE_PERCENT / 100);
  flee(b);
  EXPECT_EQ(b.outcome, Outcome::Lost);
  s.daoTam = 30;
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(s.daoTam, 30 - DAO_TAM_TAM_MA);
  EXPECT_EQ(s.trialDays, trialFor(3).days);  // the trial days stay
  EXPECT_TRUE(tamMaDue(s));

  ASSERT_TRUE(startTribulation(s, b));
  b.outcome = Outcome::Won;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_TRUE(reward.tamMaWon);
  EXPECT_FALSE(reward.brokeThrough);
  EXPECT_EQ(s.daoTam, 30);
  EXPECT_FALSE(tamMaDue(s));
  ASSERT_TRUE(startTribulation(s, b));
  EXPECT_EQ(b.kind, BattleKind::Tribulation);
  ASSERT_TRUE(breakthrough(s));
  EXPECT_EQ(s.realm, 3);
  EXPECT_EQ(s.tamMaDone, 0);

  // Into Hóa Thần (4): no tâm ma.
  s.linhKhi = realmThreshold(s, 4);
  s.booksFinished = quyenNeeded(s, 4);
  s.trialDays = trialFor(4).days;
  EXPECT_FALSE(tamMaDue(s));
}

TEST(VanQuyenDaoTam, SaveV11KeepsItAndV10StillLoads) {
  State s{};
  s.daoTam = 87;
  s.donNgoDay = 20501;
  s.tamMaDone = 6;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.daoTam, 87);
  EXPECT_EQ(back.donNgoDay, 20501u);
  EXPECT_EQ(back.tamMaDone, 6);

  uint8_t v10[SAVE_V10_BYTES];
  std::memcpy(v10, bytes, SAVE_V10_BYTES - 4);
  rewriteVersion(v10, SAVE_V10_BYTES, 10, SAVE_PAYLOAD_V10_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v10, sizeof(v10), old));
  EXPECT_EQ(old.daoTam, DAO_TAM_START);
  EXPECT_EQ(old.tamMaDone, 0);

  s.daoTam = DAO_TAM_MAX + 1;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// --- Tông môn (save v12) ---

namespace {

State sectMember(uint8_t rank = 1) {
  State s{};
  s.realm = 2;
  s.rng = 12345;
  s.sectRank = rank;
  return s;
}
}  // namespace

TEST(VanQuyenSect, JoinsFromTrucCo) {
  State s{};
  EXPECT_FALSE(canJoinSect(s));
  EXPECT_FALSE(joinSect(s));
  s.realm = SECT_JOIN_REALM;
  ASSERT_TRUE(joinSect(s));
  EXPECT_EQ(s.sectRank, 1);
  EXPECT_FALSE(joinSect(s));
}

TEST(VanQuyenSect, OneBoardAWeek) {
  State s = sectMember();
  EXPECT_FALSE(refreshQuests(s, 0));
  ASSERT_TRUE(refreshQuests(s, MONDAY));
  EXPECT_NE(s.quests[0].kind, s.quests[1].kind);
  EXPECT_EQ(s.quests[2].kind, static_cast<uint8_t>(QuestKind::Collect));
  EXPECT_EQ(s.quests[2].target, QUEST_COLLECT[1]);
  EXPECT_EQ(s.quests[2].arg % QUEST_ITEM_GRADES, QUEST_COLLECT_GRADE[1]);
  for (const Quest& q : s.quests) {
    EXPECT_EQ(q.tier, 1);
    EXPECT_GT(q.target, 0);
    EXPECT_NE(q.kind, static_cast<uint8_t>(QuestKind::YeuVuong));  // only from Chân truyền
  }
  s.donatedWeek = 20;
  EXPECT_FALSE(refreshQuests(s, MONDAY + 6));  // Sunday: same week
  EXPECT_EQ(s.donatedWeek, 20);
  EXPECT_TRUE(refreshQuests(s, MONDAY + 7));
  EXPECT_EQ(s.donatedWeek, 0);
  State outsider{};
  EXPECT_FALSE(refreshQuests(outsider, MONDAY));
}

TEST(VanQuyenSect, ReadingQuestCountsItsElementAndPaysOnce) {
  State s = sectMember();
  s.questWeek = weekOf(MONDAY);
  s.quests[0] = Quest{static_cast<uint8_t>(QuestKind::Read), static_cast<uint8_t>(Element::Hoa), 1, 0, 60, 0};
  creditMinutes(s, 30, Element::Kim, MONDAY);
  EXPECT_EQ(s.quests[0].progress, 0);
  creditMinutes(s, 40, Element::Hoa, MONDAY);
  EXPECT_EQ(s.quests[0].progress, 40);
  creditMinutes(s, 40, Element::Hoa, MONDAY);
  EXPECT_EQ(s.quests[0].progress, 60);
  EXPECT_TRUE(questDone(s.quests[0]));
  EXPECT_EQ(s.congHien, QUEST_REWARD[1]);
  creditMinutes(s, 40, Element::Hoa, MONDAY);
  EXPECT_EQ(s.congHien, QUEST_REWARD[1]);
  EXPECT_NE(s.sectNews & SECT_NEWS_DONE, 0);
}

TEST(VanQuyenSect, WinsCraftAndChestsCount) {
  State s = sectMember();
  s.quests[0] = Quest{static_cast<uint8_t>(QuestKind::Win), 0, 1, 0, 2, 0};
  s.quests[1] = Quest{static_cast<uint8_t>(QuestKind::Chest), 0, 1, 0, 3, 0};
  EXPECT_EQ(noteQuest(s, QuestKind::Win), 0);
  EXPECT_EQ(noteQuest(s, QuestKind::Win), 1);
  EXPECT_EQ(noteQuest(s, QuestKind::Chest, 3), 1);
  EXPECT_EQ(s.congHien, 2u * QUEST_REWARD[1]);
  State outsider{};
  outsider.quests[0] = s.quests[0];
  outsider.quests[0].flags = 0;
  outsider.quests[0].progress = 0;
  EXPECT_EQ(noteQuest(outsider, QuestKind::Win, 5), 0);
}

TEST(VanQuyenSect, CollectQuestTakesTheItems) {
  State s = sectMember();
  const uint8_t item = 1 * QUEST_ITEM_GRADES + 0;  // yêu cốt, Hạ phẩm
  s.quests[2] = Quest{static_cast<uint8_t>(QuestKind::Collect), item, 1, 0, 3, 0};
  s.questItems[item] = 2;
  EXPECT_FALSE(submitQuest(s, 2));
  s.questItems[item] = 4;
  ASSERT_TRUE(submitQuest(s, 2));
  EXPECT_EQ(s.questItems[item], 1);
  EXPECT_EQ(s.congHien, QUEST_COLLECT_REWARD[1]);
  EXPECT_FALSE(submitQuest(s, 2));
  EXPECT_FALSE(submitQuest(s, 0));  // not a Collect quest
}

TEST(VanQuyenSect, RanksNeedRealmAndCongHien) {
  State s = sectMember();
  s.realm = 1;
  addCongHien(s, 400);
  EXPECT_EQ(s.sectRank, 1);  // Nội môn needs Kết Đan
  s.realm = 2;
  EXPECT_EQ(promote(s), 1);
  EXPECT_EQ(s.sectRank, 2);
  s.realm = 9;
  addCongHien(s, 600);  // 1000 in all: Chân truyền
  EXPECT_EQ(s.sectRank, 3);
  addCongHien(s, 1500);
  EXPECT_EQ(s.sectRank, 4);
  EXPECT_EQ(s.congHien, 2500u);
  uint8_t realm;
  uint32_t total;
  EXPECT_FALSE(nextRankNeeds(s, realm, total));
}

TEST(VanQuyenSect, ShopSellsGradesByRank) {
  State s = sectMember();
  s.linhThach = 1000;
  EXPECT_TRUE(buyQuestItem(s, 0));
  EXPECT_EQ(s.linhThach, 1000u - QUEST_ITEM_PRICE[0]);
  EXPECT_FALSE(canBuyQuestItem(s, 1));  // Trung phẩm from Nội môn
  s.sectRank = 2;
  EXPECT_TRUE(buyQuestItem(s, 1));
  EXPECT_FALSE(canBuyQuestItem(s, 2));
  s.sectRank = 3;
  s.linhThach = QUEST_ITEM_PRICE[2] - 1;
  EXPECT_FALSE(buyQuestItem(s, 2));
  State outsider{};
  outsider.linhThach = 1000;
  EXPECT_FALSE(buyQuestItem(outsider, 0));
}

TEST(VanQuyenSect, DonationsStopAtTheWeeklyLimit) {
  State s = sectMember();
  s.questItems[2] = 5;  // Thượng phẩm: 25 each
  EXPECT_TRUE(donateQuestItem(s, 2));
  EXPECT_TRUE(donateQuestItem(s, 2));
  EXPECT_EQ(s.congHien, 50u);
  EXPECT_EQ(donateLeft(s), 0);
  EXPECT_FALSE(donateQuestItem(s, 2));
  EXPECT_EQ(s.questItems[2], 3);
  s.donatedWeek = DONATE_WEEK_MAX - 1;
  s.congHien = 0;
  EXPECT_TRUE(donateQuestItem(s, 2));  // the last point only
  EXPECT_EQ(s.congHien, 1u);
}

TEST(VanQuyenSect, DropsOnlyInTheSectAndTopGradeFromNguyenAnh) {
  const uint8_t always[QUEST_ITEM_GRADES] = {0, 0, 100};
  State s{};
  s.rng = 99;
  EXPECT_EQ(rollQuestItem(s, QuestItemKind::LinhMoc, always), 0);
  s = sectMember();
  EXPECT_EQ(rollQuestItem(s, QuestItemKind::LinhMoc, always), 0);  // Kết Đan: no Thượng phẩm
  s.realm = QUEST_ITEM_TOP_REALM;
  const uint8_t item = rollQuestItem(s, QuestItemKind::LinhMoc, always);
  EXPECT_EQ(item, 1 + 2 * QUEST_ITEM_GRADES + 2);
  EXPECT_EQ(s.questItems[item - 1], 1);
}

TEST(VanQuyenSect, SaveV12KeepsItAndV11StillLoads) {
  State s = sectMember(3);
  s.congHien = 1234;
  s.congHienTotal = 5678;
  s.questWeek = 2923;
  s.quests[1] = Quest{static_cast<uint8_t>(QuestKind::Chest), 0, 3, QUEST_DONE, 6, 6};
  s.questItems[8] = 7;
  s.donatedWeek = 33;
  s.sectNews = SECT_NEWS_RANK;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.sectRank, 3);
  EXPECT_EQ(back.congHien, 1234u);
  EXPECT_EQ(back.congHienTotal, 5678u);
  EXPECT_EQ(back.questWeek, 2923u);
  EXPECT_EQ(back.quests[1].kind, static_cast<uint8_t>(QuestKind::Chest));
  EXPECT_EQ(back.quests[1].tier, 3);
  EXPECT_TRUE(questDone(back.quests[1]));
  EXPECT_EQ(back.quests[1].progress, 6);
  EXPECT_EQ(back.questItems[8], 7);
  EXPECT_EQ(back.donatedWeek, 33);
  EXPECT_EQ(back.sectNews, SECT_NEWS_RANK);

  uint8_t v11[SAVE_V11_BYTES];
  std::memcpy(v11, bytes, SAVE_V11_BYTES - 4);
  rewriteVersion(v11, SAVE_V11_BYTES, 11, SAVE_PAYLOAD_V11_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v11, sizeof(v11), old));
  EXPECT_EQ(old.sectRank, 0);
  EXPECT_EQ(old.congHien, 0u);

  s.sectRank = SECT_RANK_COUNT;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

TEST(VanQuyenBiTich, LearnNeedsRankAndCongHien) {
  State s = sectMember(1);
  const uint8_t kim1 = biTichIndex(Element::Kim, 1);
  const uint8_t kim2 = biTichIndex(Element::Kim, 2);
  EXPECT_EQ(biTichElement(biTichIndex(Element::Tho, 3)), Element::Tho);
  EXPECT_EQ(biTichTang(biTichIndex(Element::Tho, 3)), 3);
  s.congHien = BI_TICH_COST[0] - 1;
  EXPECT_FALSE(canLearnBiTich(s, kim1));
  s.congHien = 1000;
  s.congHienTotal = 1000;
  EXPECT_FALSE(canLearnBiTich(s, kim2));  // tầng 2 from Nội môn
  ASSERT_TRUE(learnBiTich(s, kim1));
  EXPECT_EQ(s.congHien, 1000u - BI_TICH_COST[0]);
  EXPECT_EQ(s.congHienTotal, 1000u);  // spending does not lower the rank's count
  EXPECT_TRUE(biTichLearned(s, kim1));
  EXPECT_FALSE(learnBiTich(s, kim1));
  s.sectRank = 2;
  EXPECT_TRUE(learnBiTich(s, kim2));
  State outside{};
  outside.congHien = 1000;
  EXPECT_FALSE(canLearnBiTich(outside, kim1));
}

TEST(VanQuyenBiTich, WorksOnlyWhileItsRootIsHighEnough) {
  State s = sectMember(3);
  s.congHien = 5000;
  ASSERT_TRUE(learnBiTich(s, biTichIndex(Element::Moc, 2)));
  ASSERT_TRUE(learnBiTich(s, biTichIndex(Element::Moc, 3)));
  const uint8_t base = pillSuccessPercent(s);
  EXPECT_FALSE(biTichActive(s, Element::Moc, 2));
  s.rootLinhKhi[static_cast<uint8_t>(Element::Moc)] = BI_TICH_ROOT[1];
  EXPECT_TRUE(biTichActive(s, Element::Moc, 2));
  EXPECT_FALSE(biTichActive(s, Element::Moc, 3));
  EXPECT_EQ(pillSuccessPercent(s), base + BI_TICH_PILL_PERCENT);
  s.rootLinhKhi[static_cast<uint8_t>(Element::Moc)] = BI_TICH_ROOT[2];
  EXPECT_EQ(pillSuccessPercent(s), std::min<int>(base + 2 * BI_TICH_PILL_PERCENT, PILL_SUCCESS_MAX_PERCENT));
  // Chuyển thế keeps what was learned; the root starts over, so it rests.
  s.realm = LAST_REALM;
  ASSERT_TRUE(chuyenThe(s));
  EXPECT_TRUE(biTichLearned(s, biTichIndex(Element::Moc, 3)));
  EXPECT_FALSE(biTichActive(s, Element::Moc, 3));
  EXPECT_EQ(s.sectRank, 3);
}

TEST(VanQuyenBiTich, MoveTakesQuyenCuocsPlaceAndFitsTheEnemy) {
  State s = sectMember(1);
  s.congHien = 1000;
  s.encounters[0] = Encounter{YEU_THU_FIRST + 3 * YEU_THU_PER_ELEMENT + 1, 0};  // 1 + a Hỏa yêu thú
  ASSERT_EQ(speciesElement(s.encounters[0].species - 1), Element::Hoa);
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  EXPECT_EQ(b.moves[b.moveCount - 1].biTich, 0);  // nothing learned: Quyền cước
  ASSERT_TRUE(learnBiTich(s, biTichIndex(Element::Kim, 1)));
  ASSERT_TRUE(learnBiTich(s, biTichIndex(Element::Thuy, 1)));
  s.rootLinhKhi[static_cast<uint8_t>(Element::Kim)] = 9000;
  s.rootLinhKhi[static_cast<uint8_t>(Element::Thuy)] = BI_TICH_ROOT[0];
  ASSERT_TRUE(startEncounter(s, 0, b));
  const Move& m = b.moves[b.moveCount - 1];
  EXPECT_EQ(m.biTich, biTichIndex(Element::Thuy, 1) + 1);  // Thủy overcomes Hỏa
  EXPECT_EQ(m.element, Element::Thuy);
  EXPECT_EQ(m.power, BI_TICH_MOVE_POWER);
  char name[48];
  moveName(m, name, sizeof(name));
  EXPECT_STREQ(name, "Huyền Thủy Chỉ");
  // The Thủy root gone, its bí tịch rests; the Kim one is left, but Hỏa
  // overcomes Kim: Quyền cước stays.
  s.rootLinhKhi[static_cast<uint8_t>(Element::Thuy)] = 0;
  ASSERT_TRUE(startEncounter(s, 0, b));
  EXPECT_EQ(b.moves[b.moveCount - 1].biTich, 0);
  // Against a Mộc yêu thú (Kim overcomes it), the Kim move.
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1 * YEU_THU_PER_ELEMENT + 1, 0};
  ASSERT_TRUE(startEncounter(s, 0, b));
  EXPECT_EQ(b.moves[b.moveCount - 1].element, Element::Kim);
}

TEST(VanQuyenBiTich, PassivesChangeTheirSystems) {
  State s = sectMember(3);
  s.congHien = 10000;
  for (uint8_t i = 0; i < BI_TICH_COUNT; ++i) ASSERT_TRUE(learnBiTich(s, i));
  const uint8_t maxBefore = theLucMax(s);
  s.wound = 60;
  heal(s, 10);
  const uint8_t slowHeal = static_cast<uint8_t>(60 - s.wound);
  for (uint32_t& r : s.rootLinhKhi) r = BI_TICH_ROOT[2];
  EXPECT_EQ(theLucMax(s), maxBefore + THE_LUC_BI_TICH);
  s.wound = 60;
  heal(s, 10);
  EXPECT_EQ(60 - s.wound, slowHeal * BI_TICH_HEAL_PERCENT / 100);
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  EXPECT_EQ(b.hopKichRest, HOP_KICH_WAIT - 1);
  EXPECT_TRUE(b.hoaPower);
  // A won fight heals a little.
  b.outcome = Outcome::Won;
  b.cultivator.hp = b.cultivator.stats.hp / 2;
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_LE(s.wound, 50 - BI_TICH_WIN_HEAL + 1);
}

TEST(VanQuyenBiTich, SaveV13KeepsThemAndV12StillLoads) {
  State s = sectMember(2);
  s.biTich = 0x4321;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.biTich, 0x4321);
  uint8_t v12[SAVE_V12_BYTES];
  std::memcpy(v12, bytes, SAVE_V12_BYTES - 4);
  rewriteVersion(v12, SAVE_V12_BYTES, 12, SAVE_PAYLOAD_V12_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v12, sizeof(v12), old));
  EXPECT_EQ(old.biTich, 0);
  EXPECT_EQ(old.sectRank, 2);
  s.biTich = 0x8000;  // past the 15 bí tịch
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// Tông môn phase 3: a high-tầng công pháp fights only with linh căn enough.
TEST(VanQuyenCongPhapRoot, HighTangMovesNeedTheirLinhCan) {
  EXPECT_EQ(congPhapRootNeed(3), 0U);
  EXPECT_EQ(congPhapRootNeed(4), CONG_PHAP_ROOT_MID);
  EXPECT_EQ(congPhapRootNeed(6), CONG_PHAP_ROOT_MID);
  EXPECT_EQ(congPhapRootNeed(7), CONG_PHAP_ROOT_HIGH);
  State s = sectMember(1);
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  // Three books: tầng 8, 5 and 2; the hashes give their elements.
  uint32_t hashes[3] = {};
  const uint8_t tangs[3] = {8, 5, 2};
  for (uint8_t i = 0; i < 3; ++i) {
    hashes[i] = 100U + i;
    s.congPhap[i].bookHash = hashes[i];
    s.congPhap[i].tang = tangs[i];
  }
  for (uint32_t& root : s.rootLinhKhi) root = 0;
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  ASSERT_EQ(b.moveCount, 2);  // only the tầng-2 book, then Quyền cước
  EXPECT_EQ(b.moves[0].tang, 2);
  // The tầng-5 book's root at 2,000: it joins; the tầng-8 one still waits.
  s.rootLinhKhi[static_cast<uint8_t>(elementForHash(hashes[1]))] = CONG_PHAP_ROOT_MID;
  ASSERT_TRUE(startEncounter(s, 0, b));
  ASSERT_EQ(b.moveCount, 3);
  EXPECT_EQ(b.moves[0].tang, 5);
  s.rootLinhKhi[static_cast<uint8_t>(elementForHash(hashes[0]))] = CONG_PHAP_ROOT_HIGH;
  ASSERT_TRUE(startEncounter(s, 0, b));
  ASSERT_EQ(b.moveCount, 4);
  EXPECT_EQ(b.moves[0].tang, 8);
  EXPECT_EQ(b.moves[3].biTich, 0);  // Quyền cước always there
  EXPECT_EQ(b.moves[3].hasElement, false);
}

// Tiết khí and lễ (docs/development/vanquyen-tiet-khi.md).
namespace {
DayContext season(const Element e, const Festival f = Festival::None, const bool termDay = false) {
  DayContext d;
  d.known = true;
  d.season = e;
  d.festival = f;
  d.termDay = termDay;
  return d;
}
}  // namespace

TEST(VanQuyenTietKhi, SeasonsFollowTheSun) {
  EXPECT_EQ(seasonElement(0.0), Element::Moc);     // Xuân phân
  EXPECT_EQ(seasonElement(320.0), Element::Moc);   // after Lập xuân
  EXPECT_EQ(seasonElement(26.0), Element::Moc);    // 19 deg before Lập hạ
  EXPECT_EQ(seasonElement(30.0), Element::Tho);    // tứ quý
  EXPECT_EQ(seasonElement(45.0), Element::Hoa);    // Lập hạ
  EXPECT_EQ(seasonElement(120.0), Element::Tho);
  EXPECT_EQ(seasonElement(180.0), Element::Kim);   // Thu phân
  EXPECT_EQ(seasonElement(220.0), Element::Tho);
  EXPECT_EQ(seasonElement(260.0), Element::Thuy);  // Đại tuyết
  EXPECT_EQ(seasonElement(300.0), Element::Tho);   // Đại hàn
  EXPECT_EQ(seasonElement(315.0), Element::Moc);
  // About 73 days each over a year.
  int days[ELEMENT_COUNT] = {};
  for (int d = 0; d < 365; ++d) ++days[static_cast<uint8_t>(seasonElement(d * 360.0 / 365.25))];
  for (const int n : days) {
    EXPECT_GE(n, 70);
    EXPECT_LE(n, 76);
  }
}

TEST(VanQuyenTietKhi, FestivalsAndTheirLinhKhi) {
  EXPECT_EQ(festivalOf(1, 1, false), Festival::Tet);
  EXPECT_EQ(festivalOf(3, 1, false), Festival::Tet);
  EXPECT_EQ(festivalOf(4, 1, false), Festival::None);
  EXPECT_EQ(festivalOf(15, 1, false), Festival::NguyenTieu);
  EXPECT_EQ(festivalOf(10, 3, false), Festival::GioTo);
  EXPECT_EQ(festivalOf(5, 5, false), Festival::DoanNgo);
  EXPECT_EQ(festivalOf(15, 7, false), Festival::VuLan);
  EXPECT_EQ(festivalOf(15, 8, false), Festival::TrungThu);
  EXPECT_EQ(festivalOf(23, 12, false), Festival::OngTao);
  EXPECT_EQ(festivalOf(15, 8, true), Festival::None);  // never in a leap month
  EXPECT_EQ(lunarDatePercent(2, 1, false), LUNAR_BONUS_PERCENT);
  EXPECT_EQ(lunarDatePercent(15, 1, false), FESTIVAL_DOUBLE_PERCENT);
  EXPECT_EQ(lunarDatePercent(15, 8, false), FESTIVAL_DOUBLE_PERCENT);
  EXPECT_EQ(lunarDatePercent(15, 8, true), LUNAR_BONUS_PERCENT);  // a leap rằm is still a rằm
  EXPECT_EQ(lunarDatePercent(1, 4, false), LUNAR_BONUS_PERCENT);
  EXPECT_EQ(lunarDatePercent(10, 3, false), 100);
}

TEST(VanQuyenTietKhi, ABookOfTheSeasonEarnsMoreAndNoneEarnsLess) {
  State plain{};
  const uint32_t base = creditMinutes(plain, 30, Element::Thuy, 0);
  State inSeason{};
  inSeason.today = season(Element::Thuy);
  EXPECT_EQ(creditMinutes(inSeason, 30, Element::Thuy, 0), base * SEASON_BONUS_PERCENT / 100);
  EXPECT_EQ(inSeason.rootLinhKhi[static_cast<uint8_t>(Element::Thuy)], base * SEASON_BONUS_PERCENT / 100);
  // Thủy overcomes Hỏa: a Hỏa book in the Thủy season earns as ever.
  State overcome{};
  overcome.today = season(Element::Thuy);
  EXPECT_EQ(creditMinutes(overcome, 30, Element::Hoa, 0), base);
}

TEST(VanQuyenTietKhi, SomeYeuThuComeFromTheSeason) {
  State s{};
  s.rng = 4242;
  s.today = season(Element::Thuy);
  int fromSeason = 0;
  int total = 0;
  for (int i = 0; i < 4000; ++i) {
    creditMinutes(s, ENCOUNTER_ROLL_MINUTES, Element::Kim, 0);
    while (encounterCount(s) > 0) {
      const Element e = speciesElement(s.encounters[0].species - 1);
      EXPECT_TRUE(e == Element::Kim || e == Element::Thuy);
      fromSeason += e == Element::Thuy;
      ++total;
      removeEncounter(s, 0);
    }
  }
  ASSERT_GT(total, 300);
  EXPECT_NEAR(fromSeason * 100.0 / total, SEASON_ENCOUNTER_PERCENT, 5.0);
}

TEST(VanQuyenTietKhi, GiaoTietAndFestivalsGiveTheirGifts) {
  constexpr uint32_t MONDAY = 20454;
  // A giao tiết: the first reading of the day brings a big cơ duyên.
  State s{};
  s.rng = 7;
  s.today = season(Element::Kim, Festival::None, true);
  creditMinutes(s, 25, Element::Kim, MONDAY);
  EXPECT_EQ(s.coDuyen, CO_DUYEN_BIG);
  // Giỗ Tổ too; an ordinary day not.
  State g{};
  g.rng = 7;
  g.today = season(Element::Kim, Festival::GioTo);
  creditMinutes(g, 25, Element::Kim, MONDAY);
  EXPECT_EQ(g.coDuyen, CO_DUYEN_BIG);
  State o{};
  o.rng = 7;
  o.today = season(Element::Kim);
  creditMinutes(o, 25, Element::Kim, MONDAY);
  EXPECT_EQ(o.coDuyen, CO_DUYEN_SMALL);
  // Vu Lan: reading steadies the đạo tâm.
  State v{};
  v.rng = 7;
  v.today = season(Element::Kim, Festival::VuLan);
  const uint8_t before = v.daoTam;
  creditMinutes(v, 25, Element::Kim, MONDAY);
  EXPECT_GE(v.daoTam, before + VU_LAN_DAO_TAM);
  // Ông Táo: pills.
  State p{};
  const uint8_t usual = pillSuccessPercent(p);
  p.today = season(Element::Kim, Festival::OngTao);
  EXPECT_EQ(pillSuccessPercent(p), usual + ONG_TAO_PILL_PERCENT);
}

TEST(VanQuyenTietKhi, DoanNgoDoublesTheLinhThachOfAWin) {
  State s = withBeast(0, Grade::Pham);
  s.today = season(Element::Hoa, Festival::DoanNgo);
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  Battle b;
  ASSERT_TRUE(startEncounter(s, 0, b));
  for (int i = 0; i < 100 && b.outcome == Outcome::Ongoing; ++i) playTurn(b, s, 0, Command::TroCong);
  ASSERT_EQ(b.outcome, Outcome::Won);
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(reward.linhThach, winLinhThach(0) * DOAN_NGO_LINH_THACH_TIMES);
}

// --- Linh điền (docs/development/vanquyen-linh-dien.md) ---

namespace {
State farmer(const uint8_t realm = 1) {
  State s{};
  s.realm = realm;
  for (uint8_t& n : s.herbs) n = 10;
  return s;
}
// A day that is (or is not) a bad day for `plant`, from `from` on.
uint32_t dayWhere(const Element plant, const bool bad, uint32_t from = 21000) {
  while (fieldBadDay(from, plant) != bad) ++from;
  return from;
}
}  // namespace

TEST(VanQuyenField, PlotsOpenByRealmAndAllAfterPhiThang) {
  State s{};
  EXPECT_EQ(fieldPlots(s), 0);
  EXPECT_FALSE(plantField(s, 0, Element::Kim));
  s.realm = 1;
  EXPECT_EQ(fieldPlots(s), 1);
  s.realm = 3;
  EXPECT_EQ(fieldPlots(s), 2);
  s.realm = 5;
  EXPECT_EQ(fieldPlots(s), 3);
  s.realm = 0;
  s.lives = 1;
  EXPECT_EQ(fieldPlots(s), 3);
}

TEST(VanQuyenField, SeasonsFeedMatchAndOvercome) {
  EXPECT_EQ(fieldSeasonFor(Element::Thuy, Element::Moc), FieldSeason::Feeds);
  EXPECT_EQ(fieldSeasonFor(Element::Moc, Element::Moc), FieldSeason::Same);
  EXPECT_EQ(fieldSeasonFor(Element::Kim, Element::Moc), FieldSeason::Overcomes);
  EXPECT_EQ(fieldSeasonFor(Element::Hoa, Element::Moc), FieldSeason::Plain);
  EXPECT_EQ(fieldBadSeason(Element::Hoa), Element::Thuy);
  EXPECT_EQ(fieldBadSeason(Element::Kim), Element::Hoa);
  EXPECT_EQ(fieldBadSeason(Element::Thuy), Element::Tho);
  EXPECT_EQ(fieldGoodSeason(Element::Tho), Element::Hoa);
  // About one day in three is bad.
  unsigned bad = 0;
  for (uint32_t d = 20000; d < 23000; ++d) bad += fieldBadDay(d, Element::Moc) ? 1 : 0;
  EXPECT_GT(bad, 900U);
  EXPECT_LT(bad, 1100U);
  // Each element has its own bad days: Kim and Hỏa together about one day in nine.
  unsigned both = 0;
  for (uint32_t d = 20000; d < 23000; ++d) both += fieldBadDay(d, Element::Kim) && fieldBadDay(d, Element::Hoa) ? 1 : 0;
  EXPECT_GT(both, 230U);
  EXPECT_LT(both, 430U);
}

TEST(VanQuyenField, PlantGrowAndHarvest) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Hoa));
  EXPECT_EQ(s.herbs[3], 9);
  EXPECT_FALSE(plantField(s, 0, Element::Kim));  // taken
  EXPECT_FALSE(plantField(s, 1, Element::Kim));  // not open
  // A Kim book, no season known: the plain rate.
  creditMinutes(s, FIELD_GROW_MINUTES - 10, Element::Kim, 0);
  EXPECT_FALSE(plotRipe(s, 0));
  FieldHarvest h;
  EXPECT_FALSE(harvestField(s, 0, h));
  creditMinutes(s, 10, Element::Kim, 0);
  ASSERT_TRUE(plotRipe(s, 0));
  const uint8_t before = s.herbs[3];
  ASSERT_TRUE(harvestField(s, 0, h));
  EXPECT_EQ(h.herbs, FIELD_HARVEST);
  EXPECT_EQ(s.herbs[3], before + FIELD_HARVEST);
  EXPECT_FALSE(plotPlanted(s, 0));
}

TEST(VanQuyenField, ItsBookAndAFeedingSeasonGrowFaster) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Moc));
  growField(s, 100, Element::Moc);  // its own element: x1.5
  EXPECT_EQ(s.field[0].growth, 300);
  s.today = DayContext{};
  s.today.known = true;
  s.today.season = Element::Thuy;   // feeds Mộc
  growField(s, 10, Element::Kim);   // x1.5
  EXPECT_EQ(s.field[0].growth, 330);
  growField(s, 10, Element::Moc);   // both: x2
  EXPECT_EQ(s.field[0].growth, 370);
  growField(s, 1000, Element::Moc);
  EXPECT_EQ(s.field[0].growth, FIELD_GROW_UNITS);
}

TEST(VanQuyenField, OwnSeasonGivesOneMore) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Kim));
  growField(s, FIELD_GROW_MINUTES, Element::Tho);
  s.today.known = true;
  s.today.season = Element::Kim;
  EXPECT_EQ(plotYield(s, 0), FIELD_HARVEST + FIELD_SAME_SEASON_EXTRA);
}

TEST(VanQuyenField, BadDayWiltsAnUnkeptPlant) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Hoa));
  s.today.known = true;
  s.today.season = Element::Thuy;  // overcomes Hỏa: sương giá
  const uint32_t bad = dayWhere(Element::Hoa, true);
  settleField(s, bad);
  EXPECT_TRUE(plotAtRisk(s, 0));
  Attention a = attention(s);
  EXPECT_TRUE(a.field);
  // A Kim book that day does not keep it.
  creditMinutes(s, 30, Element::Kim, bad);
  EXPECT_TRUE(plotAtRisk(s, 0));
  settleField(s, bad + 1);
  EXPECT_TRUE(plotWilted(s, 0));
  EXPECT_EQ(s.field[0].wiltDay, bad);
  // Ripe and wilted: half.
  growField(s, FIELD_GROW_MINUTES, Element::Kim);
  s.today.season = Element::Kim;
  EXPECT_EQ(plotYield(s, 0), FIELD_HARVEST / 2);
}

TEST(VanQuyenField, ReadingItsElementKeepsItAndCuresIt) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Hoa));
  s.today.known = true;
  s.today.season = Element::Thuy;
  const uint32_t bad = dayWhere(Element::Hoa, true);
  creditMinutes(s, FIELD_GUARD_MINUTES, Element::Hoa, bad);
  EXPECT_FALSE(plotAtRisk(s, 0));
  settleField(s, bad + 1);
  EXPECT_FALSE(plotWilted(s, 0));
  // Wilted later: 30 minutes of Hỏa in pieces cure it.
  const uint32_t bad2 = dayWhere(Element::Hoa, true, bad + 1);
  settleField(s, bad2);
  settleField(s, bad2 + 1);
  ASSERT_TRUE(plotWilted(s, 0));
  growField(s, FIELD_CURE_MINUTES - 5, Element::Hoa);
  EXPECT_TRUE(plotWilted(s, 0));
  growField(s, 5, Element::Hoa);
  EXPECT_FALSE(plotWilted(s, 0));
}

TEST(VanQuyenField, HuyenQuyKeepsTheFirstPlot) {
  State s = farmer(3);
  ASSERT_TRUE(addBeast(s, HUYEN_QUY, Grade::Pham));
  ASSERT_TRUE(contractBeast(s, 0) || (s.beasts[0].flags & BEAST_CONTRACTED) != 0);
  ASSERT_TRUE(plantField(s, 0, Element::Hoa));
  ASSERT_TRUE(plantField(s, 1, Element::Hoa));
  s.today.known = true;
  s.today.season = Element::Thuy;
  const uint32_t bad = dayWhere(Element::Hoa, true);
  settleField(s, bad);
  EXPECT_FALSE(plotAtRisk(s, 0));
  EXPECT_TRUE(plotAtRisk(s, 1));
  settleField(s, bad + 1);
  EXPECT_FALSE(plotWilted(s, 0));
  EXPECT_TRUE(plotWilted(s, 1));
}

TEST(VanQuyenField, GoodDaysOtherSeasonsAndUnseenDaysDoNothing) {
  // Each case: one seen day, then the next day settles it.
  const auto wiltsAfter = [](const Element season, const bool known, const uint32_t day, const uint32_t next) {
    State s = farmer();
    EXPECT_TRUE(plantField(s, 0, Element::Hoa));
    s.today.known = known;
    s.today.season = season;
    settleField(s, day);
    settleField(s, next);
    return plotWilted(s, 0);
  };
  const uint32_t good = dayWhere(Element::Hoa, false);
  const uint32_t bad = dayWhere(Element::Hoa, true);
  EXPECT_TRUE(wiltsAfter(Element::Thuy, true, bad, bad + 1));
  EXPECT_FALSE(wiltsAfter(Element::Thuy, true, good, good + 1));
  // A bad day in a season that does not overcome Hỏa.
  EXPECT_FALSE(wiltsAfter(Element::Moc, true, bad, bad + 1));
  EXPECT_FALSE(wiltsAfter(Element::Hoa, true, bad, bad + 1));
  // Unknown clock: no weather.
  EXPECT_FALSE(wiltsAfter(Element::Thuy, false, bad, bad + 1));
  // Days the game never saw (bad ones among them) leave the plant alone.
  EXPECT_FALSE(wiltsAfter(Element::Thuy, true, good, good + 40));
}

TEST(VanQuyenField, AWiltedPlantDiesAfterFifteenDays) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Hoa));
  s.today.known = true;
  s.today.season = Element::Thuy;
  const uint32_t bad = dayWhere(Element::Hoa, true);
  settleField(s, bad);
  settleField(s, bad + 1);
  ASSERT_TRUE(plotWilted(s, 0));
  EXPECT_EQ(plotDaysLeft(s, 0, bad + 1), FIELD_DEATH_DAYS - 1);
  settleField(s, bad + FIELD_DEATH_DAYS - 1);
  EXPECT_TRUE(plotPlanted(s, 0));
  settleField(s, bad + FIELD_DEATH_DAYS);
  EXPECT_FALSE(plotPlanted(s, 0));
}

TEST(VanQuyenField, UprootFullStoreAndChuyenThe) {
  State s = farmer();
  ASSERT_TRUE(plantField(s, 0, Element::Tho));
  EXPECT_TRUE(uprootField(s, 0));
  EXPECT_FALSE(uprootField(s, 0));
  EXPECT_EQ(s.herbs[4], 9);  // the seed is not given back
  ASSERT_TRUE(plantField(s, 0, Element::Tho));
  growField(s, FIELD_GROW_MINUTES, Element::Kim);
  s.herbs[4] = HERB_MAX - 1;
  FieldHarvest h;
  ASSERT_TRUE(harvestField(s, 0, h));
  EXPECT_EQ(h.herbs, 1);
  EXPECT_EQ(s.herbs[4], HERB_MAX);
  // The plants stay through chuyển thế, and every plot stays open.
  ASSERT_TRUE(plantField(s, 0, Element::Kim));
  s.realm = LAST_REALM;
  ASSERT_TRUE(chuyenThe(s));
  EXPECT_TRUE(plotPlanted(s, 0));
  EXPECT_EQ(fieldPlots(s), FIELD_PLOTS);
}

TEST(VanQuyenField, HarvestDropsLinhMocInTheSect) {
  State s = sectMember(1);
  for (uint8_t& n : s.herbs) n = 10;
  unsigned items = 0;
  for (int i = 0; i < 200; ++i) {
    ASSERT_TRUE(plantField(s, 0, Element::Moc));
    growField(s, FIELD_GROW_MINUTES, Element::Kim);
    FieldHarvest h;
    ASSERT_TRUE(harvestField(s, 0, h));
    items += h.questItem != 0 ? 1 : 0;
    s.herbs[1] = 10;
  }
  EXPECT_GT(items, 40U);
  EXPECT_LT(items, 120U);
}

TEST(VanQuyenField, SaveV14KeepsItAndV13StillLoads) {
  State s = farmer(3);
  ASSERT_TRUE(plantField(s, 1, Element::Thuy));
  s.field[1].growth = 123;
  s.field[1].flags = FIELD_WILTED;
  s.field[1].cure = 7;
  s.field[1].wiltDay = 20500;
  s.fieldDay = 20501;
  s.fieldSeason = 3;
  s.fieldGuard[2] = 9;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.field[1].element, 3);
  EXPECT_EQ(back.field[1].growth, 123);
  EXPECT_EQ(back.field[1].flags, FIELD_WILTED);
  EXPECT_EQ(back.field[1].cure, 7);
  EXPECT_EQ(back.field[1].wiltDay, 20500U);
  EXPECT_EQ(back.fieldDay, 20501U);
  EXPECT_EQ(back.fieldSeason, 3);
  EXPECT_EQ(back.fieldGuard[2], 9);
  uint8_t v13[SAVE_V13_BYTES];
  std::memcpy(v13, bytes, SAVE_V13_BYTES - 4);
  rewriteVersion(v13, SAVE_V13_BYTES, 13, SAVE_PAYLOAD_V13_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v13, sizeof(v13), old));
  EXPECT_FALSE(plotPlanted(old, 1));
  EXPECT_EQ(old.fieldDay, 0U);
  s.field[0].element = ELEMENT_COUNT + 1;  // no such element
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// Trận pháp (docs/development/vanquyen-tran-phap.md).
TEST(VanQuyenFormation, BoughtInOrderByRealmWithLinhThach) {
  State s{};
  s.linhThach = 10000;
  EXPECT_FALSE(canBuyFormation(s, Formation::TuLinh));  // Luyện Khí
  s.realm = 1;
  ASSERT_TRUE(buyFormation(s, Formation::TuLinh));
  EXPECT_EQ(s.linhThach, 10000U - FORMATION_PRICE[0][0]);
  EXPECT_EQ(formationLevel(s, Formation::TuLinh), 1);
  EXPECT_FALSE(canBuyFormation(s, Formation::TuLinh));  // level 2 needs Nguyên Anh
  EXPECT_EQ(formationNextRealm(s, Formation::TuLinh), 3);
  EXPECT_FALSE(canBuyFormation(s, Formation::ThanhTam));  // Kết Đan
  s.realm = 5;
  ASSERT_TRUE(buyFormation(s, Formation::TuLinh));
  ASSERT_TRUE(buyFormation(s, Formation::TuLinh));
  EXPECT_EQ(formationLevel(s, Formation::TuLinh), 3);
  EXPECT_FALSE(buyFormation(s, Formation::TuLinh));  // all bought
  EXPECT_EQ(formationNextPrice(s, Formation::TuLinh), 0U);
  s.linhThach = FORMATION_PRICE[1][0] - 1;
  EXPECT_FALSE(buyFormation(s, Formation::HoSon));  // not enough
  EXPECT_EQ(s.linhThach, FORMATION_PRICE[1][0] - 1);
}

TEST(VanQuyenFormation, AfterChuyenTheALevelRunsFromItsRealmAgain) {
  State s{};
  s.realm = 5;
  s.formations[0] = 3;  // Tụ Linh 3
  s.formations[1] = 2;  // Hộ Sơn 2
  EXPECT_EQ(formationActive(s, Formation::TuLinh), 3);
  EXPECT_EQ(formationUpkeepPercent(s), 5 * FORMATION_UPKEEP_PERCENT);
  s.realm = 0;  // a new life
  EXPECT_EQ(formationActive(s, Formation::TuLinh), 0);
  EXPECT_EQ(formationUpkeepPercent(s), 0);
  s.realm = 3;
  EXPECT_EQ(formationActive(s, Formation::TuLinh), 2);
  EXPECT_EQ(formationActive(s, Formation::HoSon), 2);
  EXPECT_EQ(formationLevel(s, Formation::TuLinh), 3);
  // Still bought: nothing to buy again.
  s.linhThach = 100000;
  EXPECT_FALSE(buyFormation(s, Formation::TuLinh));
}

TEST(VanQuyenFormation, RunningLevelsKeepTwoPercentOfLinhThach) {
  State s{};
  EXPECT_EQ(addLinhThach(s, 100), 100U);
  s.realm = 5;
  s.formations[0] = 3;
  s.formations[1] = 3;
  s.formations[2] = 1;  // Thanh Tâm 1 needs Kết Đan: runs
  EXPECT_EQ(formationUpkeepPercent(s), 14);
  EXPECT_EQ(addLinhThach(s, 100), 86U);
  EXPECT_EQ(s.linhThach, 186U);
  EXPECT_EQ(addLinhThach(s, 7), 7U - 7U * 14U / 100U);
  // A won fight pays what is left after the upkeep.
  State f = withBeast(0, Grade::Pham);
  f.realm = 1;
  f.formations[0] = 1;
  f.encounters[0] = Encounter{YEU_THU_FIRST + 1, 0};
  Battle b;
  ASSERT_TRUE(startEncounter(f, 0, b));
  b.enemy.hp = 0;
  b.outcome = Outcome::Won;
  BattleReward reward;
  ASSERT_TRUE(finishBattle(f, b, reward));
  const uint32_t gross = winLinhThach(1);
  EXPECT_EQ(reward.linhThach, gross - gross * FORMATION_UPKEEP_PERCENT / 100U);
  EXPECT_EQ(f.linhThach, reward.linhThach);
}

TEST(VanQuyenFormation, TuLinhAddsLinhKhi) {
  State plain{};
  plain.realm = 5;
  State tuLinh = plain;
  tuLinh.formations[0] = 3;
  const uint32_t base = creditMinutes(plain, 60, Element::Kim, 0);
  CreditEvents events;
  const uint32_t more = creditMinutes(tuLinh, 60, Element::Kim, 0, 100, &events);
  EXPECT_EQ(events.tuLinhLinhKhi, base * TU_LINH_PERCENT[3] / 100U);
  EXPECT_EQ(more, base + events.tuLinhLinhKhi);
}

TEST(VanQuyenFormation, HoSonShieldsTheCultivatorAndCoversTheField) {
  State s{};
  s.realm = 1;
  s.encounters[0] = Encounter{YEU_THU_FIRST + 1, 4};
  Battle plain;
  ASSERT_TRUE(startEncounter(s, 0, plain));
  plain.enemy.hp = plain.enemy.stats.hp = 1000000;
  Battle warded = plain;
  warded.wardPercent = HO_SON_PERCENT[3];
  playTurn(plain, s, 0, Command::TroCong);
  playTurn(warded, s, 0, Command::TroCong);
  const uint32_t hit = plain.log.enemyDamage;
  EXPECT_EQ(warded.log.enemyDamage, std::max<uint32_t>(1, hit - hit * HO_SON_PERCENT[3] / 100U));
  s.formations[1] = 1;
  Battle set;
  ASSERT_TRUE(startEncounter(s, 0, set));
  EXPECT_EQ(set.wardPercent, HO_SON_PERCENT[1]);

  // The field: level 1 does not cover it, level 2 covers every plot.
  State f = farmer(5);
  ASSERT_TRUE(plantField(f, 2, Element::Hoa));
  f.today.known = true;
  f.today.season = Element::Thuy;
  const uint32_t bad = dayWhere(Element::Hoa, true);
  f.formations[1] = 1;
  settleField(f, bad);
  EXPECT_TRUE(plotAtRisk(f, 2));
  f.formations[1] = 2;
  EXPECT_TRUE(plotGuarded(f, 2));
  EXPECT_FALSE(plotAtRisk(f, 2));
  settleField(f, bad + 1);
  EXPECT_FALSE(plotWilted(f, 2));
}

TEST(VanQuyenFormation, ThanhTamWeakensTheTamMaAndHalvesABrokenStreak) {
  State s{};
  s.realm = 4;
  s.daoTam = 0;
  s.formations[2] = 2;
  EXPECT_EQ(tamMaPercent(s), TAM_MA_BASE_PERCENT - THANH_TAM_PERCENT[2]);
  constexpr uint32_t DAY = 20500;
  s.daoTam = 60;
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY);
  const uint8_t before = s.daoTam;
  s.bua = 0;
  creditMinutes(s, READING_DAY_MINUTES, Element::Kim, DAY + 3);  // two days missed: -10, halved
  EXPECT_EQ(s.daoTam, before - DAO_TAM_MISSED_DAY + DAO_TAM_READING_DAY);
}

TEST(VanQuyenFormation, SaveV15KeepsThemAndV14StillLoads) {
  State s{};
  s.formations[0] = 2;
  s.formations[2] = 3;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.formations[0], 2);
  EXPECT_EQ(back.formations[2], 3);
  uint8_t v14[SAVE_V14_BYTES];
  std::memcpy(v14, bytes, SAVE_V14_BYTES - 4);
  rewriteVersion(v14, SAVE_V14_BYTES, 14, SAVE_PAYLOAD_V14_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v14, sizeof(v14), old));
  EXPECT_EQ(old.formations[0], 0);
  s.formations[1] = 4;  // no such level
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// --- Trấn Yêu Tháp ---

namespace {

// At Phi Thăng with a Kim beast (hộ pháp) and full thể lực, `best` floors cleared.
State climber(const uint8_t best = 0) {
  State s = withBeast(static_cast<uint8_t>(Element::Kim), Grade::Pham);
  s.realm = LAST_REALM;
  s.theLuc = THE_LUC_MAX;
  s.towerBest = best;
  return s;
}

}  // namespace

TEST(VanQuyenTower, FloorsGetHarderAndWardensTakeTheElementsInTurn) {
  const TowerFloor first = towerFloor(1);
  EXPECT_EQ(first.permille, TOWER_BASE_PERMILLE);
  EXPECT_EQ(first.element, Element::Kim);
  EXPECT_FALSE(first.warden);
  EXPECT_EQ(first.trap, TowerTrap::None);
  EXPECT_EQ(towerFloor(2).element, Element::Moc);
  EXPECT_EQ(towerFloor(2).permille, TOWER_BASE_PERMILLE + TOWER_STEP_PERMILLE);
  EXPECT_EQ(speciesElement(towerFloor(7).species), towerFloor(7).element);
  const TowerTrap traps[] = {TowerTrap::KimCuong, TowerTrap::TruongSinh, TowerTrap::HuyenBang, TowerTrap::LietDiem,
                             TowerTrap::HauTho};
  for (uint8_t k = 1; k <= 9; ++k) {
    const TowerFloor w = towerFloor(static_cast<uint8_t>(10 * k));
    EXPECT_TRUE(w.warden);
    EXPECT_EQ(w.trap, traps[(k - 1) % 5]) << int(k);
    EXPECT_EQ(static_cast<uint8_t>(w.element), (k - 1) % 5);
  }
  const TowerFloor last = towerFloor(TOWER_FLOORS);
  EXPECT_TRUE(last.warden);
  EXPECT_EQ(last.trap, TowerTrap::HauTho);
  EXPECT_EQ(last.permille, (TOWER_BASE_PERMILLE + TOWER_STEP_PERMILLE * 98U) * TOWER_WARDEN_PERCENT / 100U);
  EXPECT_EQ(last.grade, Grade::Than);
  EXPECT_EQ(towerFloor(20).grade, Grade::Pham);
  EXPECT_EQ(towerFloor(21).grade, Grade::Linh);
  EXPECT_TRUE(towerFloor(30).phapBao);
  EXPECT_TRUE(towerFloor(90).phapBao);
  EXPECT_FALSE(towerFloor(99).phapBao);
  EXPECT_EQ(towerLinhThach(1), TOWER_LINH_THACH);
  EXPECT_EQ(towerLinhThach(10), TOWER_LINH_THACH + TOWER_WARDEN_LINH_THACH);
}

TEST(VanQuyenTower, OpenOnlyAtPhiThangAndOnlyTheNextFloor) {
  State s = climber();
  EXPECT_EQ(towerBlock(s), TowerBlock::None);
  EXPECT_EQ(towerNextFloor(s), 1);
  s.theLuc = TOWER_THE_LUC - 1;
  EXPECT_EQ(towerBlock(s), TowerBlock::NoTheLuc);
  s.theLuc = THE_LUC_MAX;
  s.wound = 100;
  EXPECT_EQ(towerBlock(s), TowerBlock::Wounded);
  s.wound = 0;
  s.towerBest = TOWER_FLOORS;
  EXPECT_EQ(towerNextFloor(s), 0);
  EXPECT_EQ(towerBlock(s), TowerBlock::Done);
  Battle b;
  EXPECT_FALSE(startTowerFloor(s, b));
  // A chuyển thế keeps the record and closes the tower until the next Phi Thăng.
  s.towerBest = 42;
  ASSERT_TRUE(canChuyenThe(s));
  ASSERT_TRUE(chuyenThe(s));
  EXPECT_EQ(s.towerBest, 42);
  EXPECT_EQ(towerBlock(s), TowerBlock::Closed);
  EXPECT_FALSE(startTowerFloor(s, b));
}

TEST(VanQuyenTower, AClimbCostsTheLucAndAWinClearsTheFloor) {
  State s = climber();
  Battle b;
  ASSERT_TRUE(startTowerFloor(s, b));
  EXPECT_EQ(b.kind, BattleKind::Tower);
  EXPECT_EQ(b.towerFloor, 1);
  const Stats phi = realmStats(LAST_REALM, 0);
  EXPECT_EQ(b.enemy.stats.hp, phi.hp * TOWER_BASE_PERMILLE / 1000U);
  EXPECT_EQ(b.enemy.element, Element::Kim);
  // No thu phục in the tower, even at low HP.
  b.enemy.hp = 1;
  EXPECT_FALSE(captureAllowed(s, b));
  // Lost: the thể lực and the wounds, not the floor.
  Battle lost = b;
  lost.outcome = Outcome::Lost;
  BattleReward reward;
  State l = s;
  ASSERT_TRUE(finishBattle(l, lost, reward));
  EXPECT_EQ(l.theLuc, THE_LUC_MAX - TOWER_THE_LUC);
  EXPECT_EQ(l.towerBest, 0);
  EXPECT_EQ(reward.towerFloor, 0);
  // Won: the record, linh thạch, the beast's exp.
  b.outcome = Outcome::Won;
  const uint32_t held = s.linhThach;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(s.towerBest, 1);
  EXPECT_EQ(reward.towerFloor, 1);
  EXPECT_EQ(s.theLuc, THE_LUC_MAX - TOWER_THE_LUC);
  EXPECT_EQ(reward.linhThach, TOWER_LINH_THACH);
  EXPECT_EQ(s.linhThach, held + TOWER_LINH_THACH);
  EXPECT_EQ(reward.beastExp, winExp(LAST_REALM));
  EXPECT_EQ(towerNextFloor(s), 2);
  // The same battle again (an old floor) gives nothing.
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(s.towerBest, 1);
  EXPECT_EQ(reward.towerFloor, 0);
  EXPECT_EQ(reward.linhThach, 0U);
}

TEST(VanQuyenTower, WardenFloorsGiveYeuDanAndEveryThirtiethAPhapBao) {
  State s = climber(29);
  Battle b;
  ASSERT_TRUE(startTowerFloor(s, b));
  EXPECT_EQ(b.towerTrap, static_cast<uint8_t>(TowerTrap::HuyenBang));
  EXPECT_EQ(b.enemy.element, Element::Thuy);
  b.outcome = Outcome::Won;
  BattleReward reward;
  ASSERT_TRUE(finishBattle(s, b, reward));
  EXPECT_EQ(s.towerBest, 30);
  EXPECT_EQ(reward.yeuDan, TOWER_WARDEN_YEU_DAN);
  EXPECT_EQ(reward.linhThach, TOWER_LINH_THACH + TOWER_WARDEN_LINH_THACH);
  EXPECT_EQ(reward.beastExp, winExp(LAST_REALM) * TOWER_EXP_WARDEN_TIMES);
  ASSERT_NE(reward.phapBao, 0);
  EXPECT_EQ(phapBaoGrade(static_cast<uint8_t>(reward.phapBao - 1)), TOWER_PHAP_BAO_GRADE);
  EXPECT_EQ(s.phapBao[reward.phapBao - 1], 1);
}

TEST(VanQuyenTower, TheWardensTrapsChangeTheFight) {
  // Kim Cương: Thủ +30%.
  State s = climber(9);
  Battle b;
  ASSERT_TRUE(startTowerFloor(s, b));
  const TowerFloor ten = towerFloor(10);
  EXPECT_EQ(b.enemy.stats.thu, realmStats(LAST_REALM, 0).thu * ten.permille / 1000U * KIM_CUONG_THU_PERCENT / 100U);
  // Trường Sinh: the trấn thủ heals at the turn's end.
  s = climber(19);
  ASSERT_TRUE(startTowerFloor(s, b));
  b.enemy.stats.hp = b.enemy.hp = 1000000;
  b.enemy.hp -= 100000;
  playTurn(b, s, 0, Command::TroCong);
  EXPECT_GT(b.log.enemyHealed, 0U);
  // Huyền Băng: the beast's trợ công hits 40% softer than on a plain floor of the same enemy.
  s = climber(29);
  ASSERT_TRUE(startTowerFloor(s, b));
  b.enemy.stats.hp = b.enemy.hp = 1000000;
  b.beast.stats.hp = b.beast.hp = 1000000;
  Battle plain = b;
  plain.towerTrap = 0;
  playTurn(b, s, 0, Command::TroCong);
  playTurn(plain, s, 0, Command::TroCong);
  ASSERT_GT(plain.log.beastDamage, 0U);
  EXPECT_EQ(b.log.beastDamage, std::max<uint32_t>(1, plain.log.beastDamage * HUYEN_BANG_BEAST_PERCENT / 100U));
  // Liệt Diễm: the cultivator burns each turn.
  s = climber(39);
  ASSERT_TRUE(startTowerFloor(s, b));
  b.enemy.stats.hp = b.enemy.hp = 1000000;
  playTurn(b, s, 0, Command::TroCong);
  EXPECT_EQ(b.log.burn, std::max<uint32_t>(1, b.cultivator.stats.hp * LIET_DIEM_BURN_PERCENT / 100U));
  // Hậu Thổ: hộ thể takes the whole hit.
  s = climber(49);
  ASSERT_TRUE(startTowerFloor(s, b));
  b.enemy.stats.hp = b.enemy.hp = 1000000;
  b.beast.stats.hp = b.beast.hp = 1000000;
  plain = b;
  plain.towerTrap = 0;
  playTurn(b, s, 0, Command::HoThe);
  playTurn(plain, s, 0, Command::HoThe);
  ASSERT_TRUE(b.log.blocked);
  EXPECT_GT(b.log.enemyDamage, plain.log.enemyDamage);
}

TEST(VanQuyenTower, SaveV16KeepsTheRecordAndV15StillLoads) {
  State s{};
  s.towerBest = 57;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.towerBest, 57);
  uint8_t v15[SAVE_V15_BYTES];
  std::memcpy(v15, bytes, SAVE_V15_BYTES - 4);
  rewriteVersion(v15, SAVE_V15_BYTES, 15, SAVE_PAYLOAD_V15_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v15, sizeof(v15), old));
  EXPECT_EQ(old.towerBest, 0);
  s.towerBest = TOWER_FLOORS + 1;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}

// --- Đệ tử ---

namespace {

State master(const uint8_t realm = 3) {
  State s{};
  s.realm = realm;
  s.sectRank = 1;
  s.rng = 12345;
  return s;
}

State withDisciple(const Element element, const Errand errand, const uint8_t realm = 3) {
  State s = master(realm);
  s.candidate = 1 + 0x12;
  s.candidateElement = static_cast<uint8_t>(element);
  EXPECT_TRUE(acceptCandidate(s));
  s.disciples[0].errand = static_cast<uint8_t>(errand);
  return s;
}

}  // namespace

TEST(VanQuyenDisciple, SlotsFollowTheRealmInTheSect) {
  State s = master(2);
  EXPECT_EQ(discipleSlots(s), 0);
  s.realm = 3;
  EXPECT_EQ(discipleSlots(s), 1);
  s.realm = 5;
  EXPECT_EQ(discipleSlots(s), 2);
  s.realm = 7;
  EXPECT_EQ(discipleSlots(s), 3);
  s.realm = LAST_REALM;
  EXPECT_EQ(discipleSlots(s), 3);
  s.sectRank = 0;
  EXPECT_EQ(discipleSlots(s), 0);
  char name[48];
  discipleName(0x12, name, sizeof(name));
  EXPECT_STREQ(name, "Tô Nguyệt Hoa");
}

TEST(VanQuyenDisciple, SomeoneAsksOnAReadingDayWhenThereIsRoom) {
  State s = master(2);
  CreditEvents ev;
  creditMinutes(s, 20, Element::Kim, MONDAY, 100, &ev);
  EXPECT_FALSE(ev.discipleCandidate);  // Kết Đan: no room yet
  s.realm = 3;
  creditMinutes(s, 20, Element::Kim, MONDAY + 1, 100, &ev);
  ASSERT_TRUE(ev.discipleCandidate);
  EXPECT_NE(s.candidate, 0);
  EXPECT_NE(s.sectNews & SECT_NEWS_DISCIPLE, 0);
  EXPECT_TRUE(attention(s).candidate);
  // Declined: the next reading day brings another.
  EXPECT_TRUE(declineCandidate(s));
  EXPECT_FALSE(attention(s).candidate);
  creditMinutes(s, 20, Element::Kim, MONDAY + 2, 100, &ev);
  ASSERT_TRUE(ev.discipleCandidate);
  const uint8_t name = static_cast<uint8_t>(s.candidate - 1);
  const uint8_t element = s.candidateElement;
  ASSERT_TRUE(acceptCandidate(s));
  EXPECT_EQ(discipleCount(s), 1);
  EXPECT_EQ(s.disciples[0].name, name);
  EXPECT_EQ(s.disciples[0].element, element + 1);
  EXPECT_EQ(s.candidate, 0);
  // Full: nobody asks.
  creditMinutes(s, 20, Element::Kim, MONDAY + 3, 100, &ev);
  EXPECT_FALSE(ev.discipleCandidate);
  EXPECT_FALSE(acceptCandidate(s));
}

TEST(VanQuyenDisciple, CultivatesOnTheMastersMinutes) {
  State s = withDisciple(Element::Hoa, Errand::HaiThuoc);
  const uint32_t masterBefore = s.linhKhi;
  creditMinutes(s, 60, Element::Kim, 0);
  EXPECT_EQ(s.disciples[0].linhKhi, 60U * DISCIPLE_LINH_KHI_PER_MINUTE);
  EXPECT_EQ(s.linhKhi - masterBefore, 60U * LINH_KHI_PER_MINUTE);  // the master's share is untouched
  creditMinutes(s, 60, Element::Hoa, 0);  // its element: twice
  EXPECT_EQ(s.disciples[0].linhKhi, 180U * DISCIPLE_LINH_KHI_PER_MINUTE);
  s.disciples[0].linhKhi = 0;
  ASSERT_TRUE(setErrand(s, 0, Errand::BeQuan));
  EXPECT_FALSE(setErrand(s, 0, Errand::BeQuan));
  creditMinutes(s, 60, Element::Kim, 0);
  EXPECT_EQ(s.disciples[0].linhKhi, 60U * DISCIPLE_LINH_KHI_PER_MINUTE * DISCIPLE_BE_QUAN_PERCENT / 100U);
  // The daily cap slows it as it slows the master.
  State capped = withDisciple(Element::Hoa, Errand::HaiThuoc);
  creditMinutes(capped, 130, Element::Kim, 100);
  EXPECT_EQ(capped.disciples[0].linhKhi, 120U * 11U + 10U * 11U / 2U);
  // Breakthroughs on its own linh khí.
  s.disciples[0].linhKhi = discipleNextLinhKhi(0) - 1;
  creditMinutes(s, 1, Element::Kim, 0);
  EXPECT_EQ(s.disciples[0].realm, 1);
}

TEST(VanQuyenDisciple, ErrandsBringGiftsEveryTwoHours) {
  State s = withDisciple(Element::Thuy, Errand::HaiThuoc);
  CreditEvents ev;
  creditMinutes(s, DISCIPLE_ERRAND_MINUTES - 1, Element::Kim, 0, 100, &ev);
  EXPECT_EQ(ev.discipleReturns, 0);
  const uint8_t herbs = s.herbs[static_cast<int>(Element::Thuy)];
  creditMinutes(s, 1, Element::Kim, 0, 100, &ev);
  EXPECT_EQ(ev.discipleReturns, 1);
  EXPECT_GE(s.herbs[static_cast<int>(Element::Thuy)], herbs + DISCIPLE_HERBS);
  EXPECT_EQ(s.discipleNews.returns, 1);
  EXPECT_EQ(s.discipleNews.herbs, DISCIPLE_HERBS);
  EXPECT_TRUE(attention(s).discipleGifts);
  clearDiscipleNews(s);
  EXPECT_FALSE(attention(s).discipleGifts);

  s = withDisciple(Element::Kim, Errand::SanYeu);
  s.disciples[0].realm = 2;
  creditMinutes(s, DISCIPLE_ERRAND_MINUTES, Element::Hoa, 0);
  EXPECT_EQ(s.yeuDan, DISCIPLE_YEU_DAN + 1);
  EXPECT_EQ(questItemCount(s, static_cast<uint8_t>(QuestItemKind::YeuCot) * QUEST_ITEM_GRADES + 2), 1);

  s = withDisciple(Element::Kim, Errand::KhaiKhoang);
  s.disciples[0].realm = 1;
  creditMinutes(s, DISCIPLE_ERRAND_MINUTES * 2, Element::Hoa, 0);
  EXPECT_EQ(s.linhThach, 2U * (DISCIPLE_LINH_THACH + DISCIPLE_LINH_THACH_PER_REALM));
  EXPECT_EQ(questItemCount(s, static_cast<uint8_t>(QuestItemKind::KhoangThach) * QUEST_ITEM_GRADES + 1), 2);
  EXPECT_EQ(s.discipleNews.returns, 2);

  s = withDisciple(Element::Kim, Errand::BeQuan);
  creditMinutes(s, DISCIPLE_ERRAND_MINUTES * 3, Element::Hoa, 0, 100, &ev);
  EXPECT_EQ(ev.discipleReturns, 0);
  EXPECT_EQ(s.discipleNews.returns, 0);
}

TEST(VanQuyenDisciple, GraduatesAtNguyenAnhWithAPhapBao) {
  State s = withDisciple(Element::Moc, Errand::BeQuan);
  s.disciples[0].realm = 2;
  s.disciples[0].linhKhi = discipleNextLinhKhi(2) - 1;
  const uint8_t name = s.disciples[0].name;
  s.sectNews = 0;
  CreditEvents ev;
  creditMinutes(s, 1, Element::Moc, 0, 100, &ev);
  EXPECT_TRUE(ev.discipleGraduated);
  EXPECT_EQ(discipleCount(s), 0);
  EXPECT_EQ(s.graduated, 1);
  EXPECT_EQ(s.linhThach, DISCIPLE_GRADUATE_LINH_THACH);
  EXPECT_EQ(s.discipleNews.graduateName, name + 1);
  ASSERT_NE(s.discipleNews.graduateItem, 0);
  const uint8_t item = static_cast<uint8_t>(s.discipleNews.graduateItem - 1);
  EXPECT_EQ(phapBaoElement(item), Element::Moc);
  EXPECT_EQ(phapBaoGrade(item), DISCIPLE_GRADUATE_PHAP_BAO_GRADE);
  EXPECT_EQ(s.phapBao[item], 1);
  EXPECT_NE(s.sectNews & SECT_NEWS_DISCIPLE, 0);
}

TEST(VanQuyenDisciple, GuidanceTakesOneTuKhiDanADay) {
  State s = withDisciple(Element::Tho, Errand::HaiThuoc);
  EXPECT_FALSE(guideDisciple(s, 0, 50));  // no pill
  s.pills[static_cast<int>(Pill::TuKhi)] = 2;
  EXPECT_FALSE(guideDisciple(s, 0, 0));  // no clock
  ASSERT_TRUE(guideDisciple(s, 0, 50));
  EXPECT_EQ(s.disciples[0].linhKhi, DISCIPLE_GUIDE_LINH_KHI);
  EXPECT_EQ(s.pills[static_cast<int>(Pill::TuKhi)], 1);
  EXPECT_FALSE(guideDisciple(s, 0, 50));
  EXPECT_TRUE(guideDisciple(s, 0, 51));
  EXPECT_FALSE(guideDisciple(s, 1, 52));  // an empty slot
}

TEST(VanQuyenDisciple, StayThroughChuyenTheAndCanBeDismissed) {
  State s = withDisciple(Element::Kim, Errand::HaiThuoc);
  s.realm = 0;  // a new life: no room, the disciple stays and cultivates
  EXPECT_EQ(discipleSlots(s), 0);
  creditMinutes(s, 10, Element::Kim, 0);
  EXPECT_EQ(s.disciples[0].linhKhi, 10U * DISCIPLE_LINH_KHI_PER_MINUTE * DISCIPLE_SAME_ELEMENT_TIMES);
  s.candidate = 5;
  EXPECT_FALSE(candidateWaits(s));
  EXPECT_FALSE(acceptCandidate(s));
  EXPECT_TRUE(dismissDisciple(s, 0));
  EXPECT_EQ(discipleCount(s), 0);
  EXPECT_FALSE(dismissDisciple(s, 0));
}

TEST(VanQuyenDisciple, SaveV17KeepsThemAndV16StillLoads) {
  State s = withDisciple(Element::Hoa, Errand::KhaiKhoang);
  s.disciples[0].linhKhi = 12345;
  s.disciples[0].errandMinutes = 77;
  s.disciples[0].realm = 1;
  s.candidate = 9;
  s.candidateElement = 4;
  s.guideDay = 777;
  s.graduated = 3;
  s.discipleNews.returns = 2;
  s.discipleNews.linhThach = 300;
  s.discipleNews.graduateName = 7;
  s.discipleNews.graduateItem = 40;
  uint8_t bytes[SAVE_BYTES];
  encodeState(s, bytes);
  State back{};
  ASSERT_TRUE(decodeState(bytes, sizeof(bytes), back));
  EXPECT_EQ(back.disciples[0].name, s.disciples[0].name);
  EXPECT_EQ(back.disciples[0].element, s.disciples[0].element);
  EXPECT_EQ(back.disciples[0].realm, 1);
  EXPECT_EQ(back.disciples[0].errand, static_cast<uint8_t>(Errand::KhaiKhoang));
  EXPECT_EQ(back.disciples[0].linhKhi, 12345U);
  EXPECT_EQ(back.disciples[0].errandMinutes, 77);
  EXPECT_EQ(back.candidate, 9);
  EXPECT_EQ(back.candidateElement, 4);
  EXPECT_EQ(back.guideDay, 777U);
  EXPECT_EQ(back.graduated, 3);
  EXPECT_EQ(back.discipleNews.returns, 2);
  EXPECT_EQ(back.discipleNews.linhThach, 300);
  EXPECT_EQ(back.discipleNews.graduateName, 7);
  EXPECT_EQ(back.discipleNews.graduateItem, 40);
  uint8_t v16[SAVE_V16_BYTES];
  std::memcpy(v16, bytes, SAVE_V16_BYTES - 4);
  rewriteVersion(v16, SAVE_V16_BYTES, 16, SAVE_PAYLOAD_V16_BYTES);
  State old{};
  ASSERT_TRUE(decodeState(v16, sizeof(v16), old));
  EXPECT_EQ(discipleCount(old), 0);
  EXPECT_EQ(old.graduated, 0);
  s.disciples[1].element = ELEMENT_COUNT + 1;
  encodeState(s, bytes);
  EXPECT_FALSE(decodeState(bytes, sizeof(bytes), back));
}
