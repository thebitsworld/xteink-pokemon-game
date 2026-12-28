#include <DarkModeSchedule.h>
#include <gtest/gtest.h>

namespace {
using DarkModeSchedule::latestBoundary;
using DarkModeSchedule::utcMinutes;
constexpr uint8_t kUtc = 48;
constexpr uint8_t kVietnam = 48 + 7 * 4;
constexpr uint16_t kOn = DarkModeSchedule::kDefaultOn;
constexpr uint16_t kOff = DarkModeSchedule::kDefaultOff;

int64_t at(const uint8_t day, const uint8_t hour, const uint8_t minute = 0) {
  return utcMinutes(2026, 12, day, hour, minute);
}

TEST(DarkModeSchedule, CalendarToMinutes) {
  EXPECT_EQ(utcMinutes(1970, 1, 1, 0, 0), 0);
  EXPECT_EQ(utcMinutes(2000, 2, 29, 12, 30), 951827400 / 60);
  EXPECT_EQ(utcMinutes(2026, 1, 1, 0, 0), 1767225600 / 60);
  EXPECT_EQ(utcMinutes(2026, 12, 28, 0, 0), 1798416000 / 60);
}

TEST(DarkModeSchedule, OnOverMidnightOffInTheMorning) {
  const auto evening = latestBoundary(at(1, 22), kUtc, kOn, kOff);
  EXPECT_TRUE(evening.on);
  EXPECT_FALSE(latestBoundary(at(1, 21, 59), kUtc, kOn, kOff).on);
  EXPECT_EQ(latestBoundary(at(2, 6, 59), kUtc, kOn, kOff).key, evening.key);
  const auto morning = latestBoundary(at(2, 7), kUtc, kOn, kOff);
  EXPECT_FALSE(morning.on);
  EXPECT_TRUE(morning.isNew(evening.key));
}

TEST(DarkModeSchedule, FollowsTheReadersUtcOffset) {
  EXPECT_TRUE(latestBoundary(at(1, 15), kVietnam, kOn, kOff).on);  // 22:00 in Vietnam
  EXPECT_FALSE(latestBoundary(at(1, 14, 59), kVietnam, kOn, kOff).on);
  EXPECT_FALSE(latestBoundary(at(2, 0), kVietnam, kOn, kOff).on);  // 07:00
  EXPECT_TRUE(latestBoundary(at(1, 23, 59), kVietnam, kOn, kOff).on);
}

TEST(DarkModeSchedule, ChangeByHandHoldsUntilTheNextSwitchTime) {
  const uint64_t applied = latestBoundary(at(1, 22), kUtc, kOn, kOff).key;
  for (int hour = 23; hour < 24 + 7; ++hour) {
    EXPECT_FALSE(latestBoundary(at(1, 0) + hour * 60, kUtc, kOn, kOff).isNew(applied)) << hour;
  }
  EXPECT_TRUE(latestBoundary(at(2, 7), kUtc, kOn, kOff).isNew(applied));
  // Asleep over several switch times: only the last counts.
  const auto nextNight = latestBoundary(at(3, 1), kUtc, kOn, kOff);
  EXPECT_TRUE(nextNight.isNew(applied));
  EXPECT_TRUE(nextNight.on);
}

TEST(DarkModeSchedule, ChangedScheduleAppliesAtOnce) {
  const uint64_t applied = latestBoundary(at(1, 23), kUtc, kOn, kOff).key;
  EXPECT_TRUE(latestBoundary(at(1, 23), kUtc, kOn, kOff + 1).isNew(applied));
  EXPECT_TRUE(latestBoundary(at(1, 23), kUtc + 4, kOn, kOff).isNew(applied));
  EXPECT_TRUE(latestBoundary(at(1, 23), kUtc, kOn, kOff).isNew(0));
}

TEST(DarkModeSchedule, RefusesBadInput) {
  EXPECT_FALSE(latestBoundary(0, kUtc, kOn, kOff).isNew(0));
  EXPECT_FALSE(latestBoundary(at(1, 23), 105, kOn, kOff).isNew(0));
  EXPECT_FALSE(latestBoundary(at(1, 23), kUtc, 1440, kOff).isNew(0));
  EXPECT_FALSE(latestBoundary(at(1, 23), kUtc, kOn, kOn).isNew(0));
}
}  // namespace
