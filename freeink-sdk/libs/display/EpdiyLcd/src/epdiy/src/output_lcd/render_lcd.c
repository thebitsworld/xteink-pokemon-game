/* FreeInk local change (2026-09-30): recover partial initialization; reuse clear buffers. */
#include <stdint.h>
#include <string.h>

#include "../output_common/render_method.h"

#ifdef RENDER_METHOD_LCD

#include <esp_idf_version.h>
#include <esp_log.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
#if __has_include(<rom/cache.h>)
#include <rom/cache.h>
#elif __has_include(<esp32s3/rom/cache.h>)
#include <esp32s3/rom/cache.h>
#endif
#else
#include <rom/cache.h>
#endif

#include "../epd_internals.h"
#include <esp_cpu.h>

#include "../output_common/line_queue.h"
#include "../output_common/lut.h"
#include "../output_common/render_context.h"
#include "epd_board.h"
#include "epdiy.h"
#include "lcd_driver.h"
#include "render_lcd.h"

// declare vector optimized line mask application.
void epd_apply_line_mask_VE(uint8_t* line, const uint8_t* mask, int mask_len);

#ifdef VP_HOST
void vp_line_claimed(int l);
#endif

__attribute__((optimize("O3"))) static bool IRAM_ATTR
retrieve_line_isr(RenderContext_t* ctx, uint8_t* buf) {
    if (ctx->lines_consumed >= ctx->lines_total) {
        return false;
    }
    int thread = ctx->line_threads[ctx->lines_consumed];
    if (thread >= NUM_RENDER_THREADS) {
        ctx->error |= EPD_DRAW_EMPTY_LINE_QUEUE;
        memset(buf, 0x00, ctx->display_width / 4);
        ctx->lines_consumed += 1;
        return pdFALSE;
    }

    LineQueue_t* lq = &ctx->line_queues[thread];

    BaseType_t awoken = pdFALSE;

    if (lq_read(lq, buf) != 0) {
        if (ctx->underrun_row < 0) ctx->underrun_row = ctx->lines_consumed;
        ctx->error |= EPD_DRAW_EMPTY_LINE_QUEUE;
        memset(buf, 0x00, ctx->display_width / 4);
    }

    if (atomic_load(&ctx->lines_prepared) < ctx->lines_total) {
        int queued = 0;
        for (int i = 0; i < NUM_RENDER_THREADS; i++) {
            const LineQueue_t* q = &ctx->line_queues[i];
            queued += (q->current - q->last + q->size) % q->size;
        }
        if (queued < ctx->min_queued_lines) ctx->min_queued_lines = queued;
    }

    if (ctx->lines_consumed >= ctx->display_height) {
        memset(buf, 0x00, ctx->display_width / 4);
    }
    ctx->lines_consumed += 1;
    return awoken;
}

/// start the next frame in the current update cycle
static void IRAM_ATTR handle_lcd_frame_done(RenderContext_t* ctx) {
    epd_lcd_frame_done_cb(NULL, NULL);
    epd_lcd_line_source_cb(NULL, NULL);

    BaseType_t task_awoken = pdFALSE;
    xSemaphoreGiveFromISR(ctx->frame_done, &task_awoken);

    portYIELD_FROM_ISR();
}

#ifdef TENOR_PRESS_PROBE
#include <esp_timer.h>

// Bench builds: when the longest gap between two EOFs of the last update ended (esp_timer) and in which frame.
static int64_t s_eof_dt_max_at_us;
static int s_eof_dt_max_phase = -1;

void epd_eof_dt_max_mark(int64_t* at_us, int* phase) {
    *at_us = s_eof_dt_max_at_us;
    *phase = s_eof_dt_max_phase;
}

// Bench builds, epd_feed_profile(): each feeder's lines by cycles, and the times of the frame running (esp_timer).
static const uint32_t s_hist_from[EPD_FEED_HIST_BINS - 1] = {10240, 12288, 13312, 14336, 16384, 20480, 32768};
static uint32_t s_hist[NUM_RENDER_THREADS][EPD_FEED_HIST_BINS];
static int64_t s_feed_start_us, s_trigger_us, s_feed_end_us[NUM_RENDER_THREADS], s_scan_end_us;
static int s_slack_min_us, s_slack_min_phase, s_prefill_max_us;
static const RenderContext_t* s_profiled;

void epd_feed_profile(EpdFeedProfile* out) {
    memset(out, 0, sizeof *out);
    for (int i = 0; i < NUM_RENDER_THREADS; i++) {
        for (int b = 0; b < EPD_FEED_HIST_BINS; b++) out->hist[b] += s_hist[i][b];
        if (s_profiled != NULL) out->lines += s_profiled->feed_lines[i];
    }
    out->slack_min_us = s_slack_min_phase < 0 ? -1 : s_slack_min_us;
    out->slack_min_phase = s_slack_min_phase;
    out->prefill_max_us = s_prefill_max_us;
}
#endif

/// End of a frame of an update. A frame the LCD ended before it took every line out of the queues (an
/// early VSYNC, the EOF that refills the last bounce lost or late) leaves the feeders owing lines nobody
/// takes, spinning at the top priority on both cores, so the flag that lets them out is set here, before
/// frame_done: no task would run to set it. Those lines never reached the glass, so the update fails.
/// Lines scanned trail lines taken by the two bounces: the last EOF after VSYNC is a normal frame, counted
/// with the EOF times it leaves (a DMA held up mid-frame by a late EOF leaves the same counts).
static void IRAM_ATTR handle_update_frame_done(RenderContext_t* ctx) {
    EpdLcdFrameCounts counts;
    epd_lcd_frame_counts(&counts);
    EpdShortFrame* s = &ctx->short_frame;
#ifdef TENOR_PRESS_PROBE
    s_scan_end_us = esp_timer_get_time();
#endif
    if (counts.eof_dt_max_us > s->eof_dt_max_us) {
        s->eof_dt_max_us = counts.eof_dt_max_us;
#ifdef TENOR_PRESS_PROBE
        s_eof_dt_max_at_us = counts.eof_dt_max_at_us;
        s_eof_dt_max_phase = ctx->current_frame;
#endif
    }
    if (counts.since_eof_us > s->vsync_gap_us) s->vsync_gap_us = counts.since_eof_us;
    if (ctx->lines_consumed < ctx->lines_total) {
        ctx->error |= EPD_DRAW_EMPTY_LINE_QUEUE;
        s->phase = ctx->current_frame;
        s->lines_prepared = atomic_load(&ctx->lines_prepared);
        s->lines_consumed = ctx->lines_consumed;
        s->batches = counts.batches;
        s->lines_scanned = counts.lines_scanned;
        s->eofs = counts.eof_count;
    } else if (counts.lines_scanned < ctx->lines_total) {
        s->late_eofs++;
    }
    handle_lcd_frame_done(ctx);
}

void lcd_do_update(RenderContext_t* ctx) {
#ifdef TENOR_PRESS_PROBE
    s_eof_dt_max_at_us = 0;
    s_eof_dt_max_phase = -1;
    memset(s_hist, 0, sizeof s_hist);
    s_slack_min_us = INT32_MAX;
    s_slack_min_phase = -1;
    s_prefill_max_us = 0;
    s_profiled = ctx;
#endif
    epd_scan_lock();  // xteink-pokemon: no flash write while the ISR reads the PSRAM line queues
    epd_set_mode(1);

    for (uint8_t k = 0; k < ctx->cycle_frames; k++) {
        epd_lcd_frame_done_cb((frame_done_func_t)handle_update_frame_done, ctx);
        prepare_context_for_next_frame(ctx);
#ifdef TENOR_PRESS_PROBE
        s_feed_start_us = esp_timer_get_time();
#endif

        // start both feeder tasks
        xTaskNotifyGive(ctx->feed_tasks[!xPortGetCoreID()]);
        xTaskNotifyGive(ctx->feed_tasks[xPortGetCoreID()]);

        // transmission is started in renderer threads, now wait util it's done
        xSemaphoreTake(ctx->frame_done, portMAX_DELAY);

        for (int i = 0; i < NUM_RENDER_THREADS; i++) {
            xSemaphoreTake(ctx->feed_done_smphr[i], portMAX_DELAY);
        }
        // The update has failed: the next phase would take the error path, where both feeders start a
        // frame and the second resets the DMA under the first.
        if (ctx->error) break;
#ifdef TENOR_PRESS_PROBE
        const int64_t fed = s_feed_end_us[0] > s_feed_end_us[1] ? s_feed_end_us[0] : s_feed_end_us[1];
        const int slack = (int)(s_scan_end_us - fed), prefill = (int)(s_trigger_us - s_feed_start_us);
        if (slack < s_slack_min_us) {
            s_slack_min_us = slack;
            s_slack_min_phase = ctx->current_frame;
        }
        if (prefill > s_prefill_max_us) s_prefill_max_us = prefill;
#endif

        ctx->current_frame++;

        // make the watchdog happy.
        vTaskDelay(0);
    }

    epd_lcd_line_source_cb(NULL, NULL);
    epd_lcd_frame_done_cb(NULL, NULL);

    epd_set_mode(0);
    epd_scan_unlock();
}

__attribute__((optimize("O3"))) static bool IRAM_ATTR
push_pixels_isr(RenderContext_t* ctx, uint8_t* buf) {
    // Output no-op outside of drawn area
    if (ctx->lines_consumed < ctx->area.y) {
        memset(buf, 0, ctx->display_width / 4);
    } else if (ctx->lines_consumed >= ctx->area.y + ctx->area.height) {
        memset(buf, 0, ctx->display_width / 4);
    } else {
        memcpy(buf, ctx->static_line_buffer, ctx->display_width / 4);
    }
    ctx->lines_consumed += 1;
    return pdFALSE;
}

/**
 * Populate the line mask for use in epd_push_pixels.
 */
static void push_pixels_populate_line(RenderContext_t* ctx, int color) {
    // Select fill pattern by draw color
    int fill_byte = 0;
    switch (color) {
        case 0:
            fill_byte = DARK_BYTE;
            break;
        case 1:
            fill_byte = CLEAR_BYTE;
            break;
        default:
            fill_byte = 0x00;
    }

    // Same two-bit enable mask as epd_populate_line_mask, without a scratch allocation.
    memset(ctx->line_mask, 0, ctx->display_width / 4);
    for (int x = 0; x < ctx->display_width; x++) {
        if (x >= ctx->area.x && x < ctx->area.x + ctx->area.width) {
            ctx->line_mask[x / 4] |= epd_line_mask_bits(x);
        }
    }
    memset(ctx->static_line_buffer, fill_byte, ctx->display_width / 4);
    epd_apply_line_mask(ctx->static_line_buffer, ctx->line_mask, ctx->display_width / 4);

}

void epd_push_pixels_lcd(RenderContext_t* ctx, short time, int color) {
    ctx->current_frame = 0;
    ctx->lines_total = ctx->display_height;
    ctx->lines_consumed = 0;
    // Synchronous clear runs with both feed tasks idle. Borrow their existing
    // buffer until frame_done; only the renderer owns/frees it.
    ctx->static_line_buffer = ctx->feed_line_buffers[0];

    push_pixels_populate_line(ctx, color);
    epd_lcd_frame_done_cb((frame_done_func_t)handle_lcd_frame_done, ctx);
    epd_lcd_line_source_cb((line_cb_func_t)&push_pixels_isr, ctx);

    epd_scan_lock();  // xteink-pokemon: see lcd_do_update
    epd_set_mode(1);
    epd_lcd_start_frame();
    xSemaphoreTake(ctx->frame_done, portMAX_DELAY);
    epd_set_mode(0);
    epd_scan_unlock();

    ctx->static_line_buffer = NULL;
}

#define int_min(a, b) (((a) < (b)) ? (a) : (b))

// 每帧开扫之前先算好多少行。这段预填是帧与帧之间的空档：行队列只要跑在 DMA 前面
// 就行，一行 16us 才消费一条，喂线程几微秒就算完一条，所以预填不需要很多；太少了
// 会在 ISR 延迟抖动时欠载（EPD_DRAW_EMPTY_LINE_QUEUE）。
static int s_prefill_lines = 127;

void epd_lcd_set_prefill_lines(int lines) {
    if (lines < 4) lines = 4;
    s_prefill_lines = lines;
}

int epd_lcd_prefill_lines(void) {
    return s_prefill_lines;
}
__attribute__((optimize("O3"))) void IRAM_ATTR
lcd_calculate_frame(RenderContext_t* ctx, int thread_id) {
    assert(ctx->lut_lookup_func != NULL);
    uint8_t* input_line = ctx->feed_line_buffers[thread_id];

    LineQueue_t* lq = &ctx->line_queues[thread_id];
    int l = 0;

    // if there is an error, start the frame but don't feed data.
    if (ctx->error) {
        // The LCD has read lines of this phase (zeroed in prepare_context_for_next_frame): the other feeder
        // started its frame alone, at a prefill up to one queue's room, and the error is that frame's, out or
        // done. A second start would reset the DMA under it, or scan after frame_done.
        if (ctx->lines_consumed > 0) return;
        memset(ctx->line_threads, 0, ctx->lines_total);
        epd_lcd_line_source_cb((line_cb_func_t)&retrieve_line_isr, ctx);
        epd_lcd_start_frame();
        ESP_LOGW("epd_lcd", "draw frame draw initiated, but an error flag is set: %X", ctx->error);
        return;
    }

    // line must be able to hold 2-pixel-per-byte or 1-pixel-per-byte data
    memset(input_line, 0x00, ctx->display_width);

    EpdRect area = ctx->area;
    int min_y, max_y, bytes_per_line, _ppB;
    const uint8_t* ptr_start;
    get_buffer_params(ctx, &bytes_per_line, &ptr_start, &min_y, &max_y, &_ppB);

    assert(area.width == ctx->display_width && area.x == 0 && !ctx->error);

    // index of the line that triggers the frame output when processed
    int trigger_line = int_min(s_prefill_lines, max_y - min_y);

    while (l = atomic_fetch_add(&ctx->lines_prepared, 1), l < ctx->lines_total) {
        ctx->line_threads[l] = thread_id;
#ifdef VP_HOST
        vp_line_claimed(l);  // host build only (test/host/virtual_panel.c): the owner above is written
#endif

        // queue is sufficiently filled to fill both bounce buffers, frame
        // can begin
        if (l - min_y == trigger_line) {
#ifdef TENOR_PRESS_PROBE
            s_trigger_us = esp_timer_get_time();
#endif
            epd_lcd_line_source_cb((line_cb_func_t)&retrieve_line_isr, ctx);
            epd_lcd_start_frame();
        }

        // xteink-pokemon: a staggered update (epd_set_stagger) looks a row band's line up in that band's LUT, and
        // sends a band that is held in this frame as an undriven line.
        const uint8_t* lut = ctx->conversion_lut;
        bool held_band = false;
        if (ctx->stagger_bands > 0 && !ctx->stagger_columns) {
            int b = 0;
            while (b + 1 < ctx->stagger_bands && l >= ctx->stagger_edge[b + 1]) b++;
            held_band = !ctx->stagger_live[b];
            lut = ctx->stagger_luts + (size_t)b * 1024;
        }

        if (l < min_y || l >= max_y || held_band
            || (ctx->drawn_lines != NULL && !ctx->drawn_lines[l - area.y])) {
            uint8_t* buf = NULL;
            while (buf == NULL) {
                // break in case of errors
                if (ctx->error & EPD_DRAW_EMPTY_LINE_QUEUE) {
                    lq_reset(lq);
                    return;
                };

                buf = lq_current(lq);
            }
            memset(buf, 0x00, lq->element_size);
            lq_commit(lq);
            continue;
        }

        uint32_t* lp = (uint32_t*)input_line;
        const uint8_t* ptr = ptr_start + bytes_per_line * (l - min_y);

#if defined(CONFIG_IDF_TARGET_ESP32S31)
        Cache_Start_L1_DCache_Preload((uint32_t)ptr, ctx->display_width, 0);
#else
        Cache_Start_DCache_Preload((uint32_t)ptr, ctx->display_width, 0);
#endif

        lp = (uint32_t*)ptr;

        uint8_t* buf = NULL;
        while (buf == NULL) {
            // break in case of errors
                if (ctx->error & EPD_DRAW_EMPTY_LINE_QUEUE) {
                    lq_reset(lq);
                    return;
                };

            buf = lq_current(lq);
        }

        const uint32_t started = esp_cpu_get_cycle_count();
        if (ctx->stagger_bands > 0 && ctx->stagger_columns) {
            // xteink-pokemon: column bands, each through its own LUT; edges are multiples of 16 px, so every piece
            // starts 16-byte aligned in the difference line (1 px a byte) and on a whole byte of output (4 px a byte).
            // Diagonal bands (stagger_shear) move their edges by this row's shift, also a multiple of 16.
            const int w = ctx->display_width;
            const int shift = ctx->stagger_shear > 0
                                  ? epd_stagger_shift(ctx->stagger_shear, ctx->stagger_flip_rows, l, ctx->display_height)
                                  : 0;
            for (int b = 0; b < ctx->stagger_bands; b++) {
                int v0 = ctx->stagger_edge[b] - shift, v1 = ctx->stagger_edge[b + 1] - shift;
                if (v0 < 0) v0 = 0;
                if (v1 > w) v1 = w;
                if (v0 >= v1) continue;
                const int x0 = ctx->stagger_flip_cols ? w - v1 : v0, x1 = ctx->stagger_flip_cols ? w - v0 : v1;
                if (ctx->stagger_live[b]) {
                    ctx->lut_lookup_func(lp + x0 / 4, buf + x0 / 4, ctx->stagger_luts + (size_t)b * 1024, x1 - x0);
                } else {
                    memset(buf + x0 / 4, 0x00, (size_t)(x1 - x0) / 4);
                }
            }
        } else {
            ctx->lut_lookup_func(lp, buf, lut, ctx->display_width);
        }

        // apply the line mask
        epd_apply_line_mask_VE(buf, ctx->line_mask, ctx->display_width / 4);
        const uint32_t spent = esp_cpu_get_cycle_count() - started;
        if (spent > ctx->feed_cycles_max[thread_id]) ctx->feed_cycles_max[thread_id] = spent;
        ctx->feed_cycles_sum[thread_id] += spent;
        ctx->feed_lines[thread_id] += 1;
#ifdef TENOR_PRESS_PROBE
        int bin = 0;
        while (bin < EPD_FEED_HIST_BINS - 1 && spent >= s_hist_from[bin]) bin++;
        s_hist[thread_id][bin] += 1;
#endif

        lq_commit(lq);
    }
#ifdef TENOR_PRESS_PROBE
    s_feed_end_us[thread_id] = esp_timer_get_time();
#endif
}

#endif
