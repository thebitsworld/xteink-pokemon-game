#include <ChargingLayoutPolicy.h>
#include <gtest/gtest.h>

namespace {
using namespace charging_layout;

struct Recent {
  std::string path;
};

TEST(ChargingLayout, OneMissedReadIsNotAPulledCable) {
  CableWatch cable;
  for (int round = 0; round < 3; ++round) {
    for (int i = 1; i < CableWatch::MISSES; ++i) EXPECT_FALSE(cable.gone(false));
    EXPECT_FALSE(cable.gone(true));
  }
  for (int i = 1; i < CableWatch::MISSES; ++i) EXPECT_FALSE(cable.gone(false));
  EXPECT_TRUE(cable.gone(false));
  EXPECT_TRUE(cable.gone(false));
}

TEST(ChargingLayout, ShortPressWakesOnceTheSleepPressIsOver) {
  PowerWatch power(true, 400);
  EXPECT_FALSE(power.wake(true, 0));  // the press that put the reader to sleep
  EXPECT_FALSE(power.wake(true, 5000));
  EXPECT_FALSE(power.wake(false, 5020));
  EXPECT_TRUE(power.wake(true, 5040));
}

TEST(ChargingLayout, LongPressIsNeededWhereAShortOneDoesNotWake) {
  PowerWatch power(false, 400);
  EXPECT_FALSE(power.wake(false, 0));
  EXPECT_FALSE(power.wake(true, 100));
  EXPECT_FALSE(power.wake(true, 499));
  EXPECT_FALSE(power.wake(false, 505));
  EXPECT_FALSE(power.wake(true, 600));  // counted afresh
  EXPECT_TRUE(power.wake(true, 1000));
}

TEST(ChargingLayout, HoldCountsAcrossTheClocksWrap) {
  PowerWatch power(false, 400);
  EXPECT_FALSE(power.wake(false, 0xFFFFFF00u));
  EXPECT_FALSE(power.wake(true, 0xFFFFFFF0u));
  EXPECT_FALSE(power.wake(true, 100));
  EXPECT_TRUE(power.wake(true, 400));
}

TEST(ChargingLayout, TheOpenBookComesFirstAndEachBookOnce) {
  const std::vector<Recent> recent{{"/a.epub"}, {"/b.epub"}, {"/done.epub"}, {""}, {"/c.epub"}, {"/a.epub"}};
  const auto wanted = [](const std::string& path) { return path != "/done.epub"; };
  EXPECT_EQ(booksInOrder("/b.epub", recent, wanted), (std::vector<std::string>{"/b.epub", "/a.epub", "/c.epub"}));
  EXPECT_EQ(booksInOrder("", recent, wanted), (std::vector<std::string>{"/a.epub", "/b.epub", "/c.epub"}));
  EXPECT_EQ(booksInOrder("/done.epub", std::vector<Recent>{}, wanted), std::vector<std::string>{});
}
}  // namespace
