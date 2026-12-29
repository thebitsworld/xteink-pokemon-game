#pragma once

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>

// drawFrame(grayscale, completeFrame) replays the image into the current plane.
// Complete frames include chrome; overlay masks must contain only image shades.
// Re-decoding avoids a second full framebuffer and keeps PNG memory bounded.
// xteink-pokemon: with PSRAM (X4 Pro, Metalio Plus) the large pictures decode once per frame
// (GfxRenderer::beginBitmapRowCache) and the B/W page of the first pass is kept and put back at
// the end instead of drawn a fourth time. Without PSRAM (X3) every pass decodes as before.
// allowGrayscale false draws black and white only. baseRefresh is the waveform where the panel leaves a choice.
template <typename DrawFrame>
bool renderImageViewerGrayscale(GfxRenderer& renderer, DrawFrame&& drawFrameOnce, const bool allowGrayscale = true,
                                const decltype(HalDisplay::FAST_REFRESH) baseRefresh = HalDisplay::FAST_REFRESH) {
  struct RowCacheScope {
    GfxRenderer& renderer;
    explicit RowCacheScope(GfxRenderer& r) : renderer(r) { renderer.beginBitmapRowCache(); }
    ~RowCacheScope() { renderer.endBitmapRowCache(); }
  } rowCache(renderer);
  const auto drawFrame = [&](const bool grayscale, const bool completeFrame) {
    renderer.nextBitmapRowCachePass();
    return drawFrameOnce(grayscale, completeFrame);
  };
  const auto monochrome = [&]() {
    renderer.setRenderMode(GfxRenderer::BW);
    renderer.clearScreen();
    if (!drawFrame(false, true)) return false;
    renderer.cleanupGrayscaleWithFrameBuffer();
    renderer.displayBuffer(baseRefresh);
    return true;
  };
  const bool absolute = !renderer.isDisplayInverted() && renderer.supportsAbsoluteGrayscale();
  const bool grayscale = absolute || (!renderer.isDisplayInverted() && renderer.supportsTextGrayscale());
  if (!allowGrayscale || !grayscale) return monochrome();

  renderer.setRenderMode(GfxRenderer::BW);
  renderer.clearScreen();
  if (!drawFrame(true, true)) return false;
  // The B/W page as drawn now, to put back after the grey push (else a fourth full draw).
  const bool keptBw = GfxRenderer::largeScratchMemory() && renderer.storeBwBuffer();
  const auto fallBack = [&]() {
    if (keptBw) {
      renderer.setRenderMode(GfxRenderer::BW);  // ends a grey plane first, as monochrome() would
      renderer.restoreBwBuffer();               // frees the copy; monochrome() draws the page again
    }
    return monochrome();
  };
  if (absolute) {
    const bool started = (renderer.supportsDirectGrayscale() && renderer.displayDirectGrayscaleBase()) ||
                         renderer.displayAbsoluteGrayscaleBase();
    if (!started) return fallBack();
  } else {
    renderer.displayGrayscaleBase(baseRefresh);
  }
  for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
    renderer.setRenderMode(mode);
    renderer.clearScreen(absolute ? 0xff : 0x00);
    if (!drawFrame(true, absolute)) {
      LOG_ERR("PNG", "Grayscale replay failed; trying monochrome");
      return fallBack();
    }
    if (mode == GfxRenderer::GRAYSCALE_LSB)
      renderer.copyGrayscaleLsbBuffers();
    else
      renderer.copyGrayscaleMsbBuffers();
  }
  renderer.displayGrayBuffer();
  renderer.setRenderMode(GfxRenderer::BW);
  // Popups and differential updates must see the original BW page, never a selector plane.
  if (keptBw) {
    renderer.restoreBwBuffer();  // also cleans up the grey buffers
    return true;
  }
  renderer.clearScreen();
  if (!drawFrame(true, true)) return monochrome();
  renderer.cleanupGrayscaleWithFrameBuffer();
  return true;
}
