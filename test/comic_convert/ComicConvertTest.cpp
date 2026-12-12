#include <ComicConvert.h>
#include <HalStorage.h>
#include <XtcParser.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

using namespace comic;
using namespace comic::convert;

namespace {

// The XTH value (0 white, 1 dark gray, 2 light gray, 3 black) of screen pixel (x, y), read the way the reader does.
int xthValue(const std::vector<uint8_t>& planes, const int width, const int height, const int x, const int y) {
  const size_t planeBytes = planes.size() / 2;
  const size_t at = static_cast<size_t>(width - 1 - x) * ((height + 7) / 8) + y / 8;
  const int bit = 7 - y % 8;
  return ((planes[at] >> bit) & 1) << 1 | ((planes[planeBytes + at] >> bit) & 1);
}

TEST(ComicConvert, PlansMixOfTurnedPagesPanelsAndWholePages) {
  const auto spread = planPage(1600, 1200, {Rect{0, 0, 100, 100}});
  ASSERT_EQ(spread.size(), 1u);
  EXPECT_TRUE(spread[0].turned);
  EXPECT_EQ(spread[0].source, (Rect{0, 0, 1600, 1200}));

  const auto panels = planPage(1000, 1500, {Rect{10, 10, 500, 400}, Rect{-5, 500, 2000, 400}});
  ASSERT_EQ(panels.size(), 2u);
  EXPECT_FALSE(panels[0].turned);
  EXPECT_EQ(panels[1].source, (Rect{0, 500, 1000, 400}));  // clamped to the page

  const auto whole = planPage(1000, 1500, {});
  ASSERT_EQ(whole.size(), 1u);
  EXPECT_EQ(whole[0].source, (Rect{0, 0, 1000, 1500}));
}

TEST(ComicConvert, PortraitLayoutCutsADoublePageInReadingOrder) {
  const auto rtl = planPage(1600, 1200, {}, Layout::Portrait, true);
  ASSERT_EQ(rtl.size(), 2u);
  EXPECT_FALSE(rtl[0].turned);
  EXPECT_EQ(rtl[0].source, (Rect{800, 0, 800, 1200}));  // the right half first
  EXPECT_EQ(rtl[1].source, (Rect{0, 0, 800, 1200}));
  const auto ltr = planPage(1600, 1200, {}, Layout::Portrait, false);
  ASSERT_EQ(ltr.size(), 2u);
  EXPECT_EQ(ltr[0].source, (Rect{0, 0, 800, 1200}));
  const auto page = planPage(1000, 1500, {Rect{0, 0, 500, 500}}, Layout::Portrait, true);
  ASSERT_EQ(page.size(), 1u);
  EXPECT_FALSE(page[0].turned);
}

TEST(ComicConvert, LandscapeLayoutTurnsEveryScreen) {
  const auto panels = planPage(1000, 1500, {Rect{0, 0, 500, 500}, Rect{0, 600, 900, 500}}, Layout::Landscape, true);
  ASSERT_EQ(panels.size(), 2u);
  EXPECT_TRUE(panels[0].turned);
  EXPECT_TRUE(panels[1].turned);
  const auto whole = planPage(1000, 1500, {}, Layout::Landscape, true);
  ASSERT_EQ(whole.size(), 1u);
  EXPECT_TRUE(whole[0].turned);
  EXPECT_TRUE(planPage(1600, 1200, {}, Layout::Landscape, true)[0].turned);
}

TEST(ComicConvert, LevelsMatchTheirXthTones) {
  // A gray ramp across: each pixel's level (0..15) and its XTH tone agree through levelCode.
  constexpr int W = 32, H = 16;  // screen heights are whole bytes of rows
  std::vector<uint8_t> gray(W * H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) gray[y * W + x] = static_cast<uint8_t>(x * 255 / (W - 1));
  std::vector<uint8_t> planes(xthBytes(W, H));
  std::vector<uint8_t> levels(levelBytes(W, H));
  packLevels(gray.data(), W, H, planes.data(), levels.data());
  constexpr int XTH_OF_CODE[4] = {3, 1, 2, 0};
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const size_t i = static_cast<size_t>(y) * W + x;
      const uint8_t level = (i & 1) ? levels[i / 2] & 0x0F : levels[i / 2] >> 4;
      EXPECT_EQ(level, grayLevel16(gray[i], x, y));
      EXPECT_EQ(xthValue(planes, W, H, x, y), XTH_OF_CODE[levelCode(level)]) << x << "," << y;
    }
  }
  EXPECT_EQ(grayLevel16(0, 1, 2), 0);
  EXPECT_EQ(grayLevel16(255, 3, 3), 15);
  EXPECT_EQ(levelCode(0), 0);
  EXPECT_EQ(levelCode(15), 3);
}

TEST(ComicConvert, PanelIsEnlargedToFillTheScreenWidth) {
  // A 200 x 100 black panel on a white 400 x 400 page: on a 480 x 800 screen it is enlarged (at most 2x) to 400 x 200.
  std::vector<uint8_t> page(400 * 400, 255);
  for (int y = 100; y < 200; y++) memset(page.data() + y * 400 + 100, 0, 200);
  std::vector<uint8_t> screen(480 * 800);
  drawScreen(page.data(), 400, 400, Screen{Rect{100, 100, 200, 100}, false}, 480, 800, screen.data());
  EXPECT_EQ(screen[400 * 480 + 240], 0);        // middle: the panel
  EXPECT_EQ(screen[400 * 480 + 35], 255);       // left of the 400-wide panel (starts at x 40)
  EXPECT_EQ(screen[400 * 480 + 41], 0);
  EXPECT_EQ(screen[295 * 480 + 240], 255);      // above it (it starts at y 300)
  EXPECT_EQ(screen[305 * 480 + 240], 0);
}

TEST(ComicConvert, TurnedScreenMatchesLandscapeClockwise) {
  // A wide page, black in its top half and left quarter. LandscapeClockwise puts landscape (lx, ly) at portrait
  // (ly, 799 - lx): the page's top on the screen's left, its left at the screen's bottom.
  std::vector<uint8_t> page(800 * 400, 255);
  memset(page.data(), 0, 800 * 200);
  for (int y = 200; y < 400; y++) memset(page.data() + y * 800, 0, 200);
  std::vector<uint8_t> screen(480 * 800);
  drawScreen(page.data(), 800, 400, Screen{Rect{0, 0, 800, 400}, true}, 480, 800, screen.data());
  // Fitted 1:1 into 800 x 480 (40 rows of white above and below): page row y is portrait column 40 + y.
  EXPECT_EQ(screen[400 * 480 + 100], 0);    // page top half
  EXPECT_EQ(screen[100 * 480 + 400], 255);  // page bottom half, right part (lx 699)
  EXPECT_EQ(screen[700 * 480 + 400], 0);    // page bottom half, left quarter (lx 99)
  EXPECT_EQ(screen[400 * 480 + 20], 255);   // the white margin
}

TEST(ComicConvert, PacksXthValues) {
  constexpr int w = 8, h = 8;
  std::vector<uint8_t> gray(w * h, 255);
  gray[0] = 0;              // (0, 0) black
  gray[3 * w + 5] = 0;      // (5, 3) black
  std::vector<uint8_t> planes(xthBytes(w, h));
  packXth(gray.data(), w, h, planes.data());
  EXPECT_EQ(xthValue(planes, w, h, 0, 0), 3);
  EXPECT_EQ(xthValue(planes, w, h, 5, 3), 3);
  EXPECT_EQ(xthValue(planes, w, h, 1, 0), 0);
  EXPECT_EQ(xthValue(planes, w, h, 7, 7), 0);
}

TEST(ComicConvert, BuiltBookOpensInTheParserWithItsChapters) {
  constexpr int w = 16, h = 16;
  std::vector<uint8_t> bytes(FIRST_PAGE_OFFSET);
  metadata(bytes.data() + HEADER_BYTES, "One Piece 01", "Oda");
  std::vector<std::vector<uint8_t>> table;
  for (int page = 0; page < 3; page++) {
    std::vector<uint8_t> gray(w * h, 255);
    gray[page] = 0;  // pixel (page, 0) black
    std::vector<uint8_t> planes(xthBytes(w, h));
    packXth(gray.data(), w, h, planes.data());
    const uint64_t offset = bytes.size();
    bytes.resize(offset + PAGE_HEADER_BYTES);
    pageHeader(bytes.data() + offset, w, h);
    bytes.insert(bytes.end(), planes.begin(), planes.end());
    std::vector<uint8_t> entry(TABLE_ENTRY_BYTES);
    tableEntry(entry.data(), offset, static_cast<uint32_t>(PAGE_HEADER_BYTES + planes.size()), w, h);
    table.push_back(entry);
  }
  const uint64_t chapterOffset = bytes.size();
  bytes.resize(chapterOffset + CHAPTER_ROW_BYTES * 3, 0);  // two chapters and the empty row ending them
  chapterRow(bytes.data() + chapterOffset, "Chapter 1", 0, 1);
  chapterRow(bytes.data() + chapterOffset + CHAPTER_ROW_BYTES, "Chapter 2", 2, 2);
  const uint64_t tableOffset = bytes.size();
  for (const auto& entry : table) bytes.insert(bytes.end(), entry.begin(), entry.end());
  header(bytes.data(), 3, false, tableOffset, chapterOffset);

  Storage.setFile("/panels.xtch", bytes);
  xtc::XtcParser parser;
  ASSERT_EQ(parser.open("/panels.xtch"), xtc::XtcError::OK);
  EXPECT_EQ(parser.getPageCount(), 3u);
  EXPECT_EQ(parser.getBitDepth(), 2);
  EXPECT_EQ(parser.getTitle(), "One Piece 01");
  EXPECT_EQ(parser.getAuthor(), "Oda");
  std::vector<uint8_t> loaded(xthBytes(w, h));
  for (int page = 0; page < 3; page++) {
    ASSERT_EQ(parser.loadPage(page, loaded.data(), loaded.size()), loaded.size());
    EXPECT_EQ(xthValue(loaded, w, h, page, 0), 3) << "page " << page;
    EXPECT_EQ(xthValue(loaded, w, h, page + 1, 0), 0) << "page " << page;
  }
  ASSERT_EQ(parser.getChapterCount(), 2u);
  xtc::ChapterInfo chapter{};
  ASSERT_TRUE(parser.getChapter(1, chapter));
  EXPECT_STREQ(chapter.name, "Chapter 2");
  EXPECT_EQ(chapter.startPage, 2);
  EXPECT_EQ(chapter.endPage, 2);
}

TEST(ComicConvert, MetadataCutsOnUtf8Boundary) {
  std::vector<uint8_t> block(TITLE_BYTES + AUTHOR_BYTES, 0xAA);
  std::string title(126, 'a');
  title += "\xC3\xA1";  // "á" would straddle the 127-byte limit
  metadata(block.data(), title, "");
  EXPECT_EQ(block[125], 'a');
  EXPECT_EQ(block[126], 0);
  EXPECT_EQ(block[TITLE_BYTES], 0);
}

}  // namespace
