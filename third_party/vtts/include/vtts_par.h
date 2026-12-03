/* SPDX-License-Identifier: Apache-2.0 */
/* vtts_par.h -- EchoPoint local addition: the control and statistics calls of the FreeRTOS worker
 * (src/port/vtts_par_freertos.c). Upstream declares none of them. Only built for the FreeRTOS port. */
#ifndef VTTS_PAR_H
#define VTTS_PAR_H

#include <stdint.h>

#include "vtts_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Which kernels were linked, for the boot log: the int8 dot kernels ("c" for the portable
 * reference, "esp32s3-simd" or "esp32s31-pie" for the ports) and the parallel runner ("single-core"
 * or "freertos").
 * The ports define the strong versions; vtts_kernels_ref.c has weak defaults. */
const char *vtts_port_name(void);
const char *vtts_par_name(void);

/* Create the worker task and its semaphores. 0 on success or when already running; -1 when a
 * creation step failed (everything is released again, and vtts_par_run then runs on the calling
 * core). vtts_par_run calls it on first use when the caller has not; call it from a task of your
 * own to see the failure. */
int vtts_par_init(void);

/* Stop the worker and free its semaphores. Never while vtts_par_run is running. 0 on success, -1
 * when the worker did not exit in time (it then stays usable). */
int vtts_par_deinit(void);

/* 1 (default): split the parallel passes over two cores; 0: run them on the calling core. */
void vtts_par_enable(int on);

/* ESP32-S31 only: 1 (default) splits the int8 layers between the cores; 0 runs them on the calling
 * core, which is core 0 with the plain C kernels. No effect on the ESP32-S3. */
void vtts_par_simd_enable(int on);

typedef struct {
    long calls;            /* split calls */
    long single;           /* calls run on the calling core */
    long items;            /* items in split calls */
    long items_worker;     /* of those, items the worker ran */
    int64_t caller_us;     /* time the calling core spent in its share of split calls */
    int64_t worker_us;     /* time the worker spent in its share */
    int64_t wait_us;       /* time the caller then waited for the worker */
    int caller_core;       /* -1 until the first split call */
    int worker_core;
} vtts_par_stats_t;

/* Copy the counters to *out; reset != 0 clears them afterwards. */
void vtts_par_get_stats(vtts_par_stats_t *out, int reset);

#ifdef __cplusplus
}
#endif
#endif
