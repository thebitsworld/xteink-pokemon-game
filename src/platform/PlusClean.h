#pragma once
// Metalio Plus: when the panel gets its clean pass (docs/development/metalio-e-ink4-plus.md "Ghosting"). Every partial
// push runs the manufacturer GL16 (GL16V, black reinforced), which leaves a little residue; EpdiyLcd weighs every push
// and turns one into the GC16 clean pass over the whole panel once the residue reaches a budget. The reader's
// "Refresh frequency" setting sets that budget (N pages ~ N x kPagePermille); the reader's own every-N-pages clean is
// off on the Plus (CrossPointSettings::getRefreshFrequency). Every call does nothing on other readers.
#include <cstdint>

namespace plus_clean {

// One page of text turned (measured with A3, kept for GL16V), in per-mille of the whole panel going black <-> white once (EpdiyLcd
// epdiyLcdSetAutoClean). Measured on the owner's unit 2026-12-04, 28-29 C: 93-175 per text page, ~140 on average.
constexpr uint16_t kPagePermille = 140;
// One push alone that forces a clean (EpdiyLcd's big-push rule): off. Under A3 a screen change left the old screen's
// ghost and was cleaned at 100 per-mille; GL16V switches tabs and menus without a ghost (owner, 2026-12-04).
constexpr uint16_t kBigPermille = 0;

// The budget for "a clean every `pages` pages"; 0 (never) for pages <= 0 or beyond 400.
constexpr uint16_t budgetForPages(int pages) {
  return pages <= 0 || pages > 400 ? 0 : static_cast<uint16_t>(pages * kPagePermille);
}

// After display.begin(): hands the thresholds from Settings to the panel driver.
void begin();
// Takes the reader's Refresh frequency again (called whenever the reader reads that setting).
void syncFromSettings();
// Apps that draw fast (Lua games) keep A3 only while they run; the residue is still counted.
void suspend(bool suspended);
// Test builds: change the thresholds until the setting is read again (the reader's next clean, or a restart).
void setThresholds(uint16_t budgetPermille, uint16_t bigPermille);
// The sleep screen: its clean pass clears the panel to white first (a black/white flash), then draws the picture.
void whiteBeforeNextClean();
// The weight of the last push, the residue since the last clean pass, automatic clean passes since boot.
void status(uint32_t& lastWeight, uint32_t& dirt, uint32_t& autoCleans, uint16_t& budget, uint16_t& big);

}  // namespace plus_clean
