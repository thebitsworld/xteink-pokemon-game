#include "JpegToFramebufferConverter.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <JPEGDEC.h>
#include <Logging.h>
#include <Memory.h>
#include <MemoryBudget.h>

#include <algorithm>
#include <cstddef>
#include <cstring>

#if CROSSINK_PROGRESSIVE_JPEG
#include <ProgressiveJpeg.h>
#endif

#include "DirectPixelWriter.h"
#include "DitherUtils.h"
#include "JpegDiffusion.h"
#include "PixelCache.h"

namespace {

// Context struct passed through JPEGDEC callbacks to avoid global mutable state.
// The draw callback receives this via pDraw->pUser (set by setUserPointer()).
// The file I/O callbacks receive the FsFile* via pFile->fHandle (set by jpegOpen()).
struct JpegContext {
  GfxRenderer* renderer{nullptr};
  const RenderConfig* config{nullptr};
  int screenWidth{0};
  int screenHeight{0};

  // Source dimensions after JPEGDEC's built-in scaling
  int scaledSrcWidth{0};
  int scaledSrcHeight{0};

  // Final output dimensions
  int dstWidth{0};
  int dstHeight{0};

  // Fine scale in 16.16 fixed-point (ESP32-C3 has no FPU).
  // X and Y axes use separate scale factors: the aspect ratio of the output (dstWidth/dstHeight)
  // may differ from the source (srcWidth/srcHeight) due to integer rounding of displayHeight.
  // Using a single (X-based) scale for both axes causes the wrong srcRow to be skipped
  // during nearest-neighbor downscaling, potentially losing critical image content.
  int32_t fineScaleFPX{1 << 16};  // X: src -> dst column mapping
  int32_t invScaleFPX{1 << 16};   // X: dst -> src column mapping
  int32_t fineScaleFPY{1 << 16};  // Y: src -> dst row mapping
  int32_t invScaleFPY{1 << 16};   // Y: dst -> src row mapping

  PixelCache cache;
  bool caching{false};
  JpegDiffusion diffusion;  // xteink-pokemon: active() when the picture is averaged and error-diffused
  uint32_t lastYieldMs{0};
};

// File I/O callbacks use pFile->fHandle to access the FsFile*,
// avoiding the need for global file state.
void* jpegOpen(const char* filename, int32_t* size) {
  auto f = makeUniqueNoThrow<FsFile>();
  if (!f) {
    LOG_ERR("JPG", "OOM: JPEG file handle (%u free, %u max alloc)", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    return nullptr;
  }
  if (!Storage.openFileForRead("JPG", std::string(filename), *f)) {
    return nullptr;
  }
  *size = f->size();
  return f.release();  // JPEGDEC owns this handle until jpegClose deletes it.
}

void jpegClose(void* handle) {
  FsFile* f = reinterpret_cast<FsFile*>(handle);
  if (f) {
    f->close();
    delete f;
  }
}

// JPEGDEC tracks file position via pFile->iPos internally (e.g. JPEGGetMoreData
// checks iPos < iSize to decide whether more data is available). The callbacks
// MUST maintain iPos to match the actual file position, otherwise progressive
// JPEGs with large headers fail during parsing.
int32_t jpegRead(JPEGFILE* pFile, uint8_t* pBuf, int32_t len) {
  FsFile* f = reinterpret_cast<FsFile*>(pFile->fHandle);
  if (!f) return 0;
  int32_t bytesRead = f->read(pBuf, len);
  if (bytesRead < 0) return 0;
  pFile->iPos += bytesRead;
  return bytesRead;
}

int32_t jpegSeek(JPEGFILE* pFile, int32_t pos) {
  FsFile* f = reinterpret_cast<FsFile*>(pFile->fHandle);
  if (!f) return -1;
  if (!f->seek(pos)) return -1;
  pFile->iPos = pos;
  return pos;
}

// The parser uses this conservative admission budget before extracting an
// image. Keep it in sync with the actual pinned JPEGDEC object below.
static_assert(sizeof(JPEGDEC) <= MemoryBudget::JPEG_DECODER_APPROX_BYTES, "JPEGDEC exceeded its shared memory budget");
static_assert(alignof(JPEGDEC) <= alignof(std::max_align_t), "JPEGDEC needs unsupported heap alignment");

bool initJpegDecoder(HeapObject<JPEGDEC>& decoder, const char* imagePath) {
  const MemoryPool preferredPool = MemoryBudget::jpegDecoderPool(sizeof(JPEGDEC));
  if (preferredPool == MemoryPool::None) {
    MemoryBudget::hasHeapForJpegDecoder("JPG", sizeof(JPEGDEC), imagePath);
    return false;
  }

  if (decoder.init(preferredPool)) {
    const auto internal = byteHeapSnapshot(MemoryPool::Internal);
    const auto psram = byteHeapSnapshot(MemoryPool::Psram);
    LOG_DBG("JPG", "JPEG decoder pool=%s bytes=%u; internal free=%u max=%u; psram free=%u max=%u",
            memoryPoolName(decoder.pool()), static_cast<unsigned>(sizeof(JPEGDEC)),
            static_cast<unsigned>(internal.free), static_cast<unsigned>(internal.largest),
            static_cast<unsigned>(psram.free), static_cast<unsigned>(psram.largest));
    return true;
  }

  if (preferredPool != MemoryPool::Psram) {
    const auto internal = byteHeapSnapshot(MemoryPool::Internal);
    const auto psram = byteHeapSnapshot(MemoryPool::Psram);
    LOG_ERR("JPG",
            "Failed to allocate JPEG decoder in internal heap (%u bytes; internal free=%u max=%u; psram free=%u "
            "max=%u)",
            static_cast<unsigned>(sizeof(JPEGDEC)), static_cast<unsigned>(internal.free),
            static_cast<unsigned>(internal.largest), static_cast<unsigned>(psram.free),
            static_cast<unsigned>(psram.largest));
    return false;
  }

  // A pool snapshot is only a preflight. If PSRAM changed before allocation,
  // take a fresh snapshot and use the established internal route only when it
  // remains safe; never weaken the C3 threshold as a fallback.
  const auto internal = byteHeapSnapshot(MemoryPool::Internal);
  const auto psram = byteHeapSnapshot(MemoryPool::Psram);
  LOG_ERR("JPG",
          "Failed to allocate JPEG decoder in PSRAM (%u bytes; internal free=%u max=%u; psram free=%u max=%u); "
          "checking internal fallback",
          static_cast<unsigned>(sizeof(JPEGDEC)), static_cast<unsigned>(internal.free),
          static_cast<unsigned>(internal.largest), static_cast<unsigned>(psram.free),
          static_cast<unsigned>(psram.largest));
  if (!MemoryBudget::canUseInternalHeapForJpegDecoder(internal)) {
    MemoryBudget::hasHeapForJpegDecoder("JPG", sizeof(JPEGDEC), imagePath);
    return false;
  }
  if (!decoder.init(MemoryPool::Internal)) {
    LOG_ERR("JPG", "Failed to allocate JPEG decoder in safe internal fallback (%u bytes)",
            static_cast<unsigned>(sizeof(JPEGDEC)));
    return false;
  }

  LOG_DBG("JPG", "JPEG decoder pool=internal fallback bytes=%u; internal free=%u max=%u; psram free=%u max=%u",
          static_cast<unsigned>(sizeof(JPEGDEC)), static_cast<unsigned>(byteHeapSnapshot(MemoryPool::Internal).free),
          static_cast<unsigned>(byteHeapSnapshot(MemoryPool::Internal).largest),
          static_cast<unsigned>(byteHeapSnapshot(MemoryPool::Psram).free),
          static_cast<unsigned>(byteHeapSnapshot(MemoryPool::Psram).largest));
  return true;
}

// Choose JPEGDEC's built-in scale factor for coarse downscaling.
// Returns the scale denominator (1, 2, 4, or 8) and sets jpegScaleOption.
int chooseJpegScale(float targetScale, int& jpegScaleOption) {
  if (targetScale <= 0.125f) {
    jpegScaleOption = JPEG_SCALE_EIGHTH;
    return 8;
  }
  if (targetScale <= 0.25f) {
    jpegScaleOption = JPEG_SCALE_QUARTER;
    return 4;
  }
  if (targetScale <= 0.5f) {
    jpegScaleOption = JPEG_SCALE_HALF;
    return 2;
  }
  jpegScaleOption = 0;
  return 1;
}

// Fixed-point 16.16 arithmetic avoids software float emulation on ESP32-C3 (no FPU).
constexpr int FP_SHIFT = 16;
constexpr int32_t FP_ONE = 1 << FP_SHIFT;
constexpr int32_t FP_MASK = FP_ONE - 1;

// xteink-pokemon: error diffusion for the picture about to be decoded, as scaled-down PNGs get. `srcRows`: the most rows
// of a decoded block. Only for a decode that is cached: the gray planes replay the cache, so they never see another
// dither. Without enough memory the 4x4 matrix is used as before.
void startDiffusion(JpegContext& ctx, const int srcRows) {
  const RenderConfig& config = *ctx.config;
  ctx.diffusion.end();
  if (!config.useDithering || !ctx.caching || config.cacheLevels || config.grayMap ||
      ctx.renderer->getRenderMode() != GfxRenderer::BW ||
      (!config.finalMonochrome && (!config.useGrayscale || ctx.renderer->isDisplayInverted())) ||
      std::min(ctx.fineScaleFPX, ctx.fineScaleFPY) < FP_ONE / 8) {
    return;
  }
  const int width = std::min(ctx.dstWidth, ctx.screenWidth - config.x) - std::max(0, -config.x);
  if (width <= 0) return;
  const int rows = static_cast<int>((int64_t{srcRows} * ctx.fineScaleFPY) >> FP_SHIFT) + 2;
  const size_t bytes = JpegDiffusion::bytesNeeded(width, rows);
  const auto heap = MemoryBudget::snapshot();
  if (heap.freeHeap < bytes + MemoryBudget::IMAGE_DECODER_HEADROOM || heap.maxAllocHeap < bytes + 512 ||
      !ctx.diffusion.begin(width, rows, config.finalMonochrome)) {
    LOG_INF("JPG", "No memory for error diffusion (%u bytes; %u free, %u max alloc)", static_cast<unsigned>(bytes),
            static_cast<unsigned>(heap.freeHeap), static_cast<unsigned>(heap.maxAllocHeap));
  }
}

// xteink-pokemon: a block through JpegDiffusion. Scaled down, a pixel is the mean of the source pixels that fall into it
// (as ImageToneMapper does for PNG), also when they lie in several blocks.
int drawDiffused(JpegContext& ctx, const JPEGDRAW& block, const uint8_t* pixels) {
  const RenderConfig& config = *ctx.config;
  JpegDiffusion& diffusion = ctx.diffusion;
  const int srcW = ctx.scaledSrcWidth, srcH = ctx.scaledSrcHeight, dstW = ctx.dstWidth, dstH = ctx.dstHeight;
  const int stride = block.iWidth, blockX = block.x, blockY = block.y;
  const int srcXEnd = blockX + block.iWidthUsed, srcYEnd = blockY + block.iHeight;
  // Source columns (rows) firstOf(x) to firstOf(x + 1) fall into column (row) x.
  const auto firstOf = [](const int x, const int src, const int dst) { return (x * src + dst - 1) / dst; };

  // The part of the picture that is kept, and what this block completes; column x1 (row y1) may go on in the next.
  const int xMin = std::max(0, -config.x), xMax = std::min(dstW, ctx.screenWidth - config.x);
  const int yMin = std::max(0, -config.y), yMax = std::min(dstH, ctx.screenHeight - config.y);
  const bool enlarge = ctx.fineScaleFPX > FP_ONE || ctx.fineScaleFPY > FP_ONE;
  const auto scaled = [enlarge](const int from, const int src, const int dst, const int32_t scale) {
    if (from >= src) return dst;
    return enlarge ? static_cast<int>((int64_t{from} * scale) >> FP_SHIFT) : from * dst / src;
  };
  const int x0 = scaled(blockX, srcW, dstW, ctx.fineScaleFPX), x1 = scaled(srcXEnd, srcW, dstW, ctx.fineScaleFPX);
  const int y0 = scaled(blockY, srcH, dstH, ctx.fineScaleFPY), y1 = scaled(srcYEnd, srcH, dstH, ctx.fineScaleFPY);
  if (x1 < xMin || x0 >= xMax || y1 < yMin || y0 >= yMax) return 1;
  const int left = std::max(x0, xMin), end = std::min(x1, xMax);
  const int top = std::max(y0, yMin), bottom = std::min(y1, yMax);
  const bool moreX = !enlarge && x1 < xMax && firstOf(x1, srcW, dstW) < srcXEnd;
  const bool moreY = !enlarge && y1 < yMax && firstOf(y1, srcH, dstH) < srcYEnd;
  if (bottom + (moreY ? 1 : 0) - top > diffusion.rows()) return 0;

  DirectPixelWriter pw;
  pw.init(*ctx.renderer, config.useGrayscale, config.finalMonochrome);
  if (ctx.caching && top < bottom && !ctx.cache.advanceTo(config.y + top - ctx.cache.originY)) ctx.caching = false;

  const int columnStep = srcW / dstW, columnRest = srcW % dstW;
  for (int y = top; y < bottom + (moreY ? 1 : 0); ++y) {
    const int row = y - top;
    uint8_t* gray = diffusion.grays(row, left - xMin);
    if (enlarge) {
      // Bilinear within the block, as in jpegDrawCallback.
      const int32_t fromY = y * ctx.invScaleFPY, fy = fromY & FP_MASK;
      const int sy = (fromY >> FP_SHIFT) - blockY;
      const uint8_t* upper = pixels + std::clamp(sy, 0, block.iHeight - 1) * stride;
      const uint8_t* lower = pixels + std::clamp(sy + 1, 0, block.iHeight - 1) * stride;
      int32_t fromX = left * ctx.invScaleFPX;
      for (int x = left; x < end; ++x, fromX += ctx.invScaleFPX) {
        const int32_t fx = fromX & FP_MASK;
        const int sx = (fromX >> FP_SHIFT) - blockX;
        const int a = std::clamp(sx, 0, block.iWidthUsed - 1), b = std::clamp(sx + 1, 0, block.iWidthUsed - 1);
        const int above = (upper[a] * (FP_ONE - fx) + upper[b] * fx) >> FP_SHIFT;
        const int below = (lower[a] * (FP_ONE - fx) + lower[b] * fx) >> FP_SHIFT;
        *gray++ = static_cast<uint8_t>((above * (FP_ONE - fy) + below * fy) >> FP_SHIFT);
      }
    } else if (srcW == dstW && srcH == dstH) {
      memcpy(gray, pixels + (y - blockY) * stride + (left - blockX), end - left);
    } else {
      const int rowFirst = firstOf(y, srcH, dstH), rowEnd = firstOf(y + 1, srcH, dstH);
      const uint8_t* const from = pixels + (std::max(rowFirst, blockY) - blockY) * stride;
      const int lines = std::min(rowEnd, srcYEnd) - std::max(rowFirst, blockY);
      const auto sumOf = [&](const int a, const int b) {
        uint32_t sum = 0;
        const uint8_t* p = from;
        for (int i = 0; i < lines; ++i, p += stride) {
          for (int sx = a; sx < b; ++sx) sum += p[sx - blockX];
        }
        return sum;
      };
      const bool begun = rowFirst < blockY, unfinished = y == y1;
      uint16_t& piece = diffusion.rowPieces()[row];
      // first and rest step through firstOf(x) without a division a pixel.
      int first = firstOf(left, srcW, dstW), rest = (left * srcW + dstW - 1) % dstW;
      uint32_t carried = first < blockX ? piece : 0;
      uint16_t* columns = diffusion.columnSums() + (left - xMin);
      // JPEGDEC halves until 1 or 2 source pixels a side are left: those without loops and divisions.
      const bool small = columnStep == 1 && rowEnd - rowFirst <= 2;
      const uint32_t shares[3] = {0, 65536u / (rowEnd - rowFirst), 65536u / (2 * (rowEnd - rowFirst))};
      const uint8_t* const second = lines > 1 ? from + stride : nullptr;
      for (int x = left; x < end; ++x, ++columns) {
        int next = first + columnStep;
        rest += columnRest;
        if (rest >= dstW) {
          rest -= dstW;
          ++next;
        }
        uint32_t sum;
        if (small && first >= blockX) {
          const int at = first - blockX;
          sum = from[at] + (second ? second[at] : 0);
          if (next - first == 2) sum += from[at + 1] + (second ? second[at + 1] : 0);
        } else {
          sum = carried + sumOf(std::max(first, blockX), next);
          carried = 0;
        }
        if (begun) sum += *columns;
        if (unfinished) {
          *columns = static_cast<uint16_t>(sum);
        } else {
          *gray++ = static_cast<uint8_t>(small ? sum * shares[next - first] >> 16
                                               : sum / ((next - first) * (rowEnd - rowFirst)));
        }
        first = next;
      }
      piece = moreX && end == x1 ? static_cast<uint16_t>(carried + sumOf(std::max(first, blockX), srcXEnd)) : 0;
      if (unfinished) break;
    }
    const auto span = diffusion.diffuse(row, left - xMin, end - xMin, end == xMax);
    const int outX = config.x + xMin + span.x;
    if (!config.cacheOnly) {
      pw.beginRow(config.y + y);
      pw.writeBwSpan(outX, span.values, span.count);
    }
    if (ctx.caching) {
      ctx.cache.putSpan(outX - ctx.cache.originX, config.y + y - ctx.cache.originY, span.values, span.count);
    }
  }
  return 1;
}

int jpegDrawCallback(JPEGDRAW* pDraw) {
  JpegContext* ctx = reinterpret_cast<JpegContext*>(pDraw->pUser);
  if (!ctx || !ctx->config || !ctx->renderer) return 0;
  if (ctx->config->stopRequested()) return 0;  // xteink-pokemon

  ImageToFramebufferDecoder::yieldDuringDecode(ctx->lastYieldMs);

  // In EIGHT_BIT_GRAYSCALE mode, pPixels contains 8-bit grayscale values
  // Buffer is densely packed: stride = pDraw->iWidth, valid columns = pDraw->iWidthUsed
  uint8_t* pixels = reinterpret_cast<uint8_t*>(pDraw->pPixels);
  const int stride = pDraw->iWidth;
  const int validW = pDraw->iWidthUsed;
  const int blockH = pDraw->iHeight;

  if (stride <= 0 || blockH <= 0 || validW <= 0) return 1;
  if (const uint8_t* curve = ctx->config->toneCurve) {
    // xteink-pokemon: the block's grays through the tone curve, once, before any scaling reads them.
    for (int row = 0; row < blockH; ++row) {
      uint8_t* line = pixels + row * stride;
      for (int x = 0; x < validW; ++x) line[x] = curve[line[x]];
    }
  }

  if (ctx->diffusion.active()) return drawDiffused(*ctx, *pDraw, pixels);

  const bool useDithering = ctx->config->useDithering;
  const bool finalMonochrome = ctx->config->finalMonochrome;
  const auto quantize = [useDithering, finalMonochrome, ctx](uint8_t gray, int outX, int outY) -> uint8_t {
    if (finalMonochrome) {
      return quantizeGrayToMono(gray, outX - ctx->config->x, outY - ctx->config->y, useDithering);
    }
    return useDithering ? applyBayerDither4Level(gray, outX, outY) : gray / 85;
  };
  bool caching = ctx->caching;
  const bool draw = !ctx->config->cacheOnly;  // xteink-pokemon: cache-only decode
  const int32_t fineScaleFPX = ctx->fineScaleFPX;
  const int32_t invScaleFPX = ctx->invScaleFPX;
  const int32_t fineScaleFPY = ctx->fineScaleFPY;
  const int32_t invScaleFPY = ctx->invScaleFPY;
  GfxRenderer& renderer = *ctx->renderer;
  const int cfgX = ctx->config->x;
  const int cfgY = ctx->config->y;
  const int blockX = pDraw->x;
  const int blockY = pDraw->y;

  // Determine destination pixel range covered by this source block
  const int srcYEnd = blockY + blockH;
  const int srcXEnd = blockX + validW;

  int dstYStart = (int)((int64_t)blockY * fineScaleFPY >> FP_SHIFT);
  int dstYEnd = (srcYEnd >= ctx->scaledSrcHeight) ? ctx->dstHeight : (int)((int64_t)srcYEnd * fineScaleFPY >> FP_SHIFT);
  int dstXStart = (int)((int64_t)blockX * fineScaleFPX >> FP_SHIFT);
  int dstXEnd = (srcXEnd >= ctx->scaledSrcWidth) ? ctx->dstWidth : (int)((int64_t)srcXEnd * fineScaleFPX >> FP_SHIFT);

  // Pre-clamp destination ranges to screen bounds (eliminates per-pixel screen checks)
  int clampYMax = ctx->dstHeight;
  if (ctx->screenHeight - cfgY < clampYMax) clampYMax = ctx->screenHeight - cfgY;
  if (dstYStart < -cfgY) dstYStart = -cfgY;
  if (dstYEnd > clampYMax) dstYEnd = clampYMax;

  int clampXMax = ctx->dstWidth;
  if (ctx->screenWidth - cfgX < clampXMax) clampXMax = ctx->screenWidth - cfgX;
  if (dstXStart < -cfgX) dstXStart = -cfgX;
  if (dstXEnd > clampXMax) dstXEnd = clampXMax;

  if (dstYStart >= dstYEnd || dstXStart >= dstXEnd) return 1;

  // Pre-compute orientation and render-mode state once per callback invocation
  DirectPixelWriter pw;
  pw.init(renderer, ctx->config->useGrayscale, ctx->config->finalMonochrome);

  // The cache streams to disk one MCU-row band at a time. Flushing rows below
  // this block (raster order guarantees they are final) repositions the band;
  // cacheOriginY then maps screen rows to the band-local buffer rows. If a flush
  // write fails, stop caching for the rest of this decode (and let finalize drop
  // the partial file) rather than writing past the band buffer.
  DirectCacheWriter cw;
  int cacheOriginY = 0;
  if (caching) {
    if (!ctx->cache.advanceTo(cfgY + dstYStart - ctx->cache.originY)) {
      caching = false;
      ctx->caching = false;
    } else {
      cw.init(ctx->cache.buffer, ctx->cache.bytesPerRow, ctx->cache.bandRows, ctx->cache.originX, ctx->cache.levels);
      cw.setGrayMap(ctx->config->grayMap, ctx->cache.width, ctx->cache.height, ctx->cache.originX, ctx->cache.originY);
      cacheOriginY = ctx->cache.originY + ctx->cache.bandStart;
    }
  } else if (ctx->config->grayOnly && ctx->config->grayMap) {
    // xteink-pokemon: gray only (CBZ conversion): a writer without a band keeps nothing but the gray map.
    cw.init(nullptr, 0, 0, 0, false);
    cw.setGrayMap(ctx->config->grayMap, ctx->dstWidth, ctx->dstHeight, cfgX, cfgY);
    caching = true;
  }

  // === 1:1 fast path: no scaling math ===
  if (fineScaleFPX == FP_ONE && fineScaleFPY == FP_ONE) {
    for (int dstY = dstYStart; dstY < dstYEnd; dstY++) {
      const int outY = cfgY + dstY;
      if (draw) pw.beginRow(outY);
      if (caching) cw.beginRow(outY, cacheOriginY);
      const uint8_t* row = &pixels[(dstY - blockY) * stride];
      for (int dstX = dstXStart; dstX < dstXEnd; dstX++) {
        const int outX = cfgX + dstX;
        uint8_t gray = row[dstX - blockX];
        const uint8_t dithered = quantize(gray, outX, outY);
        if (draw) pw.writePixel(outX, dithered, gray);
        if (caching) cw.writePixel(outX, dithered, gray);
      }
    }
    return 1;
  }

  // === Bilinear interpolation (upscale: fineScale > 1.0) ===
  // Smooths block boundaries that would otherwise create visible banding
  // on progressive JPEG DC-only decode (1/8 resolution upscaled to target).
  if (fineScaleFPX > FP_ONE || fineScaleFPY > FP_ONE) {
    // Safe X range: lx0 and lx0+1 both in [0, validW-1]. The rounded forward and inverse scales are not
    // exact reciprocals, so walk in from both ends with the sampler's own inverse scale (a few pixels).
    const auto sourceX = [invScaleFPX](const int x) { return static_cast<int>((int64_t{x} * invScaleFPX) >> FP_SHIFT); };
    int safeXStart = dstXStart;
    int safeXEnd = dstXEnd;
    while (safeXStart < safeXEnd && sourceX(safeXStart) < blockX) ++safeXStart;
    while (safeXEnd > safeXStart && sourceX(safeXEnd - 1) >= srcXEnd - 1) --safeXEnd;

    for (int dstY = dstYStart; dstY < dstYEnd; dstY++) {
      const int outY = cfgY + dstY;
      if (draw) pw.beginRow(outY);
      if (caching) cw.beginRow(outY, cacheOriginY);
      const int32_t srcFyFP = dstY * invScaleFPY;
      const int32_t fy = srcFyFP & FP_MASK;
      const int32_t fyInv = FP_ONE - fy;
      int ly0 = (srcFyFP >> FP_SHIFT) - blockY;
      int ly1 = ly0 + 1;
      if (ly0 < 0) ly0 = 0;
      if (ly1 < 0) ly1 = 0;
      if (ly0 >= blockH) ly0 = blockH - 1;
      if (ly1 >= blockH) ly1 = blockH - 1;

      const uint8_t* row0 = &pixels[ly0 * stride];
      const uint8_t* row1 = &pixels[ly1 * stride];

      // Left edge (with X boundary clamping)
      for (int dstX = dstXStart; dstX < safeXStart; dstX++) {
        const int outX = cfgX + dstX;
        const int32_t srcFxFP = dstX * invScaleFPX;
        const int32_t fx = srcFxFP & FP_MASK;
        const int32_t fxInv = FP_ONE - fx;
        int lx0 = (srcFxFP >> FP_SHIFT) - blockX;
        int lx1 = lx0 + 1;
        if (lx0 < 0) lx0 = 0;
        if (lx1 < 0) lx1 = 0;
        if (lx0 >= validW) lx0 = validW - 1;
        if (lx1 >= validW) lx1 = validW - 1;

        int top = ((int)row0[lx0] * fxInv + (int)row0[lx1] * fx) >> FP_SHIFT;
        int bot = ((int)row1[lx0] * fxInv + (int)row1[lx1] * fx) >> FP_SHIFT;
        uint8_t gray = (uint8_t)((top * fyInv + bot * fy) >> FP_SHIFT);

        const uint8_t dithered = quantize(gray, outX, outY);
        if (draw) pw.writePixel(outX, dithered, gray);
        if (caching) cw.writePixel(outX, dithered, gray);
      }

      // Interior (no X boundary checks — lx0 and lx0+1 guaranteed in bounds)
      for (int dstX = safeXStart; dstX < safeXEnd; dstX++) {
        const int outX = cfgX + dstX;
        const int32_t srcFxFP = dstX * invScaleFPX;
        const int32_t fx = srcFxFP & FP_MASK;
        const int32_t fxInv = FP_ONE - fx;
        const int lx0 = (srcFxFP >> FP_SHIFT) - blockX;

        int top = ((int)row0[lx0] * fxInv + (int)row0[lx0 + 1] * fx) >> FP_SHIFT;
        int bot = ((int)row1[lx0] * fxInv + (int)row1[lx0 + 1] * fx) >> FP_SHIFT;
        uint8_t gray = (uint8_t)((top * fyInv + bot * fy) >> FP_SHIFT);

        const uint8_t dithered = quantize(gray, outX, outY);
        if (draw) pw.writePixel(outX, dithered, gray);
        if (caching) cw.writePixel(outX, dithered, gray);
      }

      // Right edge (with X boundary clamping)
      for (int dstX = safeXEnd; dstX < dstXEnd; dstX++) {
        const int outX = cfgX + dstX;
        const int32_t srcFxFP = dstX * invScaleFPX;
        const int32_t fx = srcFxFP & FP_MASK;
        const int32_t fxInv = FP_ONE - fx;
        int lx0 = (srcFxFP >> FP_SHIFT) - blockX;
        int lx1 = lx0 + 1;
        if (lx0 >= validW) lx0 = validW - 1;
        if (lx1 >= validW) lx1 = validW - 1;

        int top = ((int)row0[lx0] * fxInv + (int)row0[lx1] * fx) >> FP_SHIFT;
        int bot = ((int)row1[lx0] * fxInv + (int)row1[lx1] * fx) >> FP_SHIFT;
        uint8_t gray = (uint8_t)((top * fyInv + bot * fy) >> FP_SHIFT);

        const uint8_t dithered = quantize(gray, outX, outY);
        if (draw) pw.writePixel(outX, dithered, gray);
        if (caching) cw.writePixel(outX, dithered, gray);
      }
    }
    return 1;
  }

  // === Nearest-neighbor (downscale: fineScale < 1.0) ===
  for (int dstY = dstYStart; dstY < dstYEnd; dstY++) {
    const int outY = cfgY + dstY;
    if (draw) pw.beginRow(outY);
    if (caching) cw.beginRow(outY, cacheOriginY);
    const int32_t srcFyFP = dstY * invScaleFPY;
    int ly = (srcFyFP >> FP_SHIFT) - blockY;
    if (ly < 0) ly = 0;
    if (ly >= blockH) ly = blockH - 1;
    const uint8_t* row = &pixels[ly * stride];

    for (int dstX = dstXStart; dstX < dstXEnd; dstX++) {
      const int outX = cfgX + dstX;
      const int32_t srcFxFP = dstX * invScaleFPX;
      int lx = (srcFxFP >> FP_SHIFT) - blockX;
      if (lx < 0) lx = 0;
      if (lx >= validW) lx = validW - 1;
      uint8_t gray = row[lx];

      const uint8_t dithered = quantize(gray, outX, outY);
      if (draw) pw.writePixel(outX, dithered, gray);
      if (caching) cw.writePixel(outX, dithered, gray);
    }
  }

  return 1;
}

#if CROSSINK_PROGRESSIVE_JPEG
// Progressive JPEGs at full resolution (freeink-sdk ProgressiveJpeg) on readers with PSRAM: JPEGDEC
// decodes them from their DC coefficients only, at 1/8 scale, which the draw callback then blows
// up (blurry pictures and text in images). The full decoder holds every luma coefficient of the
// image in PSRAM (about 2 bytes a pixel) until the last scan, so it runs only when PSRAM has a
// block that size plus a margin; otherwise, or on any decoder error, the 1/8 path runs as before.
constexpr size_t PROGRESSIVE_MAX_STORE_BYTES = 4u * 1024u * 1024u;
constexpr size_t PROGRESSIVE_PSRAM_MARGIN_BYTES = 512u * 1024u;
constexpr int PROGRESSIVE_BLOCK_ROWS = 16;  // rows handed to jpegDrawCallback at a time, as a JPEGDEC MCU row

struct ProgressiveSource {
  const uint8_t* data = nullptr;  // in-memory image (RenderConfig::sourceData), or
  size_t size = 0;
  size_t pos = 0;
  FsFile* file = nullptr;  // the image file
  const RenderConfig* config = nullptr;  // xteink-pokemon: its stop request ends the decode at the next read

  bool rewind() {
    pos = 0;
    return !file || file->seek(0);
  }

  static int32_t read(void* context, uint8_t* dst, uint32_t n) {
    auto* source = static_cast<ProgressiveSource*>(context);
    if (source->config && source->config->stopRequested()) return -1;
    if (source->file) {
      const int got = source->file->read(dst, n);
      return got < 0 ? -1 : got;
    }
    const size_t left = source->size - source->pos;
    const size_t count = n < left ? n : left;
    memcpy(dst, source->data + source->pos, count);
    source->pos += count;
    return static_cast<int32_t>(count);
  }
};

struct ProgressiveRows {
  JpegContext* ctx = nullptr;
  uint8_t* block = nullptr;  // PROGRESSIVE_BLOCK_ROWS rows of the image's width
  int width = 0;
  int height = 0;
  int blockStart = 0;
  int rowsInBlock = 0;
  bool failed = false;

  bool flush() {
    if (rowsInBlock == 0) return true;
    JPEGDRAW draw{};
    draw.x = 0;
    draw.y = blockStart;
    draw.iWidth = width;
    draw.iHeight = rowsInBlock;
    draw.iWidthUsed = width;
    draw.iBpp = 8;
    draw.pPixels = reinterpret_cast<uint16_t*>(block);
    draw.pUser = ctx;
    blockStart += rowsInBlock;
    rowsInBlock = 0;
    if (jpegDrawCallback(&draw) != 1) failed = true;
    return !failed;
  }

  static bool row(void* user, uint16_t y, const uint8_t* pixels, uint16_t rowWidth) {
    auto* rows = static_cast<ProgressiveRows*>(user);
    if (rows->failed || rowWidth != rows->width || y != rows->blockStart + rows->rowsInBlock) return false;
    memcpy(rows->block + static_cast<size_t>(rows->rowsInBlock) * rows->width, pixels, rowWidth);
    ++rows->rowsInBlock;
    if (rows->rowsInBlock == PROGRESSIVE_BLOCK_ROWS || y + 1 == rows->height) return rows->flush();
    return true;
  }
};

// True when the picture was drawn (and cached, when asked) from the full-resolution decode.
bool decodeProgressiveFull(const std::string& imagePath, const RenderConfig& config, JpegContext& ctx, int srcWidth,
                           int srcHeight) {
  const size_t storeBytes =
      freeink::ProgressiveJpeg::storeBytes(static_cast<uint16_t>(srcWidth), static_cast<uint16_t>(srcHeight));
  const auto psram = byteHeapSnapshot(MemoryPool::Psram);
  if (storeBytes == 0 || storeBytes > PROGRESSIVE_MAX_STORE_BYTES ||
      psram.largest < storeBytes + PROGRESSIVE_PSRAM_MARGIN_BYTES) {
    LOG_DBG("JPG", "Progressive full decode skipped: store=%u psram largest=%u", static_cast<unsigned>(storeBytes),
            static_cast<unsigned>(psram.largest));
    return false;
  }

  FsFile file;
  ProgressiveSource source;
  source.config = &config;
  if (config.sourceData) {
    source.data = config.sourceData;
    source.size = config.sourceSize;
  } else {
    if (!Storage.openFileForRead("JPG", imagePath, file)) return false;
    source.file = &file;
  }

  freeink::ProgressiveJpeg decoder;
  auto status = decoder.begin(&ProgressiveSource::read, &source);
  if (status != freeink::ProgressiveJpeg::Status::Ok || decoder.width() != srcWidth ||
      decoder.height() != srcHeight || !source.rewind()) {
    LOG_DBG("JPG", "Progressive full decode unavailable (status=%d)", static_cast<int>(status));
    return false;
  }

  const auto block = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(srcWidth) * PROGRESSIVE_BLOCK_ROWS);
  if (!block) return false;

  ctx.scaledSrcWidth = srcWidth;
  ctx.scaledSrcHeight = srcHeight;
  ctx.fineScaleFPX = (int32_t)((int64_t)ctx.dstWidth * FP_ONE / srcWidth);
  ctx.fineScaleFPY = (int32_t)((int64_t)ctx.dstHeight * FP_ONE / srcHeight);
  ctx.invScaleFPX = (int32_t)((int64_t)srcWidth * FP_ONE / ctx.dstWidth);
  ctx.invScaleFPY = (int32_t)((int64_t)srcHeight * FP_ONE / ctx.dstHeight);
  ctx.caching = !config.cachePath.empty();
  if (ctx.caching) {
    const int maxBlockDstRows = (int)(((int64_t)PROGRESSIVE_BLOCK_ROWS * ctx.fineScaleFPY) >> FP_SHIFT) + 2;
    if (!ctx.cache.begin(config.cachePath, config.cacheWidth(ctx.dstWidth), config.cacheHeight(ctx.dstHeight),
                         config.cacheOriginX(), config.cacheOriginY(), maxBlockDstRows, config.cacheLevels,
                         config.cacheOnly ? MemoryBudget::cacheBandLimit() : SIZE_MAX)) {
      if (config.cacheOnly) return false;  // xteink-pokemon: the cache is all that was asked for
      ctx.caching = false;
    }
  }

  startDiffusion(ctx, PROGRESSIVE_BLOCK_ROWS);

  ProgressiveRows rows;
  rows.ctx = &ctx;
  rows.block = block.get();
  rows.width = srcWidth;
  rows.height = srcHeight;
  ctx.lastYieldMs = millis();
  const uint32_t started = millis();
  status = decoder.decode(&ProgressiveSource::read, &source, &ProgressiveRows::row, &rows);
  const bool ok = status == freeink::ProgressiveJpeg::Status::Ok && !rows.failed && rows.blockStart == srcHeight;
  LOG_DBG("JPG", "Progressive full decode %s: %dx%d -> %dx%d status=%d time=%ums", imagePath.c_str(), srcWidth,
          srcHeight, ctx.dstWidth, ctx.dstHeight, static_cast<int>(status), static_cast<unsigned>(millis() - started));
  if (ctx.caching) {
    if (ok) {
      ctx.cache.finalize();
    } else {
      ctx.cache.abort();
    }
    ctx.caching = false;
  }
  return ok;
}
#endif

}  // namespace

bool JpegToFramebufferConverter::getDimensionsStatic(const std::string& imagePath, ImageDimensions& out) {
  HeapObject<JPEGDEC> jpeg;
  if (!initJpegDecoder(jpeg, imagePath.c_str())) {
    LOG_ERR("JPG", "Failed to allocate JPEG decoder for dimensions");
    return false;
  }

  // JPEGDEC does not close a file when JPEGInit rejects a malformed header,
  // and close() is not idempotent. Keep exactly one close after every attempt.
  const auto closeJpeg = ScopedCleanup{[&jpeg] { jpeg->close(); }};
  int rc = jpeg->open(imagePath.c_str(), jpegOpen, jpegClose, jpegRead, jpegSeek, nullptr);
  if (rc != 1) {
    LOG_ERR("JPG", "Failed to open JPEG for dimensions (err=%d): %s", jpeg->getLastError(), imagePath.c_str());
    return false;
  }

  out.width = jpeg->getWidth();
  out.height = jpeg->getHeight();

  return true;
}

bool JpegToFramebufferConverter::decodeToFramebuffer(const std::string& imagePath, GfxRenderer& renderer,
                                                     const RenderConfig& config) {
  HeapObject<JPEGDEC> jpeg;
  if (!initJpegDecoder(jpeg, imagePath.c_str())) {
    LOG_ERR("JPG", "Failed to allocate JPEG decoder");
    return false;
  }

  JpegContext ctx;
  ctx.renderer = &renderer;
  ctx.config = &config;
  ctx.screenWidth = renderer.getScreenWidth();
  ctx.screenHeight = renderer.getScreenHeight();
  if (config.cacheOnly) {
    // xteink-pokemon: no screen clipping; the cache gets the whole image and nothing is drawn.
    if (config.cachePath.empty() && !(config.grayOnly && config.grayMap)) return false;
    // A crop is clipped like a screen of its size (x, y are -cropX, -cropY).
    ctx.screenWidth = config.cropped() ? config.cropWidth : 1 << 20;
    ctx.screenHeight = config.cropped() ? config.cropHeight : 1 << 20;
  }

  // Keep exactly one close after every attempted open, including malformed
  // JPEGs where JPEGDEC returns from JPEGInit without closing its file handle.
  const auto closeJpeg = ScopedCleanup{[&jpeg] { jpeg->close(); }};
  int rc = config.sourceData ? jpeg->openRAM(const_cast<uint8_t*>(config.sourceData),
                                             static_cast<int>(config.sourceSize), jpegDrawCallback)
                             : jpeg->open(imagePath.c_str(), jpegOpen, jpegClose, jpegRead, jpegSeek, jpegDrawCallback);
  if (rc != 1) {
    LOG_ERR("JPG", "Failed to open JPEG (err=%d): %s", jpeg->getLastError(), imagePath.c_str());
    return false;
  }

  int srcWidth = jpeg->getWidth();
  int srcHeight = jpeg->getHeight();

  if (srcWidth <= 0 || srcHeight <= 0) {
    LOG_ERR("JPG", "Invalid JPEG dimensions: %dx%d", srcWidth, srcHeight);
    return false;
  }

  if (!validateImageDimensions(srcWidth, srcHeight, "JPEG", MAX_JPEG_SOURCE_WIDTH)) {
    return false;
  }

  bool isProgressive = jpeg->getJPEGType() == JPEG_MODE_PROGRESSIVE;
  if (isProgressive) {
    LOG_INF("JPG", "Progressive JPEG detected - decoding DC coefficients only (lower quality)");
  }

  // Calculate overall target scale
  float targetScale;
  int destWidth, destHeight;

  if (config.useExactDimensions && config.maxWidth > 0 && config.maxHeight > 0) {
    destWidth = config.maxWidth;
    destHeight = config.maxHeight;
    targetScale = (float)destWidth / srcWidth;
  } else {
    float scaleX = (config.maxWidth > 0 && srcWidth > config.maxWidth) ? (float)config.maxWidth / srcWidth : 1.0f;
    float scaleY = (config.maxHeight > 0 && srcHeight > config.maxHeight) ? (float)config.maxHeight / srcHeight : 1.0f;
    targetScale = (scaleX < scaleY) ? scaleX : scaleY;
    if (targetScale > 1.0f) targetScale = 1.0f;

    destWidth = (int)(srcWidth * targetScale);
    destHeight = (int)(srcHeight * targetScale);
  }

  // Choose JPEGDEC built-in scaling for coarse downscaling.
  // Progressive JPEGs: JPEGDEC forces JPEG_SCALE_EIGHTH internally (DC-only
  // decode produces 1/8 resolution). We must match this to avoid the if/else
  // priority chain in DecodeJPEG selecting a different scale.
  int jpegScaleOption;
  int jpegScaleDenom;
  if (isProgressive) {
    jpegScaleOption = JPEG_SCALE_EIGHTH;
    jpegScaleDenom = 8;
  } else {
    jpegScaleDenom = chooseJpegScale(targetScale, jpegScaleOption);
  }

  if (destWidth <= 0 || destHeight <= 0) {
    LOG_ERR("JPG", "Degenerate output dimensions %dx%d for %s, skipping render", destWidth, destHeight,
            imagePath.c_str());
    return false;
  }

#if CROSSINK_PROGRESSIVE_JPEG
  // Worth it only when the picture is drawn larger than the 1/8 DC image.
  if (isProgressive && (destWidth > (srcWidth + 7) / 8 || destHeight > (srcHeight + 7) / 8)) {
    ctx.dstWidth = destWidth;
    ctx.dstHeight = destHeight;
    if (decodeProgressiveFull(imagePath, config, ctx, srcWidth, srcHeight)) return true;
    if (config.stopRequested()) return false;
    LOG_INF("JPG", "Progressive JPEG: full decode not possible, decoding DC coefficients only");
  }
#endif

  ctx.scaledSrcWidth = (srcWidth + jpegScaleDenom - 1) / jpegScaleDenom;
  ctx.scaledSrcHeight = (srcHeight + jpegScaleDenom - 1) / jpegScaleDenom;
  ctx.dstWidth = destWidth;
  ctx.dstHeight = destHeight;
  if (ctx.scaledSrcWidth <= 0 || ctx.scaledSrcHeight <= 0) {
    LOG_ERR("JPG", "Invalid scaled JPEG dimensions: src=%dx%d scaled=%dx%d dst=%dx%d", srcWidth, srcHeight,
            ctx.scaledSrcWidth, ctx.scaledSrcHeight, destWidth, destHeight);
    return false;
  }

  ctx.fineScaleFPX = (int32_t)((int64_t)destWidth * FP_ONE / ctx.scaledSrcWidth);
  ctx.fineScaleFPY = (int32_t)((int64_t)destHeight * FP_ONE / ctx.scaledSrcHeight);
  ctx.invScaleFPX = (int32_t)((int64_t)ctx.scaledSrcWidth * FP_ONE / destWidth);
  ctx.invScaleFPY = (int32_t)((int64_t)ctx.scaledSrcHeight * FP_ONE / destHeight);

  // Set pixel type to 8-bit grayscale (must be after open())
  jpeg->setPixelType(EIGHT_BIT_GRAYSCALE);
  jpeg->setUserPointer(&ctx);

  // Start streaming the pixel cache to disk. The band only needs to hold the
  // tallest single decode block: a JPEGDEC MCU cell is at most 16 scaled-source
  // rows tall, which our fine scale maps to this many output rows.
  ctx.caching = !config.cachePath.empty();
  if (ctx.caching) {
    const int maxBlockDstRows = (int)(((int64_t)16 * ctx.fineScaleFPY) >> FP_SHIFT) + 2;
    if (!ctx.cache.begin(config.cachePath, config.cacheWidth(destWidth), config.cacheHeight(destHeight),
                         config.cacheOriginX(), config.cacheOriginY(), maxBlockDstRows, config.cacheLevels,
                         config.cacheOnly ? MemoryBudget::cacheBandLimit() : SIZE_MAX)) {
      if (config.cacheOnly) return false;  // xteink-pokemon: the cache is all that was asked for
      LOG_ERR("JPG", "Failed to start cache stream, continuing without caching");
      ctx.caching = false;
    }
  }

  startDiffusion(ctx, 16 / jpegScaleDenom);

  ctx.lastYieldMs = millis();
  const uint32_t decodeStarted = millis();
  rc = jpeg->decode(0, 0, jpegScaleOption);
  LOG_DBG("JPG", "Decoded %s: ok=%d time=%ums", imagePath.c_str(), rc == 1,
          static_cast<unsigned>(millis() - decodeStarted));

  if (rc != 1) {
    LOG_ERR("JPG", "Decode failed (rc=%d, lastError=%d)", rc, jpeg->getLastError());
    if (ctx.caching) ctx.cache.abort();
    return false;
  }

  // Finalize the streamed cache file. Note: a flush failure mid-decode clears
  // ctx.caching (the partial file is dropped), so re-read the flag here.
  if (ctx.caching) {
    ctx.cache.finalize();
  }

  return true;
}

bool JpegToFramebufferConverter::supportsFormat(const std::string& extension) {
  return FsHelpers::hasJpgExtension(extension);
}
