#include "PlusPageWipe.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <EpdiyLcd.h>
#include <GfxRenderer.h>

#include "CrossPointSettings.h"

namespace plus_page_wipe {

// GfxRenderer's rotateCoordinates puts the page's x on the panel's rows in portrait (Portrait: row = height - 1 - x,
// PortraitInverted: row = x) and on its columns in landscape (LandscapeClockwise: column = width - 1 - x,
// LandscapeCounterClockwise: column = x). A forward turn starts at the page's right edge (the largest x): the panel's
// first band where x grows towards row / column 0, its last band otherwise. A turn back starts at the other edge.
Scope::Scope(const GfxRenderer& renderer, const Turn turn) {
  if (turn == 0 || SETTINGS.plusPageAnimation == 0) return;
  freeink::EpdiyLcdWipe wipe{};
  bool rightEdgeFirst = false;  // the page's right edge sits in the panel's first band
  switch (renderer.getOrientation()) {
    case GfxRenderer::Portrait:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Rows;
      rightEdgeFirst = true;
      break;
    case GfxRenderer::PortraitInverted:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Rows;
      break;
    case GfxRenderer::LandscapeClockwise:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Columns;
      rightEdgeFirst = true;
      break;
    case GfxRenderer::LandscapeCounterClockwise:
    default:
      wipe.axis = freeink::EpdiyLcdWipeAxis::Columns;
      break;
  }
  const bool forward = turn > 0;
  wipe.fromEnd = forward != rightEdgeFirst;
  wipe.bands = kBands;
  wipe.stepPhases = kStepPhases;
  freeink::epdiyLcdWipeNext(&wipe);
  armed_ = true;
}

Scope::~Scope() {
  if (armed_) freeink::epdiyLcdWipeNext(nullptr);
}

}  // namespace plus_page_wipe

#else

namespace plus_page_wipe {
Scope::Scope(const GfxRenderer&, Turn) {}
Scope::~Scope() {}
}  // namespace plus_page_wipe

#endif
