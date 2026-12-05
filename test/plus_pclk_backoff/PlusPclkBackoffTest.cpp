#include <gtest/gtest.h>

#include "EpdiyPclkBackoff.h"

using freeink::PclkBackoff;
using freeink::pclkKeepsLineTiming;
using freeink::slowerPclkMhz;

namespace {
// The Metalio Plus line: 1216 px / 4 a byte on the 8-bit bus + LE 9 + porch 4 + tail 23 (BoardMetalioPlus,
// test_power_sequence lineMatchesVendorBoot).
constexpr int kPlusLine = 340;
}  // namespace

TEST(PclkBackoff, PlusLineTimingPicksTenMegahertz) {
  EXPECT_TRUE(pclkKeepsLineTiming(kPlusLine, 20));
  EXPECT_FALSE(pclkKeepsLineTiming(kPlusLine, 12));  // 28.33 us a line: the gate clock would slide every row
  EXPECT_FALSE(pclkKeepsLineTiming(kPlusLine, 16));
  EXPECT_FALSE(pclkKeepsLineTiming(kPlusLine, 17));  // whole ticks, but 160 MHz / 17 is not a whole divider
  EXPECT_TRUE(pclkKeepsLineTiming(kPlusLine, 10));
  EXPECT_EQ(slowerPclkMhz(kPlusLine, 20), 10);
  EXPECT_EQ(slowerPclkMhz(7, 20, 11), 0);  // 11-15 MHz: none keeps the timing, the policy stays off
}

TEST(PclkBackoff, OffWithoutASlowClock) {
  PclkBackoff b;
  b.reset(20, 0);
  EXPECT_FALSE(b.enabled());
  EXPECT_EQ(b.onScanFault(0), 20);
  EXPECT_EQ(b.beforePush(1), 20);
}

TEST(PclkBackoff, FaultSlowsThenCooldownRaises) {
  PclkBackoff b;
  b.reset(20, 10);
  EXPECT_EQ(b.beforePush(0), 20);
  EXPECT_EQ(b.onScanFault(1000), 10);
  EXPECT_EQ(b.beforePush(1001), 10);  // the push again
  EXPECT_EQ(b.beforePush(1000 + PclkBackoff::kBaseCooldownMs - 1), 10);
  EXPECT_EQ(b.beforePush(1000 + PclkBackoff::kBaseCooldownMs), 20);
}

TEST(PclkBackoff, RepeatedFaultsDoubleTheCooldownUpToTheCap) {
  PclkBackoff b;
  b.reset(20, 10);
  uint32_t t = 0;
  uint32_t expected = PclkBackoff::kBaseCooldownMs;
  for (int i = 0; i < 10; ++i) {
    b.onScanFault(t);
    EXPECT_EQ(b.cooldownMs(), expected < PclkBackoff::kMaxCooldownMs ? expected : PclkBackoff::kMaxCooldownMs);
    t += b.cooldownMs();
    EXPECT_EQ(b.beforePush(t), 20);
    expected *= 2;
  }
  EXPECT_EQ(b.cooldownMs(), PclkBackoff::kMaxCooldownMs);
}

TEST(PclkBackoff, FaultWhileSlowRestartsTheCooldownWithoutDoubling) {
  PclkBackoff b;
  b.reset(20, 10);
  b.onScanFault(0);
  b.onScanFault(50000);  // still slow
  EXPECT_EQ(b.cooldownMs(), PclkBackoff::kBaseCooldownMs);
  EXPECT_EQ(b.level(), 1);
  EXPECT_EQ(b.beforePush(PclkBackoff::kBaseCooldownMs), 10);
  EXPECT_EQ(b.beforePush(50000 + PclkBackoff::kBaseCooldownMs), 20);
}

TEST(PclkBackoff, GoodFramesAtNormalForgetAStep) {
  PclkBackoff b;
  b.reset(20, 10);
  b.onScanFault(0);
  b.beforePush(PclkBackoff::kBaseCooldownMs);
  b.onScanFault(PclkBackoff::kBaseCooldownMs);  // level 2
  EXPECT_EQ(b.level(), 2);
  const uint32_t t = PclkBackoff::kBaseCooldownMs * 4;
  EXPECT_EQ(b.beforePush(t), 20);
  for (uint16_t i = 0; i < PclkBackoff::kGoodFramesToForgive; ++i) b.onGoodPush();
  EXPECT_EQ(b.level(), 1);
  for (uint16_t i = 0; i < PclkBackoff::kGoodFramesToForgive; ++i) b.onGoodPush();
  EXPECT_EQ(b.level(), 0);
  b.onScanFault(t + 1);
  EXPECT_EQ(b.cooldownMs(), PclkBackoff::kBaseCooldownMs);
}

TEST(PclkBackoff, ClockWraparound) {
  PclkBackoff b;
  b.reset(20, 10);
  const uint32_t nearWrap = 0xFFFFFFFFu - 1000u;
  b.onScanFault(nearWrap);
  EXPECT_EQ(b.beforePush(nearWrap + 500u), 10);
  EXPECT_EQ(b.beforePush(nearWrap + PclkBackoff::kBaseCooldownMs), 20);  // wrapped past zero
}
