/* SPDX-License-Identifier: Apache-2.0 */
/* vtts_runtime.c -- EchoPoint local addition: lays out the runtime block (vtts_runtime.h). */
#include "vtts_runtime.h"

#include <string.h>

#include "vtts.h"
#include "vtts_rt.h"

size_t vtts_runtime_bytes(void) {
    return vtts_synth_rt_bytes() + vtts_text_rt_bytes() + vtts_text_en_rt_bytes();
}

int vtts_runtime_bind(void *mem, size_t bytes) {
    if (!mem) {
        vtts_synth_rt_bind(NULL);
        vtts_text_rt_bind(NULL);
        vtts_text_en_rt_bind(NULL);
        return VTTS_OK;
    }
    if ((uintptr_t)mem & 15u) return VTTS_ERR_ARGS;
    if (bytes < vtts_runtime_bytes()) return VTTS_ERR_ARENA;
    uint8_t *p = mem;
    memset(p, 0, vtts_runtime_bytes());
    vtts_synth_rt_bind(p);
    p += vtts_synth_rt_bytes();
    vtts_text_rt_bind(p);
    p += vtts_text_rt_bytes();
    vtts_text_en_rt_bind(p);
    return VTTS_OK;
}
