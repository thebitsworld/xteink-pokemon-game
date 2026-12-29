#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "../../src/activities/reader/TxtLineSpacingFit.h"

namespace {
struct Row {
  int height;
  int offset;
};
struct Line {
  std::string text;
  Row row;
};
std::vector<Line> page(const int rows, const int height) { return std::vector<Line>(rows, {"text", {height, 0}}); }
int total(const std::vector<Line>& lines) {
  int sum = 0;
  for (const auto& line : lines) sum += line.row.height;
  return sum;
}
}  // namespace

TEST(TxtLineSpacing, SharesTheGapBetweenTheRows) {
  auto lines = page(4, 20);
  txt_line_spacing::fitPage(lines, 87, false, [](const std::string&) { return 16; });
  EXPECT_EQ(total(lines), 87);
  EXPECT_EQ(lines.back().row.height, 20);
  for (int i = 0; i < 3; ++i) {
    EXPECT_GE(lines[i].row.height, 22);
    EXPECT_LE(lines[i].row.height, 23);
    EXPECT_EQ(lines[i].row.offset, 0);
  }
}

TEST(TxtLineSpacing, LeavesShortAndExactPagesAlone) {
  for (const int viewport : {80, 100, 79, 300}) {
    auto lines = page(4, 20);
    txt_line_spacing::fitPage(lines, viewport, false, [](const std::string&) { return 16; });
    EXPECT_EQ(total(lines), 80) << viewport;
  }
  auto single = page(1, 20);
  txt_line_spacing::fitPage(single, 30, false, [](const std::string&) { return 16; });
  EXPECT_EQ(single[0].row.height, 20);
}

TEST(TxtLineSpacing, KeepsTheLastLinesInkOnThePage) {
  auto lines = page(3, 10);  // tight spacing: the ink is 14 high
  txt_line_spacing::fitPage(lines, 38, false, [](const std::string&) { return 14; });
  EXPECT_EQ(lines[0].row.height + lines[1].row.height + 14, 38);
}

TEST(TxtLineSpacing, CentersTheTextOfRuledRows) {
  auto lines = page(3, 20);
  txt_line_spacing::fitPage(lines, 68, true, [](const std::string&) { return 0; });
  EXPECT_EQ(lines[0].row.height, 24);
  EXPECT_EQ(lines[0].row.offset, 2);
  EXPECT_EQ(lines[2].row.offset, 0);
}
