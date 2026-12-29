#include <gtest/gtest.h>

#include "src/util/PressTiming.h"

using namespace press_timing;

TEST(PressTiming, DefaultKeepsEachKeysOwnTime) {
  EXPECT_EQ(longPress(0, POWER_LONG_PRESS_MS), 400);
  EXPECT_EQ(longPress(0, READER_KEY_LONG_PRESS_MS), 600);
  EXPECT_EQ(longPress(0, READER_BACK_LONG_PRESS_MS), 1000);
  EXPECT_EQ(doubleTap(0), 300);
}

TEST(PressTiming, AChoiceIsTheSameForEveryKey) {
  for (const uint8_t choice : LONG_PRESS_CHOICES) {
    EXPECT_EQ(longPress(choice, POWER_LONG_PRESS_MS), choice * 10);
    EXPECT_EQ(longPress(choice, READER_BACK_LONG_PRESS_MS), choice * 10);
  }
  for (const uint8_t choice : DOUBLE_TAP_CHOICES) EXPECT_EQ(doubleTap(choice), choice * 10);
}

TEST(PressTiming, AnythingElseIsTheDefault) {
  for (int stored = 1; stored < 256; ++stored) {
    const auto value = static_cast<uint8_t>(stored);
    const uint16_t press = longPress(value, READER_KEY_LONG_PRESS_MS);
    EXPECT_GE(press, 300) << stored;
    EXPECT_LE(press, 1200) << stored;
    EXPECT_GE(doubleTap(value), 200) << stored;
    EXPECT_LE(doubleTap(value), 500) << stored;
  }
  EXPECT_EQ(longPress(1, READER_KEY_LONG_PRESS_MS), 600);
  EXPECT_EQ(longPress(255, POWER_LONG_PRESS_MS), 400);
}
