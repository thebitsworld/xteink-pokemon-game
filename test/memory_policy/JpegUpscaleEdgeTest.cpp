#include <GfxRenderer.h>
#include <HalStorage.h>
#include <JPEGDEC.h>
#include <JpegToFramebufferConverter.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

// The bilinear upscale of jpegDrawCallback may only read the block it was given. Every block here is a heap
// allocation of its exact size (the address sanitizer sees one byte too far) with poison in the unused columns.
namespace {
constexpr uint8_t GRAY = 104;
constexpr uint8_t POISON = 255;

struct Scale {
  int srcW, srcH, dstW, dstH;
};

class JpegUpscaleEdgeTest : public testing::Test {
 protected:
  void SetUp() override {
    fakeheap::reset(false);
    Storage.reset();
    Storage.put("image.jpg", {0xff, 0xd8, 0xff, 0xd9});
    jpegdec_test::reset();
  }

  // Decodes a srcW x srcH image of one gray, blockW x blockH pixels at a time, and returns the scaled grays.
  static std::vector<uint8_t> decode(const Scale& s, const int blockW, const int blockH) {
    jpegdec_test::width = s.srcW;
    jpegdec_test::height = s.srcH;
    jpegdec_test::drawBlocks = [&](JPEG_DRAW_CALLBACK* draw, void* user) {
      for (int y = 0; y < s.srcH; y += blockH) {
        for (int x = 0; x < s.srcW; x += blockW) {
          JPEGDRAW block{};
          block.x = x;
          block.y = y;
          block.iWidth = blockW;
          block.iWidthUsed = std::min(blockW, s.srcW - x);
          block.iHeight = std::min(blockH, s.srcH - y);
          block.iBpp = 8;
          block.pUser = user;
          const size_t bytes = static_cast<size_t>(block.iWidth) * block.iHeight;
          std::unique_ptr<uint8_t[]> pixels(new uint8_t[bytes]);
          for (size_t i = 0; i < bytes; ++i) {
            pixels[i] = static_cast<int>(i % block.iWidth) < block.iWidthUsed ? GRAY : POISON;
          }
          block.pPixels = reinterpret_cast<uint16_t*>(pixels.get());
          ASSERT_EQ((*draw)(&block), 1);
        }
      }
    };

    std::vector<uint8_t> grays(static_cast<size_t>(s.dstW) * s.dstH, 0);
    RenderConfig config{};
    config.maxWidth = s.dstW;
    config.maxHeight = s.dstH;
    config.useExactDimensions = true;
    config.cacheOnly = true;
    config.grayOnly = true;
    config.grayMap = grays.data();
    GfxRenderer renderer;
    JpegToFramebufferConverter converter;
    EXPECT_TRUE(converter.decodeToFramebuffer("image.jpg", renderer, config));
    return grays;
  }

  static void expectFlat(const Scale& s, const int blockW, const int blockH) {
    SCOPED_TRACE(testing::Message() << s.srcW << "x" << s.srcH << " -> " << s.dstW << "x" << s.dstH << ", blocks "
                                    << blockW << "x" << blockH);
    const auto grays = decode(s, blockW, blockH);
    const auto wrong = std::find_if(grays.begin(), grays.end(), [](const uint8_t g) { return g != GRAY; });
    EXPECT_EQ(wrong, grays.end()) << "gray " << static_cast<int>(wrong == grays.end() ? GRAY : *wrong) << " at "
                                  << (wrong - grays.begin()) % s.dstW << "," << (wrong - grays.begin()) / s.dstW;
  }
};
}  // namespace

// At 1.5x, x = 768 maps just below source column 512: the block's first pixel reached back to column -1.
TEST_F(JpegUpscaleEdgeTest, FirstColumnOfABlockStaysInside) { expectFlat({528, 40, 792, 60}, 512, 8); }

TEST_F(JpegUpscaleEdgeTest, FirstRowOfABlockStaysInside) { expectFlat({40, 528, 60, 792}, 16, 16); }

TEST_F(JpegUpscaleEdgeTest, EveryScaleStaysInsideItsBlocks) {
  for (int srcW = 90; srcW <= 330; srcW += 17) {
    for (int dstW = srcW + 1; dstW <= 480; dstW += 13) {
      expectFlat({srcW, srcW, dstW, dstW}, 128, 16);
      expectFlat({srcW, srcW, dstW, dstW}, 16, 8);
    }
  }
}

// One axis up, the other down: both go through the bilinear path.
TEST_F(JpegUpscaleEdgeTest, MixedScalesStayInside) {
  expectFlat({200, 300, 417, 290}, 16, 16);
  expectFlat({300, 200, 290, 417}, 16, 16);
}
