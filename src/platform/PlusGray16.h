#pragma once
// Metalio Plus: images at 16 levels. The renderer keeps each image pixel's own level beside the 2-bit value it
// draws (GfxRenderer::enableGray16); this hands them to the panel driver, which lays them over the grey page it
// composes (freeink::epdiyLcdSetGrayOverlay). The simulator, which shows 4 tones, writes them to
// $CROSSPOINT_SIM_GRAY16_DIR/g16-<ms>.pgm when that is set (the raw overlay bytes, physical frame), for a check.

#include <cstdint>

namespace plus_gray16 {

// GfxRenderer::Gray16Sink.
void sink(const uint8_t* overlay, int width, int height, int x0, int y0, int x1, int y1);

}  // namespace plus_gray16
