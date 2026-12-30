#pragma once

#include <BitmapHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <stdint.h>

#include "DitherUtils.h"

// Direct framebuffer writer that eliminates per-pixel overhead from the image
// rendering hot path.  Pre-computes orientation transform as linear coefficients
// and caches render-mode state so pixel writes avoid renderer method calls.
// The standalone viewer may map shades to B&W; inline pages supply final pixels.
//
// Caller is responsible for ensuring (outX, outY) are within screen bounds.
// ImageBlock::render() already validates this before entering the pixel loop,
// and the JPEG/PNG callbacks pre-clamp destination ranges to screen bounds.
struct DirectPixelWriter {
  uint8_t* fb;
  GfxRenderer::RenderMode mode;
  bool grayscale;
  bool finalMonochrome;
  bool absoluteGray;
  int logicalRow;
  uint16_t displayWidthBytes;  // Runtime framebuffer stride (X4: 100, X3: 99)
  // Active write target: for tiled grayscale, fb is the band scratch, originY is
  // the band's top physical row, and clipRows is the band height. Off-band
  // pixels are dropped. With no strip active these collapse to the full frame
  // (originY 0, clipRows panelHeight) so the clip doubles as a bounds guard.
  int originY;
  int clipRows;
  // xteink-pokemon: the renderer while it keeps 16-level image pixels (GfxRenderer::gray16Pass), else nullptr.
  const GfxRenderer* g16;
  int phyWidth, phyHeight;

  // Orientation is collapsed into a linear transform:
  //   phyX = phyXBase + x * phyXStepX + y * phyXStepY
  //   phyY = phyYBase + x * phyYStepX + y * phyYStepY
  int phyXBase, phyYBase;
  int phyXStepX, phyYStepX;  // per logical-X step
  int phyXStepY, phyYStepY;  // per logical-Y step

  // Row-precomputed: the Y-dependent portion of the physical coords
  int rowPhyXBase, rowPhyYBase;

  void init(GfxRenderer& renderer, const bool imageGrayscale = true, const bool monoPixels = false) {
    fb = renderer.getWriteTarget();
    originY = renderer.getWriteOriginY();
    clipRows = renderer.getWriteRows();
    mode = renderer.getRenderMode();
    absoluteGray = renderer.grayPlanesAreAbsolute();
    // Night Mode suppresses grayscale overlays, so its BW image must retain
    // midtones through dithering instead of leaving an unfinished silhouette.
    grayscale = imageGrayscale && !renderer.isDisplayInverted();
    finalMonochrome = monoPixels;
    displayWidthBytes = renderer.getDisplayWidthBytes();

    const int phyW = renderer.getDisplayWidth();
    const int phyH = renderer.getDisplayHeight();
    phyWidth = phyW;
    phyHeight = phyH;
    g16 = renderer.gray16Pass() && grayscale && !finalMonochrome ? &renderer : nullptr;

    switch (renderer.getOrientation()) {
      case GfxRenderer::Portrait:
        // phyX = y, phyY = (phyH-1) - x
        phyXBase = 0;
        phyYBase = phyH - 1;
        phyXStepX = 0;
        phyYStepX = -1;
        phyXStepY = 1;
        phyYStepY = 0;
        break;
      case GfxRenderer::LandscapeClockwise:
        // phyX = (phyW-1) - x, phyY = (phyH-1) - y
        phyXBase = phyW - 1;
        phyYBase = phyH - 1;
        phyXStepX = -1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = -1;
        break;
      case GfxRenderer::PortraitInverted:
        // phyX = (phyW-1) - y, phyY = x
        phyXBase = phyW - 1;
        phyYBase = 0;
        phyXStepX = 0;
        phyYStepX = 1;
        phyXStepY = -1;
        phyYStepY = 0;
        break;
      case GfxRenderer::LandscapeCounterClockwise:
        // phyX = x, phyY = y
        phyXBase = 0;
        phyYBase = 0;
        phyXStepX = 1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = 1;
        break;
      default:
        // Fallback to LandscapeCounterClockwise (identity transform)
        phyXBase = 0;
        phyYBase = 0;
        phyXStepX = 1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = 1;
        break;
    }
  }

  // Call once per row before the column loop.
  // Pre-computes the Y-dependent portion so writePixel() only needs the X part.
  inline void beginRow(int logicalY) {
    logicalRow = logicalY;
    rowPhyXBase = phyXBase + logicalY * phyXStepY;
    rowPhyYBase = phyYBase + logicalY * phyYStepY;
  }

  // xteink-pokemon: keep this pixel's 16-level value (`code` its 2-bit one) while the renderer asks for them.
  inline void putLevel(int logicalX, uint8_t code, uint8_t level) const {
    const int phyX = rowPhyXBase + logicalX * phyXStepX;
    const int phyY = rowPhyYBase + logicalX * phyYStepX;
    if (static_cast<unsigned>(phyX) >= static_cast<unsigned>(phyWidth) ||
        static_cast<unsigned>(phyY) >= static_cast<unsigned>(phyHeight))
      return;
    g16->putGray16(phyX, phyY, code, level);
  }

  // A pixel replayed from a cache with levels: its 2-bit value and its 16-level one.
  inline void writePixelLevel(int logicalX, uint8_t code, uint8_t level) const {
    if (g16) putLevel(logicalX, code, level);
    writePixel(logicalX, code);
  }

  // xteink-pokemon: writePixel for pixels side by side in the BW pass of a cached picture (black: 0 of a monochrome
  // one, else all but white).
  __attribute__((noinline, optimize("O2"))) void writeBwSpan(const int logicalX, const uint8_t* values, int count) const {
    int phyX = rowPhyXBase + logicalX * phyXStepX;
    int sy = rowPhyYBase + logicalX * phyYStepX - originY;
    const int white = finalMonochrome ? 1 : 3;
    for (; count > 0; --count, phyX += phyXStepX, sy += phyYStepX) {
      const int value = *values++;
      if (static_cast<unsigned>(sy) >= static_cast<unsigned>(clipRows)) continue;
      uint8_t& byte = fb[static_cast<uint32_t>(sy) * displayWidthBytes + (phyX >> 3)];
      const uint8_t bit = 0x80 >> (phyX & 7);
      byte = value >= white ? byte | bit : byte & ~bit;
    }
  }

  // Write a single 2-bit dithered pixel value to the framebuffer.
  // Must be called after beginRow() for the current row.
  // No bounds checking — caller guarantees coordinates are valid.
  // `gray`, when given (0..255), is the luminance the value was quantized from: the 16-level pass keeps it.
  inline void writePixel(int logicalX, uint8_t pixelValue, int gray = -1) const {
    if (g16 && gray >= 0) {
      putLevel(logicalX, pixelValue, GfxRenderer::gray16Level(static_cast<uint8_t>(gray), logicalX, logicalRow));
    }
    // Determine whether to draw based on render mode
    bool draw;
    bool state;
    switch (mode) {
      case GfxRenderer::BW:
        // For inline monochrome use the final black/white pixel unchanged.
        // Keep the standalone viewer's existing four-level fallback.
        draw = finalMonochrome ? pixelValue == 0
               : grayscale
                   ? pixelValue < 3
                   : pixelValue * 85 <
                         bayer4x4[(logicalRow + (logicalX >> 2)) & 3][(logicalX + (logicalRow >> 2)) & 3] * 16 + 8;
        // Replace white pixels too: a redraw can start from an image whose
        // polarity was already preserved, rather than a cleared background.
        state = draw;
        draw = true;
        break;
      case GfxRenderer::GRAYSCALE_MSB:
      case GfxRenderer::GRAYSCALE_LSB: {
        if (finalMonochrome) return;
        const auto pixel = grayPlanePixel(pixelValue, mode == GfxRenderer::GRAYSCALE_MSB, absoluteGray);
        draw = pixel.write;
        state = pixel.black;
        break;
      }
      default:
        return;
    }

    if (!draw) return;

    const int phyX = rowPhyXBase + logicalX * phyXStepX;
    const int phyY = rowPhyYBase + logicalX * phyYStepX;

    // Band-local row. The unsigned compare drops both off-band pixels (strip
    // mode) and any out-of-frame row (full-frame mode) in one branch.
    const int sy = phyY - originY;
    if (static_cast<unsigned>(sy) >= static_cast<unsigned>(clipRows)) return;

    const uint32_t byteIndex = static_cast<uint32_t>(sy) * displayWidthBytes + (phyX >> 3);  // xteink-pokemon: the Plus frame is > 64 KB
    const uint8_t bitMask = 1 << (7 - (phyX & 7));

    if (state) {
      fb[byteIndex] &= ~bitMask;  // Clear bit (draw black)
    } else {
      fb[byteIndex] |= bitMask;  // Set bit (draw white)
    }
  }
};

// Direct cache writer that eliminates per-pixel overhead from PixelCache::setPixel().
// Pre-computes row pointer so the inner loop is just byte index + bit manipulation.
//
// The cache buffer is a small streaming band (e.g. 16 rows), not the full image,
// so a band-relative row/column that lands outside it would corrupt adjacent
// heap. This writer therefore bounds-checks every access: beginRow() invalidates
// the row when it falls outside the band, and writePixel() drops out-of-range
// columns. This path only runs during the single decode that populates the
// cache, never on the screen render hot path, so the checks are cheap.
struct DirectCacheWriter {
  uint8_t* buffer;
  int bytesPerRow;
  int bandRows;
  int originX;
  uint8_t* rowPtr;  // Pre-computed for current row; nullptr if row is out of band
  bool levels;      // xteink-pokemon: a byte a pixel, the 2-bit value << 4 | the 16-level one (PixelCache::levels)
  int rowY;
  // xteink-pokemon: RenderConfig::grayMap, or null.
  uint8_t* grayMap = nullptr;
  int mapWidth = 0;
  int mapHeight = 0;
  int mapOriginX = 0;
  int mapOriginY = 0;

  void init(uint8_t* cacheBuffer, int cacheBytesPerRow, int cacheBandRows, int cacheOriginX,
            bool cacheLevels = false) {
    buffer = cacheBuffer;
    bytesPerRow = cacheBytesPerRow;
    bandRows = cacheBandRows;
    originX = cacheOriginX;
    rowPtr = nullptr;
    levels = cacheLevels;
    rowY = 0;
    grayMap = nullptr;
  }

  // xteink-pokemon: also keep each pixel's gray before dithering in `map` (w x h, its pixel 0 at screen ox, oy).
  void setGrayMap(uint8_t* map, int w, int h, int ox, int oy) {
    grayMap = map;
    mapWidth = w;
    mapHeight = h;
    mapOriginX = ox;
    mapOriginY = oy;
  }

  // Call once per row before the column loop. Drops rows outside the band.
  inline void beginRow(int screenY, int cacheOriginY) {
    rowY = screenY;
    const int localRow = screenY - cacheOriginY;
    rowPtr = (static_cast<unsigned>(localRow) < static_cast<unsigned>(bandRows))
                 ? buffer + (size_t)localRow * bytesPerRow
                 : nullptr;
  }

  // Write a 2-bit pixel value. Drops the write if the row is out of band or the
  // column is out of range.
  inline void writePixel(int screenX, uint8_t value, int gray = -1) const {
    if (grayMap) {
      const int mx = screenX - mapOriginX, my = rowY - mapOriginY;
      if (static_cast<unsigned>(mx) < static_cast<unsigned>(mapWidth) &&
          static_cast<unsigned>(my) < static_cast<unsigned>(mapHeight)) {
        grayMap[static_cast<size_t>(my) * mapWidth + mx] =
            gray >= 0 ? static_cast<uint8_t>(gray) : static_cast<uint8_t>((value & 0x03) * 85);
      }
    }
    if (!rowPtr) return;
    const int localX = screenX - originX;
    if (levels) {
      if (static_cast<unsigned>(localX) >= static_cast<unsigned>(bytesPerRow)) return;
      // Without a luminance (a mapped or monochrome value) the level is the 2-bit value's own.
      const uint8_t level =
          gray >= 0 ? GfxRenderer::gray16Level(static_cast<uint8_t>(gray), screenX, rowY) : (value & 0x03) * 5;
      rowPtr[localX] = static_cast<uint8_t>((value & 0x03) << 4 | level);
      return;
    }
    const int byteIdx = localX >> 2;  // localX / 4
    if (static_cast<unsigned>(byteIdx) >= static_cast<unsigned>(bytesPerRow)) return;
    const int bitShift = 6 - (localX & 3) * 2;  // MSB first: pixel 0 at bits 6-7
    rowPtr[byteIdx] = (rowPtr[byteIdx] & ~(0x03 << bitShift)) | ((value & 0x03) << bitShift);
  }
};
