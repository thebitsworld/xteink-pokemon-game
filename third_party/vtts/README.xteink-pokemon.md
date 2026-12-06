# Read aloud: vendored code (xteink-pokemon)

On-device read aloud for the Metalio E-Ink4 Plus (`CROSSINK_TTS`, env `pokemon-metalio-plus` only), ported from
EchoPoint (github.com/hva-org/echopoint, branch `feat/metalio-eink4-plus`, commit `a4238f4`). The three folders
below are linked into that env alone (`symlink://third_party/...` in `platformio.ini`); no other env builds them.

| Here | From EchoPoint | Licence | Changes |
| --- | --- | --- | --- |
| `third_party/vtts` | `lib/vtts` (vtts v0.13.0 runtime with EchoPoint's patches, see `README.EchoPoint.md`) | Apache-2.0 (`LICENSE`, `NOTICE`) | none |
| `third_party/sonic` | `lib/sonic` (waywardgeek/sonic, see its `README.md`) | Apache-2.0 (`LICENSE`) | none |
| `third_party/ReadAloudText` | `lib/ReadAloudText` (`ReadAloudText.*`, `ReadAloudSpeed.h`) and `lib/Audiobook/PcmPipeline.*` | MIT (EchoPoint, Copyright (c) 2025 CrossPoint Reader organization) | `Utterance::lastWord` (marked `xteink-pokemon`) |

`README.EchoPoint.md` describes vtts as EchoPoint built it; read its `lib/vtts` paths as `third_party/vtts`. Two of
its points differ here:

- The English word list (`/voices/lex_en.bin`) is not imported into a flash data partition (the Plus has none
  free). `src/audio/ReadAloudService.cpp` reads it from the SD card into a 16-byte aligned PSRAM block when a
  session starts, only for voices that read English (the English and the Vietnamese + English voices; the
  Vietnamese-only nu10 voices use token set v1, which needs no word list), and frees it with the session.
- Audio goes to `src/platform/PlusAudio.h` (16 kHz mono), not EchoPoint's HalAudio.

Check after a build that the S31 kernels are linked: `riscv32-esp-elf-objdump -d firmware.elf` shows
`esp.vmulas.s8.xacc` in `vtts_dots_s8s8`, and the boot log line `Read-aloud build: kernels esp32s31-pie`.

The firmware side (not vendored, adapted to CrossInk's reader): `src/audio/ReadAloudService.*`,
`src/activities/reader/ReadAloudReader.*`, `ReadAloudPageWords.*`, `ReadAloudSettingsActivity.*`.

## Upstream gone (2026-12-06)

github.com/tuanpmt/vtts and huggingface.co/tuanpm/vtts are no longer public. This copy builds on its own. A full copy of
upstream's source (runtime, training pipeline: `src/vtts/teacher`, `student`, `export`, data and eval scripts; v0.5.0,
2026-11-19; no model files) is kept as the fork github.com/thebitsworld/vtts (of anhtannguyen1999/vtts). The six voices
and `lex_en.bin` are published by this repository as `xteink-pokemon-voices.zip` on each release (same files as
EchoPoint's 2.3.0-echo.1 pack, with LICENSE-vtts, NOTICE-vtts and cmudict). Upstream also released a male Vietnamese +
English voice `nam-1` (v0.4.0, `vtts-vien-nam1-{s,m}-v0.4.q8.vtts`), Korean `nu-ko` and Chinese `nu-zh`; no public copy of
those files was found.
