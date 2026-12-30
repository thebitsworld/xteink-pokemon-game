#include <gtest/gtest.h>

#include "src/util/WordHoldActions.h"

using namespace word_hold;

namespace {
constexpr uint8_t ALL = LOOKUP | HIGHLIGHT | ASK_AI;
constexpr uint8_t NO_AI = LOOKUP | HIGHLIGHT;
}  // namespace

TEST(WordHoldActions, EverythingOnIsTheOldToolbar) {
  EXPECT_EQ(offered(ALL, ALL), ALL);
  EXPECT_EQ(offered(ALL, NO_AI), NO_AI);
  for (const bool still : {false, true}) EXPECT_EQ(atRelease(NO_AI, 0, still), 0);
  // Long-press Text on Look Up or Clip runs at once, but not after a drag.
  EXPECT_EQ(atRelease(ALL, LOOKUP, true), LOOKUP);
  EXPECT_EQ(atRelease(ALL, HIGHLIGHT, true), HIGHLIGHT);
  EXPECT_EQ(atRelease(ALL, LOOKUP, false), 0);
}

TEST(WordHoldActions, TheOnlyOneLeftRunsAtOnce) {
  for (const uint8_t action : {LOOKUP, HIGHLIGHT, ASK_AI}) {
    EXPECT_EQ(offered(action, ALL), action);
    for (const bool still : {false, true}) {
      EXPECT_EQ(atRelease(action, 0, still), action);
      EXPECT_EQ(atRelease(action, LOOKUP, still), action);
    }
  }
}

TEST(WordHoldActions, NothingLeftIsEverything) {
  EXPECT_EQ(offered(0, NO_AI), NO_AI);
  EXPECT_EQ(offered(ASK_AI, NO_AI), NO_AI);  // Ask AI alone, on a reader without it
  EXPECT_EQ(atRelease(offered(0, NO_AI), 0, true), 0);
}

TEST(WordHoldActions, ASwitchedOffActionIsNotRunByLongPressText) {
  const uint8_t left = offered(HIGHLIGHT | ASK_AI, ALL);
  EXPECT_EQ(atRelease(left, LOOKUP, true), 0);
  EXPECT_EQ(atRelease(left, HIGHLIGHT, true), HIGHLIGHT);
}

TEST(WordHoldActions, OneSwitchStaysOn) {
  EXPECT_EQ(kept(LOOKUP, ALL, ALL), LOOKUP);
  EXPECT_EQ(kept(0, HIGHLIGHT, ALL), HIGHLIGHT);
  EXPECT_EQ(kept(0, LOOKUP | HIGHLIGHT, ALL), LOOKUP | HIGHLIGHT);  // a web save can turn several off at once
  EXPECT_EQ(kept(0, 0, ALL), ALL);
  // Ask AI has no switch to see on a reader without it.
  EXPECT_EQ(kept(ASK_AI, LOOKUP | ASK_AI, NO_AI), LOOKUP | ASK_AI);
  EXPECT_EQ(kept(ASK_AI, ASK_AI, NO_AI), ALL);
}

TEST(WordHoldActions, MaskFollowsTheThreeSwitches) {
  EXPECT_EQ(mask(false, false, false), 0);
  EXPECT_EQ(mask(true, false, true), LOOKUP | ASK_AI);
  EXPECT_EQ(mask(true, true, true), ALL);
}
