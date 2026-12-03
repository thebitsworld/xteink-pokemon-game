/* SPDX-License-Identifier: Apache-2.0 */
/* vtts_rt.h -- EchoPoint local addition: the pieces of the runtime block (vtts_runtime.h) that each
 * module owns. vtts_runtime.c lays them out one after another and zeroes the block first. */
#ifndef VTTS_RT_H
#define VTTS_RT_H

#include <stddef.h>
#include <stdint.h>

#define VTTS_RT_ALIGN(n) (((n) + (size_t)15) & ~(size_t)15)

#ifdef __cplusplus
extern "C" {
#endif

size_t vtts_synth_rt_bytes(void);   /* vtts_synth.c: GELU table, iSTFT twiddles and window, stream state */
void vtts_synth_rt_bind(void *mem); /* NULL unbinds */
size_t vtts_text_rt_bytes(void);    /* vtts_text.c: word spans and tags of a sentence */
void vtts_text_rt_bind(void *mem);
size_t vtts_text_en_rt_bytes(void); /* vtts_text_en.c: number words */
void vtts_text_en_rt_bind(void *mem);

#ifdef __cplusplus
}
#endif
#endif
