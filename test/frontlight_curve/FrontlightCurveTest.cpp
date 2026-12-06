#include <gtest/gtest.h>

#include "FrontlightCurve.h"

using namespace freeink::frontlight;

namespace {
constexpr uint32_t FULL_10BIT = 1023;
}

TEST(FrontlightCurve, OffAndKneeAndAboveUnchanged) {
  EXPECT_EQ(totalDuty(0, FULL_10BIT, 0, 100), 0u);
  for (uint32_t p = kSoftKneePercent; p <= 100; ++p) {
    EXPECT_EQ(totalDuty(p, FULL_10BIT, 0, 100), curveDuty(p, FULL_10BIT, 0, 100)) << p;
    EXPECT_EQ(totalDuty(p, FULL_10BIT, 0, 20), curveDuty(p, FULL_10BIT, 0, 20)) << p;
  }
  EXPECT_EQ(totalDuty(100, FULL_10BIT, 0, 100), FULL_10BIT);
}

TEST(FrontlightCurve, X4ProBottomIsDimmerAndEveryStepDistinct) {
  // 1% stays the dimmest light (1 LSB); each step up to the knee adds light, never more than the old curve.
  EXPECT_EQ(totalDuty(1, FULL_10BIT, 0, 100), 1u);
  uint32_t last = 0;
  for (uint32_t p = 1; p <= 100; ++p) {
    const uint32_t d = totalDuty(p, FULL_10BIT, 0, 100);
    EXPECT_GT(d, last) << p;
    EXPECT_LE(d, curveDuty(p, FULL_10BIT, 0, 100)) << p;
    last = d;
  }
  EXPECT_EQ(totalDuty(10, FULL_10BIT, 0, 100), 10u);  // was 23
  EXPECT_LT(totalDuty(20, FULL_10BIT, 0, 100), curveDuty(20, FULL_10BIT, 0, 100));
}

TEST(FrontlightCurve, CappedLightNeverBrighterAndMonotonic) {
  // Metalio Plus: 20% cap, 204 LSB. The bottom has no spare resolution: the old values stay.
  uint32_t last = 0;
  for (uint32_t p = 1; p <= 100; ++p) {
    const uint32_t d = totalDuty(p, FULL_10BIT, 0, 20);
    EXPECT_GE(d, last) << p;
    EXPECT_GE(d, 1u) << p;
    EXPECT_LE(d, curveDuty(p, FULL_10BIT, 0, 20)) << p;
    last = d;
  }
  EXPECT_EQ(totalDuty(100, FULL_10BIT, 0, 20), FULL_10BIT * 20 / 100);
}

TEST(FrontlightCurve, BoostFloorKeptAsTheDimmest) {
  const uint32_t floor = 100;  // a boost EN board's hold floor
  EXPECT_GE(totalDuty(1, FULL_10BIT, floor, 100), floor);
  uint32_t last = 0;
  for (uint32_t p = 1; p <= 100; ++p) {
    const uint32_t d = totalDuty(p, FULL_10BIT, floor, 100);
    EXPECT_GE(d, floor) << p;
    EXPECT_GT(d, last) << p;
    last = d;
  }
}
