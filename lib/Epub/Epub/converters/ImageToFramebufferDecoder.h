#pragma once
#include <HalStorage.h>

#include <cstdint>
#include <memory>
#include <string>

class GfxRenderer;

struct ImageDimensions {
  int16_t width;
  int16_t height;
};

struct RenderConfig {
  int x, y;
  int maxWidth, maxHeight;
  bool useGrayscale = true;
  bool useDithering = true;
  // For inline EPUB B&W/Night, quantize resized luminance straight to black/white.
  bool finalMonochrome = false;
  bool performanceMode = false;
  bool useExactDimensions = false;      // If true, use maxWidth/maxHeight as exact output size (no recalculation)
  const uint8_t* sourceData = nullptr;  // borrowed only for this decode
  size_t sourceSize = 0;
  std::string cachePath;  // If non-empty, decoder will write pixel cache to this path
  // xteink-pokemon: the cache keeps each pixel's 16-level value beside its 2-bit one (one byte a pixel), for the
  // Metalio Plus's 16-level images (ImageBlock::setLevelCache).
  bool cacheLevels = false;
  // xteink-pokemon: write only the pixel cache (cachePath), the whole image even past the screen, and leave the
  // framebuffer alone (CBZ pages decoded ahead and zoomed pages; JPEG and PNG only).
  bool cacheOnly = false;
  // xteink-pokemon: with cacheOnly, the cache keeps only this part of the decoded image (output pixels; set x, y to
  // -cropX, -cropY), so a page decoded far larger than the screen caches one screen-sized piece (CBZ panels).
  int cropX = 0;
  int cropY = 0;
  int cropWidth = 0;
  int cropHeight = 0;
  bool cropped() const { return cacheOnly && cropWidth > 0 && cropHeight > 0; }
  // The cache's size, and where its pixel 0 sits in output coordinates, for an image decoded at width x height.
  int cacheWidth(const int width) const { return cropped() ? cropWidth : width; }
  int cacheHeight(const int height) const { return cropped() ? cropHeight : height; }
  int cacheOriginX() const { return cropped() ? 0 : x; }
  int cacheOriginY() const { return cropped() ? 0 : y; }
  // xteink-pokemon: 256 entries mapping each decoded gray before it is scaled and quantized (CBZ contrast), or none.
  const uint8_t* toneCurve = nullptr;
  // xteink-pokemon: with the pixel cache, also each pixel's gray before dithering, one byte a pixel over the cache's
  // width x height (CBZ panels are found on it: dithering breaks thin gutters and frames). Owned by the caller.
  uint8_t* grayMap = nullptr;
  // xteink-pokemon: with cacheOnly and grayMap, no cache file at all: the decode only fills grayMap (maxWidth x
  // maxHeight, its pixel 0 at x, y). CBZ conversion (PLAN 147).
  bool grayOnly = false;
  // xteink-pokemon: polled while decoding (JPEG and PNG); true stops the decode, which then fails (CBZ pages decoded
  // in the background give way to the reader's input).
  bool (*shouldStop)() = nullptr;
  bool stopRequested() const { return shouldStop && shouldStop(); }
};

class ImageToFramebufferDecoder {
 public:
  virtual ~ImageToFramebufferDecoder() = default;

  virtual bool decodeToFramebuffer(const std::string& imagePath, GfxRenderer& renderer, const RenderConfig& config) = 0;

  virtual bool getDimensions(const std::string& imagePath, ImageDimensions& dims) const = 0;

  virtual const char* getFormatName() const = 0;

  // Decode callbacks can run for seconds on large, valid source images. Yield
  // occasionally so the watchdog's idle task can run without changing limits.
  static void yieldDuringDecode(uint32_t& lastYieldMs);

 protected:
  // Size validation helpers
  static constexpr int MAX_SOURCE_WIDTH = 2048;
  // JPEGDEC streams scaled MCU blocks, so moderately wider JPEG sources are
  // safe as long as the total-pixel and heap guards still pass.
  static constexpr int MAX_JPEG_SOURCE_WIDTH = 4096;
  static constexpr int MAX_SOURCE_HEIGHT = 3072;
  static constexpr int64_t MAX_SOURCE_PIXELS = 2048LL * 3072LL;

  bool validateImageDimensions(int width, int height, const std::string& format, int maxSourceWidth = MAX_SOURCE_WIDTH);
  void warnUnsupportedFeature(const std::string& feature, const std::string& imagePath);
};
