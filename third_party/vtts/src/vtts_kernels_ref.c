/* SPDX-License-Identifier: Apache-2.0 */
/* Modified for EchoPoint: the changes are marked "EchoPoint"; see lib/vtts/README.EchoPoint.md. */
/* vtts_kernels_ref.c -- portable reference kernels (weak so a port can override). */
#include "vtts_par.h" /* EchoPoint: vtts_port_name, vtts_par_name */
#include "vtts_port.h"

__attribute__((weak)) int32_t vtts_dot_s8s8(const int8_t *a, const int8_t *b, int n) {
    int32_t s = 0;
    for (int i = 0; i < n; i++) s += (int32_t)a[i] * (int32_t)b[i];
    return s;
}

__attribute__((weak)) void vtts_dots_s8s8(const int8_t *w, const int8_t *x, int stride, int n, int len,
                                          int32_t *out) {
    for (int t = 0; t < n; t++) out[t] = vtts_dot_s8s8(w, x + (long)t * stride, len);
}

__attribute__((weak)) void vtts_par_run(vtts_par_fn fn, int n, void *ctx) { fn(0, n, ctx); }

__attribute__((weak)) void vtts_par_run_simd(vtts_par_fn fn, int n, void *ctx) { vtts_par_run(fn, n, ctx); }

/* EchoPoint: names of the linked kernels, for the boot log. */
__attribute__((weak)) const char *vtts_port_name(void) { return "c"; }

__attribute__((weak)) const char *vtts_par_name(void) { return "single-core"; }
