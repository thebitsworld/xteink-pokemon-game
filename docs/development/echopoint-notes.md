# What to learn from EchoPoint (hva-org/echopoint)

Read 2026-12-03. EchoPoint is a CrossPoint fork for the Metalio E-Ink 4 (ESP32-S3) and, on branch
`feat/metalio-eink4-plus` (beta releases `plus-2.1.0-echo.1`/`.2`, 2026-11-30), the E-Ink 4 Plus (ESP32-S31). Like
us it builds with PlatformIO + Arduino (pioarduino 61.04.00-RC1 for the S31). It adds on-device read aloud (TTS), an
audiobook player and Bluetooth headphones. Root code is MIT; vtts is Apache-2.0; faad2 is GPL.

## Ranked for our Plus

1. **Trim the prebuilt TinyUSB (`scripts/trim_tinyusb.py`, post: script).** The S31 Arduino libs link every TinyUSB
   class and the host stack, ~49 KB of internal .bss, even for MSC only. The script links a copy of
   `libarduino_tinyusb.a` without the unused objects plus stubs; MSC then costs ~7 KB. They hit the same
   `esp_wifi_init` ESP_ERR_NO_MEM we did. Small change, measurable at once.
2. **On-device read aloud with vtts** (github.com/tuanpmt/vtts v0.13.0, `lib/vtts`, `src/audio/ReadAloudService.*`,
   `lib/ReadAloudText`). Voices for English, Vietnamese and Vietnamese with English words, S and M sizes
   (`echopoint-voices-*.zip`, 11.4 MB, `/voices/` on the SD card; `lex_en.bin` is imported once into a 2 MB data
   partition). 16 kHz mono through the BT audio module. PSRAM: the model plus a 1.3 MB (S) / 1.7 MB (M) arena.
   On the S31 their `vtts_port_s31.c` runs the int8 dot products on the PIE vector unit (core 1 only): 6.3x faster
   on two cores than the C kernels, which were ~2x slower than real time. Worker priority 1 on core 1
   (`VTTS_PAR_PRIORITY=1`) so it does not starve the UI. Local patches: the ~40 KB of statics moved into a caller
   block (PSRAM), a checked worker start. This would replace our Gemini-streamed read aloud, whose stutter comes from
   the 5.7 KB TCP window: no network at all.
   Read-aloud UI lessons: one sentence at a time, the spoken sentence underlined/shaded, the page turns when the
   speech reaches the next page, manual page turns only move the view ("Go to Reading Position" returns), the
   highlight waits while little speech is buffered, and on picture pages (no quick partial update) it stays still.
3. **Bluetooth headphones through the BH1098G module** (`lib/MetalioBtModule`, pure code, host-testable;
   `src/audio/AudioOutput.*`, `lib/hal/HalAudio.*`). Mode 1 speaker `AT+RX=2` / `AT+MODE=1` (what we send); mode 2
   headset `AT+TX=1`, 700 ms, `AT+MODE=2`, `AT+INQUIRING`, `AT+CONNECT=<12 hex>`, music `AT+BTSCO=0`, `AT+PP=1`.
   Timings: 2 s between mode switches (the module ignores a second switch sooner), scan 20 s, connect 15 s. Plus
   wiring (`lib/hal/MetalioPlusAudio.h`): UART1 TX39/RX38 115200, I2S0 slave BCLK42 WS43 DOUT44 DIN45, amplifier
   on expander P0.4 - the same as ours.
4. **Audiobook player** (`lib/Audiobook`: MP3 by minimp3, M4B/M4A AAC by faad2, speed without pitch change by
   sonic; chapters, 30 s skips, position per book). A feature, not a fix.
5. **NimBLE-Arduino on the S31** (`scripts/patch_nimble_s31.py`): builds only NimBLE-Arduino 2.5.1's C++ wrapper
   against the host in the prebuilt `libbt.a`, host memory wrapped to PSRAM. We use our own `NimBLEIdf` instead;
   worth comparing only if ours gives trouble.

## Upstream Plus support

- CrossPoint draft PR #4277 ("UI scaling & Metalio 4Plus support", branch `feat-metalio-eink4plus`) and FreeInk SDK
  PR #166 (EPDiy from the vendor's S31 port; open, 2026-12-02). EchoPoint builds on both through its SDK fork
  hva-org/freeink-sdk. When these merge, our `EpdiyLcd`/`BoardMetalioPlus` port will overlap with upstream's
  `epdiy`/`MetalioPlusBoard`: decide then whether to switch. EchoPoint lists "some screen changes flash black and
  white three times" as an upstream driver issue.
- Their Plus partition table gives 6.94 MB app slots and a 2 MB data partition.
