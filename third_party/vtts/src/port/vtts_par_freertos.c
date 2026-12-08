/* SPDX-License-Identifier: Apache-2.0 */
/* Modified for EchoPoint: the changes are marked "EchoPoint"; see lib/vtts/README.EchoPoint.md. */
/* vtts_par_freertos.c -- vtts_par_run on a dual-core FreeRTOS chip.
 *
 * ESP32-P4, ESP32-S3: the caller runs [0, mid) while a worker pinned to core 1 runs [mid, n).
 *
 * ESP32-S31: only core 1 has the PIE vector unit, and FreeRTOS moves a task that runs a PIE
 * instruction on core 0 to core 1 for good. EchoPoint: the worker runs on core 1, where the int8
 * kernels of vtts_port_s31.c use PIE, and the caller (the synthesis task, on core 0) takes their
 * plain C path. The two cores differ in speed (core 1 is several times faster on the int8 layers,
 * equal on the float passes), so a fixed split does not fit: the caller claims single items from
 * the front of [0, n) and the worker claims single items from the back until they meet. Every item
 * is computed by one core with the same arithmetic, so results do not depend on the split.
 *
 * EchoPoint changes (see README.EchoPoint.md): the worker's priority, core and stack are macros;
 * vtts_par_init checks every creation step and vtts_par_run falls back to the calling core when it
 * failed (upstream ignored the failures and then waited forever); vtts_par_deinit stops the worker;
 * vtts_par_run yields to the idle task about every 200 ms; the stats are returned, not printed; on
 * the ESP32-S31 the worker on core 1 runs the PIE kernels and the caller claims single items. */
#include "vtts_par.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

/* EchoPoint: worker task settings, overridable with -D */
#ifndef VTTS_PAR_PRIORITY
#define VTTS_PAR_PRIORITY 2
#endif
#ifndef VTTS_PAR_CORE
#define VTTS_PAR_CORE 1
#endif
#ifndef VTTS_PAR_STACK
#define VTTS_PAR_STACK 4096
#endif
#define VTTS_PAR_YIELD_US 200000 /* longest stretch without a vTaskDelay(1) in vtts_par_run */

static struct {
    SemaphoreHandle_t go, done;
    vtts_par_fn fn;
    void *ctx;
    int lo, hi;
    int ready, enabled;
    volatile int quit, exited; /* EchoPoint: vtts_par_deinit handshake */
    int failed;                /* EchoPoint: the last vtts_par_init failed; run on the calling core */
    int64_t last_yield;
} s_par = {.enabled = 1};

/* diagnostics (vtts_par_get_stats): split calls, time on each core, worker items, cores seen */
static struct {
    long calls, single, items_w, items;
    int64_t t_c, t_w, t_wait;
    int core_c, core_w;
} s_st = {.core_c = -1, .core_w = -1};

#if CONFIG_IDF_TARGET_ESP32S31
/* EchoPoint: the PIE kernels are EchoPoint's vtts_port_s31.c, and they run in the worker: it stays on
 * core 1 (the PIE core) at the EchoPoint priority, while the caller (the synthesis task, core 0)
 * takes the C path. Upstream put the caller on core 1 and the worker on core 0 at priority 9. */
#define PAR_WORKER_CORE VTTS_PAR_CORE
#define PAR_WORKER_PRIO VTTS_PAR_PRIORITY
#define PAR_WORKER_STACK VTTS_PAR_STACK
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static int s_front, s_back; /* unclaimed items: [s_front, s_back) */

/* claim up to `want` items from the front (caller) or one from the back (worker); 0 when none left */
static int claim(int front, int want, int *lo) {
    int got = 0;
    portENTER_CRITICAL(&s_mux);
    int left = s_back - s_front;
    if (left > 0) {
        got = front ? (want < left ? want : left) : 1;
        if (front) { *lo = s_front; s_front += got; }
        else { s_back -= got; *lo = s_back; }
    }
    portEXIT_CRITICAL(&s_mux);
    return got;
}

static void par_worker(void *arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(s_par.go, portMAX_DELAY);
        if (s_par.quit) break; /* EchoPoint */
        int64_t t = esp_timer_get_time();
        int lo, items = 0;
        while (claim(0, 1, &lo)) {
            s_par.fn(lo, lo + 1, s_par.ctx);
            items++;
        }
        s_st.items_w += items;
        s_st.t_w += esp_timer_get_time() - t;
        s_st.core_w = xPortGetCoreID();
        xSemaphoreGive(s_par.done);
    }
    s_par.exited = 1; /* EchoPoint: the last use of any shared state */
    vTaskDelete(NULL);
}

static void par_split(vtts_par_fn fn, int n, void *ctx) {
    s_par.fn = fn;
    s_par.ctx = ctx;
    s_front = 0;
    s_back = n;
    xSemaphoreGive(s_par.go);
    int64_t t0 = esp_timer_get_time();
    /* EchoPoint: the caller is the slow (C) side here, so it claims single items like the worker; a
     * block of n / 16 (upstream, where the caller had PIE) could leave the worker waiting at the end. */
    int lo, got, block = 1;
    while ((got = claim(1, block, &lo))) fn(lo, lo + got, ctx);
    int64_t t1 = esp_timer_get_time();
    xSemaphoreTake(s_par.done, portMAX_DELAY);
    s_st.t_c += t1 - t0;
    s_st.t_wait += esp_timer_get_time() - t1;
}
#else
/* EchoPoint: was priority configMAX_PRIORITIES - 2 (23) on core 1, which starves the other tasks
 * there while a split runs. The caller waits for the worker anyway, so a low priority costs nothing. */
#define PAR_WORKER_CORE VTTS_PAR_CORE
#define PAR_WORKER_PRIO VTTS_PAR_PRIORITY
#define PAR_WORKER_STACK VTTS_PAR_STACK

static void par_worker(void *arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(s_par.go, portMAX_DELAY);
        if (s_par.quit) break; /* EchoPoint */
        int64_t t = esp_timer_get_time();
        s_par.fn(s_par.lo, s_par.hi, s_par.ctx);
        s_st.items_w += s_par.hi - s_par.lo;
        s_st.t_w += esp_timer_get_time() - t;
        s_st.core_w = xPortGetCoreID();
        xSemaphoreGive(s_par.done);
    }
    s_par.exited = 1; /* EchoPoint: the last use of any shared state */
    vTaskDelete(NULL);
}

static void par_split(vtts_par_fn fn, int n, void *ctx) {
    int mid = n / 2;
    s_par.fn = fn;
    s_par.ctx = ctx;
    s_par.lo = mid;
    s_par.hi = n;
    xSemaphoreGive(s_par.go);
    int64_t t0 = esp_timer_get_time();
    fn(0, mid, ctx);
    int64_t t1 = esp_timer_get_time();
    xSemaphoreTake(s_par.done, portMAX_DELAY);
    s_st.t_c += t1 - t0;
    s_st.t_wait += esp_timer_get_time() - t1;
}
#endif

void vtts_par_enable(int on) { s_par.enabled = on; }

/* EchoPoint: name of the linked runner, for the boot log. */
const char *vtts_par_name(void) { return "freertos"; }

/* ESP32-S31: whether the int8 layers are split between the cores; 0 runs them on the calling core
 * (core 0, plain C kernels) */
static int s_simd_split = 1;
void vtts_par_simd_enable(int on) { s_simd_split = on; }

#if CONFIG_IDF_TARGET_ESP32S31
void vtts_par_run_simd(vtts_par_fn fn, int n, void *ctx) {
    if (s_simd_split) vtts_par_run(fn, n, ctx);
    else fn(0, n, ctx);
}
#endif

/* EchoPoint: create the semaphores and the worker, checking each step. Idempotent. */
int vtts_par_init(void) {
    if (s_par.ready) return 0;
    s_par.quit = s_par.exited = 0;
    s_par.go = xSemaphoreCreateBinary();
    s_par.done = xSemaphoreCreateBinary();
    if (s_par.go && s_par.done &&
        xTaskCreatePinnedToCore(par_worker, "vtts_par", PAR_WORKER_STACK, NULL, PAR_WORKER_PRIO, NULL,
                                PAR_WORKER_CORE) == pdPASS) {
        s_par.ready = 1;
        s_par.failed = 0;
        s_par.last_yield = esp_timer_get_time();
        return 0;
    }
    if (s_par.go) vSemaphoreDelete(s_par.go);
    if (s_par.done) vSemaphoreDelete(s_par.done);
    s_par.go = s_par.done = NULL;
    s_par.failed = 1;
    return -1;
}

/* EchoPoint: stop the worker and free the semaphores. Not while vtts_par_run is running. Returns 0, or
 * -1 when the worker did not exit within 100 ticks (the semaphores are then kept, so the worker never
 * touches freed memory, and the module stays ready). */
int vtts_par_deinit(void) {
    if (!s_par.ready) return 0;
    s_par.quit = 1;
    xSemaphoreGive(s_par.go);
    for (int i = 0; i < 100 && !s_par.exited; i++) vTaskDelay(1);
    if (!s_par.exited) {
        s_par.quit = 0;
        return -1;
    }
    vSemaphoreDelete(s_par.go);
    vSemaphoreDelete(s_par.done);
    s_par.go = s_par.done = NULL;
    s_par.ready = 0;
    return 0;
}

void vtts_par_run(vtts_par_fn fn, int n, void *ctx) {
    /* EchoPoint: the idle task of the calling core needs a turn now and then, or its watchdog fires */
    if (esp_timer_get_time() - s_par.last_yield > VTTS_PAR_YIELD_US) {
        vTaskDelay(1);
        s_par.last_yield = esp_timer_get_time();
    }
    if (!s_par.ready && !s_par.failed) vtts_par_init();
    if (!s_par.ready || !s_par.enabled || n < 16) {
        s_st.single++;
        fn(0, n, ctx);
        return;
    }
    par_split(fn, n, ctx);
    s_st.calls++;
    s_st.items += n;
    s_st.core_c = xPortGetCoreID();
}

/* EchoPoint: returns the counters instead of printing them (upstream vtts_par_stats used printf) */
void vtts_par_get_stats(vtts_par_stats_t *out, int reset) {
    out->calls = s_st.calls;
    out->single = s_st.single;
    out->items = s_st.items;
    out->items_worker = s_st.items_w;
    out->caller_us = s_st.t_c;
    out->worker_us = s_st.t_w;
    out->wait_us = s_st.t_wait;
    out->caller_core = s_st.core_c;
    out->worker_core = s_st.core_w;
    if (reset) {
        s_st.calls = s_st.single = s_st.items = s_st.items_w = 0;
        s_st.t_c = s_st.t_w = s_st.t_wait = 0;
    }
}
