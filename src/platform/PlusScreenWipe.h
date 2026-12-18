#pragma once
// Metalio Plus: the screen sweep (Settings > Display > Screen transition: Off (default), Top to bottom, Diagonal, Right
// to left). When a new screen comes up (a screen opened, a tab switched, back to the screen before), its first push
// sweeps across the screen: the panel is cut into kBands bands across the sweep, and each band starts the panel's
// page-turn waveform (GL16V) kStepPhases after the one before it. It is still one push: every pixel runs its GL16V row once, so the screen reached, its evenness and the clean
// budget are those of a plain push (EpdiyLcd epdiyLcdWipeNext); the push takes (bands - 1) x step phases longer. A clean
// pass (Half, Full, the residue budget) runs plain. The reader's page turns keep their own wipe (PlusPageWipe). Every
// call does nothing on other readers and in the simulator.
#include <cstdint>

class GfxRenderer;

namespace plus_screen_wipe {

// One GL16V phase scans the whole panel in about 22 ms (A3 34 phases ~0.78 s on the owner's unit). 32 bands 1 phase
// apart: the first band starts at once, the last one 31 phases (~0.68 s) later, as long as 2.16.0's 16 bands 2 phases
// apart, but the front moves on every phase by half as much (owner, 2026-12-18: 16 x 2 came up in visible steps).
// Each band holds a 1 KB LUT in internal RAM while it runs (32 KB, kept once made).
constexpr uint8_t kBands = 32;
constexpr uint8_t kStepPhases = 1;

// A new screen is current (ActivityManager): the next render's first push sweeps.
void screenChanged();

// Around one render of the render task: arms the sweep for the render's first push when a screen change is pending and
// the setting is on, laid out top to bottom for the renderer's orientation; RAII withdraws it after the render, so a
// render that pushed nothing does not hand it to a later one.
class RenderScope {
 public:
  explicit RenderScope(const GfxRenderer& renderer);
  ~RenderScope();
  RenderScope(const RenderScope&) = delete;
  RenderScope& operator=(const RenderScope&) = delete;

 private:
  bool armed_ = false;
};

// The sweep's direction; the values are those of the setting (plusScreenAnimation), 0 = as the setting says.
enum class Direction : uint8_t { Setting = 0, TopDown = 1, Diagonal = 2, RightToLeft = 3 };

// Test builds (CMD:SWEEP): change the bands, the step and the direction (Setting: the setting's) until restart; bands 0
// turns it off. Values out of range are clamped (bands 2..48, step 1..20, (bands - 1) x step at most 60).
void setShape(uint8_t bands, uint8_t stepPhases, Direction direction);
void shape(uint8_t& bands, uint8_t& stepPhases, Direction& direction, int& lastAddedPhases);

}  // namespace plus_screen_wipe
