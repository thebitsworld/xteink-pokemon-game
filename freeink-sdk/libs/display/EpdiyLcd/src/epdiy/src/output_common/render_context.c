#include "render_context.h"

#include <string.h>
#include "esp_log.h"

#include "../epdiy.h"
#include "lut.h"
#include "render_method.h"

/// For waveforms without per-phase timing, the default hold time for each line is 12us
const static int DEFAULT_FRAME_TIME = 120;

static inline int min(int x, int y) {
    return x < y ? x : y;
}

void get_buffer_params(
    RenderContext_t* ctx,
    int* bytes_per_line,
    const uint8_t** start_ptr,
    int* min_y,
    int* max_y,
    int* pixels_per_byte
) {
    EpdRect area = ctx->area;

    enum EpdDrawMode mode = ctx->mode;
    const EpdRect crop_to = ctx->crop_to;
    const bool horizontally_cropped = !(crop_to.x == 0 && crop_to.width == area.width);
    const bool vertically_cropped = !(crop_to.y == 0 && crop_to.height == area.height);

    // number of pixels per byte of input data
    int width_divider = 0;

    if (mode & MODE_PACKING_1PPB_DIFFERENCE) {
        *bytes_per_line = area.width;
        width_divider = 1;
    } else if (mode & MODE_PACKING_2PPB) {
        *bytes_per_line = area.width / 2 + area.width % 2;
        width_divider = 2;
    } else if (mode & MODE_PACKING_8PPB) {
        *bytes_per_line = (area.width / 8 + (area.width % 8 > 0));
        width_divider = 8;
    } else {
        ctx->error |= EPD_DRAW_INVALID_PACKING_MODE;
    }

    int crop_x = (horizontally_cropped ? crop_to.x : 0);
    int crop_y = (vertically_cropped ? crop_to.y : 0);
    int crop_h = (vertically_cropped ? crop_to.height : 0);

    const uint8_t* ptr_start = ctx->data_ptr;

    // Adjust for negative starting coordinates with optional crop
    if (area.x - crop_x < 0) {
        ptr_start += -(area.x - crop_x) / width_divider;
    }

    if (area.y - crop_y < 0) {
        ptr_start += -(area.y - crop_y) * *bytes_per_line;
    }

    // calculate start and end row with crop
    *min_y = area.y + crop_y;
    *max_y = min(*min_y + (vertically_cropped ? crop_h : area.height), area.height);
    *start_ptr = ptr_start;
    *pixels_per_byte = width_divider;
}

void IRAM_ATTR prepare_context_for_next_frame(RenderContext_t* ctx) {
    int frame_time = DEFAULT_FRAME_TIME;
    if (ctx->phase_times != NULL) {
        frame_time = ctx->phase_times[ctx->current_frame];
    }

    if (ctx->mode & MODE_EPDIY_MONOCHROME) {
        frame_time = MONOCHROME_FRAME_TIME;
    }
    ctx->frame_time = frame_time;

    const EpdWaveformPhases* phases
        = ctx->waveform->mode_data[ctx->waveform_index]->range_data[ctx->waveform_range];

    assert(ctx->lut_build_func != NULL);
    if (ctx->stagger_bands > 0) {
        // xteink-pokemon: each band at its own phase (epd_set_stagger); a band before or past its run is held. The
        // shared LUT is not used, and current_frame may run past the table here.
        for (int b = 0; b < ctx->stagger_bands; b++) {
            const int phase = ctx->current_frame - ctx->stagger_offset[b];
            ctx->stagger_live[b] = phase >= 0 && phase < phases->phases;
            if (ctx->stagger_live[b]) {
                ctx->lut_build_func(ctx->stagger_luts + (size_t)b * 1024, phases, phase);
            }
        }
    } else {
        ctx->lut_build_func(ctx->conversion_lut, phases, ctx->current_frame);
    }

    ctx->lines_prepared = 0;
    ctx->lines_consumed = 0;
    // A frame the LCD ended before it read every line leaves those lines queued, and the next frame
    // would start behind them: with the prefill near the queues' room its trigger line is never
    // claimed. Here the LCD is stopped and both feeders are idle.
    for (int i = 0; i < NUM_RENDER_THREADS; i++) lq_reset(&ctx->line_queues[i]);
    if (ctx->line_threads != NULL) {
        for (int i = 0; i < ctx->lines_total; i++) {
            ctx->line_threads[i] = i % NUM_RENDER_THREADS;
        }
    }
}

void epd_populate_line_mask(uint8_t* line_mask, const uint8_t* dirty_columns, int mask_len) {
    if (dirty_columns == NULL) {
        memset(line_mask, 0xFF, mask_len);
    } else {
        int pixels = mask_len * 4;
        for (int c = 0; c < pixels / 2; c += 2) {
            uint8_t mask = 0;
#if defined(CONFIG_IDF_TARGET_ESP32S31)
            // Match the S31 lookup output: p0 is bits 7:6, p3 is bits 1:0 (vendor render_context.c).
            mask |= (dirty_columns[c] & 0x0F) != 0 ? 0xC0 : 0x00;
            mask |= (dirty_columns[c] & 0xF0) != 0 ? 0x30 : 0x00;
            mask |= (dirty_columns[c + 1] & 0x0F) != 0 ? 0x0C : 0x00;
            mask |= (dirty_columns[c + 1] & 0xF0) != 0 ? 0x03 : 0x00;
#else
            mask |= (dirty_columns[c + 1] & 0xF0) != 0 ? 0xC0 : 0x00;
            mask |= (dirty_columns[c + 1] & 0x0F) != 0 ? 0x30 : 0x00;
            mask |= (dirty_columns[c] & 0xF0) != 0 ? 0x0C : 0x00;
            mask |= (dirty_columns[c] & 0x0F) != 0 ? 0x03 : 0x00;
#endif
            line_mask[c / 2] = mask;
        }
    }
}