#include <gtest/gtest.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "Comic.h"

namespace {

TEST(ComicPages, KeepsDrawableImagesOnly) {
  EXPECT_TRUE(comic::isPageName("001.jpg"));
  EXPECT_TRUE(comic::isPageName("ch1/002.JPEG"));
  EXPECT_TRUE(comic::isPageName("a/b/c.Png"));
  EXPECT_TRUE(comic::isPageName("x.gif"));
  EXPECT_FALSE(comic::isPageName("ch1/"));
  EXPECT_FALSE(comic::isPageName("__MACOSX/._001.jpg"));
  EXPECT_FALSE(comic::isPageName("vol/__MACOSX/001.jpg"));
  EXPECT_FALSE(comic::isPageName("ch1/.hidden.jpg"));
  EXPECT_FALSE(comic::isPageName("ComicInfo.xml"));
  EXPECT_FALSE(comic::isPageName("001.webp"));
  EXPECT_FALSE(comic::isPageName("notes.txt"));
}

TEST(ComicPages, NaturalOrder) {
  EXPECT_TRUE(comic::naturalLess("p2.jpg", "p10.jpg"));
  EXPECT_FALSE(comic::naturalLess("p10.jpg", "p2.jpg"));
  EXPECT_TRUE(comic::naturalLess("Page 9", "page 10"));
  EXPECT_TRUE(comic::naturalLess("01.jpg", "1.jpg"));
  EXPECT_FALSE(comic::naturalLess("1.jpg", "01.jpg"));
  EXPECT_TRUE(comic::naturalLess("ch2/010.jpg", "ch10/001.jpg"));
  EXPECT_TRUE(comic::naturalLess("a.jpg", "a1.jpg"));
  EXPECT_FALSE(comic::naturalLess("x.jpg", "x.jpg"));
  // Equal but for case: still a strict order.
  EXPECT_NE(comic::naturalLess("A.jpg", "a.jpg"), comic::naturalLess("a.jpg", "A.jpg"));
  // Digits sort before letters (a KCC cover "000_x" before "kcc-0000").
  EXPECT_TRUE(comic::naturalLess("v/0001/000_Erza.jpg", "v/0001/kcc-0000-kcc_Erza.jpg"));
}

TEST(ComicPages, ListSortsAndFindsComicInfo) {
  comic::PageList list;
  for (const char* name : {"ComicInfo.xml", "vol/", "vol/0010/kcc-0011.jpg", "vol/0002/kcc-0003.jpg", "vol/0002/",
                           "vol/0002/kcc-0002.jpg", "__MACOSX/vol/._a.jpg", "vol/cover.webp", "vol/0010/a.txt",
                           "vol/ComicInfo.xml"}) {
    list.offer(name);
  }
  list.finish();
  ASSERT_EQ(list.size(), 3u);
  EXPECT_EQ(list.at(0), "vol/0002/kcc-0002.jpg");
  EXPECT_EQ(list.at(1), "vol/0002/kcc-0003.jpg");
  EXPECT_EQ(list.at(2), "vol/0010/kcc-0011.jpg");
  EXPECT_EQ(list.infoEntry(), "ComicInfo.xml");
  EXPECT_EQ(list.unsupportedImages(), 1u);
}

TEST(ComicInfo, ReadsTheUsualTags) {
  const auto info = comic::parseComicInfo(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?><ComicInfo xmlns:xsd=\"x\"><Series>7 Vi\xC3\xAAn Ng\xE1\xBB\x8D"
      "c R\xE1\xBB\x93ng</Series><Number>3</Number><Writer> Toriyama Akira </Writer>"
      "<Manga>YesAndRightToLeft</Manga></ComicInfo>");
  EXPECT_EQ(info.series, "7 Vi\xC3\xAAn Ng\xE1\xBB\x8D" "c R\xE1\xBB\x93ng");
  EXPECT_EQ(info.writer, "Toriyama Akira");
  EXPECT_TRUE(info.manga);
  EXPECT_EQ(info.displayTitle(), "7 Vi\xC3\xAAn Ng\xE1\xBB\x8D" "c R\xE1\xBB\x93ng #3");
}

TEST(ComicInfo, EntitiesTitleAndNoManga) {
  const auto info = comic::parseComicInfo(
      "<ComicInfo><Title>Tom &amp; Jerry &#8212; &#x4E00;</Title><Manga>Yes</Manga></ComicInfo>");
  EXPECT_EQ(info.title, "Tom & Jerry \xE2\x80\x94 \xE4\xB8\x80");
  EXPECT_FALSE(info.manga);  // "Yes" is a manga read left to right
  EXPECT_EQ(info.displayTitle(), info.title);
  EXPECT_EQ(comic::parseComicInfo("not xml").displayTitle(), "");
}

TEST(ComicGeometry, FitKeepsAspectAndCentres) {
  // 1209x1612 page on a 480x800 screen: width-bound.
  const auto r = comic::fitRect(1209, 1612, 480, 800);
  EXPECT_EQ(r.width, 480);
  EXPECT_EQ(r.height, 640);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 80);
  // A double page on a landscape 800x480 screen: width-bound too.
  const auto d = comic::fitRect(2418, 1612, 800, 480);
  EXPECT_EQ(d.width, 720);
  EXPECT_EQ(d.height, 480);
  EXPECT_EQ(d.x, 40);
  // A tiny image is not blown up past maxScale.
  const auto t = comic::fitRect(100, 100, 800, 800, 2.0f);
  EXPECT_EQ(t.width, 200);
  EXPECT_EQ(t.x, 300);
  EXPECT_EQ(comic::fitRect(0, 10, 10, 10).width, 0);
}

TEST(ComicGeometry, DoublePage) {
  EXPECT_TRUE(comic::isDoublePage(2418, 1612));
  EXPECT_FALSE(comic::isDoublePage(1209, 1612));
  EXPECT_FALSE(comic::isDoublePage(1000, 1000));
}

TEST(ComicGeometry, ZoomTilesInReadingOrder) {
  // 55% of 1000 x 1600 each way.
  const auto t0 = comic::zoomTile(1000, 1600, 0, false);
  EXPECT_EQ(t0, (comic::Rect{0, 0, 550, 880}));
  EXPECT_EQ(comic::zoomTile(1000, 1600, 1, false), (comic::Rect{450, 0, 550, 880}));
  EXPECT_EQ(comic::zoomTile(1000, 1600, 2, false), (comic::Rect{0, 720, 550, 880}));
  EXPECT_EQ(comic::zoomTile(1000, 1600, 3, false), (comic::Rect{450, 720, 550, 880}));
  // Manga: right column first.
  EXPECT_EQ(comic::zoomTile(1000, 1600, 0, true), (comic::Rect{450, 0, 550, 880}));
  EXPECT_EQ(comic::zoomTile(1000, 1600, 1, true), (comic::Rect{0, 0, 550, 880}));
  EXPECT_EQ(comic::zoomTile(1000, 1600, 3, true), (comic::Rect{0, 720, 550, 880}));
  // Neighbours overlap by 10% of the image.
  EXPECT_EQ(t0.x + t0.width - comic::zoomTile(1000, 1600, 1, false).x, 100);
  EXPECT_EQ(comic::zoomTile(1000, 1600, 4, false).width, 0);
}

// A white page with black-framed panels drawn in (values 0 = black ... 3 = white).
struct TestPage {
  int width;
  int height;
  std::vector<uint8_t> values;
  TestPage(int w, int h) : width(w), height(h), values(static_cast<size_t>(w) * h, 3) {}
  void fill(int x, int y, int w, int h, uint8_t v) {
    for (int yy = y; yy < y + h; yy++)
      for (int xx = x; xx < x + w; xx++) values[static_cast<size_t>(yy) * width + xx] = v;
  }
  // A panel: a black frame around a grey inside, like an inked panel with tones.
  void panel(int x, int y, int w, int h) {
    fill(x, y, w, h, 0);
    fill(x + 2, y + 2, w - 4, h - 4, 2);
  }
  std::vector<comic::Rect> find(bool rtl = false) const {
    return comic::findPanels(values.data(), width, height, rtl);
  }
};

bool near(const comic::Rect& r, int x, int y, int w, int h) {
  const int slack = 12;  // the padding added around a panel
  return std::abs(r.x - x) <= slack && std::abs(r.y - y) <= slack && std::abs(r.width - w) <= 2 * slack &&
         std::abs(r.height - h) <= 2 * slack;
}

TEST(ComicPanels, GridInReadingOrder) {
  TestPage page(480, 800);
  page.panel(20, 20, 210, 370);   // top left
  page.panel(250, 20, 210, 370);  // top right
  page.panel(20, 410, 440, 370);  // bottom, full width
  page.fill(235, 790, 10, 6, 0);  // a page number in the margin
  const auto panels = page.find();
  ASSERT_EQ(panels.size(), 3u);
  EXPECT_TRUE(near(panels[0], 20, 20, 210, 370));
  EXPECT_TRUE(near(panels[1], 250, 20, 210, 370));
  EXPECT_TRUE(near(panels[2], 20, 410, 440, 370));
}

TEST(ComicPanels, MangaReadsRightToLeft) {
  TestPage page(480, 800);
  page.panel(20, 20, 210, 760);
  page.panel(250, 20, 210, 370);
  page.panel(250, 410, 210, 370);
  const auto panels = page.find(true);
  ASSERT_EQ(panels.size(), 3u);
  EXPECT_TRUE(near(panels[0], 250, 20, 210, 370));   // right column, top
  EXPECT_TRUE(near(panels[1], 250, 410, 210, 370));  // right column, bottom
  EXPECT_TRUE(near(panels[2], 20, 20, 210, 760));    // then the left column
}

TEST(ComicPanels, StrayDotsInAGutterDoNotJoinPanels) {
  TestPage page(480, 800);
  page.panel(20, 20, 440, 370);
  page.panel(20, 410, 440, 370);
  for (int x = 30; x < 450; x += 97) page.fill(x, 400, 1, 1, 0);  // dither specks in the gutter
  EXPECT_EQ(page.find().size(), 2u);
}

TEST(ComicPanels, OnePanelOrNoGuttersMeansNone) {
  TestPage single(480, 800);
  single.panel(20, 20, 440, 760);
  EXPECT_TRUE(single.find().empty());
  TestPage splash(480, 800);
  splash.fill(0, 0, 480, 800, 1);  // art to every edge
  EXPECT_TRUE(splash.find().empty());
  TestPage blank(480, 800);
  EXPECT_TRUE(blank.find().empty());
}

TEST(ComicPanels, TooManyMeansNone) {
  TestPage page(480, 800);
  for (int row = 0; row < 6; row++)
    for (int col = 0; col < 4; col++) page.panel(10 + col * 117, 10 + row * 130, 100, 115);
  EXPECT_TRUE(page.find().empty());  // 24 panels: a page of thumbnails, not worth stepping through
}

TEST(ComicPanels, GreyHairlineGutterBetweenFramesSplits) {
  // Two panels whose gutter, a pixel wide at screen size, came out grey (half its pixels dithered dark).
  TestPage page(480, 800);
  page.panel(20, 20, 220, 760);
  page.panel(243, 20, 217, 760);
  for (int y = 20; y < 780; y += 2) page.fill(240, y, 3, 1, 1);
  const auto panels = page.find();
  ASSERT_EQ(panels.size(), 2u);
  EXPECT_LT(panels[0].x + panels[0].width, panels[1].x + 12);
}

TEST(ComicPanels, ShapesWithoutFramesAreNotPanels) {
  // An illustrated page: round blobs of art with white between them, no frames.
  TestPage page(480, 800);
  const auto disk = [&](int cx, int cy, int r) {
    for (int y = cy - r; y <= cy + r; y++)
      for (int x = cx - r; x <= cx + r; x++)
        if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) page.fill(x, y, 1, 1, 1);
  };
  disk(130, 150, 100);
  disk(360, 160, 90);
  disk(240, 560, 170);
  EXPECT_TRUE(page.find().empty());
}

TEST(ComicPanels, SlantedGutterSplitsAlongTheIslands) {
  // Two framed panels parted by a slanted gutter: no straight line of paper crosses the page.
  TestPage page(480, 800);
  for (int x = 20; x < 460; x++) {
    const int edge = 300 + (x - 20) * 80 / 440;  // the gutter runs from y 300 (left) down to y 380 (right)
    const bool side = x < 22 || x >= 458;
    page.fill(x, 20, 1, edge - 20, 0);
    if (!side) page.fill(x, 22, 1, edge - 24, 2);
    page.fill(x, edge + 8, 1, 780 - edge - 8, 0);
    if (!side) page.fill(x, edge + 10, 1, 780 - edge - 12, 2);
  }
  const auto panels = page.find();
  ASSERT_EQ(panels.size(), 2u);
  EXPECT_LT(panels[0].y, panels[1].y);
  EXPECT_LE(panels[0].y + panels[0].height, 400);
  EXPECT_GE(panels[1].y, 290);
}

TEST(ComicPanels, ScaleFitsTheScreenWithinLimits) {
  EXPECT_FLOAT_EQ(comic::panelScale({0, 0, 240, 400}, 480, 800, 3.0f), 2.0f);
  EXPECT_FLOAT_EQ(comic::panelScale({0, 0, 100, 100}, 480, 800, 2.0f), 2.0f);   // capped
  EXPECT_FLOAT_EQ(comic::panelScale({0, 0, 480, 300}, 480, 800, 2.0f), 1.0f);   // already full width
}

}  // namespace
