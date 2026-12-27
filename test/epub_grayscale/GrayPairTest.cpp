// Both gray planes in one traversal against one plane at a time, over the built-in reading fonts (PLAN 168).
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_regular.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace {
constexpr const char* LINES[] = {"Quick wizards jumped, fjord: ffi 0123456789",
                                 "Đường về nhà ngắn ngủi, trời ửng hồng; ỷ lại", "Ægir Øresund ß „Größe“ — naïve…"};

struct Planes {
  std::vector<uint8_t> lsb, msb;
  bool operator==(const Planes&) const = default;
};

struct GrayPairTest : testing::Test {
  void SetUp() override { fakeheap::reset(true); }
};

TEST_F(GrayPairTest, RealFontsGiveTheSamePlanes) {
  EpdFont regular12(&notosans_12_regular), bold12(&notosans_12_bold);
  EpdFont regular16(&notosans_16_regular), bold16(&notosans_16_bold);
  HalDisplay display;
  GfxRenderer renderer(display);
  renderer.begin();
  renderer.insertFont(1, EpdFontFamily(&regular12, &bold12));
  renderer.insertFont(2, EpdFontFamily(&regular16, &bold16));
  FontDecompressor decompressor;
  FontCacheManager fonts(renderer.getFontMap(), renderer.getSdCardFonts());
  fonts.setFontDecompressor(&decompressor);
  renderer.setFontCacheManager(&fonts);
  const std::vector<uint8_t> frame(display.bw);
  const size_t size = static_cast<size_t>(renderer.getDisplayWidthBytes()) * renderer.getDisplayHeight();

  int traversals = 0;
  const auto drawPage = [&] {
    ++traversals;
    int y = -9;  // the first line is cut by the edge, long ones by the other side
    for (int line = 0; line < 12; ++line, y += 37) {
      const auto style = static_cast<EpdFontFamily::Style>(
          line % 4 == 0   ? EpdFontFamily::REGULAR
          : line % 4 == 1 ? EpdFontFamily::BOLD
          : line % 4 == 2 ? EpdFontFamily::REGULAR | EpdFontFamily::UNDERLINE
                          : EpdFontFamily::REGULAR | EpdFontFamily::STRIKETHROUGH);
      renderer.drawText(1 + line % 2, line * 3 - 7, y, LINES[line % 3], true, style);
    }
  };
  const auto separate = [&] {
    Planes planes{std::vector<uint8_t>(size), std::vector<uint8_t>(size)};
    for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
      renderer.setRenderMode(mode);
      renderer.beginStripTarget(mode == GfxRenderer::GRAYSCALE_LSB ? planes.lsb.data() : planes.msb.data(), 0,
                                renderer.getDisplayHeight());
      renderer.clearScreen(0x00);
      drawPage();
      renderer.endStripTarget();
    }
    renderer.setRenderMode(GfxRenderer::BW);
    return planes;
  };
  const auto paired = [&] {
    Planes planes{std::vector<uint8_t>(size, 0xA5), std::vector<uint8_t>(size, 0x5A)};
    renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
    renderer.beginGrayPairTarget(planes.lsb.data(), planes.msb.data());
    renderer.clearScreen(0x00);
    drawPage();
    renderer.endStripTarget();
    renderer.setRenderMode(GfxRenderer::BW);
    return planes;
  };

  for (const bool dark : {false, true}) {  // panels that show gray text in Dark Mode take the same two planes
    display.inverted = dark;
    display.invertedOverlaySupported = true;
    for (const auto orientation : {GfxRenderer::Portrait, GfxRenderer::LandscapeClockwise,
                                   GfxRenderer::PortraitInverted, GfxRenderer::LandscapeCounterClockwise}) {
      renderer.setOrientation(orientation);
      for (uint8_t darkness = 0; darkness <= 4; ++darkness) {  // 3 and 4 also widen the strokes
        SCOPED_TRACE(testing::Message() << "dark " << dark << " orientation " << orientation << " darkness "
                                        << static_cast<int>(darkness));
        const GfxRenderer::TextDarknessScope scope(renderer, darkness);
        traversals = 0;
        const auto before = separate();
        EXPECT_EQ(traversals, 2);
        traversals = 0;
        const auto after = paired();
        EXPECT_EQ(traversals, 1);
        EXPECT_TRUE(before == after);
        // Light gray is in one plane only; darker text has none left.
        if (darkness == 0) EXPECT_TRUE(before.lsb != before.msb);
        EXPECT_NE(std::count(before.lsb.begin(), before.lsb.end(), 0), static_cast<long>(size));
        EXPECT_EQ(display.bw, frame);
        EXPECT_FALSE(renderer.isGrayPairTargetActive());
      }
    }
  }
}
}  // namespace
