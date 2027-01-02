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
BootFacts cable(const bool enabled) {
  BootFacts facts;
  facts.enabled = enabled;
  facts.cablePowerOn = true;
  return facts;
}

TEST(ChargeBoot, ACableStartsTheWorkOnlyWithTheSettingOn) {
  EXPECT_EQ(bootStep(cable(true)), BootStep::LayOut);
  EXPECT_EQ(bootStep(cable(false)), BootStep::Normal);  // setup() goes back to sleep as before
  BootFacts wake;
  wake.chargerWake = true;
  EXPECT_EQ(bootStep(wake), BootStep::Sleep);
  wake.enabled = true;
  EXPECT_EQ(bootStep(wake), BootStep::LayOut);
}

TEST(ChargeBoot, OtherBootsAreLeftAlone) {
  BootFacts facts;
  facts.enabled = true;
  EXPECT_EQ(bootStep(facts), BootStep::Normal);
  facts.chargerWake = facts.cablePowerOn = true;
  facts.deskRun = true;
  EXPECT_EQ(bootStep(facts), BootStep::Normal);
  facts.deskRun = false;
  facts.powerWake = true;
  EXPECT_EQ(bootStep(facts), BootStep::Normal);
  facts.crashed = true;  // the owner's press comes first
  EXPECT_EQ(bootStep(facts), BootStep::Normal);
}

TEST(ChargeBoot, ACrashIsNotFollowedByAnotherTry) {
  BootFacts facts = cable(true);
  facts.crashed = true;
  EXPECT_EQ(bootStep(facts), BootStep::SleepAfterCrash);

  RunMark mark;
  mark.arm();
  EXPECT_FALSE(mark.consume(false));  // a power-on or a flash
  EXPECT_FALSE(mark.consume(true));   // and it is gone after one boot
  mark.arm();
  EXPECT_TRUE(mark.consume(true));
  EXPECT_FALSE(mark.consume(true));
  mark.arm();
  mark.clear();
  EXPECT_FALSE(mark.consume(true));
}

TEST(ChargeBoot, TriesRunOut) {
  Tries tries;
  EXPECT_TRUE(tries.another());
  tries.running = 1;
  EXPECT_FALSE(tries.another());
  tries.running = 0;
  tries.count = Tries::MAX - 1;
  EXPECT_TRUE(tries.another());
  tries.count = Tries::MAX;
  EXPECT_FALSE(tries.another());
}

TEST(ChargingLayout, ABookThatCrashedTwiceIsLeftOutAndTheRestGoesOn) {
  Tries tries;
  const auto unfinished = [&](const uint32_t key) {
    tries.book = key;
    tries.settleBook();
  };
  tries.settleBook();
  EXPECT_EQ(tries.bookCount, 0);
  unfinished(22);  // the battery gave way, say
  EXPECT_EQ(tries.book, 0u);
  EXPECT_FALSE(tries.leavesOut(22));
  unfinished(11);
  unfinished(22);
  EXPECT_TRUE(tries.leavesOut(22));
  EXPECT_FALSE(tries.leavesOut(11));
  tries.settleBook();
  EXPECT_FALSE(tries.leavesOut(11));
  // Done in between: counted afresh.
  tries.finished(11);
  tries.finished(33);  // never counted
  unfinished(11);
  EXPECT_FALSE(tries.leavesOut(11));
  EXPECT_TRUE(tries.leavesOut(22));
  for (int i = 0; i < 300; ++i) unfinished(22);
  EXPECT_TRUE(tries.leavesOut(22));
  // The starts by a charger are counted apart.
  EXPECT_TRUE(tries.another());
  // Full: the oldest goes.
  for (uint32_t key = 100; key < 100u + Tries::MAX_BOOKS; ++key) {
    unfinished(key);
    unfinished(key);
  }
  EXPECT_TRUE(tries.valid());
  EXPECT_FALSE(tries.leavesOut(22));
  EXPECT_TRUE(tries.leavesOut(100));
  EXPECT_TRUE(tries.leavesOut(99u + Tries::MAX_BOOKS));
}

TEST(ChargingLayout, AChangedBookOrFirmwareIsTriedAgain) {
  const uint32_t key = bookKey("/books/a.epub", 1000, 7, "abc");
  EXPECT_EQ(key, bookKey("/books/a.epub", 1000, 7, "abc"));
  EXPECT_NE(key, bookKey("/books/b.epub", 1000, 7, "abc"));
  EXPECT_NE(key, bookKey("/books/a.epub", 1001, 7, "abc"));
  EXPECT_NE(key, bookKey("/books/a.epub", 1000, 8, "abc"));
  EXPECT_NE(key, bookKey("/books/a.epub", 1000, 7, "abd"));
}

TEST(ChargeBoot, WaitsForAChargerAgainOnlyWithWorkLeft) {
  for (const End end : {End::NotRun, End::Unplugged, End::CardFailed}) EXPECT_TRUE(watchAgain(end));
  for (const End end : {End::Done, End::TimedOut, End::Woken, End::Stuck, End::StuckWoken}) EXPECT_FALSE(watchAgain(end));
}

TEST(ChargeBoot, AReminderTheStandbyWaitsForComesFirst) {
  constexpr uint64_t HOUR = 3600 * 1000;
  constexpr uint32_t OFF_AT_ONCE = 0xFFFFFFFFu;
  EXPECT_FALSE(standbyRingsFor(0, 600));
  EXPECT_FALSE(standbyRingsFor(0, 0));
  // Within a day the standby puts its power-off after the reminder, however short it is set.
  for (const uint32_t off : {600u, 8u * 3600u, 0u, OFF_AT_ONCE}) {
    EXPECT_TRUE(standbyRingsFor(1, off));
    EXPECT_TRUE(standbyRingsFor(24 * HOUR, off));
  }
  EXPECT_FALSE(standbyRingsFor(24 * HOUR + 1, 600));  // powered off long before
  EXPECT_FALSE(standbyRingsFor(24 * HOUR + 1, OFF_AT_ONCE));
  EXPECT_TRUE(standbyRingsFor(24 * HOUR + 1, 0));
}

TEST(ChargingLayout, AReminderEndsIt) {
  EXPECT_EQ(runLimitMs(false, 0), 0u);
  EXPECT_EQ(runLimitMs(true, 0), PLUGGED_IN_LIMIT_MS);
  EXPECT_EQ(runLimitMs(false, 90000), 90000u);
  EXPECT_EQ(runLimitMs(true, 90000), 90000u);
  EXPECT_EQ(runLimitMs(false, PLUGGED_IN_LIMIT_MS + 1ull), PLUGGED_IN_LIMIT_MS + 1);
  EXPECT_EQ(runLimitMs(true, PLUGGED_IN_LIMIT_MS + 1ull), PLUGGED_IN_LIMIT_MS);
  // Weeks away: no limit, and no overflow.
  EXPECT_EQ(runLimitMs(false, (1ull << 32) + 5), 0u);
}

TEST(ChargeBoot, APressSinceTheBootCounts) {
  PowerWatch shortPress(true, 400, true);
  EXPECT_TRUE(shortPress.wake(true, 0));
  PowerWatch longPress(false, 400, true);
  EXPECT_FALSE(longPress.wake(true, 100));
  EXPECT_TRUE(longPress.wake(true, 500));
}

}  // namespace
