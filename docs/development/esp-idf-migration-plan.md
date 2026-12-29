# Moving the firmware from PlatformIO + Arduino to ESP-IDF

> **On hold (owner, 2026-12-03):** the firmware stays on PlatformIO + Arduino for every device, the Plus included.
> Kept for reference if the limits below come back.

Plan written 2026-12-02. Not started. The owner chose:

- **Staged, ending in pure ESP-IDF.** First the build moves to ESP-IDF with Arduino as a component. Then the Arduino
  APIs are replaced area by area. Arduino leaves last. Every stage must give a firmware that can be flashed and used.
- **Order: Metalio Plus, then X4 Pro, then X3.** The X3 goes last because it is USB-locked and updates only from the
  SD card.
- **Upstream CrossInk is no longer followed.** The fork goes its own way; fixes from upstream are copied by hand when
  wanted. No compatibility layer is kept for future merges.
- **Build with idf.py / CMake**, as inkdesk-metalio does. PlatformIO goes away with Arduino.

## Why

These are the limits hit on 2026-12-02. All of them come from pioarduino's prebuilt Arduino libraries:

- **TCP window.** lwIP's TCP window and send buffer are fixed at 5.7 KB inside the prebuilt libraries. This is why
  Gemini Live stutters on a long answer over a link with 80-150 ms round trips.
- **Failed rebuild.** `custom_sdkconfig` on the Plus rebuilt the IDF libraries with a different component set: TinyUSB
  went missing and the Bluetooth configuration no longer matched. The nested `pio` also uninstalled the platform.
- **Fixed configuration.** RAM placement (Wi-Fi/lwIP/mbedTLS in PSRAM), unused components (Zigbee, RainMaker, modem)
  and per-component optimisation cannot be chosen.

Speed is not a reason: Arduino is a thin layer over ESP-IDF, and the CPU runs the same code either way.

## What exists to build on

**inkdesk-metalio** (`~/inkdesk-metalio` in WSL) is a pure ESP-IDF v6.1 firmware for the same Plus.

- Built with IDF v6.1 (`~/esp/v6.1`, tag commit `fff9895c`) plus `patches/esp-idf/sdmmc-preserve-write-error.patch`:
  `idf.py --preview set-target esp32s31`, then `idf.py build`.
- Its `sdkconfig.defaults` is a known-good base for this board.
- `components/metalio_bsp` is a working IDF board layer. It covers epdiy LCD, TPS65185, TCA9555 keys, FT6336U touch,
  SDMMC + FATFS, TinyUSB MSC through ANA_SW, bq27220/charger, PCF8563, SC7A20H, frontlight, audio over the BT chip's
  UART + I2S, VCOM, and S31 sleep wraps.
- It already carries IDF ports of lib/Desk, lib/Lua, lib/Pokemon, the Pokemon stores and parts of lib/Epub/EpdFont.

**freeink-sdk** has the start of an IDF component: `freeink-sdk/CMakeLists.txt` with a small Arduino shim in
`freeink-sdk/idf/`. See `docs/esp-idf.md` in the SDK. `Wire` is declared there but not implemented.

**Portable code that needs no porting:** `lib/Lua`, `lib/Pokemon`, `lib/Desk`, `lib/AiCore`, `lib/GfxRenderer`,
`lib/InkUi`, expat, miniz, uzlib, PeanutGB, WalnutCGB, ArduinoJson (works without Arduino), JsonSax, ContentProtection.

## Size of the Arduino dependence (inventory 2026-12-02)

| Area | Count | Where | Replacement |
|---|---|---|---|
| `Arduino.h` | ~132 files (src 50, lib 33, sdk 49) | everywhere | own `platform/` header |
| `millis` / `micros` / `delay` | ~155 files | everywhere | `esp_timer_get_time`, `vTaskDelay` behind `plat::millis()` / `plat::sleepMs()` |
| `ESP.*` | ~60 files | `getFreeHeap`, `restart`... | `heap_caps_*`, `esp_restart` |
| `String` | ~38 files | Lua runner, app store, AI key page, Desk weather, SDCardManager | `std::string` |
| `Serial` / HWCDC | 26 files | logging, `UsbSerialFileTransfer`, board files | `usb_serial_jtag` driver + `esp_log`/vprintf hook |
| `Preferences` | 12 files | settings, BT, calibration, `DeviceSecret`, `TrustedTime` | NVS (`nvs_open`...) |
| GPIO / ledc / analogRead / interrupts | ~40 files | `lib/hal`, hardware libs | `driver/gpio`, `driver/ledc`, `adc_oneshot`, `gpio_isr` |
| `Wire` (I2C) | 21 files | BoardConfig PMIC/IOE headers, BatteryMonitor, Rtc, Imu, InputManager, Desk power | `i2c_master` (IDF 5.2+ driver) |
| `SPI` | 8 files | display bus, SD on the X3 | `spi_master` |
| WiFi / NetworkClient | 41 files | `WifiControl`, `HalWifi`, ~25 activities, `ai_xiaozhi`, web servers, downloaders | `esp_wifi` + `esp_netif` behind one `net::` module |
| TLS / HTTP client | SecureNet (wolfSSL over `WiFiClient`), `HTTPClient` in KOReaderSync | | `esp_http_client` + esp-tls (mbedTLS). `HttpDownloader` / `OtaUpdater` already use `esp_http_client` |
| Web server | `WebServer` + `links2004/WebSockets` | CrossPointWebServer, WebDAVHandler, plugin server, Calibre, AI key page | `esp_http_server` (with its websocket support) |
| mDNS / NTP | 3 + 1 files | Desk agent, Calibre, web server; `TrustedTime` | `espressif/mdns`, `esp_sntp` |
| USB MSC | `UsbMassStorage` (Arduino `USBMSC`) | | `esp_tinyusb` (inkdesk's `metalio_usb_disk.cc` for the S31) |
| BLE | NimBLE-Arduino (X3, X4 Pro) | `BleKeyboardHost` | IDF NimBLE through `NimBLEIdf` (already the Plus's) |
| SD | SdFat 2.3.1 through `HalStorage` / `FsFile` (~170 call sites) | | keep SdFat as a component (see decisions) |
| OTA from SD | Arduino `Update` in `SdFirmwareUpdateActivity` | | `esp_ota_*` (already used by `OtaUpdater`) |

**Build steps that are PlatformIO extra_scripts today:**

- **Code generation:** `gen_i18n.py`, `build_web.py`, `share_builtin_tables.py`, `git_branch.py`, the six
  `generate_pokemon_*_build.py`.
- **Library patching:** `patch_wolfssl`, `patch_jpegdec`, `patch_animatedgif`, `patch_pngdec`, `patch_websockets`, `patch_sdfat`.
- **Post-link checks:** `check_firmware_size`, `check_app_touch_gate`, `check_cache_safe_memcpy` (fails an ESP32-C3 / S3 image whose
  `memcpy` is in flash), `rename_firmware`.
- **Plus-only:** `c_std.py`, `check_idf_commit.py`.
- **X3-only:** `patch_arduino_ble_controller.py`.

## Stage 0: preparation

1. Delete the stale generated `sdkconfig.defaults` (a full C3 config for IDF 5.5.2) and `managed_components/` in the
   repo root. `idf.py` would pick them up silently.
2. Vendor the patched third-party libraries as components with the patches applied once, in git:
   SdFat, JPEGDEC, AnimatedGIF, PNGdec, QRCode, ArduinoJson. The `.pio/libdeps` patchers then go away.
   WebSockets and Arduino-wolfSSL are not vendored: they are replaced in stage 2.
3. Turn the generators into CMake custom commands (Python, same scripts, outputs in the build dir), and the post-link
   checks into a post-build step.
4. **Choose the IDF baseline for the Plus: v6.1 tag + inkdesk's SDMMC patch.** Re-validate `lib/hal/S31Sleep.cpp`
   against that commit's `pmu_sleep.c`. Today it is pinned to `94639ab7251`, the commit inside pioarduino's
   libraries.

## Stage 1: Metalio Plus on ESP-IDF with Arduino as a component

- **Project layout.** `CMakeLists.txt` at the root and a `firmware/plus/` target directory, or one project with a
  per-device `sdkconfig.defaults.<device>`. Components:
  - `crossink_core`: `src/`;
  - one component per `lib/*` and per used `freeink-sdk/libs/*`;
  - `third_party/opus` and `esp_websocket_client`;
  - `espressif/arduino-esp32` (4.x, as an IDF component) until stage 3.
- **Configuration.** `sdkconfig.defaults`: inkdesk's, plus our choices:
  - qio flash;
  - TCP window and send buffer 32 KB;
  - Wi-Fi/lwIP/mbedTLS in PSRAM;
  - USB-Serial-JTAG console;
  - Bluetooth as the Plus env has it;
  - `FREERTOS_HZ=1000` as Arduino has it, so timing code does not change in this stage.
- **Link options.** The linker wraps of the Plus env move to `target_link_options`.
- **Partition table.** Keep `partitions_metalio_plus.csv` (vendor offsets, NVS with the panel's VCOM never erased).
  Units in the field were flashed with it.
- **Flashing.** `flash_plus.py` keeps working: app at 0x10000, backup first.
- **Done when** the Plus does everything the PlatformIO build does:
  - reader, Library, Pokemon, Lua apps, Desk, USB Drive;
  - Bluetooth remote, AI text and voice;
  - sleep / standby, OTA from SD.

  Then compare RAM free after boot (today 129 KB internal) and flash size. Gemini Live reading a long passage should
  no longer stutter.

Estimate: 3-5 working days, most of it the build system and the first boot.

## Stage 2: Arduino APIs out, area by area (Plus first)

Each area is one or a few commits, built and tried on the Plus. The order goes from least to most risky:

1. **Platform basics:** `plat::millis/micros/sleepMs`, `ESP.*` to `heap_caps`/`esp_restart`, `String` to
   `std::string`, `Serial`/logging to `esp_log` + the USB-Serial-JTAG driver.
2. **Persistent settings:** `Preferences` to NVS.
3. **Hardware:** GPIO, ledc, ADC, interrupts. `Wire` to `i2c_master` (fills the SDK shim's gap). `SPI` to
   `spi_master`. The Plus board files can follow inkdesk's `metalio_bsp`.
4. **Storage:** SdFat stays (decision below). Its `FS.h` / `Print` / `SPI` edges get small replacements.
5. **Network:**
   - one `net::` module over `esp_wifi`/`esp_netif` (connect, scan, saved networks, stay connected, the Wi-Fi switch);
   - HTTP and TLS through `esp_http_client` + esp-tls;
   - `WebServer` + WebSockets to `esp_http_server`;
   - mDNS and SNTP from IDF.

   This is the largest area.
6. **USB MSC:** to `esp_tinyusb` (inkdesk's code for the S31).
7. **OTA from SD:** Arduino `Update` to `esp_ota_*`.

## Stage 3: Arduino removed; then the other readers

- **Plus.** Remove the arduino-esp32 component and `setup()` / `loop()`, which become `app_main` + the main task.
  Lower `FREERTOS_HZ` only after timing code is checked.
- **X4 Pro (ESP32-S3).** Same components, `sdkconfig.defaults.x4pro`, its partition table. Things to settle:
  - USB MSC through `esp_tinyusb`;
  - NimBLE through `NimBLEIdf`;
  - the IRAM placement of the Game Boy hot path (`WALNUT_HOT`);
  - PSRAM framebuffer;
  - display speed checks for the Game Boy.
- **X3 (ESP32-C3), last:**
  - The new image must boot from the reader's existing bootloader and partition table (OTA writes only the app),
    keep DIO flash and the same flash settings.
  - It must call `esp_ota_mark_app_valid_cancel_rollback()` once it is up. Arduino does that today; a firmware that
    never marks itself valid is rolled back.
  - It must carry the SD-card update itself, tested before it reaches the X3. A firmware that boots but cannot update
    from the card leaves a USB-locked X3 stuck on it.
  - **Try it first on an unlocked C3 with the X3's real partition table:** boot, a forced rollback, then an update
    from the card to the same image.
  - The C3's RAM budget is the tightest: start from today's `firmware_tuned` options and the flash-only BT
    controller.

## Simulator and tests

- **Simulator.** It shims the Arduino API today (crossink-simulator, our fork thebitsworld/crossink-simulator). As
  code moves to `plat::` / `net::` / NVS wrappers, the simulator implements those small interfaces instead of Arduino.
  With upstream no longer followed, the fork becomes ours to change freely.
- **Host tests** (`test/`, 80 stub folders shaped like Arduino and HAL) keep working as long as `HalStorage` and the
  logging API keep their shape. Stubs follow the new headers as each area moves.
- **CI.** Build the three targets with idf.py, run the host tests. The Plus is not built in CI today.

## Decisions still open (owner)

1. **SD storage.** Keep SdFat (one library, ~170 call sites through `HalStorage` unchanged, the X3's SPI SD) or move
   to IDF FATFS/VFS as inkdesk does. Proposed: keep SdFat; it is the smaller change.
2. **TLS.**
   - Proposal: mbedTLS through esp-tls everywhere.
   - wolfSSL is used today by SecureNet and the language-bundle download (pinned by checksum).
   - Dropping it saves flash. On IDF 6.1 it means mbedTLS 4 for every reader, and the `idf6` shim headers already show
     the API changes.
3. **Plus partition table.**
   - Keep ours (vendor offsets) or take inkdesk's (bootloader 0x2000, app 0x20000, littlefs).
   - Proposed: keep ours; a unit cannot change its table without a full flash, which also risks the NVS that holds
     VCOM.
   - inkdesk reads VCOM from the BT chip instead, which is worth checking: if it is right, NVS stops being precious.
4. **FreeRTOS tick.** 1000 Hz as Arduino has it, or inkdesk's 100 Hz (less wake-up overhead, coarser `vTaskDelay`).
   Proposed: keep 1000 until stage 3.

## Risks

- **The network area is the largest piece of work.** Web server, WebDAV, plugin server, Calibre, downloads, OTA and
  KOReader all depend on it, and each has its own tests in the simulator smoke routes.
- **The S31 is a preview target in IDF 6.1.** IDF updates may move the sleep code that `S31Sleep.cpp` wraps.
- **The X3 can be lost** if a firmware without a working SD update is marked valid. See stage 3.
- **Flash.** The X4 Pro was at 95.9% and the X3 at 97.9% when this was written (89.3% and 91.6% since the font cut of
  2026-12-04). Dropping Arduino and wolfSSL should free space, but each
  stage must be measured before the X3 build is attempted.
