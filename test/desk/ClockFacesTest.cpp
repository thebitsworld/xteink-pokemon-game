#include <gtest/gtest.h>

#include <set>

#include "ClockFaces.h"

namespace {

TEST(ClockFaces, UnknownSavedFaceIsTheDigits) {
  EXPECT_EQ(desk::clockFaceOf(0), desk::ClockFace::Digits);
  EXPECT_EQ(desk::clockFaceOf(4), desk::ClockFace::Calendar);
  EXPECT_EQ(desk::clockFaceOf(5), desk::ClockFace::Digits);
  EXPECT_EQ(desk::clockFaceOf(255), desk::ClockFace::Digits);
}

TEST(ClockFaces, DialPointsRunClockwiseFromTheTop) {
  const auto at = [](const float sixtieths) { return desk::dialPoint(100, 100, sixtieths, 50.0f); };
  EXPECT_EQ(at(0).x, 100);
  EXPECT_EQ(at(0).y, 50);
  EXPECT_EQ(at(15).x, 150);
  EXPECT_EQ(at(15).y, 100);
  EXPECT_EQ(at(30).x, 100);
  EXPECT_EQ(at(30).y, 150);
  EXPECT_EQ(at(45).x, 50);
  EXPECT_EQ(at(45).y, 100);
}

TEST(ClockFaces, HourHandCreepsWithTheMinutes) {
  EXPECT_FLOAT_EQ(desk::hourHandAt(0, 0), 0.0f);
  EXPECT_FLOAT_EQ(desk::hourHandAt(12, 0), 0.0f);
  EXPECT_FLOAT_EQ(desk::hourHandAt(15, 30), 17.5f);
  EXPECT_FLOAT_EQ(desk::hourHandAt(23, 48), 59.0f);
}

TEST(ClockFaces, EveryDigitLightsItsOwnSegments) {
  std::set<int> seen;
  for (int d = 0; d <= 9; ++d) seen.insert(desk::digitSegments(d));
  EXPECT_EQ(seen.size(), 10u);
  EXPECT_EQ(desk::digitSegments(8), 0x7F);
  EXPECT_EQ(desk::digitSegments(1), 0x06);  // both right-hand segments
  EXPECT_EQ(desk::digitSegments(-1), 0);
  EXPECT_EQ(desk::digitSegments(10), 0);
}

}  // namespace
