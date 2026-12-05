#include <gtest/gtest.h>

#include "PlusPower/PlusCpuPolicy.h"

using plus_cpu::evaluate;
using plus_cpu::Inputs;
using plus_cpu::needsLowSpeedMspi;
using plus_cpu::State;
using plus_cpu::targetMhz;

TEST(PlusCpuPolicy, MspiThresholdAtPsram250) {
  // PSRAM at 250 MHz (CONFIG_SPIRAM_SPEED_250M on the S31 libs): 240 and 320 keep the high-speed mode, 80 and 160 do
  // not - the 240 -> 80 switch that froze the unit needed the low-speed mode first.
  EXPECT_FALSE(needsLowSpeedMspi(320, 250));
  EXPECT_FALSE(needsLowSpeedMspi(240, 250));
  EXPECT_FALSE(needsLowSpeedMspi(188, 250));
  EXPECT_TRUE(needsLowSpeedMspi(187, 250));
  EXPECT_TRUE(needsLowSpeedMspi(160, 250));
  EXPECT_TRUE(needsLowSpeedMspi(80, 250));
}

TEST(PlusCpuPolicy, OffByDefaultNeverIdles) {
  Inputs in;
  in.idleRequested = true;
  EXPECT_EQ(evaluate(in), State::Active);
  EXPECT_EQ(targetMhz(evaluate(in), 240, 80), 240);
}

TEST(PlusCpuPolicy, IdleOnlyWithTheSettingAndNoCriticalWork) {
  Inputs in;
  in.savingOn = true;
  EXPECT_EQ(evaluate(in), State::Active);
  in.idleRequested = true;
  EXPECT_EQ(evaluate(in), State::Idle);
  EXPECT_EQ(targetMhz(evaluate(in), 240, 80), 80);
  for (int which = 0; which < 3; ++which) {
    Inputs c = in;
    if (which == 0) c.locked = true;
    if (which == 1) c.wifiOn = true;
    if (which == 2) c.audioOpen = true;
    EXPECT_EQ(evaluate(c), State::Critical) << which;
    EXPECT_EQ(targetMhz(evaluate(c), 240, 80), 240) << which;
  }
}
