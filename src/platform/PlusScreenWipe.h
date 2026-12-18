#pragma once
// Metalio Plus: the screen sweep (Settings > Display > Screen transition, off by default). When a new screen comes up (a screen opened,
// a tab switched, back to the screen before), its first push sweeps across the screen diagonally, from the top-left
// corner to the bottom-right one (owner, 2026-12-18: top to bottom looked jerky): the panel is cut into kBands diagonal
// bands, and each band starts the panel's page-turn waveform (GL16V) kStepPhases after the one before it. It is still one push: every pixel runs its GL16V row once, so the screen reached, its evenness and the clean
// budget are those of a plain push (EpdiyLcd epdiyLcdWipeNext); the push takes (bands - 1) x step phases longer. A clean
// pass (Half, Full, the residue budget) runs plain. The reader's page turns keep their own wipe (PlusPageWipe). Every
// call does nothing on other readers and in the simulator.
#include <cstdint>

class GfxRenderer;

namespace plus_screen_wipe {

// One GL16V phase scans the whole panel in about 22 ms (A3 34 phases ~0.78 s on the owner's unit). 16 bands 2 phases
// apart: the top band starts at once, the bottom one 30 phases (~0.66 s) later.
constexpr uint8_t kBands = 16;
constexpr uint8_t kStepPhases = 2;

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

// The sweep's direction.
enum class Direction : uint8_t { TopDown = 0, Diagonal = 1 };

// Test builds (CMD:SWEEP): change the bands, the step and the direction until restart; bands 0 turns it off. Values out
// of range are clamped (bands 2..16, step 1..20, (bands - 1) x step at most 60).
void setShape(uint8_t bands, uint8_t stepPhases, Direction direction);
void shape(uint8_t& bands, uint8_t& stepPhases, Direction& direction, int& lastAddedPhases);

}  // namespace plus_screen_wipe
