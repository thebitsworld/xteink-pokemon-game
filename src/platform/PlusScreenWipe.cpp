#include "PlusScreenWipe.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <EpdiyLcd.h>
#include <GfxRenderer.h>

#include <atomic>

#include "CrossPointSettings.h"

namespace plus_screen_wipe {
namespace {
std::atomic<bool> s_pending{false};
uint8_t s_bands = kBands;
uint8_t s_step = kStepPhases;
}  // namespace

void screenChanged() { s_pending.store(true); }

// GfxRenderer's rotateCoordinates puts the screen's y on the panel's columns in portrait (Portrait: column = y,
// PortraitInverted: column = width - 1 - y) and on its rows in landscape (LandscapeCounterClockwise: row = y,
// LandscapeClockwise: row = height - 1 - y). The sweep starts at the screen's top (y = 0).
RenderScope::RenderScope(const GfxRenderer& renderer) {
  if (!s_pending.exchange(false) || SETTINGS.plusScreenAnimation == 0 || s_bands < 2) return;
  freeink::EpdiyLcdWipe wipe{};
  switch (renderer.getOrientation()) {
    case GfxRenderer::Portrait:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Columns;
      wipe.fromEnd = false;
      break;
    case GfxRenderer::PortraitInverted:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Columns;
      wipe.fromEnd = true;
      break;
    case GfxRenderer::LandscapeClockwise:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Rows;
      wipe.fromEnd = true;
      break;
    case GfxRenderer::LandscapeCounterClockwise:
    default:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Rows;
      wipe.fromEnd = false;
      break;
  }
  wipe.bands = s_bands;
  wipe.stepPhases = s_step;
  freeink::epdiyLcdWipeNext(&wipe);
  armed_ = true;
}

RenderScope::~RenderScope() {
  if (armed_) freeink::epdiyLcdWipeNext(nullptr);
}

void setShape(const uint8_t bands, const uint8_t stepPhases) {
  if (bands < 2) {
    s_bands = 0;
    return;
  }
  s_bands = bands > 16 ? 16 : bands;
  uint8_t step = stepPhases < 1 ? 1 : stepPhases > 20 ? 20 : stepPhases;
  while ((s_bands - 1) * step > 60 && step > 1) --step;
  s_step = step;
}

void shape(uint8_t& bands, uint8_t& stepPhases, int& lastAddedPhases) {
  bands = s_bands;
  stepPhases = s_step;
  lastAddedPhases = freeink::epdiyLcdLastWipePhases();
}

}  // namespace plus_screen_wipe

#else

namespace plus_screen_wipe {
void screenChanged() {}
RenderScope::RenderScope(const GfxRenderer&) {}
RenderScope::~RenderScope() {}
void setShape(uint8_t, uint8_t) {}
void shape(uint8_t& bands, uint8_t& stepPhases, int& lastAddedPhases) {
  bands = stepPhases = 0;
  lastAddedPhases = 0;
}
}  // namespace plus_screen_wipe

#endif
