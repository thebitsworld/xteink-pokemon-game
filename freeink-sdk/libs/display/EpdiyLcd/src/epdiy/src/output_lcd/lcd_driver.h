#pragma once

#include "epd_lcd.h"

#include <stdbool.h>
#include <stdint.h>

typedef bool (*line_cb_func_t)(void*, uint8_t*);
typedef void (*frame_done_func_t)(void*);

void epd_lcd_frame_done_cb(frame_done_func_t, void* payload);
void epd_lcd_line_source_cb(line_cb_func_t, void* payload);
void epd_lcd_start_frame();

/// The running frame's counters, for the frame-done callback: VSYNC batches before the last, lines the
/// LCD took (8 a bounce-buffer EOF), EOF interrupts handled, the longest time between two of them and
/// the time since the last one.
typedef struct {
    int batches;
    int lines_scanned;
    int eof_count;
    int eof_dt_max_us;
    int since_eof_us;
#ifdef TENOR_PRESS_PROBE
    int64_t eof_dt_max_at_us;  // esp_timer when the longest gap ended (bench builds)
#endif
} EpdLcdFrameCounts;
void epd_lcd_frame_counts(EpdLcdFrameCounts* out);
