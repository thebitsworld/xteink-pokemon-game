/* SPDX-License-Identifier: Apache-2.0 */
/* EchoPoint: new in this repository (see lib/vtts/README.EchoPoint.md); not from upstream vtts. */
/* vtts_port_s31.c -- ESP32-S31 int8 kernels on the PIE vector unit (overrides the weak C ones).
 *
 * Only core 1 of the S31 has the PIE unit, so the vector path runs only there: in EchoPoint the
 * parallel worker (vtts_par_freertos.c), pinned to core 1. The synthesis task on core 0 takes the
 * plain C loop. Like the S3 port, the loop is a branch loop (no hardware loop) of plain loads and
 * esp.vmulas.s8.xacc, which multiplies 16 signed byte pairs into the 40-bit XACC. A dot product of
 * vtts sizes fits 32 bits, so the low word of XACC is the result.
 *
 * The first call on core 1 compares the vector result with the C one on a fixed pattern; if they
 * differ, the vector path stays off for the rest of the run. */
#if defined(__riscv)
#include "sdkconfig.h"
#endif

#if defined(__riscv) && CONFIG_IDF_TARGET_ESP32S31

#include <stdint.h>

#include "esp_cpu.h"
#include "esp_log.h"
#include "vtts_par.h"
#include "vtts_port.h"

static int32_t dot_scalar(const int8_t *a, const int8_t *b, int n) {
    int32_t s = 0;
    for (int i = 0; i < n; i++) s += (int32_t)a[i] * (int32_t)b[i];
    return s;
}

/* blocks of 16 bytes (>= 1), both pointers 16-byte aligned; core 1 only */
static inline int32_t dot_pie(const int8_t *a, const int8_t *b, int32_t blocks) {
    int32_t res;
    asm volatile(
        "esp.zero.xacc\n\t"
        "1:\n\t"
        "esp.vld.128.ip q0, %[a], 16\n\t"
        "esp.vld.128.ip q1, %[b], 16\n\t"
        "addi %[k], %[k], -1\n\t"
        "esp.vmulas.s8.xacc q0, q1\n\t"
        "bnez %[k], 1b\n\t"
        "esp.movx.r.xacc.l %[res]\n\t"
        : [res] "=&r"(res), [a] "+r"(a), [b] "+r"(b), [k] "+r"(blocks)
        :
        : "memory");
    return res;
}

/* -1 untested, 0 off (mismatch), 1 on. Only the core-1 task reads or writes it. */
static int s_pie = -1;

static int pie_checked(void) {
    if (s_pie >= 0) return s_pie;
    static int8_t a[64] __attribute__((aligned(16)));
    static int8_t b[64] __attribute__((aligned(16)));
    for (int i = 0; i < 64; i++) {
        a[i] = (int8_t)(i * 37 - 128);
        b[i] = (int8_t)(127 - i * 23);
    }
    const int32_t want = dot_scalar(a, b, 64);
    const int32_t got = dot_pie(a, b, 4);
    s_pie = got == want;
    if (!s_pie) ESP_LOGE("vtts", "PIE dot product mismatch (%ld, expected %ld): vector kernels off", (long)got, (long)want);
    return s_pie;
}

static inline int use_pie(const int8_t *a, const int8_t *b, int n) {
    if ((((uintptr_t)a | (uintptr_t)b) & 15) || (n & 15) || n == 0) return 0;
    return esp_cpu_get_core_id() == 1 && pie_checked();
}

int32_t vtts_dot_s8s8(const int8_t *a, const int8_t *b, int n) {
    return use_pie(a, b, n) ? dot_pie(a, b, n >> 4) : dot_scalar(a, b, n);
}

/* out[t] = dot(w, x + t * stride) for t in [0, n) */
void vtts_dots_s8s8(const int8_t *w, const int8_t *x, int stride, int n, int len, int32_t *out) {
    if (n <= 0) return;
    if (use_pie(w, x, len) && !(stride & 15)) {
        for (int t = 0; t < n; t++) out[t] = dot_pie(w, x + (long)t * stride, len >> 4);
    } else {
        for (int t = 0; t < n; t++) out[t] = dot_scalar(w, x + (long)t * stride, len);
    }
}

/* EchoPoint: name of the linked kernels, for the boot log. */
const char *vtts_port_name(void) { return "esp32s31-pie"; }

#endif /* __riscv && CONFIG_IDF_TARGET_ESP32S31 */
