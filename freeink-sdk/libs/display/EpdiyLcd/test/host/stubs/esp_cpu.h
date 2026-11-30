#pragma once
#include <stdint.h>
static inline uint32_t esp_cpu_get_cycle_count(void) { static uint32_t c; return c += 1000; }
