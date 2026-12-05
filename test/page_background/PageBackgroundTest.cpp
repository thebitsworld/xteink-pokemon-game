#include <gtest/gtest.h>

#include "lib/Epub/Epub/PageBackground.h"

using pageBackground::Pattern;

TEST(PageBackground, OldRuledLineValuesKeepTheirMeaning) {
  EXPECT_FALSE(pageBackground::enabled(0));
  for (uint8_t shade = 1; shade <= 3; ++shade) {
    EXPECT_TRUE(pageBackground::enabled(shade));
    EXPECT_EQ(pageBackground::pattern(shade), Pattern::Lines);
    EXPECT_EQ(pageBackground::shade(shade), shade);
    // The dotted line spacing the ruled lines always used: 4, 2, 1 pixels.
    EXPECT_EQ(pageBackground::strokeStep(shade), 1 << (3 - shade));
  }
}

TEST(PageBackground, EveryPatternHasThreeShades) {
  for (Pattern p : {Pattern::Lines, Pattern::Grid, Pattern::Dots}) {
    for (uint8_t shade = 1; shade <= 3; ++shade) {
      const uint8_t setting = pageBackground::settingFor(p, shade);
      EXPECT_LT(setting, pageBackground::SETTING_COUNT);
      EXPECT_EQ(pageBackground::pattern(setting), p);
      EXPECT_EQ(pageBackground::shade(setting), shade);
    }
    EXPECT_EQ(pageBackground::settingFor(p, 0), 0);
    EXPECT_EQ(pageBackground::settingFor(p, 4), 0);
  }
  for (uint8_t bad : {10, 11, 255}) {
    EXPECT_FALSE(pageBackground::enabled(bad));
    EXPECT_EQ(pageBackground::shade(bad), 0);
  }
}

TEST(PageBackground, LatticeStartsOnTheGrid) {
  EXPECT_EQ(pageBackground::firstLatticeAtOrAfter(10, 7, 0), 10);
  EXPECT_EQ(pageBackground::firstLatticeAtOrAfter(10, 7, 10), 10);
  EXPECT_EQ(pageBackground::firstLatticeAtOrAfter(10, 7, 11), 17);
  EXPECT_EQ(pageBackground::firstLatticeAtOrAfter(10, 7, 17), 17);
  EXPECT_EQ(pageBackground::dotSize(1), 1);
  EXPECT_EQ(pageBackground::dotSize(3), 3);
}
