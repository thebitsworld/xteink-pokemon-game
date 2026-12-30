#pragma once
#include <cstdint>
struct CrossPointSettings {
  enum SHORT_PWRBTN : uint8_t { IGNORE, TOGGLE_FRONTLIGHT, QUICK_LOCK, FORCE_REFRESH, SCREENSHOT };
  uint8_t bluetoothEnabled = 1;
  void saveToFile() {}
};
inline CrossPointSettings SETTINGS;
