# vtts in EchoPoint

On-device text-to-speech runtime used by read-aloud (`CROSSPOINT_TTS`, envs
`metalio_eink4-audiobook-tts`, the release env `metalio_eink4-audiobook-gh_release` and, on the
Metalio E-Ink 4 Plus beta branch, `metalio_eink4_plus-audiobook-tts`). It is
vendored with local patches. Only the English and Vietnamese front-ends are built.

- Upstream: https://github.com/tuanpmt/vtts, tag v0.13.0, commit
  `794e36c52b3b1e73da56e4c7bbb0f4dbf5ad8289`, directory `runtime/`.
- License: Apache-2.0 (`LICENSE`). `NOTICE` is the upstream file, copied unchanged.
  The firmware is GPLv3; Apache-2.0 code can be included in it.

## Files

Copied unchanged from upstream `runtime/` (but see patch 1 for the two name functions added to `vtts_kernels_ref.c` and `vtts_port_s3.c`, and for the `__XTENSA__` guard around `vtts_port_s3.c`):

| Here | Upstream |
| --- | --- |
| `include/vtts.h`, `vtts_jlex.h`, `vtts_langs.h`, `vtts_lex.h`, `vtts_port.h`, `vtts_resample.h`, `vtts_rlex.h`, `vtts_text.h`, `vtts_zlex.h` | `include/` (all headers) |
| `src/vtts_model.c`, `vtts_kernels_ref.c`, `vtts_text_lt.c`, `vtts_lex.c` | `src/` |
| `src/*.h` (language headers and tables) | `src/`, only the headers the sources above include |
| `src/port/vtts_port_s3.c` | `ports/esp32s3/` |

Copied with local patches (see below): `src/vtts_synth.c`, `src/vtts_text.c`,
`src/vtts_text_en.c`, `src/port/vtts_par_freertos.c` (from `ports/freertos/`).

New in this repository: `include/vtts_runtime.h`, `include/vtts_par.h`, `src/vtts_rt.h`,
`src/vtts_runtime.c`, `src/port/vtts_port_s31.c`, `library.json`, this file.

Not vendored: `vtts_resample.c` (the firmware's `PcmPipeline` resamples), `vtts_re.c`, the other
language modules, `ports/esp32p4`, tools, tests, bench. `vtts_text_lt.c` is needed even with Spanish,
Indonesian and Portuguese off: it builds the Unicode tables and the English word list that
`vtts_text.c` calls. The language headers are needed because `vtts_text.c` includes them all.

## Build (library.json)

- `-O2` with `-Os` unflagged (Arduino builds with `-Os`), `-fno-math-errno`,
  `-DVTTS_BLOCK=64 -DVTTS_HEAD_BLOCK=16 -DVTTS_STREAM_STEP=64`: the upstream ESP-IDF firmware flags.
- `-DVTTS_ENABLE_<L>=0` for the 27 optional languages in `include/vtts_langs.h`.
  English and Vietnamese are always built.
- `"libArchive": false`: the weak C kernels in `vtts_kernels_ref.c` must lose to the strong ones in
  `src/port/vtts_port_s3.c`, `src/port/vtts_port_s31.c` and `vtts_par_freertos.c`. An archive would
  let the linker pick the weak ones. ESP32-S3: check with `objdump -d` on the linked ELF that
  `vtts_dots_s8s8` contains `ee.vmulas`. ESP32-S31: the boot log line `Read-aloud build: kernels
  esp32s31-pie` shows that `vtts_port_s31.c` was linked; `kernels c` means it was not (it compiled empty, or the
  weak default won the link).
- `vtts_s3_kernel` stays 0, the default: the plain-loop kernel with the frame loop in assembly
  (`dots_frames`). The SIMD path needs 16-byte aligned pointers and lengths that are multiples of
  16, otherwise it runs scalar code: load the model blob at a 16-byte aligned address.
- Do not define `VTTS_PROFILE`; it needs `vtts_now_us`.
- The library is in `lib_ignore` of every env except `metalio_eink4-audiobook-tts`,
  `metalio_eink4-audiobook-gh_release` and `metalio_eink4_plus-audiobook-tts`.

## Local patches

Search for `EchoPoint` in the sources to find each change.

### 1. Parallel worker (`src/port/vtts_par_freertos.c`, new `include/vtts_par.h`)

Why: upstream creates the worker task and two semaphores on the first call and ignores a failed
creation. The caller then waits forever on `xSemaphoreTake(done, portMAX_DELAY)`. The worker also
runs at priority 23 on core 1, and a long synthesis can starve the idle task of core 0 (task
watchdog).

- Priority, core and stack are `VTTS_PAR_PRIORITY` (2), `VTTS_PAR_CORE` (1), `VTTS_PAR_STACK`
  (4096). Override with `-D`.
- `int vtts_par_init(void)` creates the semaphores and the task, checks each step, releases
  everything on failure and returns -1. It is idempotent. After a failure `vtts_par_run` runs on
  the calling core. The caller can log the result; the library does not log.
- `int vtts_par_deinit(void)` stops the worker and frees the semaphores. Not while `vtts_par_run`
  runs. It returns -1 if the worker does not exit within 100 ticks.
- `vtts_par_run` calls `vTaskDelay(1)` when more than 200 ms passed since the last yield.
- `vtts_par_stats` (raw `printf`) is replaced by `vtts_par_get_stats(vtts_par_stats_t*, reset)`.
- `vtts_port_name()` and `vtts_par_name()` return the names of the linked kernels for the boot
  log: `esp32s3-simd`, `esp32s31-pie` and `freertos` from the ports, `c` and `single-core` from
  the weak defaults in `vtts_kernels_ref.c`.
- `vtts_par_enable`, `vtts_par_simd_enable`, `vtts_par_init`, `vtts_par_deinit`,
  `vtts_par_get_stats`, `vtts_port_name`, `vtts_par_name` are declared in `vtts_par.h` (upstream has no header for them).
- ESP32-S31 (Metalio E-Ink 4 Plus): upstream's branch claims work from both ends of the range,
  with the caller on core 1 (PIE) and the worker on core 0 at priority 9. Here the PIE kernels are
  EchoPoint's own `src/port/vtts_port_s31.c` and run in the worker, which keeps the core, priority
  and stack macros above (core 1, the only S31 core with PIE). The caller, the synthesis task on
  core 0, takes the C path and claims single items, not blocks of n / 16.
- `src/port/vtts_port_s3.c` builds only for Xtensa (`__XTENSA__`).
- `src/port/vtts_port_s31.c` (new, not from upstream; upstream's `ports/esp32p4` is not vendored)
  builds only for the ESP32-S31. Its int8 dot products use `esp.vmulas.s8.xacc` on core 1 and the C
  loop elsewhere. The first call on core 1 checks the vector result against the C one and turns
  the vector path off on a mismatch.

### 2. Static data in a caller-provided block (`vtts_synth.c`, `vtts_text.c`, `vtts_text_en.c`, new `vtts_runtime.[ch]`, `vtts_rt.h`)

Why: upstream keeps about 40 KB in static arrays. On the ESP32-S3 these would sit in internal RAM
(BSS cannot be placed in PSRAM), where the BLE page turner leaves about 66 KB free.

The arrays now live in one block (`vtts_runtime_bytes()`, 39,968 bytes on the S3). The caller
allocates it, for example in PSRAM, 16-byte aligned, and calls `vtts_runtime_bind(mem, bytes)`.

| Upstream static | Bytes (32-bit) | Where |
| --- | --- | --- |
| `s_gelu` (GELU table) | 8,200 | `vtts_synth.c` |
| `s_tw` (iSTFT twiddles) | 2,056 | `vtts_synth.c` |
| `s_hann`, `s_envp` (window) | 8,192 + 2,048 | `vtts_synth.c` |
| `static st_t st` (stream state) | 2,004 | `vtts_synth.c`, `stream_run` |
| `cs`, `ce`, `tag`, `neu` | 3 x 4,096 + 1,024 | `vtts_text.c`, `v2_sentence` |
| `static words_t wt` | 4,112 | `vtts_text_en.c`, `vtts_en_normalize` |

Behaviour is unchanged. Binding zeroes the block, so the lazily built tables are built on first
use, as before. Calls that need the block fail when it is not bound: `vtts_stream_arena_bytes`
returns 0, the synthesis calls return `VTTS_ERR_ARGS`, `vtts_text_to_ids_ex` returns -1.
`vtts_stream_arena_bytes` still must not run during a synthesis: its dry run uses the same
`st_t`, as in upstream.

## Checks done when vendoring

- A host build of `src/*.c` (no port files) with the flags above plus `-ffp-contract=off` links
  with no unresolved symbols and no warnings under `-Wall -Wextra`.
- Streaming synthesis through the bound block (first chunk 12, chunk 128, 150 ms between text
  chunks) gives samples identical to the upstream `vtts_say` render of the same text, model and
  length scale, for the English S voice (`lex_en.bin`, length scale 1.49) and the Vietnamese S
  voice (nu-10, length scale 1.00).
- Every `.c` compiles with the Xtensa S3 toolchain. `vtts_dots_s8s8` in `vtts_port_s3.o` contains
  `ee.vmulas.s8.accx`.

## Updating

1. Check out the new upstream tag in a scratch directory.
2. For each patched file, take the diff between the old upstream commit above and the new one,
   and apply it here, for example with `git merge-file <here> <old-upstream> <new-upstream>`.
   Copy the unchanged files over.
3. Re-run the sources list: `gcc -MM` over the `.c` files shows which `src/*.h` are needed.
4. Check that no new static array over 512 bytes appeared (`nm -S --size-sort` on the objects,
   look for `b` and `d` symbols), that `vtts_dots_s8s8` still has `ee.vmulas` in the S3 build,
   and that the Plus boot log still says `kernels esp32s31-pie`.
5. Re-run the host render check and update the commit and tag in this file.
