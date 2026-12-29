#include <gtest/gtest.h>

#include "ImageZoomGeometry.h"

using namespace image_zoom;

TEST(ImageZoomGeometry, WholePictureFitsTheViewInItsOwnShape) {
  const Size view{480, 760};
  const Size wide = fit({600, 300}, view);
  EXPECT_EQ(wide.width, 480);
  EXPECT_EQ(wide.height, 240);
  const Size tall = fit({100, 400}, view);
  EXPECT_EQ(tall.width, 190);
  EXPECT_EQ(tall.height, 760);
  EXPECT_EQ(fit({4000, 1}, view).height, 1);
  EXPECT_EQ(fit({0, 10}, view).width, 0);
}

TEST(ImageZoomGeometry, LevelsGoRoundAndSkipThoseThatCouldNotBeMade) {
  EXPECT_EQ(nextLevel(2, MAX), 3);
  EXPECT_EQ(nextLevel(3, MAX), 4);
  EXPECT_EQ(nextLevel(4, MAX), WHOLE);
  EXPECT_EQ(nextLevel(WHOLE, MAX), 2);
  EXPECT_EQ(nextLevel(3, 3), WHOLE);
  EXPECT_EQ(nextLevel(WHOLE, WHOLE), WHOLE);
}

TEST(ImageZoomGeometry, TheViewStaysOnThePictureAndSmallOnesAreCentred) {
  const Size view{480, 760};
  const Point far = clampOffset({5000, -20}, {960, 1520}, view);
  EXPECT_EQ(far.x, 480);
  EXPECT_EQ(far.y, 0);
  const Point low = clampOffset({5000, 300}, {960, 480}, view);
  EXPECT_EQ(low.x, 480);
  EXPECT_EQ(low.y, -140);
}

TEST(ImageZoomGeometry, ZoomingKeepsTheSpotUnderTheFinger) {
  const Size view{480, 760};
  const Size two{960, 1520};
  const Size four{1920, 3040};
  const Point anchor{100, 200};
  const Point at = zoomOffset({300, 400}, two, four, view, anchor);
  EXPECT_EQ((at.x + anchor.x) / 2, 300 + anchor.x);
  EXPECT_EQ((at.y + anchor.y) / 2, 400 + anchor.y);
  const Point back = zoomOffset(at, four, two, view, anchor);
  EXPECT_EQ(back.x, 300);
  EXPECT_EQ(back.y, 400);
  // A finger beside a centred picture counts as its nearest edge, and the view still ends on the picture.
  const Point edge = zoomOffset({0, -260}, {480, 240}, two, view, {470, 10});
  EXPECT_EQ(edge.y, 0);
  EXPECT_EQ(edge.x, 470);
}

TEST(ImageZoomGeometry, KeysReachEveryPartOfThePicture) {
  const Size view{480, 760};
  const Size size{1920, 3040};
  Point at{0, 0};
  int seen = view.width;
  int presses = 0;
  while (at.x + view.width < size.width && presses < 20) {
    at = panOffset(at, size, view, 1, 0);
    EXPECT_LE(at.x, seen);  // no strip skipped
    seen = at.x + view.width;
    ++presses;
  }
  EXPECT_EQ(presses, 5);
  EXPECT_EQ(at.y, 0);
  at = panOffset(at, size, view, 0, 1);
  EXPECT_EQ(at.y, 456);
  at = panOffset(at, size, view, -1, 0);
  EXPECT_EQ(at.x, 1440 - 288);
}
