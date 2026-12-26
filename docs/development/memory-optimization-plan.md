# Flash and RAM optimization plan (X3, X4 Pro, Metalio Plus)

Research of 2 December 2026; what was done since is in the "Update" sections below (3 and 4 December: options C, K,
L, M, O and a font cut instead of A). The tables are the 2 December measurements. Measured from the linker maps and ELFs of `pokemon-x3`,
`pokemon-x4-pro` and `pokemon-metalio-plus` built at feat/metalio-plus ae317677f (AI, voice assistant, Plus Bluetooth
and USB Drive included). Figures marked "est." are estimates; the rest are measured. Older measurements and options
(v1.10 era) are in [flash-size-plan.md](flash-size-plan.md).

## How it was measured (redo after big changes)

- pioarduino writes `.pio/build/<env>/firmware.map` itself; a later `pio run` of another env deletes that build dir, so
  copy the map and ELF out right after each build (they were kept in WSL `~/maps/`, outside git).
- `~/.platformio/penv/bin/python -m esp_idf_size <map>` (summary), `--archives` / `--files --format csv` (per archive,
  per object). Note: S31 maps have `Flash`/`DIRAM` columns, C3/S3 `Flash Code`/`Flash Data`/`DRAM`.
- Per project library: group the map's input sections by `.pio/build/<env>/libXXX/<Lib>/` path.
- Per symbol: `<toolchain>-nm -S --size-sort -C firmware.elf` (on the S3, flash rodata shows as `d`, not `r`).
- Merged string literals (`.rodata.str1.*`) are attributed by the map to the first object that contributed one
  (`Wire.cpp.o` here): "lib:Wire 347 KB" is all string literals, not I2C.

## Where things stand

| Device | App image / slot | Free | Static RAM (link) | Runtime heap (recorded) |
|---|---|---|---|---|
| X3 / X4 (C3) | 6.47 / 6.55 MB (98.8%) | 78 KB | DRAM 151 / 321 KB | ~91 KB outside a book, ~75 KB in one; the BT radio needs a 48 KB block |
| X4 Pro (S3) | 6.50 / 6.55 MB (99.3%) | 48 KB | DIRAM 265 / 342 KB, IRAM 16/16 KB | 58 KB with the radio up; ~38 KB after one Wi-Fi cycle |
| X4 Classic (S3) | 6.30 / 6.55 MB (96.1%) | 249 KB | not recorded | not recorded |
| Plus (S31) | 7.54 / 8.26 MB (91.4%) | 697 KB | DIRAM 297 / 504 KB | plenty (206 KB DIRAM left at link + 16 MB PSRAM) |

Flash: `firmware.bin` against the app slot (0x640000 on the Xteink readers, 0x7e0000 on the Plus), measured
2026-12-18 on the v2.14.0 code (test images of abb146ab2 / d966e75dc). The RAM columns are older measurements, taken
before the TTF / tab-bar work; measure them again before relying on them.

PLAN 200 (v2.18.0, 2026-12-20): the built-in faces keep the Latin alphabet only and
the Cyrillic / Hebrew / Arabic letters come with the language pack. Measured `firmware.bin`: X3 / X4 6,255,088 B
(95.4%, -236 KB against 2.17.0), X4 Pro 6,279,408-6,284,240 B (95.9%, -238 KB), X4 Classic 6,073,104 B (92.7%),
Plus 7,379,568 B (89.4%, -183 KB; X4 Classic at the fonts-only commit 586040329).

PlatformIO's "RAM 53.8%" on the Plus is against a nominal 320 KB; the S31 has 504 KB DIRAM. USB Drive's +49 KB
(TinyUSB class buffers) is no concern there.

## Where the flash goes

Same on all three unless noted (KB):

| What | X3 | X4 Pro | Plus |
|---|---|---|---|
| Noto Sans 10-16 Regular/Bold (Latin, VI, Cyrillic, Hebrew, Arabic) | 449 | 449 | 487 |
| Noto Sans 10-16 Italic/BoldItalic | 386 | 386 | 417 |
| Noto Sans 8 + UI symbols | 44 | 44 | 49 |
| `notoui_*` 1-bit UI set (12-22), **uncompressed** | - | - | 762 (`notoui_22_bold` alone 135) |
| Desk clock/digits fonts | 18 | 18 | 18 |
| Merged string literals (log/printf formats ~111, `STR_` key names 36, settings keys 7, ESP_ERR names 6, TLS cipher names 5, IDF/lwIP asserts 10, file paths 16) | 321 | similar | similar |
| i18n tables (`STRINGS_EN` 32, `STRINGS_VI` 44, `TRANSLATION_KEYS` 41 = 24 B x 1788 keys) | 123 | 123 | 123 |
| Web pages + jszip (already gzipped) | 101 | 101 | 101 |
| wolfSSL (Arduino-wolfSSL) | 209 | ~200 | ~200 |
| mbedTLS (mbedcrypto 101-109 + mbedtls 69 + mbedtls_2 39-43) + full cert bundle 65 | ~280 | ~250 | ~300 (tfpsacrypto 131) |
| BT controller | btdm_app_flash 234 | btdm_app 86 | ble_app 257 + libbt 114 |
| mDNS | 40 | 32 | 35 |
| Opus (voice) | - | - | ~140 |
| Hyphenation tries in firmware (en) | 26 | 26 | 26 |

Largest app objects on the X3: `main.cpp.o` 933 (mostly the fonts), CrossPointWebServer 168, EpubReaderActivity 102,
EpubReaderDrawerActivity 72, PokemonActivity 66, PluginCatalogActivity 54, ApplicationsInk 45, FileBrowser 42,
Settings 39 + SettingsList 33, OpdsBookBrowser 37, SleepActivity 32, DeskActivity 31, CrossPointPluginServer 29,
StatsUploadActivity 29, LuaRunner 24, FontDownload 23, NearbyBookTransfer 22, XtcReader 21, NearbySync 20,
KOReaderSync 17 (+ lib 56), WebDAV 16, UsbSerialFileTransfer 16. Libraries: Epub 360, I18n 170, NimBLE-Arduino 102,
Lua 98, expat 61, Pokemon 52, EpdFont 51.

Fonts are already compressed (`--2bit --compress --zopfli`, DEFLATE groups) except `notoui_*` and the Desk fonts. The
glyph tables are not: `EpdGlyph` is 16 bytes (w, h u8; advanceX, left, top, dataLength u16/i16; dataOffset u32) for
~1450 glyphs a face, 18-22 KB per face, ~345 KB on the X3/X4 Pro.

## Where the internal RAM goes

- X3 DRAM (shared with IRAM on the C3): app .bss 33 KB (largest: logMessages 4, g_cnxMgr 3.8, I18n 3.6,
  fontCacheManager 2.1, BleKeyboardHost 2.1), IRAM code of FreeRTOS 13.9, spi_flash 9.1 (+5.4 data), heap 7.8,
  esp_hw_support 6.8, hal 6.7, ringbuf 4.7, phy 4.4, newlib 3.0. Its effective sdkconfig (rebuilt framework,
  `[firmware_tuned]`) has none of `CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH`, `CONFIG_HEAP_PLACE_FUNCTION_INTO_FLASH`,
  `CONFIG_RINGBUF_PLACE_FUNCTIONS_INTO_FLASH`, `CONFIG_SPI_FLASH_ROM_IMPL`; it has `CONFIG_ESP_PHY_IRAM_OPT=y`,
  `CONFIG_LIBC_MISC_IN_IRAM=y`, `CONFIG_LIBC_LOCKS_PLACE_IN_IRAM=y`, `CONFIG_ESP_ERR_TO_NAME_LOOKUP=y`,
  `CONFIG_COMPILER_OPTIMIZATION_ASSERTION_LEVEL=2`, `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL=y`.
- X4 Pro DIRAM: app .bss 43 + IRAM code 30 (Walnut hot path ~40 KB IRAM total), TinyUSB .bss 30 (USB Drive), btdm 21,
  FreeRTOS 20, spi_flash 19. Already in PSRAM: frame buffers, every malloc >= 256 B (`CROSSINK_EXTMEM_MALLOC_BYTES`),
  TLS (`CROSSINK_TLS_PSRAM`), NimBLE host (`CROSSINK_NIMBLE_HOST_PSRAM`), AI tasks. The prebuilt S3 framework has no
  `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY` and no `CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP`. Wi-Fi (corrected
  2026-12-03): Arduino's `useStaticBuffers()` is false, so WiFiGeneric.cpp sets 0 static TX, 4 static RX (~6.4 KB)
  and 32 + 32 dynamic RX/TX buffers taken from internal RAM during traffic - the likely cause of the 24-35 KB dips
  during Ask AI's TLS. No custom_sdkconfig on the X4 Pro (standing rule).
- Plus: S31 framework has `CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP=y`; extmem malloc 256 as the X4 Pro.
- Internal task stacks: render task 16 KB on the X3 / X4, 24 KB on the S3 and S31 readers since the TTF work
  (`READER_RENDER_TASK_STACK_BYTES` in `src/main.cpp`), loop task 10 KB (`SET_LOOP_TASK_STACK_SIZE`),
  Game Boy emulator 12 KB, DeskNet 10 KB while Desk runs, fi_input 4 KB, ble-conn 4 KB, audio_io 4 KB (Plus).

## Partition tables

- The X3 and the X4 share one image (`firmware-x3-x4.bin`, env `pokemon-x3`), so it must fit the smaller slot. The
  owner's X3 has its factory table with 0x770000 app slots (`/.crosspoint/partitions.txt`); the X4's is 0x640000
  (`partitions.csv`, CrossPoint's), the build limit (`board_upload.maximum_size = 6553600`).
- X4 Pro factory table: 0x7E0000 slots (freeink-sdk/docs/xteink-x4pro-support.md), but a unit last fully flashed with
  CrossPoint has 0x640000 - the table follows the last full flash, not the model.
- Plus: `partitions_metalio_plus.csv`, 0x7E0000 slots.

## Update 2 December 2026: the Plus's runtime internal RAM

Static figures hid it: after boot the Plus had only 51 KB internal free (largest 25 KB; DMA-capable 25 KB) with USB
Drive in, and Wi-Fi failed to start. epdiy held ~85 KB (two 128-line queues = 78 KB), TinyUSB 46 KB. Fixed by the
queues in PSRAM behind a scan lock (see CLAUDE.md, 0a119e216): 129 KB free after boot, 43 KB internal left inside a
xiaozhi session (Wi-Fi + TLS + WebSocket + I2S). Lowering the PSRAM malloc threshold 256 -> 32 B gained only 3 KB.
The render task's stack cannot go to PSRAM (it reads flash through esp_partition_read).

## Update 3 December 2026: TinyUSB trimmed on the X4 Pro, library audit

`scripts/metalio_plus/trim_tinyusb.py` now runs for `pokemon-x4-pro` too (Xtensa's `-mlongcalls` accepted as the
stub ABI flag): .dram0.bss 105.3 -> 79.5 KB; on the unit after boot with Bluetooth up 83 KB internal free, largest
block 41-43 KB (58 / 31.7 before). USB Drive still works (8 MB copied and verified, eject -> restart -> COM back;
writes ~0.42 MB/s, no earlier X4 Pro figure to compare).

Link-map audit of the other libraries (X3 63adf9e23, X4 Pro b8ce7c1c9, Plus), ranked by internal RAM per effort:

| # | Device | What | How | Risk |
|---|---|---|---|---|
| K | X4 Pro | Wi-Fi dynamic RX/TX buffers (32 + 32, internal, at run time) | `--wrap=esp_wifi_init`: 12-16 each, `rx_ba_win` 4, static RX 2; or point the Wi-Fi OSI malloc at PSRAM | low (slower Wi-Fi) / medium-high; measure with CMD:HEAP during Ask AI |
| L | X4 Pro, Plus, X3 | `libespcoredump`: X4 Pro 2.7 KB RAM + 11 KB flash, Plus 2.2 KB, X3 12 KB flash; unused (crash_report.txt comes from HalSystem) | archive trim + stubs like TinyUSB (S3/S31); `CONFIG_ESP_COREDUMP_ENABLE_TO_NONE` on the X3 | medium: force a crash and check crash_report.txt |
| M | X4 Pro, X3 | NimBLE pools: EXT_ADV `ble_adv_reattempt` 1.9 KB, ATT prepared-write entries 0.8 KB | drop `CONFIG_BT_NIMBLE_EXT_ADV` if remotes advertise legacy; `MYNEWT_VAL_BLE_ATT_SVR_MAX_PREP_ENTRIES=1`, `..._QUEUED_WRITE=0` | low; re-test pairing |
| N | X3 | lwIP IPv6 (~18 KB flash, ~1 KB RAM), PPP 3 KB, NAPT 4 KB | `[firmware_tuned]` custom_sdkconfig | low-medium |
| O | X4 Pro, Plus | App singletons in internal .bss/.data (~21 KB): I18n 3.8, `UiAppThemeDetail::tokenSlots` 3.4, TouchRegistry 2.6, fontCacheManager 2.2, BleKeyboardHost 2.2, UITheme 2.0, PluginEvents 1.6, deskBattery 1.2, SDCardManager 1.2 | allocate on the heap at start (>= 256 B goes to PSRAM) | low; nothing for the X3 |
| P | Plus | EpdiyLcd waveform tables 23 KB internal | PSRAM at init | medium (read while scanning) |
| Q | all | WiFiProv/protocomm, espnow, smartconfig, Ethernet, AsyncUDP (~15-17 KB flash) | archive trim | low gain |

Owner's order (2026-12-03): O first, then C, K, L, M (N not chosen). Done the same day (aed4e2724..d4fe9b7f4):
O (X4 Pro .bss/.data -18.8 KB), K (cap 16), L (X4 Pro/Plus `scripts/stub_coredump.py`, X3 sdkconfig), M (prepared
writes only; EXT_ADV kept for BT5 remotes), C (X3: IRAM text 48.7 -> 38.4 KB, data+bss -4.7 KB, ~15 KB more heap;
`CONFIG_LIBC_MISC_IN_IRAM` stayed y). Measured after boot: X4 Pro 58 -> 105.5 KB internal free (largest block
31.7 -> 63.5 KB), Plus 168.7 -> 191 KB. X4 Pro 4 MB web upload 178 KB/s before and after K. The owner's X3 runs
d4fe9b7f4 from the SD card: reading, Bluetooth, sleep/wake, Wi-Fi and Lua apps fine.

## Update 4 December 2026: font cut (owner's choice, instead of option A)

895895cef: built-in italics are dropped rather than moved to the card. Every firmware keeps Noto Sans Regular + Bold
10-16 pt; book italics draw upright unless the reader uses an SD-card font. The Plus keeps only 14/16 pt (no Noto
8/10/12: Tiny and Small read at 14) plus its 1-bit `notoui` set; Lua's noto10/noto12 map to the `notoui` 10/12 faces
(df533e22b added `notoui_8`/`notoui_10` so Lua apps draw at the X3/X4 sizes). `NOTOSANS_*_FONT_ID` hash Regular +
Bold, so section caches rebuild once. Flash after the cut: Plus 95.9% -> 87.4%, X4 Pro 95.4% -> 89.3%, X3 ~97% ->
91.6%, X4 Classic ~90% -> 84.4%. Measure fonts per ELF with `nm -S` (symbols `_ZL<n><face>Bitmaps/Glyphs/...`).

SD-card fonts come from this project's own release repo (thebitsworld/xteink-pokemon-fonts, `FONT_DOWNLOAD_BASE_URL`
in `FontDownloadActivity.h`): X3/X4 sets of 8-20 pt (`fonts.json`) and a Plus set of 16-32 pt (`fonts-plus.json`).
A Plus family is 12-20 MB on the card, an X4 family 5-10 MB. The `notoui` set is still uncompressed (option B
open); the rest of A (14/16 Regular/Bold off flash) is not planned.

## Options

Ordered by gain for the work. "All" = X3, X4 Pro and Plus.

### A. Reading fonts on the SD card (all; largest gain without splitting images) - recommended first

Keep in flash only what the UI and a card-less reader need: Noto 10 and 12 Regular/Bold (UI_10, UI_12), Noto 8
(SMALL_FONT_ID); on the Plus one `notoui` size Regular/Bold for the error screens. Move to `.cpfont` files on the card
(format v4, `SdCardFont`, FontDownloadActivity and the SD-font picker already exist; Lexend/Inter already live there):
Noto 14/16 all styles, Italic/BoldItalic at every size, the other `notoui` sizes.
- Saves est. ~630 KB on X3/X4 Pro (italics 386 + 14/16 Regular/Bold ~245), est. ~1.1 MB on the Plus (+ ~550 `notoui`).
- X4 Pro/Plus: load the whole face into PSRAM when a book opens - as fast as flash.
- X3: glyphs per page from the card (page cache up to 512 glyphs): slower first page and a little more RAM while
  reading, where the X3 is tightest - measure; fallback: keep size 14 in flash on the X3 only.
- Distribution: put the .cpfont files in the SD bundle that `LanguageBundle` already unpacks at boot (or a bundle of
  its own), and on releases; OTA users get them through the font download screen.
- Missing card / file: read with built-in 10/12; italics drawn as regular or as a synthetic slant.
- Owner to choose: regular vs synthetic slant for missing italics; whether the X3 keeps size 14 built in.

### B. Compress the Plus `notoui` set (Plus; cheap) - done 2026-12-17 (PLAN 185)

`compress_whole.py` stores each `notoui_*` face as one DEFLATE stream (467 -> 188 KB for the 9 faces kept) and
`ResidentFont::inflate()` unpacks them into PSRAM at boot (458 KB). With no 22 / 8 pt faces and no 2-bit Noto Sans on
the Plus: 98.5% -> 90.8% of the slot with full TTF (CFF) on top.

### C. X3 sdkconfig: IRAM code to flash (X3; +RAM and -flash)

In `[firmware_tuned]` custom_sdkconfig: `CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH=y`,
`CONFIG_HEAP_PLACE_FUNCTION_INTO_FLASH=y`, `CONFIG_RINGBUF_PLACE_FUNCTIONS_INTO_FLASH=y`, `CONFIG_SPI_FLASH_ROM_IMPL=y`,
`CONFIG_ESP_PHY_IRAM_OPT=n`, `CONFIG_LIBC_MISC_IN_IRAM=n` -> est. +25-35 KB heap (the BT radio's 48 KB block). Plus
`CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_CMN=y` (est. -45 KB flash; rare servers may fail TLS),
`CONFIG_ESP_ERR_TO_NAME_LOOKUP=n` (-6 KB), assertion level 1 (est. -10 KB). Test on the X3 (radio, flash writes,
sleep); build from a fresh clone (stale `sdkconfig.pokemon-x3` once broke the X3 image, see CLAUDE.md).

### D. Render task stack to PSRAM (X4 Pro only; +24 KB internal) - built, off, waits for a unit (PLAN 66)

    PLATFORMIO_BUILD_FLAGS="-DCROSSINK_RENDER_STACK_PSRAM=1 -DCROSSINK_SERIAL_INPUT=1" pio run -e pokemon-x4-pro

The first flag creates the render task with its 24 KB stack in PSRAM (`ActivityManager::begin`; internal RAM if PSRAM is
short). Never on the Plus (`#error`). The second one adds `CMD:HEAP`, used below; a normal build does not answer it.

What decides it (IDF 5.5.5 of the prebuilt S3 core, read 2026-12-26):

- The S3 core has neither `CONFIG_SPIRAM_FETCH_INSTRUCTIONS` / `RODATA` nor `CONFIG_SPI_FLASH_AUTO_SUSPEND`, so **every**
  flash read, write, erase and mapping switches the cache off, and PSRAM with it. `spi_flash/cache_utils.c` asserts that
  the calling task's stack is internal (`esp_task_stack_is_sane_cache_disabled`): a wrong call restarts the reader with
  that assert in `crash_report.txt`, it does not corrupt anything silently.
- **Another task writing flash is safe**: the writer stops the scheduler on both cores (`esp_ipc_call_nonblocking`, the
  IPC tasks have internal stacks) and masks interrupts whose code is not in IRAM, so the render task is not running and
  nothing touches its stack until the cache is back. The Library scan and cover tasks run this way already.
- `esp_restart()` from the task is handled by IDF (it moves the stack pointer to internal RAM). SD transfers go through the
  driver's own internal buffer, the display's SPI writes through the CPU.

What the render task reaches, from the firmware's references (every function an instruction of the ELF names, from
`ActivityManager::renderTaskLoop` and all `::render*` functions: 337 roots, 6,075 functions):

| Flash access | Reached from the render task |
|---|---|
| UI language, hyphenation packs, script font | no: mapped at boot on the main task, then read as memory |
| Installing or removing those, `esp_partition_*`, OTA, light / deep sleep | no |
| NVS `cphw`, `ai`, clock floor, screen calibration, wake key, Bluetooth bonds, Wi-Fi | no |
| NVS `devid` (`deviceSecret`, read once a boot; written the first time) | **yes**: `Epub::generateCoverBmp` -> `openProtection` -> `bookkey` for a protected book |

The one hit needs a protected book whose key nobody asked for before; the main task normally did when it opened the
book. The search cannot follow virtual calls and `std::function`s, so it does not prove the rest: hence off.

To try on an X4 Pro with that build (each must end without a restart; `CMD:HEAP` over serial before and after):

1. Open a protected EPUB right after a restart, go to its cover page, and let Today / Library draw its cover.
2. Read an EPUB with a hyphenation pack, a TTF font and images; an XTC book; open every tab, Pokemon, Van Quyen, a Lua app.
3. While a page renders: change a setting, pair a Bluetooth remote, join a Wi-Fi network, sync the clock (NVS writes from
   the other tasks).
4. Install a hyphenation pack and a UI language, then an OTA or SD update (long erases) with the progress screen drawing.
5. Sleep and wake, 20 times; page-turn time against the normal build.

`CMD:HEAP` also prints `render stack spare`, the least the task ever had free: if it stays large, a smaller internal stack
is the safer way to part of the same gain.

### E. X4 Pro: internal RAM lost after a Wi-Fi round (~20 KB measured 2026-12-01) - PLAN 66

Read 2026-12-26 (Arduino core 3.3.11, IDF 5.5.5). The suspicion was wrong: `WiFi.mode(WIFI_OFF)`, which every feature ends
with, does stop **and** deinitialise the driver (`espWiFiStop` -> `wifiLowLevelDeinit` -> `esp_wifi_deinit`), destroys both
netifs and removes its event handlers.

| Allocated by a round | Afterwards |
|---|---|
| Driver, its task, RX / TX buffers, supplicant, PHY | freed by `esp_wifi_deinit` |
| Netifs, DHCP client, event handlers | freed |
| lwIP's task (4 KB stack), `arduino_events` (4 KB), `sys_evt` (2 KB+), their queues: ~11 KB | **stay until a restart**, once: IDF cannot stop lwIP, Arduino never ends its two |
| Closed TCP connections (TIME_WAIT, ~200 B each) | freed by lwIP after 2 minutes |
| TLS, HTTP buffers | freed; from 256 B (mbedTLS: 1 KB) up in PSRAM anyway |
| mDNS (Desk's search for the PC) | `MDNS.end()` right after the query |
| DeskNet task (10 KB stack) | freed when the job ends |
| Bluetooth paused for Desk | its host and controller are freed and started again |

So about 11 KB of the 20 is the framework's one-time price. The other ~9 KB is not explained by reading; the old figures do
not say whether Bluetooth was up for both. The log below settles it.

Ours, fixed:

- **Wi-Fi switched off in Settings:** a screen that asks for Wi-Fi started the driver first and was refused only at
  `esp_wifi_start`. Arduino then sees a radio that never started and never deinitialises it. Now refused at `esp_wifi_init`,
  before it takes anything (all readers).
- **Desk closed while its network job was ending**, or while a job ran on a Wi-Fi an earlier job had kept up: Desk and the
  job each left the radio to the other and it stayed on. One exchange now decides who takes it down (all readers).

Not fixed: `esp_wifi_start` failing by itself (no memory) leaves the driver initialised the same way until a later round
works; Arduino keeps that state private.

Log (X4 Pro, X4 Classic; serial), around every round whichever feature ran it:

    RAM at boot: internal free N largest N
    RAM before Wi-Fi round 1: internal free N largest N
    RAM after Wi-Fi round 1: internal free N (-d) largest N (-d); since round 1 -d / -d
    RAM since boot after round 1: internal free -d largest -d

Arduino creates the framework's network tasks before the first `esp_wifi_init`, so "before round 1" is already without their
~11 KB: only the line since boot shows them ("at boot" is taken at the end of `setup()`).

To measure: Bluetooth off, restart, then 4-5 rounds of Settings > clock sync, back to the same screen each time, waiting
2 minutes before the last. Then the same with Bluetooth on.

| Figure | Expected | Otherwise |
|---|---|---|
| Round 1's own change, and "since round 1" later | about 0 (a few hundred bytes of closed connections) | a loss that stays after the 2 minutes, or grows every round: a leak in the feature just used |
| "since boot" after round 1 | about -11 KB, plus whatever the screens opened since boot keep | clearly more: the part not explained above |
| "since boot" later | the same as after round 1 | as for "since round 1" |

These are worked out from the code, not measured. Use clock sync, not Desk: a Desk job runs in DeskNet, whose 10 KB stack
counts as used while the task lives. A round it starts and Desk ends later reads about 10 KB too good and can hide a leak;
one that ends inside the task reads about 10 KB too bad since boot.

Known, not fixed: a Desk job left running when Desk closes switches Wi-Fi off itself when it ends, if it or an earlier job
had kept Wi-Fi up (`DeskActivity::netTaskEntry`). It does not check whether the next screen has started using Wi-Fi
meanwhile, so it can cut that screen's connection.

### F. Compact glyph tables (all) - dropped (owner, 2026-12-18)

`EpdGlyph` 16 B -> 8-10 B for built-in faces (u8 left/top, u16 within-group offset). Est. -130-170 KB X3/X4 Pro,
~-200 KB Plus (less after A). Touches EpdFontData, fontconvert.py and the renderer; check the .cpfont format.

### G. Smaller i18n key table (all) - dropped (owner, 2026-12-18)

`TranslationKey` (2 x u64 hash, name pointer, id, flag = 24 B) -> 32-bit key hash + id, no name strings in flash:
est. -60 KB. Upstream CrossInk code: merge conflicts later.

### H. Owner's choices (X3 mostly)

- No `-DENABLE_SERIAL_LOG` in release envs: -147 KB (measured on v1.10); crash_report loses its log tail.
- Compile out rarely used upstream features on the X3: Plugins (~85 KB), Nearby sync/transfer (~60 + lib), OPDS
  (~70), KOReader sync (~72), Stats upload (29), WebDAV (16), XTC reader (20), mDNS (40; Desk then needs the PC
  address typed).

### I. Split the X3 image from the X4 (X3; +1.2 MB)

Its own env/image with a 0x770000 limit; CI builds one more C3 image; OTA and SD update pick the file by device type
(`custom_firmware_device_type`) and check the next slot's size before writing. Only if A-H are not enough.

### J. One TLS stack (all; -110-175 KB, large)

OTA (`OtaUpdater`), `HttpDownloader`'s esp_http_client path and the AI client (`src/ai/ai_net`) through wolfSSL's
SecureHttpClient (streaming needed for AI), then drop mbedTLS's SSL layer and the cert bundle (mbedcrypto stays for
Wi-Fi). Last resort.

## Proposed order

A (owner's two choices first) -> C -> D + E -> then F/G only if still short -> H/I/J as decisions.

Status (4 December 2026): C done (3 December); A replaced by the font cut (italics dropped, Plus 14/16 only). Open:
B (the `notoui` set), D, E, F, G; H's "Plugins off on the X3" is not wanted now (owner); I and J not
needed at the current flash use.
