#include <gtest/gtest.h>

#include "LuaViewport.h"

using lua_view::View;

namespace {
// The X4 Pro's default calibration (9 / 7 / 3 / 7 px) on its 480x800 portrait screen.
constexpr View X4_PRO{7, 9, 466, 788};
}  // namespace

TEST(LuaViewport, TouchInsideTheViewMovesByItsOrigin) {
  const auto p = lua_view::toApp(X4_PRO, 100, 200);
  EXPECT_EQ(p.x, 93);
  EXPECT_EQ(p.y, 191);
  const auto corner = lua_view::toApp(X4_PRO, 7, 9);
  EXPECT_EQ(corner.x, 0);
  EXPECT_EQ(corner.y, 0);
}

TEST(LuaViewport, TouchOnTheBezelCountsAsTheNearestEdge) {
  const auto topLeft = lua_view::toApp(X4_PRO, 0, 0);
  EXPECT_EQ(topLeft.x, 0);
  EXPECT_EQ(topLeft.y, 0);
  const auto bottomRight = lua_view::toApp(X4_PRO, 479, 799);
  EXPECT_EQ(bottomRight.x, 465);
  EXPECT_EQ(bottomRight.y, 787);
}

TEST(LuaViewport, UncalibratedScreenIsTheView) {
  const View whole{0, 0, 480, 800};
  const auto p = lua_view::toApp(whole, 123, 456);
  EXPECT_EQ(p.x, 123);
  EXPECT_EQ(p.y, 456);
  EXPECT_EQ(lua_view::centredX(whole, 80), 200);
}

TEST(LuaViewport, CentredTextUsesTheView) {
  EXPECT_EQ(lua_view::centredX(X4_PRO, 66), 7 + 200);
  EXPECT_EQ(lua_view::centredX(X4_PRO, 466), 7);
  EXPECT_EQ(lua_view::centredX(X4_PRO, 600), 7);
}
