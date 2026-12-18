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
Direction s_direction = Direction::Setting;  // CMD:SWEEP's override
// EpdiyLcdWipe's limits (EPD_STAGGER_MAX_BANDS, EPD_STAGGER_MAX_OFFSET in epdiy.h).
constexpr uint8_t kMaxBands = 48;
constexpr int kMaxOffset = 60;

// The bands of `direction` for the renderer's orientation. GfxRenderer's rotateCoordinates maps the screen to the panel
// (width 1216 x height 684 on the Plus) as: Portrait column = y, row = H - 1 - x; PortraitInverted column = W - 1 - y,
// row = x; LandscapeClockwise column = W - 1 - x, row = H - 1 - y; LandscapeCounterClockwise column = x, row = y.
void layOut(const Direction direction, const GfxRenderer::Orientation orientation, freeink::EpdiyLcdWipe& wipe) {
  using Axis = freeink::EpdiyLcdWipeAxis;
  const bool portrait = orientation == GfxRenderer::Portrait || orientation == GfxRenderer::PortraitInverted;
  switch (direction) {
    case Direction::Diagonal:
      // From the screen's top-left corner (x = 0, y = 0): on the panel row H - 1, column 0 in Portrait; row 0, column
      // W - 1 in PortraitInverted; row H - 1, column W - 1 in LandscapeClockwise; row 0, column 0 in
      // LandscapeCounterClockwise. The driver's diagonal bands lean the panel's width over its height, so the front runs
      // corner to corner on the screen too.
      wipe.axis = Axis::Diagonal;
      wipe.flipRows = orientation == GfxRenderer::Portrait || orientation == GfxRenderer::LandscapeClockwise;
      wipe.flipCols = orientation == GfxRenderer::PortraitInverted || orientation == GfxRenderer::LandscapeClockwise;
      break;
    case Direction::RightToLeft:
      // From the screen's right edge (largest x): row 0 in Portrait, row H - 1 in PortraitInverted, column 0 in
      // LandscapeClockwise, column W - 1 in LandscapeCounterClockwise.
      wipe.axis = portrait ? Axis::Rows : Axis::Columns;
      wipe.fromEnd = orientation == GfxRenderer::PortraitInverted || orientation == GfxRenderer::LandscapeCounterClockwise;
      break;
    case Direction::TopDown:
    default:
      // From the screen's top (y = 0): column 0 in Portrait, column W - 1 in PortraitInverted, row H - 1 in
      // LandscapeClockwise, row 0 in LandscapeCounterClockwise.
      wipe.axis = portrait ? Axis::Columns : Axis::Rows;
      wipe.fromEnd = orientation == GfxRenderer::PortraitInverted || orientation == GfxRenderer::LandscapeClockwise;
      break;
  }
}
}  // namespace

void screenChanged() { s_pending.store(true); }

RenderScope::RenderScope(const GfxRenderer& renderer) {
  if (!s_pending.exchange(false) || s_bands < 2) return;
  const uint8_t setting = SETTINGS.plusScreenAnimation;
  if (setting == 0 || setting > static_cast<uint8_t>(Direction::RightToLeft)) return;
  const Direction direction = s_direction != Direction::Setting ? s_direction : static_cast<Direction>(setting);
  freeink::EpdiyLcdWipe wipe{};
  layOut(direction, renderer.getOrientation(), wipe);
  wipe.bands = s_bands;
  wipe.stepPhases = s_step;
  freeink::epdiyLcdWipeNext(&wipe);
  armed_ = true;
}

RenderScope::~RenderScope() {
  if (armed_) freeink::epdiyLcdWipeNext(nullptr);
}

void setShape(const uint8_t bands, const uint8_t stepPhases, const Direction direction) {
  s_direction = direction > Direction::RightToLeft ? Direction::Setting : direction;
  if (bands < 2) {
    s_bands = 0;
    return;
  }
  s_bands = bands > kMaxBands ? kMaxBands : bands;
  uint8_t step = stepPhases < 1 ? 1 : stepPhases > 20 ? 20 : stepPhases;
  while ((s_bands - 1) * step > kMaxOffset && step > 1) --step;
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
  direction = Direction::Setting;
  lastAddedPhases = 0;
}
}  // namespace plus_screen_wipe

#endif
