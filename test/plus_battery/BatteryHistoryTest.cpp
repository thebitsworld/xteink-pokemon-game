#include <gtest/gtest.h>

#include <vector>

#include "PlusBattery/BatteryHistory.h"

namespace bh = battery_history;

namespace {
constexpr uint32_t T0 = 1796700000;  // 2026-12

bh::Sample s(uint32_t dt, uint8_t soc, char ev, bool charging = false) {
  bh::Sample x;
  x.t = T0 + dt;
  x.soc = soc;
  x.mah = static_cast<uint16_t>(soc * 18);
  x.ev = ev;
  x.charging = charging;
  return x;
}
}  // namespace

TEST(BatteryHistory, LineRoundTrip) {
  char line[64];
  const bh::Sample a = s(60, 87, bh::EV_SLEEP, true);
  bh::formatLine(line, sizeof(line), a);
  EXPECT_STREQ(line, "1796700060,87,1566,s,1\n");
  bh::Sample b;
  ASSERT_TRUE(bh::parseLine(line, b));
  EXPECT_EQ(b.t, a.t);
  EXPECT_EQ(b.soc, 87);
  EXPECT_EQ(b.mah, 1566);
  EXPECT_EQ(b.ev, bh::EV_SLEEP);
  EXPECT_TRUE(b.charging);
}

TEST(BatteryHistory, ParseRejectsJunk) {
  bh::Sample x;
  EXPECT_FALSE(bh::parseLine("", x));
  EXPECT_FALSE(bh::parseLine("1796700060,101,1,a,0", x));  // percent
  EXPECT_FALSE(bh::parseLine("1796700060,50,1,x,0", x));   // event
  EXPECT_FALSE(bh::parseLine("1000,50,1,a,0", x));         // clock not set
  EXPECT_FALSE(bh::parseLine("1796700060,50,1,a,", x));
  EXPECT_TRUE(bh::parseLine("1796700060,50,1,a,0", x));
}

TEST(BatteryHistory, AwakeGapCappedThenStandby) {
  const auto p = bh::splitInterval(s(0, 80, bh::EV_AWAKE), s(3600, 78, bh::EV_AWAKE), 600);
  EXPECT_EQ(p.on, bh::AWAKE_GAP_MAX_S);
  EXPECT_EQ(p.standby, 3600 - bh::AWAKE_GAP_MAX_S);
  EXPECT_EQ(p.off, 0u);
}

TEST(BatteryHistory, SleepThenWakeIsAllStandby) {
  const auto p = bh::splitInterval(s(0, 80, bh::EV_SLEEP), s(7200, 76, bh::EV_WAKE), 600);
  EXPECT_EQ(p.standby, 7200u);
  EXPECT_EQ(p.off, 0u);
}

TEST(BatteryHistory, SleepThenColdStartIsStandbyThenOff) {
  const auto p = bh::splitInterval(s(0, 80, bh::EV_SLEEP), s(7200, 79, bh::EV_BOOT), 600);
  EXPECT_EQ(p.standby, 600u);
  EXPECT_EQ(p.off, 6600u);
  const auto now = bh::splitInterval(s(0, 80, bh::EV_SLEEP), s(7200, 79, bh::EV_BOOT), 0);  // "Immediately"
  EXPECT_EQ(now.off, 7200u);
}

TEST(BatteryHistory, LevelRiseWhileAsleepIsCharging) {
  const auto p = bh::splitInterval(s(0, 40, bh::EV_SLEEP), s(7200, 95, bh::EV_BOOT), 600);
  EXPECT_EQ(p.charging, 7200u);
  const auto wobble = bh::splitInterval(s(0, 40, bh::EV_SLEEP), s(7200, 41, bh::EV_BOOT), 600);
  EXPECT_EQ(wobble.charging, 0u);
}

TEST(BatteryHistory, SummarySinceLastCharge) {
  const std::vector<bh::Sample> v = {
      s(0, 80, bh::EV_AWAKE, true),     s(300, 95, bh::EV_AWAKE, true),  // charging
      s(600, 100, bh::EV_AWAKE),         // unplugged by now
      s(900, 99, bh::EV_AWAKE),         s(1000, 99, bh::EV_SLEEP),
      s(4600, 97, bh::EV_WAKE),         s(4900, 96, bh::EV_AWAKE),
  };
  const auto sum = bh::summarize(v.data(), v.size(), T0 + 5000, 600);
  ASSERT_TRUE(sum.fromCharge);
  EXPECT_FALSE(sum.chargingNow);
  EXPECT_EQ(sum.sinceT, T0 + 600);
  EXPECT_EQ(sum.socSince, 100);
  EXPECT_EQ(sum.on, 300u + 100u + 300u + 100u);
  EXPECT_EQ(sum.standby, 3600u);
  EXPECT_EQ(sum.off, 0u);
  EXPECT_EQ(sum.socUsed, 4u);
  EXPECT_EQ(sum.mahUsed, 4u * 18u);
}

// A top-up that stops short of full does not start a new cycle: the totals run from the last full charge, and the
// level the top-up added is not counted as used.
TEST(BatteryHistory, PartialChargeKeepsTheCycle) {
  const std::vector<bh::Sample> v = {
      s(0, 99, bh::EV_AWAKE, true), s(300, 100, bh::EV_AWAKE),  // full, unplugged
      s(600, 80, bh::EV_AWAKE),                                 // 20% used
      s(900, 80, bh::EV_AWAKE, true), s(1200, 90, bh::EV_AWAKE),  // topped up to 90
      s(1500, 85, bh::EV_AWAKE),                                // 5% more
  };
  const auto sum = bh::summarize(v.data(), v.size(), T0 + 1500, 600);
  ASSERT_TRUE(sum.fromCharge);
  EXPECT_EQ(sum.sinceT, T0 + 300);
  EXPECT_EQ(sum.socUsed, 25u);
  EXPECT_EQ(sum.on, 300u + 300u + 300u);
}

// Charging now: the cycle that the charge ends is the one shown, not the charge itself.
TEST(BatteryHistory, ChargingNowShowsTheCycleItEnds) {
  const std::vector<bh::Sample> v = {
      s(0, 99, bh::EV_AWAKE, true), s(300, 100, bh::EV_AWAKE),
      s(3900, 40, bh::EV_AWAKE),
      s(4200, 45, bh::EV_AWAKE, true), s(4500, 97, bh::EV_AWAKE, true),  // plugged in, nearly full
  };
  const auto sum = bh::summarize(v.data(), v.size(), T0 + 4500, 600);
  ASSERT_TRUE(sum.fromCharge);
  EXPECT_TRUE(sum.chargingNow);
  EXPECT_EQ(sum.sinceT, T0 + 300);
  EXPECT_EQ(sum.socUsed, 60u);
}

TEST(BatteryHistory, SummaryWithoutChargeStartsAtFirstSample) {
  const std::vector<bh::Sample> v = {s(0, 90, bh::EV_BOOT), s(300, 89, bh::EV_SLEEP), s(10000, 88, bh::EV_BOOT)};
  const auto sum = bh::summarize(v.data(), v.size(), T0 + 10000, 600);
  EXPECT_FALSE(sum.fromCharge);
  EXPECT_EQ(sum.sinceT, T0);
  EXPECT_EQ(sum.on, 300u);
  EXPECT_EQ(sum.standby, 600u);
  EXPECT_EQ(sum.off, 9100u);
}

TEST(BatteryHistory, SegmentsClipAndSplit) {
  const std::vector<bh::Sample> v = {s(0, 80, bh::EV_SLEEP), s(4000, 70, bh::EV_BOOT), s(4300, 70, bh::EV_AWAKE)};
  uint32_t on = 0, standby = 0, off = 0;
  int firstLevel = -1;
  bh::forEachSegment(v.data(), v.size(), T0 + 1000, T0 + 5000, 600,
                     [&](uint32_t t0, uint32_t t1, int l0, int, bh::Kind k) {
                       if (firstLevel < 0) firstLevel = l0;
                       if (k == bh::Kind::ScreenOn) on += t1 - t0;
                       if (k == bh::Kind::Standby) standby += t1 - t0;
                       if (k == bh::Kind::Off) off += t1 - t0;
                     });
  EXPECT_EQ(standby, 0u);   // the standby (first 600 s) is before the window
  EXPECT_EQ(off, 3000u);    // 1000 -> 4000
  EXPECT_EQ(on, 300u);      // 4000 -> 4300
  EXPECT_EQ(firstLevel, 78);
}
