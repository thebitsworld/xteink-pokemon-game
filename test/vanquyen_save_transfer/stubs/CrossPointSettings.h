#pragma once

#include <cstdint>

struct CrossPointSettings {
  uint8_t clockUtcOffsetQ = 76;  // UTC+7
};
inline CrossPointSettings SETTINGS;
