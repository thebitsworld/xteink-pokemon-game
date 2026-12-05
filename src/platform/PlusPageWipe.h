#pragma once
// Metalio Plus: the page-turn wipe (Settings > Reader > Page turn animation). The new page comes in as a few bands
// across the page, from the right edge on a forward turn and from the left on a turn back, each band starting the
// panel's page-turn waveform (GL16V) kStepPhases after the one before it. It is still one push: every pixel runs its
// GL16V row once, so the page reached, its evenness and the clean budget are those of a plain turn (EpdiyLcd
// epdiyLcdWipeNext); the turn takes (kBands - 1) x kStepPhases phases longer. A clean pass (the residue budget, Half,
// Full) runs plain. Every call does nothing on other readers and in the simulator.
#include <cstdint>

class GfxRenderer;

namespace plus_page_wipe {

// Bands the page comes in as (the "frames" of the wipe), and the phases between two band starts. One GL16V phase
// scans the whole panel in about 22 ms (A3 34 phases ~0.78 s, the clean 56 phases ~1.27 s on the owner's unit), so
// the bands start 0 / ~130 / ~265 ms after the turn begins and the turn grows from ~0.85 s (37 phases) to ~1.1 s.
constexpr uint8_t kBands = 3;
constexpr uint8_t kStepPhases = 6;

// The turn a reader is about to show: +1 forward, -1 back, 0 none (no wipe).
using Turn = int8_t;

// Arms the wipe for the panel's next page push, laid out for the renderer's orientation, when the setting is on and
// `turn` is not 0; RAII disarms it when the page is up (or was never pushed), so a stale wipe never reaches another
// screen.
class Scope {
 public:
  Scope(const GfxRenderer& renderer, Turn turn);
  ~Scope();
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  bool armed_ = false;
};

}  // namespace plus_page_wipe
