/* SPDX-License-Identifier: Apache-2.0 */
/* vtts_runtime.h -- EchoPoint local addition (see README.EchoPoint.md).
 *
 * Upstream keeps about 40 KB of tables and scratch state in static arrays. Here they live in one
 * block the caller provides, so a firmware can put it in PSRAM and free it when the voice is
 * closed. Bind the block before the first call to vtts_stream_arena_bytes, vtts_synthesize*,
 * vtts_durations, vtts_latent, vtts_decode or vtts_text_to_ids_ex with a language other than V1.
 * Unbound, those calls fail (0 bytes, VTTS_ERR_ARGS, or -1) instead of touching memory.
 *
 * One text conversion and one synthesis at a time per bound block, as upstream. Do not call
 * vtts_stream_arena_bytes during a synthesis: its dry run uses the same block. */
#ifndef VTTS_RUNTIME_H
#define VTTS_RUNTIME_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bytes of the runtime block, a multiple of 16. Constant for a given build. */
size_t vtts_runtime_bytes(void);

/* Bind a block of at least vtts_runtime_bytes() bytes, 16-byte aligned. The block is zeroed.
 * Returns 0, VTTS_ERR_ARGS (misaligned) or VTTS_ERR_ARENA (too small). mem == NULL unbinds.
 * The block must stay valid while bound; do not unbind or rebind during a call. */
int vtts_runtime_bind(void *mem, size_t bytes);

#ifdef __cplusplus
}
#endif
#endif
