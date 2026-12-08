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
}

void suspend(const bool suspended) { freeink::epdiyLcdSuspendAutoClean(suspended); }


void setThresholds(const uint16_t budgetPermille, const uint16_t bigPermille) {
  s_budget = budgetPermille;
  s_big = bigPermille;
  freeink::epdiyLcdSetAutoClean(s_budget, s_big);
}

void whiteBeforeNextClean() { freeink::epdiyLcdWhiteFirstNext(); }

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
void suspend(bool) {}
void setThresholds(uint16_t, uint16_t) {}
void whiteBeforeNextClean() {}
void status(uint32_t& lastWeight, uint32_t& dirt, uint32_t& autoCleans, uint16_t& budget, uint16_t& big) {
  lastWeight = dirt = autoCleans = 0;
  budget = big = 0;
}
}  // namespace plus_clean

#endif
