// Fake LCD driver, FreeRTOS on pthreads and the virtual glass. See virtual_panel.h.
#include "virtual_panel.h"

#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <driver/gpio.h>
#include <freertos/FreeRTOS.h>

#include "epd_lcd.h"
#include "output_common/render_context.h"
#include "output_lcd/lcd_driver.h"

// --- FreeRTOS ------------------------------------------------------------------

// Priorities as on the chip: each feeder (epd_prep) runs at configMAX_PRIORITIES - 1 pinned to its own core
// (render.c), the draw task at 1. While both feeders run, no other task gets a CPU; here a task that is not a
// feeder leaves a semaphore wait only once a feeder is back asleep. Without it the host ran the draw task
// while both feeders spun, which the chip never does.
static _Thread_local bool is_feeder;
static atomic_int feeders_running;
// vp_late_feeder: core 1's feeder wakes that pass before the late one, the update frames done (dma_frame) it
// waits for, and the late wakes taken.
static atomic_int late_after = -1, late_until, late_fired, frames_done;

static void wait_for_cpu(void) {
    while (!is_feeder && atomic_load(&feeders_running) >= NUM_RENDER_THREADS) sched_yield();
}

typedef struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    unsigned count;
} sem_t_;

static sem_t_* sem_new(void) {
    sem_t_* s = calloc(1, sizeof(*s));
    pthread_mutex_init(&s->m, NULL);
    pthread_cond_init(&s->c, NULL);
    return s;
}

SemaphoreHandle_t xSemaphoreCreateBinary(void) { return sem_new(); }

BaseType_t xSemaphoreTake(SemaphoreHandle_t h, TickType_t wait) {
    sem_t_* s = h;
    pthread_mutex_lock(&s->m);
    while (s->count == 0 && wait != 0) pthread_cond_wait(&s->c, &s->m);
    const BaseType_t got = s->count > 0;
    if (got) s->count--;
    pthread_mutex_unlock(&s->m);
    if (got) wait_for_cpu();
    return got;
}

// A feeder gives only its feed_done, as the last thing before it sleeps.
BaseType_t xSemaphoreGive(SemaphoreHandle_t h) {
    sem_t_* s = h;
    if (is_feeder) atomic_fetch_sub(&feeders_running, 1);
    pthread_mutex_lock(&s->m);
    s->count = 1;  // binary
    pthread_cond_signal(&s->c);
    pthread_mutex_unlock(&s->m);
    return pdTRUE;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t h, BaseType_t* woken) {
    if (woken) *woken = pdFALSE;
    return xSemaphoreGive(h);
}

void vSemaphoreDelete(SemaphoreHandle_t h) {
    sem_t_* s = h;
    pthread_cond_destroy(&s->c);
    pthread_mutex_destroy(&s->m);
    free(s);
}

typedef struct {
    pthread_t th;
    TaskFunction_t fn;
    void* arg;
    int core;
    bool feeder;  // epd_prep, not epd_diff (also on core 1)
    sem_t_ notify;  // count is the notification value
    atomic_bool dead;
} task_t_;

static _Thread_local task_t_* cur_task;

static void* task_main(void* p) {
    cur_task = p;
    is_feeder = true;  // the core creates no other task
    cur_task->fn(cur_task->arg);
    return NULL;
}

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg,
                                   UBaseType_t prio, TaskHandle_t* out, BaseType_t core) {
    (void)stack, (void)prio;
    task_t_* t = calloc(1, sizeof(*t));
    t->fn = fn;
    t->arg = arg;
    t->core = core;
    t->feeder = strcmp(name, "epd_prep") == 0;
    pthread_mutex_init(&t->notify.m, NULL);
    pthread_cond_init(&t->notify.c, NULL);
    if (pthread_create(&t->th, NULL, task_main, t) != 0) return 0;
    *out = t;
    return pdPASS;
}

// Only ever called on an idle feeder (renderer deinit), parked in ulTaskNotifyTake.
void vTaskDelete(TaskHandle_t h) {
    task_t_* t = h;
    pthread_mutex_lock(&t->notify.m);
    atomic_store(&t->dead, true);
    pthread_cond_signal(&t->notify.c);
    pthread_mutex_unlock(&t->notify.m);
    pthread_join(t->th, NULL);
    free(t);
}

BaseType_t xTaskNotifyGive(TaskHandle_t h) {
    task_t_* t = h;
    pthread_mutex_lock(&t->notify.m);
    t->notify.count++;
    pthread_cond_signal(&t->notify.c);
    pthread_mutex_unlock(&t->notify.m);
    return pdPASS;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait) {
    (void)wait;
    task_t_* t = cur_task;
    pthread_mutex_lock(&t->notify.m);
    while (t->notify.count == 0 && !atomic_load(&t->dead)) pthread_cond_wait(&t->notify.c, &t->notify.m);
    if (atomic_load(&t->dead)) {
        pthread_mutex_unlock(&t->notify.m);
        pthread_exit(NULL);
    }
    const uint32_t v = t->notify.count;
    t->notify.count = clear ? 0 : v - 1;
    pthread_mutex_unlock(&t->notify.m);
    // vp_late_feeder: this feeder wakes once its phase's frame is done, which the other feeder started alone.
    if (t->feeder && t->core == 1 && atomic_fetch_sub(&late_after, 1) == 0) {
        // The count is fixed when armed: a frame done before this wake still counts. 5 s cap: a prefill of 128 or
        // more leaves the other feeder on a full queue with no frame (the hang probe reports it first).
        const struct timespec ts = {0, 20000};
        for (int i = 0; i < 250000 && atomic_load(&frames_done) < atomic_load(&late_until); i++) nanosleep(&ts, NULL);
        atomic_fetch_add(&late_fired, 1);
    }
    atomic_fetch_add(&feeders_running, 1);
    return v;
}

void vTaskDelay(TickType_t ticks) {
    (void)ticks;
    sched_yield();
}

BaseType_t xPortGetCoreID(void) { return cur_task ? cur_task->core : 0; }

// --- virtual glass -------------------------------------------------------------

#define LINE_BYTES (VP_W / 4)
#define MAX_FRAMES 96  // xteink-pokemon: A3 (34) + the longest wipe (60 phases of offsets)
// Rail model: pushes needed to saturate a pixel. The trimmed tables' shortest
// black saturation run is 9 (17 - sat_cut 5, shortest source run 14); a knob,
// not a measurement of this glass.
#define RAIL 9

static struct {
    int xoe_pin, mode_pin;
    bool xoe, mode;
    const EpdWaveformPhases* expect;
    int8_t level[VP_H][VP_W];
    int8_t rail[VP_H][VP_W];
    int16_t net[VP_H][VP_W];  // black pushes minus white pushes since vp_net_reset
    bool driven[VP_H][VP_W];
    int8_t first[VP_H][VP_W];  // xteink-pokemon: frame of the last update a pixel was first driven in, -1 none
    bool shifted;              // xteink-pokemon: vp_expect_shifted
    bool uniform;             // this update is a uniform push (epd_clear): decoded on the rail model
    uint8_t frames[MAX_FRAMES][VP_H][LINE_BYTES];
    int nframes, last_frames, updates, faults;
    uint8_t perm[256];  // bus byte -> byte as the panel's D0..D7 see it
} g;

void vp_reset(int xoe_pin, int mode_pin) {
    g.xoe_pin = xoe_pin;
    g.mode_pin = mode_pin;
    g.xoe = g.mode = false;
    g.expect = NULL;
    memset(g.level, VP_UNKNOWN, sizeof(g.level));
    memset(g.rail, RAIL / 2, sizeof(g.rail));
    memset(g.driven, 0, sizeof(g.driven));
    memset(g.first, -1, sizeof(g.first));
    memset(g.net, 0, sizeof(g.net));
    g.nframes = g.last_frames = g.updates = g.faults = 0;
}

void vp_net_reset(void) { memset(g.net, 0, sizeof(g.net)); }

int vp_net(int x, int y) { return g.net[y][x]; }

void vp_expect(const EpdWaveformPhases* phases) { g.expect = phases; }

void vp_expect_shifted(bool on) { g.shifted = on; }

int vp_first_frame(int x, int y) { return g.first[y][x]; }

int vp_level(int x, int y) { return g.level[y][x]; }

int vp_level_portrait(int xL, int yL) { return g.level[VP_H - 1 - xL][yL]; }

bool vp_driven(int x, int y) { return g.driven[y][x]; }

int vp_last_frames(void) { return g.last_frames; }

int vp_updates(void) { return g.updates; }

int vp_faults(void) { return g.faults; }

// Vendor S31 packing (Metalio-E-INK4-Plus lut.c, lookup_pixels_in_VE_LUT): the
// first pixel of a 4-pixel group sits in bits 7:6, the last in bits 1:0.
static inline int action_at(const uint8_t* line, int x) { return (line[x / 4] >> (6 - 2 * (x % 4))) & 3; }

typedef struct {
    uint64_t hi, lo;
} key_t_;

static inline void key_push(key_t_* k, int a) {
    k->hi = (k->hi << 2) | (k->lo >> 62);
    k->lo = (k->lo << 2) | (uint64_t)a;
}

// The waveform row for (to, from) as the last n phases, or valid = false when the
// row drives in a phase the update did not send (leading holds may be skipped).
static key_t_ row_key(int to, int from, int n, bool* valid) {
    key_t_ k = {0, 0};
    const int p = g.expect->phases;
    *valid = n <= p;
    for (int f = 0; f < p && *valid; f++) {
        const int a = (g.expect->luts[(f * 16 + to) * 4 + from / 4] >> (6 - 2 * (from % 4))) & 3;
        if (f < p - n) *valid = a == 0;
        else key_push(&k, a);
    }
    return k;
}

// xteink-pokemon: a key without its trailing holds (vp_expect_shifted).
static key_t_ key_trim(key_t_ k) {
    while ((k.hi || k.lo) && (k.lo & 3) == 0) {
        k.lo = (k.lo >> 2) | (k.hi << 62);
        k.hi >>= 2;
    }
    return k;
}

static void update_end(void) {
    const int n = g.nframes;
    g.last_frames = n;
    g.updates++;
    g.nframes = 0;
    if (n == 0) return;

    key_t_ rows[16][16];
    bool ok[16][16];
    if (g.expect) {
        for (int to = 0; to < 16; to++)
            for (int from = 0; from < 16; from++) {
                if (g.shifted) {
                    // A staggered update: the row may start late and end before the update does.
                    rows[to][from] = key_trim(row_key(to, from, g.expect->phases, &ok[to][from]));
                    ok[to][from] = ok[to][from] && n >= g.expect->phases;
                } else {
                    rows[to][from] = row_key(to, from, n, &ok[to][from]);
                }
            }
    }
    for (int y = 0; y < VP_H; y++) {
        for (int x = 0; x < VP_W; x++) {
            key_t_ k = {0, 0};
            int r = g.rail[y][x], net = 0;
            g.first[y][x] = -1;
            for (int f = 0; f < n; f++) {
                const int a = action_at(g.frames[f][y], x);
                key_push(&k, a);
                if (a != 0 && g.first[y][x] < 0) g.first[y][x] = (int8_t)f;
                if (a == 1 && r > 0) r--;
                if (a == 2 && r < RAIL) r++;
                net += a == 1 ? 1 : a == 2 ? -1 : 0;
            }
            g.rail[y][x] = (int8_t)r;
            g.net[y][x] = (int16_t)(g.net[y][x] + net);
            g.driven[y][x] = k.hi || k.lo;
            if (!g.driven[y][x]) continue;
            if (g.shifted) k = key_trim(k);
            int found = VP_UNKNOWN;
            if (!g.expect || g.uniform) {
                found = r == 0 ? 0 : r == RAIL ? 15 : VP_UNKNOWN;
            } else if (g.level[y][x] != VP_UNKNOWN) {
                const int from = g.level[y][x];
                int hits = 0;
                for (int to = 0; to < 16; to++) {
                    if (ok[to][from] && rows[to][from].hi == k.hi && rows[to][from].lo == k.lo) {
                        found = to;
                        hits++;
                    }
                }
                if (hits != 1) found = VP_UNKNOWN;
            }
            g.level[y][x] = (int8_t)found;
        }
    }
}

void gpio_set_direction(gpio_num_t pin, int mode) { (void)pin, (void)mode; }

void gpio_set_level(gpio_num_t pin, int level) {
    if (pin == g.xoe_pin) g.xoe = level != 0;
    if (pin != g.mode_pin) return;
    const bool up = level != 0;
    if (up && !g.mode) g.nframes = 0, g.uniform = false;  // MODE rising: a new update starts
    if (!up && g.mode) update_end();
    g.mode = up;
}

// --- fake LCD driver -------------------------------------------------------------

// Lines of a bounce buffer (lcd_driver.c BOUNCE_BUF_LINES), and the virtual time one takes on the glass.
#define BB_LINES 8
#define BB_US 128

static struct {
    LcdEpdConfig_t cfg;
    int lines;  // display height rounded up to the bounce-buffer multiple, as the real driver
    line_cb_func_t line_cb;
    void* line_payload;
    frame_done_func_t done_cb;
    void* done_payload;
    atomic_int scanned;  // lines of the running frame scanned so far, 8 a handled EOF
    int eof_dt_max_us, since_eof_us;  // at VSYNC of the running frame
    int eof_dt_max_at_us;             // virtual time in the frame when that gap ended
} lcd;

esp_err_t epd_lcd_init(const LcdEpdConfig_t* config, int display_width, int display_height) {
    lcd.cfg = *config;
    lcd.lines = (display_height + 7) / 8 * 8;
    if (display_width != VP_W || display_height != VP_H || config->bus_width != 8) g.faults++;
    // Bus bit i leaves on GPIO data[i]; the panel's Dk is GPIO 8 + k (vendor config.h).
    for (int b = 0; b < 256; b++) {
        uint8_t v = 0;
        for (int i = 0; i < 8; i++) {
            const int k = config->bus.data[i] - 8;
            if (k < 0 || k > 7) continue;
            if (b & (1 << i)) v |= (uint8_t)(1 << k);
        }
        g.perm[b] = v;
    }
    for (int i = 0; i < 8; i++) {
        if (config->bus.data[i] < 8 || config->bus.data[i] > 15) g.faults++;
    }
    return ESP_OK;
}

void epd_lcd_deinit(void) {}
void epd_lcd_set_pixel_clock_MHz(int frequency) { (void)frequency; }
void epd_lcd_set_line_timing(const LcdLineTiming_t* timing) { (void)timing; }

// xteink-pokemon: lcd_driver.c's scan lock (render_lcd.c holds it over a scan), recursive as there.
static pthread_mutex_t scan_lock;
static pthread_once_t scan_lock_once = PTHREAD_ONCE_INIT;

static void scan_lock_init(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&scan_lock, &attr);
    pthread_mutexattr_destroy(&attr);
}

void epd_scan_lock(void) {
    pthread_once(&scan_lock_once, scan_lock_init);
    pthread_mutex_lock(&scan_lock);
}

void epd_scan_unlock(void) { pthread_mutex_unlock(&scan_lock); }

void epd_lcd_line_source_cb(line_cb_func_t cb, void* payload) {
    lcd.line_cb = cb;
    lcd.line_payload = payload;
}

// Lines whose owner (ctx->line_threads) a feeder has written this frame (vp_line_claimed, render_lcd.c under VP_HOST). The
// feeder takes a line with atomic_fetch_add and writes its owner after it; a host thread can be descheduled between
// the two for milliseconds, and the fake read the guess (n % 2) in that window: the queue it waited on held the other
// feeder's line, the ISR read the owner's empty queue, an underrun that only a loaded host made. Cleared at frame
// done, while both feeders are idle (prepare_context_for_next_frame).
static atomic_bool claimed[1024];

void vp_line_claimed(int l) {
    if (l >= 0 && l < (int)(sizeof claimed / sizeof claimed[0])) atomic_store(&claimed[l], true);
}

static void claims_clear(void) {
    for (size_t i = 0; i < sizeof claimed / sizeof claimed[0]; i++) atomic_store(&claimed[i], false);
}

static atomic_bool frame_out;
static RenderContext_t* seen_ctx;
static atomic_int frames_started, double_starts, error_starts, short_after = -1, short_eofs, short_late, stall_after = -1,
    stall_at, realtime_us, feed_delay_us, under_after = -1, under_at, under_row = -1;

void epd_lcd_frame_done_cb(frame_done_func_t cb, void* payload) {
    lcd.done_cb = cb;
    lcd.done_payload = payload;
    if (payload != NULL) seen_ctx = payload;
}

// As the driver: 8 lines a handled EOF; the fake has no VSYNC batches.
void epd_lcd_frame_counts(EpdLcdFrameCounts* out) {
    out->lines_scanned = atomic_load(&lcd.scanned);
    out->eof_count = out->lines_scanned / BB_LINES;
    out->batches = 0;
    out->eof_dt_max_us = lcd.eof_dt_max_us;
    out->since_eof_us = lcd.since_eof_us;
#ifdef TENOR_PRESS_PROBE
    out->eof_dt_max_at_us = lcd.eof_dt_max_at_us;
#endif
}

void vp_realtime(int bounce_us) { atomic_store(&realtime_us, bounce_us); }

void vp_feed_delay(int us) { atomic_store(&feed_delay_us, us); }

void vp_feed_line(void) {
    const int us = atomic_load(&feed_delay_us);
    if (us <= 0) return;
    const struct timespec ts = {0, us * 1000L};
    nanosleep(&ts, NULL);
}

// ESP_LOGE of the code under test (stubs/esp_log.h with VP_LOG_ERRORS), one line each, until vp_errors_clear().
static char errors[4096];

int vp_loge(const char* tag, const char* format, ...) {
    const size_t used = strlen(errors);
    int n = snprintf(errors + used, sizeof errors - used, "%s: ", tag);
    if (n < 0 || used + n >= sizeof errors) return 0;
    va_list ap;
    va_start(ap, format);
    vsnprintf(errors + used + n, sizeof errors - used - n, format, ap);
    va_end(ap);
    const size_t end = strlen(errors);
    if (end + 1 < sizeof errors) errors[end] = '\n', errors[end + 1] = '\0';
    return 0;
}

const char* vp_errors(void) { return errors; }

void vp_errors_clear(void) { errors[0] = '\0'; }

void vp_short_frame(int skip, int eofs, int late) {
    atomic_store(&short_eofs, eofs);
    atomic_store(&short_late, late);
    atomic_store(&short_after, skip);
}

void vp_scan_underrun(int skip, int row) {
    atomic_store(&under_at, row);
    atomic_store(&under_after, skip);
}

void vp_late_feeder(int skip) {
    atomic_store(&late_until, atomic_load(&frames_done) + skip + 1);
    atomic_store(&late_after, skip);
}

int vp_late_fired(void) { return atomic_load(&late_fired); }

int vp_error_starts(void) { return atomic_load(&error_starts); }

void vp_dma_stall(int skip, int at) {
    atomic_store(&stall_at, at);
    atomic_store(&stall_after, skip);
}

int vp_frames_started(void) { return atomic_load(&frames_started); }

int vp_double_starts(void) { return atomic_load(&double_starts); }

void vp_feed_state(vp_feed_state_t* st) {
    memset(st, 0, sizeof(*st));
    RenderContext_t* ctx = seen_ctx;
    if (ctx == NULL) return;
    st->lines_prepared = atomic_load(&ctx->lines_prepared);
    st->lines_consumed = ctx->lines_consumed;
    st->lines_total = ctx->lines_total;
    st->error = ctx->error;
    st->current_frame = ctx->current_frame;
    for (int i = 0; i < NUM_RENDER_THREADS; i++) {
        const LineQueue_t* q = &ctx->line_queues[i];
        st->queued[i] = (atomic_load(&q->current) - atomic_load(&q->last) + q->size) % q->size;
    }
    st->frame_out = atomic_load(&frame_out);
}

// The fake DMA never underruns: before pulling a line from a feeder's queue it
// waits (up to 30 s) until that feeder has committed one. Timing faults of the real
// ISR are out of scope; a feeder that never delivers still ends in the core's
// EPD_DRAW_EMPTY_LINE_QUEUE path.
//
// line_threads[n] holds a guess (n % 2) until a feeder claims line n, so the wait
// first waits for the claim and its owner (claimed[n]) and reads the owner after it; waiting on the guessed
// queue let this fake pull another thread's line, or spin on a queue that never
// fills. The deadline is wall clock (clock() is CPU time) and long: a busy host
// can keep a feeder off the CPU for seconds, and a missed deadline sets the core's
// error flag, after which both feeders start a frame (see epd_lcd_start_frame).
static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// A wait yields at first and sleeps 20 us once it has yielded 64 times: spinning on
// sched_yield alone took the CPU from the feeders it waited for on a loaded host,
// and sleeping on every line made a run 8 times slower.
static void pause_wait(int* spins) {
    if (++*spins < 64) {
        sched_yield();
        return;
    }
    const struct timespec ts = {0, 20000};
    nanosleep(&ts, NULL);
}

static void wait_for_line(RenderContext_t* ctx) {
    const int n = ctx->lines_consumed;
    if (ctx->static_line_buffer != NULL || n >= ctx->lines_total) return;
    // The core's error path feeds nothing; the real ISR (retrieve_line_isr) never waits, it reads an empty
    // queue as an underrun. Waiting here cost 30 s a line.
    if (ctx->error) return;
    if (atomic_load(&realtime_us) > 0) return;  // the ISR reads what the queue holds
    const double until = now_s() + 30.0;
    int spins = 0;
    while (!atomic_load(&claimed[n]) && now_s() < until) pause_wait(&spins);
    const int t = ctx->line_threads[n];
    if (t >= NUM_RENDER_THREADS) return;
    LineQueue_t* q = &ctx->line_queues[t];
    while (atomic_load(&q->current) == atomic_load(&q->last) && now_s() < until) pause_wait(&spins);
}

// One bounce buffer from the line source, as fill_bounce_buffer (8-bit bus: one dummy byte leads every line).
// Past the last line the core's source leaves the buffer as it was.
static void fill(RenderContext_t* ctx, uint8_t bb[BB_LINES][1 + LINE_BYTES]) {
    for (int i = 0; i < BB_LINES; i++) {
        if (lcd.line_cb != NULL) {
            wait_for_line(ctx);
            const bool cut = ctx != NULL && ctx->lines_consumed == atomic_load(&under_row);
            lcd.line_cb(lcd.line_payload, bb[i] + 1);
            if (cut) {  // vp_scan_underrun: this line read an empty queue, as retrieve_line_isr records one
                if (ctx->underrun_row < 0) ctx->underrun_row = ctx->lines_consumed - 1;
                ctx->error |= EPD_DRAW_EMPTY_LINE_QUEUE;
                memset(bb[i] + 1, 0x00, LINE_BYTES);
            }
        } else {
            memset(bb[i] + 1, 0, LINE_BYTES);
        }
    }
}

// The short frames measured on the chip ended with every line claimed (prepared 690) or with the feeders
// stuck on full queues; the fake's feeders may still be working when it ends one, so it waits for either.
static void wait_feeders_settle(RenderContext_t* ctx) {
    const double until = now_s() + 3.0;
    int spins = 0;
    for (;;) {
        int full = 0;
        for (int i = 0; i < NUM_RENDER_THREADS; i++) {
            const LineQueue_t* q = &ctx->line_queues[i];
            full += (atomic_load(&q->current) - atomic_load(&q->last) + q->size) % q->size == q->size - 1;
        }
        if (atomic_load(&ctx->lines_prepared) >= ctx->lines_total || full == NUM_RENDER_THREADS) return;
        if (now_s() >= until) return;
        pause_wait(&spins);
    }
}

// One frame at a time: a start while a frame is out is dropped and counted (vp_double_starts). On the
// chip that start resets the DMA and the LCD FIFO under the running frame (lcd_driver.c,
// epd_lcd_start_frame); the core's error path (lcd_calculate_frame with ctx->error set) makes one from each
// feeder. Two fake frames at once pulled each other's lines and never ended.
static void* dma_frame(void* arg) {
    (void)arg;
    RenderContext_t* ctx = lcd.line_payload;
    uint8_t bb[2][BB_LINES][1 + LINE_BYTES];
    memset(bb, 0, sizeof(bb));
    const bool latched = g.xoe && g.mode && g.nframes < MAX_FRAMES;
    if (!latched) g.faults++;
    if (ctx != NULL && ctx->static_line_buffer != NULL) g.uniform = true;
    // A frame of the core's update path (not epd_clear) counts towards the fault knobs. A slot is 8 rows
    // of the frame: it sends bounce b, or nothing while the DMA waits.
    int slots = lcd.lines / BB_LINES, late = 0, stall = -1;
    const int rt = atomic_load(&realtime_us);
    const double t0 = now_s();
    bool knob = false;
    if (ctx != NULL && ctx->static_line_buffer == NULL) {
        knob = atomic_fetch_sub(&short_after, 1) == 0;
        if (knob) slots = atomic_load(&short_eofs), late = atomic_load(&short_late);
        if (atomic_fetch_sub(&stall_after, 1) == 0) stall = atomic_load(&stall_at);
        atomic_store(&under_row, atomic_fetch_sub(&under_after, 1) == 0 ? atomic_load(&under_at) : -1);
        atomic_fetch_add(&frames_started, 1);
    }
    const int sent = slots - (stall >= 0);
    atomic_store(&lcd.scanned, 0);
    int eofs = 0, held = 0, b = 0;  // EOFs handled: the buffer an EOF refills is eofs & 1, as bb_eof_count
    int last_eof_us = -1;
    lcd.eof_dt_max_us = 0;
    fill(ctx, bb[0]);
    fill(ctx, bb[1]);
    for (int s = 0; s < slots; s++) {
        if (s != stall) {
            for (int i = 0; i < BB_LINES; i++) {
                const int n = s * BB_LINES + i;
                const uint8_t* line = bb[b & 1][i] + 1;
                if (n >= VP_H) {
                    for (int j = 0; j < LINE_BYTES; j++) g.faults += line[j] != 0;
                } else if (latched) {
                    for (int j = 0; j < LINE_BYTES; j++) g.frames[g.nframes][n][j] = g.perm[line[j]];
                }
            }
            if (b++ >= sent - late) continue;  // its EOF comes after VSYNC
            held++;
            if (stall >= 0 && b > stall - 2 && b <= stall) continue;  // held up until the DMA has waited
        } else if (latched) {
            for (int n = s * BB_LINES; n < (s + 1) * BB_LINES; n++) memset(g.frames[g.nframes][n], 0, LINE_BYTES);
        }
        const int t = (s + 1) * BB_US;
        if (rt > 0) {
            const double until = t0 + (s + 1) * rt * 1e-6;
            while (now_s() < until) sched_yield();
        }
        for (; held > 0; held--) {
            if (last_eof_us >= 0 && t - last_eof_us > lcd.eof_dt_max_us) {
                lcd.eof_dt_max_us = t - last_eof_us;
                lcd.eof_dt_max_at_us = t;
            }
            last_eof_us = t;
            atomic_fetch_add(&lcd.scanned, BB_LINES);
            fill(ctx, bb[eofs++ & 1]);
        }
    }
    lcd.since_eof_us = slots * BB_US - last_eof_us;
    if (knob) wait_feeders_settle(ctx);
    // Rows the frame never reached get no drive.
    if (latched) {
        for (int n = slots * BB_LINES; n < VP_H; n++) memset(g.frames[g.nframes][n], 0, LINE_BYTES);
        g.nframes++;
    }
    atomic_store(&under_row, -1);
    atomic_store(&frame_out, false);
    claims_clear();
    if (lcd.done_cb != NULL) lcd.done_cb(lcd.done_payload);
    if (ctx != NULL && ctx->static_line_buffer == NULL) atomic_fetch_add(&frames_done, 1);
    return NULL;
}

void epd_lcd_start_frame(void) {
    const RenderContext_t* ctx = lcd.line_payload;
    if (ctx != NULL && ctx->static_line_buffer == NULL && ctx->error) atomic_fetch_add(&error_starts, 1);
    if (atomic_exchange(&frame_out, true)) {
        atomic_fetch_add(&double_starts, 1);
        return;
    }
    pthread_t th;
    pthread_create(&th, NULL, dma_frame, NULL);
    pthread_detach(th);
}

bool vp_write_ppm(const char* path, bool portrait) {
    FILE* f = fopen(path, "wb");
    if (f == NULL) return false;
    const int w = portrait ? VP_H : VP_W, h = portrait ? VP_W : VP_H;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const int l = portrait ? vp_level_portrait(x, y) : vp_level(x, y);
            const uint8_t v = (uint8_t)(l * 17);
            const uint8_t px[3] = {l == VP_UNKNOWN ? 255 : v, l == VP_UNKNOWN ? 0 : v, l == VP_UNKNOWN ? 0 : v};
            fwrite(px, 1, 3, f);
        }
    }
    return fclose(f) == 0;
}
