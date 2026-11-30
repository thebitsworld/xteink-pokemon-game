#pragma once
#include <cstdarg>
#include <cstdio>
#include <string>
#include "Sim.h"
namespace sim {
inline std::vector<std::string> romLines;  // every esp_rom_printf, formatted
}
inline int esp_rom_printf(const char* fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  sim::romLines.push_back(buf);
  return n;
}
inline void esp_rom_delay_us(uint32_t us) { sim::advanceUs(us); }
