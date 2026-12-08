// Line and gate clock arithmetic, shared by lcd_driver.c and the Metalio Plus host test (BoardMetalioPlus/test/host).
#pragma once
#include <stdint.h>

// One line in 0.1 us CKV ticks, rounded to the nearest tick (lcd_driver.c rebuild_line_geometry).
static inline int epd_line_01us(int line_cycles, int pclk_mhz) {
    if (pclk_mhz < 1) pclk_mhz = 1;
    const int t = (line_cycles * 10 + pclk_mhz / 2) / pclk_mhz;
    return t < 1 ? 1 : t;
}

// The gate clock lasts exactly one line: line_cycles / pclk_hz == ckv_ticks / rmt_hz, compared by integer cross product.
static inline int epd_line_timing_matches(int line_cycles, uint32_t pclk_hz, int ckv_ticks, uint32_t rmt_hz) {
    return (uint64_t)line_cycles * rmt_hz == (uint64_t)ckv_ticks * pclk_hz;
}
