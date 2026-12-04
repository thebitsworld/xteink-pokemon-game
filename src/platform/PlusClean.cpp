#include "PlusClean.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <EpdiyLcd.h>

#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"

namespace plus_clean {
namespace {
uint16_t s_budget = 0;
uint16_t s_big = kBigPermille;

// Runs in the render task, inside the push (the render lock is held, so the activity cannot change under it).
bool outsideBook() { return !activityManager.isReaderActivity(); }
// The screen is a book's page itself, no menu over it (A3R's gate).
bool onBookPage() {
  return activityManager.isCurrentActivityNamed("EpubReader") || activityManager.isCurrentActivityNamed("TxtReader") ||
         activityManager.isCurrentActivityNamed("XtcReader") || activityManager.isCurrentActivityNamed("Reader");
}

int pagesFromSetting(const uint8_t value) {
  switch (value) {
    case CrossPointSettings::REFRESH_1:
      return 1;
    case CrossPointSettings::REFRESH_2:
      return 2;
    case CrossPointSettings::REFRESH_3:
      return 3;
    case CrossPointSettings::REFRESH_5:
      return 5;
    case CrossPointSettings::REFRESH_10:
      return 10;
    case CrossPointSettings::REFRESH_30:
      return 30;
    case CrossPointSettings::REFRESH_NEVER:
      return 0;
    case CrossPointSettings::REFRESH_15:
    default:
      return 15;
  }
}
}  // namespace

void syncFromSettings() {
  freeink::epdiyLcdSetPageTurnReset(SETTINGS.plusPageTurn == 1);
  freeink::epdiyLcdSetVendorDrive(SETTINGS.plusPageTurn == 2);
  const uint16_t budget = budgetForPages(pagesFromSetting(SETTINGS.refreshFrequency));
  if (budget == s_budget && s_big == kBigPermille) return;
  s_budget = budget;
  s_big = kBigPermille;
  freeink::epdiyLcdSetAutoClean(s_budget, s_big);
}

void begin() {
  s_budget = budgetForPages(pagesFromSetting(SETTINGS.refreshFrequency));
  s_big = kBigPermille;
  freeink::epdiyLcdSetAutoClean(s_budget, s_big);
  freeink::epdiyLcdSetBigCleanGate(&outsideBook);
  freeink::epdiyLcdSetPageTurnResetGate(&onBookPage);
  freeink::epdiyLcdSetPageTurnReset(SETTINGS.plusPageTurn == 1);
  freeink::epdiyLcdSetVendorDrive(SETTINGS.plusPageTurn == 2);
  // Before the first push: nothing reads the tables yet.
  freeink::epdiyLcdSetBlackDepth(kBlackDepth, nullptr, nullptr);
  freeink::epdiyLcdSetA3BlackTopup(kA3BlackTopup);
}

int setA3BlackTopup(const int pushes) { return freeink::epdiyLcdSetA3BlackTopup(pushes); }

bool setBlackDepth(const int pushes, int& a3Phases, int& cleanPhases) {
  return freeink::epdiyLcdSetBlackDepth(pushes, &a3Phases, &cleanPhases);
}

void suspend(const bool suspended) { freeink::epdiyLcdSuspendAutoClean(suspended); }

// Not on the vendor's drive: GL16V re-drives the black under a closed menu, so the page needs no clean pass.
void cleanNext() {
  if (SETTINGS.plusPageTurn == 2) return;
  freeink::epdiyLcdCleanNext();
}

void setThresholds(const uint16_t budgetPermille, const uint16_t bigPermille) {
  s_budget = budgetPermille;
  s_big = bigPermille;
  freeink::epdiyLcdSetAutoClean(s_budget, s_big);
}

void status(uint32_t& lastWeight, uint32_t& dirt, uint32_t& autoCleans, uint16_t& budget, uint16_t& big) {
  freeink::epdiyLcdDirt(&lastWeight, &dirt, &autoCleans);
  budget = s_budget;
  big = s_big;
}

}  // namespace plus_clean

#else  // not the Plus

namespace plus_clean {
void begin() {}
void syncFromSettings() {}
int setA3BlackTopup(int) { return 0; }
bool setBlackDepth(int, int& a3Phases, int& cleanPhases) {
  a3Phases = cleanPhases = 0;
  return false;
}
void suspend(bool) {}
void cleanNext() {}
void setThresholds(uint16_t, uint16_t) {}
void status(uint32_t& lastWeight, uint32_t& dirt, uint32_t& autoCleans, uint16_t& budget, uint16_t& big) {
  lastWeight = dirt = autoCleans = 0;
  budget = big = 0;
}
}  // namespace plus_clean

#endif
