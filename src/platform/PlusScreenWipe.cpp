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
Direction s_direction = Direction::Diagonal;
}  // namespace

void screenChanged() { s_pending.store(true); }

// GfxRenderer's rotateCoordinates puts the screen's y on the panel's columns in portrait (Portrait: column = y,
// PortraitInverted: column = width - 1 - y) and on its rows in landscape (LandscapeCounterClockwise: row = y,
// LandscapeClockwise: row = height - 1 - y). The sweep starts at the screen's top (y = 0).
//
// Diagonal: the screen's top-left corner (x = 0, y = 0) is, on the panel, row height - 1 and column 0 in Portrait
// (row = height - 1 - x), row 0 and column width - 1 in PortraitInverted, row height - 1 and column width - 1 in
// LandscapeClockwise, row 0 and column 0 in LandscapeCounterClockwise. The driver's diagonal bands lean the panel's
// width over its height, so the front runs corner to corner on the screen too.
RenderScope::RenderScope(const GfxRenderer& renderer) {
  if (!s_pending.exchange(false) || SETTINGS.plusScreenAnimation == 0 || s_bands < 2) return;
  freeink::EpdiyLcdWipe wipe{};
  if (s_direction == Direction::Diagonal) {
    wipe.axis = freeink::EpdiyLcdWipeAxis::Diagonal;
    switch (renderer.getOrientation()) {
      case GfxRenderer::Portrait:
        wipe.flipRows = true;
        break;
      case GfxRenderer::PortraitInverted:
        wipe.flipCols = true;
        break;
      case GfxRenderer::LandscapeClockwise:
        wipe.flipRows = true;
        wipe.flipCols = true;
        break;
      case GfxRenderer::LandscapeCounterClockwise:
      default:
        break;
    }
    wipe.bands = s_bands;
    wipe.stepPhases = s_step;
    freeink::epdiyLcdWipeNext(&wipe);
    armed_ = true;
    return;
  }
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

void setShape(const uint8_t bands, const uint8_t stepPhases, const Direction direction) {
  s_direction = direction;
  if (bands < 2) {
    s_bands = 0;
    return;
  }
  s_bands = bands > 16 ? 16 : bands;
  uint8_t step = stepPhases < 1 ? 1 : stepPhases > 20 ? 20 : stepPhases;
  while ((s_bands - 1) * step > 60 && step > 1) --step;
  s_step = step;
}

void shape(uint8_t& bands, uint8_t& stepPhases, Direction& direction, int& lastAddedPhases) {
  bands = s_bands;
  stepPhases = s_step;
  direction = s_direction;
  lastAddedPhases = freeink::epdiyLcdLastWipePhases();
}

}  // namespace plus_screen_wipe

#else

namespace plus_screen_wipe {
void screenChanged() {}
RenderScope::RenderScope(const GfxRenderer&) {}
RenderScope::~RenderScope() {}
void setShape(uint8_t, uint8_t, Direction) {}
void shape(uint8_t& bands, uint8_t& stepPhases, Direction& direction, int& lastAddedPhases) {
  bands = stepPhases = 0;
  direction = Direction::Diagonal;
  lastAddedPhases = 0;
}
}  // namespace plus_screen_wipe

#endif
