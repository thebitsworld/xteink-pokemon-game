#include <gtest/gtest.h>

#include "src/util/TapZones.h"

using tap_zones::Layout;
using tap_zones::Zone;

namespace {
constexpr int W = 480;
constexpr int H = 800;

Zone at(const Layout layout, const int x, const int y, const bool mirrored = false, const bool rtl = false,
        const bool menu = true) {
  return tap_zones::zoneAt(layout, x, y, W, H, mirrored, rtl, menu);
}
}  // namespace

// The layout every reader had before the setting: ReaderUtils' old formula, at every x.
TEST(TapZones, TheDefaultIsTheOldLayout) {
  for (const bool mirrored : {false, true}) {
    for (const bool rtl : {false, true}) {
      for (int x = 0; x < W; ++x) {
        const bool inverted = mirrored != rtl;
        const bool next = inverted ? x < (W * 2) / 3 : x >= W / 3;
        ASSERT_EQ(at(Layout::LeftThird, x, H / 2, mirrored, rtl), next ? Zone::Next : Zone::Previous) << x;
      }
    }
  }
}

TEST(TapZones, HalvesSplitInTheMiddle) {
  EXPECT_EQ(at(Layout::LeftHalf, W / 2 - 1, 10), Zone::Previous);
  EXPECT_EQ(at(Layout::LeftHalf, W / 2, 10), Zone::Next);
  EXPECT_EQ(at(Layout::LeftHalf, W / 2 - 1, 10, true), Zone::Next);
  EXPECT_EQ(at(Layout::LeftHalf, W / 2, 10, false, true), Zone::Previous);
  EXPECT_EQ(at(Layout::LeftHalf, W / 2, 10, true, true), Zone::Next);
}

TEST(TapZones, TopThirdIsTheSameForBothHandsAndBothReadingDirections) {
  for (const int x : {0, W / 2, W - 1}) {
    for (const bool rtl : {false, true}) {
      EXPECT_EQ(at(Layout::TopThird, x, H / 3 - 1, false, rtl), Zone::Previous);
      EXPECT_EQ(at(Layout::TopThird, x, H / 3, false, rtl), Zone::Next);
      EXPECT_EQ(at(Layout::TopThird, x, 0, true, rtl), Zone::Next);
      EXPECT_EQ(at(Layout::TopThird, x, H - 1, true, rtl), Zone::Previous);
    }
  }
}

TEST(TapZones, MenuTakesTheMiddleThirdOnlyWhereThereIsAMenu) {
  EXPECT_EQ(at(Layout::MenuMiddle, W / 3 - 1, 10), Zone::Previous);
  EXPECT_EQ(at(Layout::MenuMiddle, W / 3, 10), Zone::Menu);
  EXPECT_EQ(at(Layout::MenuMiddle, W * 2 / 3 - 1, 10), Zone::Menu);
  EXPECT_EQ(at(Layout::MenuMiddle, W * 2 / 3, 10), Zone::Next);
  EXPECT_EQ(at(Layout::MenuMiddle, W / 2, 10, true), Zone::Menu);
  EXPECT_EQ(at(Layout::MenuMiddle, 0, 10, true), Zone::Next);
  EXPECT_EQ(at(Layout::MenuMiddle, W - 1, 10, false, true), Zone::Previous);
  EXPECT_EQ(at(Layout::MenuMiddle, W / 2, 10, false, false, false), Zone::Next);
}
