#include <DirectPixelWriter.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <JPEGDEC.h>
#include <JpegDiffusion.h>
#include <JpegToFramebufferConverter.h>
#include <MemoryBudget.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

// JPEG blocks averaged and error-diffused as they come must give what the whole picture, row by row, gives. Blocks are
// heap allocations of their exact size, for the address sanitizer.
namespace {
using Pixels = std::vector<uint8_t>;

struct Shape {
  int srcW, srcH, dstW, dstH, blockW, blockH;
  int denominator = 1;  // JPEGDEC's own scaling: the image is this many times srcW x srcH
};
struct Crop {
  int x = 0, y = 0, w = 0, h = 0;
};

uint8_t sourcePixel(const int x, const int y) {
  if (x % 23 == 0) return 0;  // thin lines, also at block edges
  return static_cast<uint8_t>((x * 3 + y * 2 + (x * 7919 + y * 104729) % 41) % 256);
}

class JpegDiffusionTest : public testing::Test {
 protected:
  void SetUp() override {
    fakeheap::reset(false);
    Storage.reset();
    Storage.put("image.jpg", {0xff, 0xd8, 0xff, 0xd9});
    jpegdec_test::reset();
  }
  void TearDown() override { EXPECT_TRUE(fakeheap::live.empty()); }

  // The pixel cache's values; `grays`: the grays before dithering instead (no diffusion then).
  static Pixels decode(const Shape& s, const bool mono, const Crop& crop = {}, Pixels* grays = nullptr) {
    jpegdec_test::width = s.srcW * s.denominator;
    jpegdec_test::height = s.srcH * s.denominator;
    jpegdec_test::drawBlocks = [&](JPEG_DRAW_CALLBACK* draw, void* user) {
      for (int y = 0; y < s.srcH; y += s.blockH) {
        for (int x = 0; x < s.srcW; x += s.blockW) {
          JPEGDRAW block{};
          block.x = x;
          block.y = y;
          block.iWidth = s.blockW;
          block.iWidthUsed = std::min(s.blockW, s.srcW - x);
          block.iHeight = std::min(s.blockH, s.srcH - y);
          block.iBpp = 8;
          block.pUser = user;
          std::unique_ptr<uint8_t[]> pixels(new uint8_t[static_cast<size_t>(s.blockW) * block.iHeight]);
          for (int r = 0; r < block.iHeight; ++r) {
            for (int c = 0; c < s.blockW; ++c) {
              pixels[r * s.blockW + c] = c < block.iWidthUsed ? sourcePixel(x + c, y + r) : 255;
            }
          }
          block.pPixels = reinterpret_cast<uint16_t*>(pixels.get());
          ASSERT_EQ((*draw)(&block), 1);
        }
      }
    };
    const int w = crop.w ? crop.w : s.dstW, h = crop.h ? crop.h : s.dstH;
    if (grays) grays->assign(static_cast<size_t>(w) * h, 0);
    RenderConfig config{};
    config.x = -crop.x;
    config.y = -crop.y;
    config.cropX = crop.x;
    config.cropY = crop.y;
    config.cropWidth = crop.w;
    config.cropHeight = crop.h;
    config.maxWidth = s.dstW;
    config.maxHeight = s.dstH;
    config.useExactDimensions = true;
    config.useDithering = true;
    config.useGrayscale = !mono;
    config.finalMonochrome = mono;
    config.cacheOnly = true;
    config.cachePath = "image.pxc";
    config.grayMap = grays ? grays->data() : nullptr;
    GfxRenderer renderer;
    JpegToFramebufferConverter converter;
    EXPECT_TRUE(converter.decodeToFramebuffer("image.jpg", renderer, config));
    const auto& cache = Storage.bytes("image.pxc");
    const size_t stride = (w + 3) / 4;
    Pixels out(static_cast<size_t>(w) * h);
    EXPECT_EQ(cache.size(), 4 + stride * h);
    if (cache.size() != 4 + stride * h) return out;
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) out[y * w + x] = (cache[4 + y * stride + x / 4] >> (6 - x % 4 * 2)) & 3;
    }
    return out;
  }

  static Pixels averaged(const Shape& s) {
    std::vector<int> sum(static_cast<size_t>(s.dstW) * s.dstH), count(sum.size());
    for (int y = 0; y < s.srcH; ++y) {
      for (int x = 0; x < s.srcW; ++x) {
        const size_t i = static_cast<size_t>(y * s.dstH / s.srcH) * s.dstW + x * s.dstW / s.srcW;
        sum[i] += sourcePixel(x, y);
        ++count[i];
      }
    }
    Pixels out(sum.size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<uint8_t>(sum[i] / count[i]);
    return out;
  }

  static Pixels cut(const Pixels& in, const int width, const Crop& c) {
    Pixels out;
    for (int y = c.y; y < c.y + c.h; ++y) out.insert(out.end(), &in[y * width + c.x], &in[y * width + c.x] + c.w);
    return out;
  }

  static Pixels diffused(const Pixels& in, const int w, const bool mono) {
    const int h = static_cast<int>(in.size()) / w, step = mono ? 255 : 85;
    std::vector<int> now(w + 2), next(w + 2);
    Pixels out(in.size());
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const int gray = in[y * w + x];
        const int toned = std::clamp(mono ? (gray - 8) * 272 >> 8 : (gray - 29) * 322 >> 8, 0, 255);
        const int wanted = std::clamp(toned + now[x + 1], 0, 255), level = (wanted + step / 2) / step;
        const int error = wanted - level * step;
        out[y * w + x] = static_cast<uint8_t>(mono ? level * 3 : level);
        const int right = (error * 7) >> 4, left = (error * 3) >> 4, down = (error * 5) >> 4;
        now[x + 2] += right;
        next[x] += left;
        next[x + 1] += down;
        next[x + 2] += error - right - left - down;
      }
      now.swap(next);
      std::fill(next.begin(), next.end(), 0);
    }
    return out;
  }
};

const Shape SCALED_DOWN[] = {
    {160, 120, 160, 120, 16, 16},  // as it is
    {160, 120, 160, 120, 64, 8},
    {150, 101, 99, 67, 16, 16},  // pixels across block edges both ways
    {150, 101, 99, 67, 8, 8},
    {150, 101, 99, 67, 150, 16},  // whole rows, as the progressive decoder hands them over
    {150, 101, 149, 100, 32, 16},
    {97, 131, 53, 71, 16, 8},
    {97, 131, 49, 66, 48, 16},
    {60, 45, 47, 35, 8, 8, 2},  // JPEGDEC scales too: blocks of 8 to 1 rows
    {60, 45, 47, 35, 8, 4, 4},
    {60, 45, 47, 35, 4, 2, 4},
    {60, 45, 47, 35, 6, 2, 8},
    {60, 45, 47, 35, 6, 1, 8},
};
}  // namespace

TEST_F(JpegDiffusionTest, BlocksGiveWhatWholeRowsGive) {
  for (const auto& s : SCALED_DOWN) {
    for (const bool mono : {false, true}) {
      SCOPED_TRACE(testing::Message() << s.srcW << "x" << s.srcH << " -> " << s.dstW << "x" << s.dstH << ", blocks "
                                      << s.blockW << "x" << s.blockH << (mono ? " mono" : ""));
      EXPECT_EQ(decode(s, mono), diffused(averaged(s), s.dstW, mono));
    }
  }
}

// The picture zoom keeps a part only: diffusion begins at its edges.
TEST_F(JpegDiffusionTest, CropIsAveragedFromTheWholePicture) {
  for (const auto& s : SCALED_DOWN) {
    for (const Crop c : {Crop{0, 0, 40, 30}, Crop{13, 7, 29, 27}, Crop{s.dstW - 21, s.dstH - 17, 21, 17}}) {
      SCOPED_TRACE(testing::Message() << s.dstW << "x" << s.dstH << " crop " << c.x << "," << c.y);
      EXPECT_EQ(decode(s, false, c), diffused(cut(averaged(s), s.dstW, c), c.w, false));
    }
  }
}

TEST_F(JpegDiffusionTest, EnlargedPicturesKeepTheirInterpolation) {
  for (const Shape& s : {Shape{90, 70, 135, 105, 16, 16}, Shape{60, 44, 317, 233, 32, 2}, Shape{70, 90, 111, 80, 16, 8}}) {
    for (const bool mono : {false, true}) {
      Pixels grays;
      decode(s, mono, {}, &grays);
      EXPECT_EQ(decode(s, mono), diffused(grays, s.dstW, mono)) << s.dstW << "x" << s.dstH;
    }
  }
}

// The frame gets the cached pixels, in every orientation as a pixel at a time.
TEST_F(JpegDiffusionTest, SpansDrawWhatSinglePixelsDraw) {
  const uint8_t values[] = {0, 3, 1, 2, 3, 3, 0, 1, 2, 0, 3, 0, 0};
  for (const auto orientation : {GfxRenderer::Portrait, GfxRenderer::LandscapeClockwise, GfxRenderer::PortraitInverted,
                                 GfxRenderer::LandscapeCounterClockwise}) {
    for (const bool mono : {false, true}) {
      GfxRenderer spans, pixels;
      spans.orientation = pixels.orientation = orientation;
      DirectPixelWriter a, b;
      a.init(spans, !mono, mono);
      b.init(pixels, !mono, mono);
      for (int y = 3; y < 9; ++y) {
        a.beginRow(y);
        b.beginRow(y);
        a.writeBwSpan(5 + y, values, 13);
        for (int x = 0; x < 13; ++x) b.writePixel(5 + y + x, values[x]);
      }
      EXPECT_TRUE(std::equal(spans.getWriteTarget(), spans.getWriteTarget() + 48000, pixels.getWriteTarget()))
          << orientation << (mono ? " mono" : "");
    }
  }
}

TEST_F(JpegDiffusionTest, PaperAndInkStayClean) {
  JpegDiffusion diffusion;
  for (const bool mono : {false, true}) {
    ASSERT_TRUE(diffusion.begin(32, 2, mono));
    for (const auto& [gray, value] : {std::pair<uint8_t, int>{mono ? 248 : 232, 3}, {mono ? 8 : 29, 0}}) {
      for (int row = 0; row < 2; ++row) {
        memset(diffusion.grays(row, 0), gray, 32);
        const auto span = diffusion.diffuse(row, 0, 32, true);
        EXPECT_EQ(span.count, 32);
        for (int x = 0; x < span.count; ++x) EXPECT_EQ(span.values[x], value);
      }
    }
  }
}

TEST_F(JpegDiffusionTest, LittleMemoryFallsBackToTheMatrix) {
  const Shape s{160, 120, 160, 120, 16, 16};
  Pixels grays;
  const auto matrix = decode(s, false, {}, &grays);  // a gray map needs each pixel's own gray: never diffused
  EXPECT_NE(decode(s, false), matrix);
  jpegdec_test::opened = [] { fakeheap::internal.free = MemoryBudget::IMAGE_DECODER_HEADROOM + 1024; };
  EXPECT_EQ(decode(s, false), matrix);
}

TEST_F(JpegDiffusionTest, NeedsFewKilobytes) {
  EXPECT_LT(JpegDiffusion::bytesNeeded(528, 18), 3300u);  // X3, scaled down
  EXPECT_LT(JpegDiffusion::bytesNeeded(528, 34), 3900u);      // enlarged twice
}
