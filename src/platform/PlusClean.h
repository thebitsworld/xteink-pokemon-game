#pragma once
// Metalio Plus: when the panel gets its clean pass (docs/development/metalio-e-ink4-plus.md "Ghosting"). Page turns run
// A3, which drives only the pixels that change and leaves a little residue each time; EpdiyLcd weighs every push and
// turns an A3 push into the clean pass over the whole panel once the residue reaches a budget. The reader's
// "Refresh frequency" setting sets that budget (N pages ~ N x kPagePermille); the reader's own every-N-pages clean is
// off on the Plus (CrossPointSettings::getRefreshFrequency). Every call does nothing on other readers.
#include <cstdint>

namespace plus_clean {

// One page of text turned with A3, in per-mille of the whole panel going black <-> white once (EpdiyLcd
// epdiyLcdSetAutoClean). Measured on the owner's unit 2026-12-04, 28-29 C: 93-175 per text page, ~140 on average.
constexpr uint16_t kPagePermille = 140;
// One push alone that forces a clean, outside a book only (EpdiyLcd's gate: ActivityManager::isReaderActivity()).
// Measured 2026-12-04: switching Home's tabs 84-193, moving the cursor in a menu 0-2; inside a book a dense page
// weighs as much as a screen change (93-228), so there the budget alone decides. The owner saw the chart bars' ghost
// when moving between menus with no such rule. Some tabs come as two pushes (the tab bar 84, then the page 122-193):
// at 100 a tab switch cleans once, not twice.
constexpr uint16_t kBigPermille = 100;
// Experiment on by default in this branch's test builds (owner judges by eye, 2026-12-04): A3 re-presses black that
// stays black with 2 white then 2 black pushes, against text that came out fainter where it overlapped the old page's.
// Raised from 2 to 4 after the owner still saw darker and fainter letters side by side (2026-12-04).
constexpr int kA3BlackTopup = 4;
// Pushes past the black rail for A3 and the clean pass (EpdiyLcd epdiyLcdSetBlackDepth, DC-balanced). Owner,
// 2026-12-04: text redrawn after a menu closed came out darker than the text around it that had stayed - black fades
// back after a push that does not go deep enough. 4 (Φ(0) 18 -> 22) was not enough by eye; 8 = Φ(0) 26, the most the
// builder takes: A3 stays 34 phases, the clean pass 50 -> 64.
constexpr int kBlackDepth = 8;
// Test builds: CMD:BLACKDEPTH:<n>. Hold the render lock. False when refused.
bool setBlackDepth(int pushes, int& a3Phases, int& cleanPhases);

// The budget for "a clean every `pages` pages"; 0 (never) for pages <= 0 or beyond 400.
constexpr uint16_t budgetForPages(int pages) {
  return pages <= 0 || pages > 400 ? 0 : static_cast<uint16_t>(pages * kPagePermille);
}

// After display.begin(): hands the thresholds from Settings to the panel driver.
void begin();
// Takes the reader's Refresh frequency again (called whenever the reader reads that setting).
void syncFromSettings();
// Test builds, experiment: A3 re-presses black that stays black (EpdiyLcd epdiyLcdSetA3BlackTopup); 0 = held. Returns
// the A3 phase count, 0 when refused. Hold the render lock around it.
int setA3BlackTopup(int pushes);
// The next page-turn-type push runs the clean pass instead (a menu over the book just closed).
void cleanNext();
// Apps that draw fast (Lua games) keep A3 only while they run; the residue is still counted.
void suspend(bool suspended);
// Test builds: change the thresholds until the setting is read again (the reader's next clean, or a restart).
void setThresholds(uint16_t budgetPermille, uint16_t bigPermille);
// The weight of the last push, the residue since the last clean pass, automatic clean passes since boot.
void status(uint32_t& lastWeight, uint32_t& dirt, uint32_t& autoCleans, uint16_t& budget, uint16_t& big);

}  // namespace plus_clean
