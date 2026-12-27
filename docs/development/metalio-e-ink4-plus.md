---
title: Metalio E-INK4 Plus (port notes)
parent: Development
nav_order: 9
---

# Metalio E-INK4 Plus: notes for a possible port

Research notes, collected 21 October 2026, on whether this firmware - and in
particular its Game Boy screen - could run on the Metalio E-INK4 Plus. The port
has since been built and runs on the owner's unit (`pokemon-metalio-plus`, merged into
main): the sections from "Port status" to "Flashing and the first test" describe it; "The device" and
below are the October research. Figures marked *estimate* are back-of-the-envelope
numbers, not measurements.

## Port status (branch `feat/metalio-plus`, started 30 November 2026)

Board support comes from [thebitsworld/reader](https://github.com/thebitsworld/reader), a separate
Metalio Plus firmware with its own UI, whose SDK copy already drives the panel, touch, keys and power.
Its SDK forked from a different upstream point than ours, so only the Plus parts were ported, by hand:

| Piece | Where | From the reader |
| --- | --- | --- |
| Device, profile (1216x684, FT6336U + cover keys, 20% frontlight cap, SDMMC 4-bit, BQ27220, PCF8563) | `BoardConfig.h`, `MetalioPlusBoard.h`, `MetalioPlusLogic.h`, `TouchFrameRing.h`, `TouchResetPulse.h` | translated to English (identifiers, comments, log keys; were `ChamVong.h`, `ChamXung.h`), `uiScale` 1.5 (297 PPI) |
| Panel: epdiy LCD output path, E0470 waveforms, TPS65185 power and VCOM | `libs/display/EpdiyLcd`, `EpdiyLcdDriver.*`, `libs/hardware/BoardMetalioPlus` | as is |
| Volume/Power keys on the TCA9555, cover keys (Home/Back/Next), FT6336U boot reset, register check and repair, reset while running | `InputManager` | lean port: no counters, frame ring or probes |
| One I2C bus for every chip: lock and bus rebuild after a failed read (IDF 6.1 i2c_master bug) | `I2cBusLock.h` (lock on the Plus), Rtc, BatteryMonitor | reworked onto our `I2cBusLock` |
| SDMMC through a fixed 4 KB internal DMA buffer | `SdmmcBlockDevice.cpp` | as is |
| Power-off (pulse train on P1.3), awake with the panel off while USB holds it up | `HalPowerManager.cpp` | as is |
| USB detection from the charger's VBUS status | `HalGPIO.cpp` | new |
| NVS guard (never erase the vendor's NVS; Wi-Fi/PHY namespaces read-only) | `src/platform/PlusNvsGuard.*` | as is |
| Partition table (two 0x7E0000 app slots, vendor nvs/otadata/phy/coredump kept) | `partitions_metalio_plus.csv` | as is |

Build: `pio run -e pokemon-metalio-plus` with PlatformIO Core 6.2.0 exactly (6.2.0.post1 drops the S31
platform). Use a separate core dir so the IDF 6.1 packages stay away from the X3/X4 Pro builds:
`PLATFORMIO_CORE_DIR=~/.platformio-s31`.

### Sleep: light-sleep standby

On battery, sleep is a light-sleep standby after inkdesk-metalio's `metalio_standby.cc` (itself CloudZao
v2.0.83's power policy), in `lib/hal/HalPowerManager.cpp` (`plusStandby`):

1. `enterDeepSleep()` draws the sleep screen, saves the state, writes the frame on the glass to
   `/.crosspoint/plus-glass.g4` and seals EpdiyLcd's glass record (RTC memory; `src/platform/PlusGlass`, as the
   reader's wake path does), shuts the SD card down and puts the panel to sleep (TPS65185 to SLEEP).
2. Frontlight off, SD and panel bus pins driven low and latched, the TCA9555's port 1 left with only the power
   key (and the RTC INT) as inputs, the radio rail (P1.4) cut. P5 stays on (since 2.5.3): cut, as the vendor and
   inkdesk do, the unit drew ~52 mA asleep, kept on ~28 mA (see "Standby drain" below).
3. Light-sleep slices of 10 min, woken by EXT1 on GPIO2 (the expander INT) or the timer.
4. Power: keys restored, radio rail back, GPIO36 (ANA_SW, USB to the serial port) high, then a full system reset through
   the RTC watchdog (`RESET_SYSTEM` keeps RTC memory; `esp_restart()` resets the CPU only and left the USB
   peripheral dead). The boot reopens the book; its first push turns the page with the page-turn waveform (A3
   until 2026-12-04, GL16V since) from the matched glass record instead of a blind black/white clear.
5. After the "Standby before power off" time (default 30 min, vendor and inkdesk default): power-off with the
   pulse train, the radio rail left cut (raising it right before the pulses reset the chip with ESP_RST_PWR_GLITCH
   and the "off" unit came back on, 2026-12-07).

**Standby drain (PLAN 110, owner's unit, 2026-12-07/08).** Measured with the BQ27220 (RemainingCapacity and
AverageCurrent, which follows a change within about a minute):
- Powered off: ~0.7 mA (1198 -> 1183 mAh over ~17 h): the board leaks nothing worth chasing when off.
- Light-sleep standby with P5 cut: ~52 mA; deep sleep (20 s ticks) the same, awake with the same parking 101 mA: the
  chip is not the load.
- Standby load probe (`CROSSINK_STANDBY_PROBE`, branch test/plus-standby-probe, kept unmerged): 60 s slices, the
  gauge read into an RTC ring at every wake, one change per 3 slices, written to `/.crosspoint/standby-probe.csv` at
  the next boot. P5 kept on: 28-29 mA, P5 cut 52 mA in all four rounds. Nothing else moved it by more than 1-3 mA:
  FT6336U deep sleep, SC7A20H power-down, TCA P1.2 low, the Bluetooth UART / I2S / 4G pins low, SD pins floating,
  ANA_SW low, GPIO6/7 low (29), the radio rail kept on (26). The ~28 mA left is out of the firmware's reach.
- `/.crosspoint/boot-log.csv` (every Plus build): one line per boot with the reset reason (r1 power-on, r14 power
  glitch), whether a standby came before (`standby=1`), how it ended (`result` 1 Power, 2 power-off deadline, 4 Desk
  tick) and `err=ff0` once it reached the power-off pulses.

**Board revision.** This build is for the V1.4 boards only: the panel's MODE line is driven on GPIO19, and GPIO36 is
taken as ANA_SW (the USB data switch) and driven high at boot, as the vendor firmware and inkdesk-metalio do. On a V1.2
board GPIO36 is the panel's MODE line instead (thebitsworld/reader's rules therefore never touch it). The user's
unit is V1.4 by both signs: the panel draws with MODE on GPIO19, and driving GPIO36 high brought USB back after a
standby wake (30/11).

With USB in, sleep still powers off and stays awake with the panel off. No idle CPU down-clock on the S31:
`setCpuFrequencyMhz()` froze the unit (the reader measured it); a safe one needs `esp_pm`, absent from the prebuilt
libraries.

The IDF in the Arduino libraries (release/v6.1 `94639ab7251`) lacks two S31 light-sleep fixes, added by linker
wraps in `lib/hal/S31Sleep.cpp`: the MPLL analog init before its calibration (Espressif `9726078b`) and the PMU
PSRAM clock handoff (PSRAM to XTAL before the sleep, back to MPLL after). `scripts/metalio_plus/check_idf_commit.py`
stops the build on another IDF commit. `esp_timer` does not advance through these sleeps: standby time is read on
the RTC clock.

The last standby is printed 10, 30 and 60 s after the wake (`Plus standby report`: reset reason, slices, seconds
asleep, wake cause, result, timer and stray wakes). Measured 30/11: Power wake by EXT1, about 1 s to the page, no
flash. Still to measure: standby current over a night, and how often a slice ends on a stray wake.

Left out for now: the Game Boy (its IRAM hot path and speed presets are S3/UC8279-specific; the per-pixel pulse
scan below is the real goal there), the charger/gauge writes the reader keeps behind flags.
Bluetooth (on IDF's own NimBLE host through `NimBLEIdf`; not yet tried with a remote on the unit) and USB Drive came
later (2026-12-01/02); a user VCOM setting came on 2026-12-04 (Panel VCOM, below).

**Clock (PCF8563).** The Plus has no backup cell for the RTC: a long Power hold to escape a hung screen cuts it, and
Today then hides the clock, reading and weather cards until the clock is synced (Settings: Sync Date/Time). Since
b28c8cf04 the SDK's `Rtc` `set()` clears Control_status_1's STOP bit after writing the time (a halted clock runs again
after a sync; a
failed clear returns false), and `now()` refuses a frame whose fields are not BCD or out of calendar range (a read at
390 kHz with no bus error once decoded to day 45), logging `APP rtc bad_bcd` at most once a second.
BoardMetalioPlus `test_rtc` covers both.

**Installing.** The unit must already be on the two-slot table (the reader's `scripts/plus/plus.py
two-slots`, over the cable, once). Never write a full flash image or erase flash: NVS holds the panel's
VCOM calibration.

### Pixel lookup, pixel clock, deep sleep, CPU clock (branch feat/plus-hw, 2026-12-05; nothing tried on a unit)

PLAN items 14-17. Everything that changes the unit's behaviour is off by default: a setting or a build flag.

**Upstream PRs compared (FreeInk SDK #166, CrossPoint #4277, both open 2026-12-03).**

| | FreeInk SDK #166 / CrossPoint #4277 | ours (EpdiyLcd, BoardMetalioPlus) |
|---|---|---|
| epdiy | a submodule, Free-Ink/epdiy branch `esp32s31` (2.1.3 + the vendor's S31 port), vendor waveforms through `epd_hl_*` | our own trimmed copy (vendor + mogo LCD path), manufacturer tables E0470 GL16V / GC16 48 |
| Line queues | 104 rows per producer in internal RAM (vendor 128; the 192-row prefill needs 96) | 344 rows each in PSRAM, prefill 400: a whole frame between the two, so the feeders may lag |
| Lookup | `EPD_LUT_64K` = an S31 pixel-pair table expanded from the 1K one each phase (~21 us a row against ~37 us; 34 us is a feeder's budget at 20 MHz) | 1K lookup (C stub); the pair lookup now behind `FREEINK_EPDIY_S31_PAIR_LUT=1` |
| CPU | 320 MHz set once at boot (`setCpuFrequencyMhz(320)` in HalPowerManager::begin): "the producers keep the stream fed only at 320" | 240 MHz (Arduino default); never changed while running unless CPU power saving is on |
| Fault | a line-stream fault redraws the frame once; still failing, the next frame drives every pixel | the same (N058 push again, then the clean pass), plus the pixel-clock backoff below behind a flag |
| Sleep | power-off pulses; if they fail, deep sleep woken by EXT1 on GPIO2 after `prepareKeyWake()`, stray wakes sleep again at the top of `setup()` | light-sleep standby, now also a deep-sleep standby (below); no RMT fix in the PRs |
| Light sleep | "not usable yet": PSRAM frame buffers came back corrupted on IDF 6.1 | works since 30/11 through `lib/hal/S31Sleep.cpp` (the vendor's S31 sleep fixes) |
| UI scaling (#4277) | CrossPoint's scaled fonts and layouts for the 1216x684 panel | not needed: the Inkdex UI sizes per device (`ink::Theme`, `px()`) |

Brought over: the pair lookup (behind its flag: 64 KB of internal RAM, which the Plus needs for Wi-Fi + TLS, and our
PSRAM queues already absorb the feeders' lag; the page-turn wipe's stagger runs only on the 1K table, so with the
flag on the wipe is skipped). Not brought over: 104-row internal queues (ours are in PSRAM on purpose), 320 MHz at
boot (would need the MSPI handling below for nothing measured; worth a try if `[EPDF]` ever shows underruns again).
`epd_pair_lookup_selftest()` checks the pair table against the 1K lookup for every pixel pair
(`freeink-sdk/libs/display/EpdiyLcd/test/host/run.sh`, test_pixel_order).

**Pixel clock backoff (`FREEINK_EPDIY_PCLK_BACKOFF=1`, build flag, default off).** After a scan fault (`[EPDE]`, an
underrun or a short frame) the push again and the frames after it run at a slower LCD clock, then the clock goes back
to 20 MHz after a cooldown of 1 min, doubled on each fault (up to 30 min); 50 good frames at 20 MHz forget one step
(`EpdiyPclkBackoff.h`, host test `test/plus_pclk_backoff`). The idea is mogo-e4p's (20 -> 12 MHz; its licence is
non-commercial, nothing copied). 12 MHz does not fit our line: CKV is an RMT free run in 0.1 us ticks, and 340 clocks
at 12 MHz is 28.33 us, so the gate clock would slide every row (LINE_TIMING_MISMATCH); the policy takes the fastest
clock at or below 3/4 of 20 that keeps whole ticks and a whole 160 MHz divider: 10 MHz (34 us a line). Each phase then
lasts twice as long, a drive the waveform tables were not timed for - judge the glass on a unit before turning it on
for everyone. Logged as `[EPDE] pclk 20 -> 10 MHz (backoff level n, cooldown s)`.

**Deep-sleep standby (Settings > System > Device > Standby type: Light sleep / Deep sleep, default Light).** Deep sleep:
the same parking as the light standby, then `esp_deep_sleep_start()` woken by EXT1 on GPIO2 (any low; GPIO2's RTC
pull-up kept) or the timer at the "Standby before power off" deadline (none for Never). Every wake is a fresh boot;
`plusDeepStandbyBoot()` (HalPowerManager::begin, before the panel and the card start) reads the RTC record: Power down
-> a standby wake (result 1, the book and the glass record come back as after the light standby's restart); the
deadline -> power-off; anything else (the RTC INT, the accelerometer's INT1 on the same line, a bounce) -> park and
sleep again (counted as `stray`). A reset that is not a deep-sleep wake ends it as an ordinary boot. The standby report
line has `deep=2` after one. Since 2.5.1 Desk's battery ticks deep-sleep too (`plusDeepStandbySleep(true, tickMs)`, deep = 3:
the timer wake goes on as a tick, result 4; the light-sleep tick stays as the fallback), and every standby cuts the
radio rail TCA P1.4 (`plusRadioRail`: Bluetooth chip, amplifier, 4G) - the owner's Desk log of 2026-12-06 read ~55 mA
average, ~45 mA of it asleep. Desk's tick lines log `p/z/t/y/d` (the standby record) and the drawn lines `-a` (ms awake). Mikeung/metalio-4plus-firmware (MIT) found that
after a deep sleep the S31's RMT memory stayed powered down even across chip resets, so CKV (GPIO40) never toggled and
the panel stayed blank while every draw reported success (their PATCHES.md #35); `rmt_compat.c` now forces it on
whenever the RMT clock is enabled (`RMT.sys_conf.mem_force_pu`, `HP_SYSTEM.sys_rmt_mem_lp_ctrl` force_ctrl=1 / lp_en=0,
`peri_mem_clk_force_on.rmt_mem_clk_force_on`), on every boot. To try on a unit: drain over a night against the light
standby, the wake time (a full boot, ~2-3 s?), the panel after the wake (the RMT fix), that the book and its page come
back, that stray wakes go back to sleep (report line), and that the deadline powers off.

**CPU power saving (Settings > System > Device > CPU power saving, default off).** The vendor's policy
(CloudZao/Metalio-E-INK4-Plus v2.0.86 `main/sysmgmt/power/policy/power_policy_cpu.cc`, MIT): three states - critical
work (display refresh, network, audio) 320 MHz, active (input within 1.5 s) 320, idle 53 MHz in its Normal mode -
applied through `esp_pm_configure(min = max = target)`. What explains our freeze (240 -> 80 MHz froze the unit 2-4 s
later, a white screen after raising it again): Arduino's `setCpuFrequencyMhz()` switches only the CPU clock, while
esp_pm's `do_switch()` also puts the MSPI into its low-speed mode first
(`esp_clk_utils_mspi_speed_mode_sync_before/after_cpu_freq_switching`). On the S31 the AXI bus follows the CPU clock,
and below 3/4 of the PSRAM clock / 4 (PSRAM runs at 250 MHz here, so below 188 MHz) MSPI writes overflow: PSRAM - the
frame buffers and epdiy's line queues - is corrupted. The prebuilt Arduino S31 libraries leave `CONFIG_PM_ENABLE` out,
so esp_pm itself is unavailable; `s31SetCpuFrequencyMhz()` (HalPowerManager.cpp) makes the same two calls around
`setCpuFrequencyMhz()`. Differences from the vendor: our normal clock stays 240 (not 320), the idle clock is 80 (not
53), "idle" is the main loop's existing second without input, critical = a `HalPowerManager::Lock` (every render),
Wi-Fi, or the speaker/headphones path open (`plusaudio::isOpen()`); at 80 MHz flash and PSRAM run in the low-speed
mode (20 MHz), so anything that runs in the background then is slow. Pure logic and the MSPI threshold:
`lib/PlusPower/PlusCpuPolicy.h`, host test `test/plus_cpu_policy`. To try on a unit: turn it on, leave a book idle for
minutes and page on (the log prints `Plus CPU 80 MHz` / `240 MHz`), then the same with the card busy (library scan),
read aloud and USB Drive; watch for a freeze or garbage in a page.

### Read aloud (offline TTS)

Ported from EchoPoint (hva-org/echopoint, `feat/metalio-eink4-plus` a4238f4), Plus only (`-DCROSSINK_TTS=1` in
`pokemon-metalio-plus`). Reader drawer > More: Start / Pause / Resume read aloud, Stop, Go to reading position (shown
when the view left the speech), Read aloud settings (voice Auto / English / Vietnamese / Vietnamese + English, size
S or M, speed 0.75x-2x, highlight underline / light shade / dark shade / off). Auto reads a book tagged (or written
in) Vietnamese with the Vietnamese + English voice, anything else with the English one.

- **Files on the card**: EchoPoint's release zip folder as is: `/voices/vtts-*.vtts` (six voices) and
  `/voices/lex_en.bin` (1.86 MB English word list, needed by the English and Vietnamese + English voices only). No
  flash import: the voice and the word list are read into 16-byte aligned PSRAM when a session starts (a few
  seconds) and freed when it ends.
- **Code**: engine in `third_party/vtts`, `third_party/sonic`, `third_party/ReadAloudText`
  ([README](../../third_party/vtts/README.xteink-pokemon.md)); service `src/audio/ReadAloudService.*` (synthesis task
  on core 0, vtts's PIE worker on core 1 at priority 1, output task feeding `plusaudio` with 0.4 s queued); reader side
  `src/activities/reader/ReadAloudReader.*`, `ReadAloudPageWords.*`, `ReadAloudSettingsActivity.*`; settings
  `readAloudVoice/VoiceSize/Speed/Highlight` (category-less, on the web settings page too).
- **Behaviour**: starts at the page shown, a sentence at a time; the page turns when the speech reaches the next
  page; a page turn by hand only moves the view. Sentences come from the chapter on screen only; at a chapter's end the
  follower opens the next chapter. Reading goes on under the drawer and the settings, stops when the book closes or
  the reader really sleeps; while it speaks the idle timer does not sleep the reader (paused after 3 h without input). The
  AI's spoken answers and the voice assistant stop it before they take the speaker.
- **Screen off** (`src/activities/reader/ReadAloudPower.h`, decisions in `ReadAloudScreenOff.h`, host test
  `test/readaloud/ReadAloudScreenOffTest.cpp`): a Power press or key set to Sleep, or a short Power press with no action
  set, while the voice speaks does not sleep the reader. The reader activity stays current because only its `render()`
  loads and builds chapters for the voice; it draws one lock screen (HALF) and from then on loads, saves the place and
  counts reading time without drawing. The light goes out (`SETTINGS.frontlightOn` is not touched) and Bluetooth keys,
  touch, tilt and rotation do nothing. A menu or settings screen over the page is closed first, as the Home/Reader
  shortcut does, and the light goes out once they are gone (the light panel saves the light it finds); a short press with
  no action set is Confirm there and in the quick-actions popup, and stays Confirm. Any Power press, short or long and
  whatever it is set to (Quick Lock too), leaves the mode: light as it was, page at the spoken sentence, HALF. Ignored
  input gives no buzz and resets neither the idle timer nor the 3 h limit. A gap in the speech (chapter change, build)
  counts as speaking for 60 s. After the voice ends, fails or is paused by the 3 h limit the lock screen stays and the
  idle sleep follows (with Sleep opens Desk, Desk opens with the light still out). A reminder that comes due ends the
  mode and shows; when nothing is pressed for 3 minutes and the voice still speaks, it closes and the screen goes off
  again. Other alerts (a read aloud error) wait until the screen is on, and are lost if the reader sleeps first.
- **Measured on the unit (2026-12-03)**, English S voice, 1x, an English EPUB: load 3 s (model 1.2 MB, word list
  1.86 MB, arena 1.2 MB, about 4.8 MB of PSRAM in all); internal RAM about 106 KB free while it speaks; 34 sentences,
  no underrun. The highlight repaints cost the synthesis: `rtf` (synthesis time / speech time) is about 0.45 while
  the drawer covers the page and 0.85-0.95 with a repaint per sentence, and the speaker's I2S blocks arrive 40-46 ms
  late during each repaint. 1x keeps up; faster speeds with the highlight on may not. Not yet judged by ear (stutter
  during a repaint), and not tried with Vietnamese books or the M voices. Without `/voices/` the screen says which
  file to copy.

### USB Drive

Library > More > File Transfer > USB Drive: the card as a disk on the PC (Arduino TinyUSB MSC on the S31's OTG,
`lib/hal/PlusUsbRoute.h`). The prebuilt TinyUSB is trimmed at link time to the MSC class
(`scripts/metalio_plus/trim_tinyusb.py`, 41 KB of internal RAM back). Measured 2026-12-03: the drive appears in
about 2.5 s, 12.6 MB copied in 5.8 s, eject -> restart -> COM port back in 2 s to 45 s (Windows' re-enumeration
varies). An eject that Windows sends again succeeds, and after it the card reports no medium (SDK `UsbMassStorage`,
marked `xteink-pokemon:`). "The drive is busy" on the first eject comes from Windows (an Explorer window on the
drive, a flush still running), not from the reader.

### USB-C earbuds (built 2026-12-05; plays on the owner's unit since 2026-12-06)

**Tried on the unit 2026-12-06** (UGREEN CM720 USB Audio, VID 2b89 PID 64ec, UAC2, high speed, 48 kHz 16-bit stereo,
config descriptor 285 B): test tone, read aloud and an audiobook play through it; unplugging ends the session cleanly
and the COM port comes back without a restart. Audiobooks at 1.5x crackled now and then (one session: 8 underruns and 3
skipped packets in ~100 s): see "Crackle and stumbles under load" below. Two bugs found on the way, both fixed (22ddc569f):

- **No device ever enumerated.** The S31 framework is built with `CONFIG_USB_HOST_ENABLE_ENUM_FILTER_CALLBACK=y`; with
  no `enum_filter_cb` in `usb_host_config_t`, enum.c 1.5.0 cancels every device at SELECT_CONFIG ("Canceled
  enumeration of the device 0x64ec:0x2b89, configuration value=1"), retrying every ~2.5 s, and the screen says "No
  earbuds found" after 10 s. PlusUsbAudio's `enumFilter` takes every device in its first configuration.
- **The crash** ("System crash", no reason, task IDLE0, MCAUSE 5 at address 0, `proc_req_callback` usb_host.c:347 from
  hcd_dwc `intr_hdlr_main`): every session that ended (here after "No earbuds found") ran `usb_host_uninstall()`, which
  powers the root port off and clears `p_host_lib_obj` right after; the port's interrupt arrived after that. The
  teardown now calls `usb_host_lib_set_root_port_power(false)` while usb_lib still handles events, waits 200 ms, then
  uninstalls (its own root stop is then a no-op). The owner's first report ("crashed in read aloud") was this crash:
  read aloud was only what ran when the 10 s wait ended.

Diagnostics kept (the serial console is gone during a session):

- **Session log** `/.crosspoint/usb-audio-log.txt` (appended per session, cut at 64 KB): the host library's ESP_LOG
  lines (the framework's maximum level is ERROR), every enum.c line at all levels (its ESP_LOG macros call
  `xpg_usb_enum_log`), the DWC registers GOTGCTL/GUSBCFG/GINTSTS/HPRT every second while waiting and every 10 s while
  playing, a health line every 5 s (ring, PlusAudio's queue, servo trim, underruns, cuts, skipped, the longest wait
  between transfer callbacks and between producer blocks, internal RAM, battery mA). HPRT reads 0x1000
  powered and empty, 0x21401 a full-speed connect, 0x1005 enabled at high speed, 0x1901 in reset.
- **Reset report**: a reset in the middle of a session (or any brownout) leaves stage, RAM, battery current and the
  counters in RTC memory; `captureResetEvidence()` (before HalSystem::begin clears the log ring) and `begin()` append
  them and the last 16 log lines to `/crash_report.txt`.
- Read the files with `CMND T` over serial at Home; from Git Bash set `MSYS_NO_PATHCONV=1`, else `/crash_report.txt`
  becomes a Windows path and the reader answers ERR:fopen.

**Crackle and stumbles under load (2026-12-06, 50cf518c0).** The owner played audiobooks at x1.5 and x2 while
browsing menus. The health lines showed three things in turn:

- The clocks barely drift: in calm stretches the servo settles within +-500 ppm. A drift servo (`uac::DriftServo` in
  lib/UsbAudio/UacResampler.h, PI on the ring's fill, trims the resampler by up to 0.5%) keeps the ring near 100 ms
  anyway; host test with +-0.45% drift and 300 ms stalls.
- The heavy crackle that faded by itself: the panel's feeders (`epd_prep`, configMAX_PRIORITIES - 1, one per core)
  spin while their line queue is full, so nothing below them runs on either core for a whole refresh (~0.7 s). The
  USB tasks went without CPU, the DAC ran dry, the ring overfilled to ~290 ms and was trimmed a frame a packet (1 in
  6) for seconds. Now the USB tasks run at the feeders' level (time-sliced: longest callback wait 5 ms), 8 transfers
  are in flight, and an overfull ring is cut back to the target once.
- What is left, stumbles while switching screens nonstop: the audiobook decoder (priority 5) gets too little CPU
  under the feeders; PlusAudio's queue (now 4 s, the audiobook keeps ~3 s) drains from ~2.5 s to 0 over 20-30 s of
  constant switching. Raising `audio_io` did nothing (its "producer wait" is an empty play queue). Letting a feeder
  sleep one tick when its queue is full was tried (no stripes on the panel) but changed little, and the owner chose
  to leave the panel driver alone. Accepted for now (owner: normal use does not switch screens that fast).

**Output chosen at playback (2026-12-06, owner's choice).** `src/platform/PlusAutoOutput.*`: before audiobooks and
read aloud open PlusAudio, `plus_auto_output::choose()` probes USB-C (`plus_usb_audio::probe()`: the boost on, 2.5 s
for a device; nothing found, or a charger/PC on the port, ends in Off without an error on the screen), then connects
the saved Bluetooth headset (10 s), else the speaker. Neither can be seen while idle: a dongle needs 5 V to show up,
headphones link only in the chip's mode 2. The AI does too (built 2026-12-06, not yet tried on the unit): AiSpeaker
(spoken answers) as it starts, while the first sentence is fetched; the voice assistant USB-C only (mode 2 has no
microphone), before its TLS connect so the USB host takes its internal RAM first - internal RAM with the USB host,
Wi-Fi and TLS together is still unmeasured. The AI's tasks have PSRAM stacks, so a failed Bluetooth try goes back
through `plus_headset::stopTrying()` (useSpeaker() without its NVS write).

Sound output also has **Play a test tone** (2 s, 440 then 660 Hz, through whatever plusaudio drives): the serial
`CMD:AUDIO TONE` cannot reach a unit whose port is on the earbuds.

Settings > System > Device > Sound output (was "Bluetooth headphones") > USB-C earbuds: digital USB-C earbuds or a
USB-C DAC dongle (USB Audio Class 1 or 2). A passive USB-C-to-3.5 mm adapter cannot work: the board has no analog
path or CC detection on the port, so nothing enumerates (the screen says so). `CROSSINK_USB_AUDIO` in
`pokemon-metalio-plus` (and the Plus simulator, a stub for the screen); `src/platform/PlusUsbAudio.*`. Plan after
mzhBIT/MyPaperS31 (docs/S31_USB_AUDIO.md, docs/USB_AUDIO_OUTPUT_DESIGN.md there; the repo has no licence, so its docs
and register map were read and nothing was copied; its `uac2_host` is MIT but not used).

- **Power: the owner's one charger exception.** The port gets 5 V from the CX25601N's OTG boost. Allowed writes
  (MetalioPlusLogic.h `CHARGER_OTG_FIELDS`, host-tested): 0x0A [7:4] / 0x0B [3:0] OTG current (20 mA steps, 1000 mA),
  0x0C [7:6] / 0x0D [4:0] OTG voltage (80 mV steps, 5040 mV), 0x16 [5] EN_CHG [4] HIZ [1:0] I2C watchdog, 0x18 [6]
  EN_OTG. Nothing else of the charger (VREG, ICHG, IINDPM, the BATFET bit 0 of 0x18) and nothing of the gauge.
  Every write goes through BoardMetalioPlus `chargerOtgWrite` (whitelist check, read-modify-write of the masked bits,
  read back). On: charging/HIZ/watchdog off, limits, EN_OTG, 30 ms, then EN_OTG read back and VBUS_STAT 7 (or 0),
  else rolled back. Off: EN_OTG off first, the saved limits, HIZ/watchdog as saved, charging on. Refused (screen:
  Owner (2026-12-05): HIZ and the I2C watchdog off while it plays are approved as part of the exception (without
  them the charger could reset and cut the boost mid-play); both are restored when it stops.
  "Unplug the charger or PC cable first") when VBUS_STAT reads an input, the gauge reads charge current (VBUS_STAT
  reads 0 with a cable in on the Plus), or the USB-Serial/JTAG sees a PC; while it runs the charger and gauge are
  polled every second and a cable or charge current ends it. A boost found on at boot (reset during a session) is
  switched off with charging on (`chargerOtgOffAtBoot`). The image's stamp reads `PLUS-WRITES:gauge=0;charger=otg`;
  `flash_plus.py`, the web flasher and release.yml accept exactly that besides `charger=0`. The watchdog bits follow
  MyPaperS31: with the charger's I2C watchdog running and never kicked, it would reset the charger (boost off)
  mid-play.
- **Port.** ANA_SW (GPIO36) low = the OTG controller (`plusUsbRouteToOtgHost`, lib/hal/PlusUsbRoute.h), high again
  afterwards (`plusUsbRouteHostBackToSerial`, no restart, unlike USB Drive). The serial console is gone while it
  runs: the last line before the switch is "USB-C to the earbuds now: the serial console stops here", with internal
  RAM free. Exclusive with USB Drive (`stopForUsbDrive`: USB Drive stops it and refuses it until its restart).
- **USB host.** IDF's USB Host library 1.5.0 (prebuilt in the S31 Arduino libs, `libespressif__usb.a`), interrupt
  LEVEL1 without IRAM (MyPaperS31: the IRAM flag fails with this library's handler in flash). Its enumeration reads
  configuration descriptors of at most 256 bytes (sdkconfig `CONFIG_USB_HOST_CONTROL_TRANSFER_MAX_SIZE`), too short
  for a headset with a microphone and buttons: `third_party/esp_usb_enum` is esp-usb's 1.5.0 `enum.c` (0ebd996,
  Apache-2.0) with 1 KB, linked ahead of the prebuilt one (PlusUsbAudio references its `xpg_usb_enum_ctrl_max`; the
  "host up" log line prints it: 1024 means ours was linked). Tasks: `usb_lib`, `usb_audio` (client and transfer
  callbacks), `usb_audio_ctl` (start/stop/plug state machine).
- **Device.** `lib/UsbAudio/UacDescriptors.h` (host test `test/usb_audio`): the playback alternate with an
  isochronous OUT data endpoint and Type I PCM, preferring stereo, 16-bit, then 32/24; UAC1 rates from the format
  descriptor (48k, 44.1k, ... preferred), UAC2 rate through the clock source behind the terminal (CUR 48k, then
  44.1k, 96k, 32k, 16k, read back). SET_INTERFACE, rate, then 4 isochronous transfers of ~4 ms (`PacketClock`
  carries 44.1 kHz remainders) kept in flight. Asynchronous endpoints are fed at the nominal rate (the feedback
  endpoint is not read): expect a rare click on such DACs. No hardware volume (Feature Unit) yet.
- **Sound.** PlusAudio keeps its API and its I2S loop (the chip's I2S clock paces it, and the microphone still works):
  with USB routing on, the speaker gets silence and the amplifier stays off, the samples (volume curve x 0.2, -14 dB:
  a DAC's full scale is far louder in the ear than the speaker) go to `pushMono`: a 32-tap, 128-phase windowed-sinc
  resampler (`UacResampler.h`, image -49 dB at 6 kHz in the host test) to the device's rate, duplicated to stereo,
  into a 400 ms PSRAM ring. The transfer callbacks take from it; empty = silence until 40 ms are queued again; over
  160 ms one frame a packet is dropped (the I2S and USB clocks drift). `playFinish` also waits for the ring.
- **Ends.** Unplugged (DEV_GONE), the row tapped again, Speaker, a Bluetooth search/connect, sleep and standby
  (`enterDeepSleep` stops it before the standby, which would otherwise see our 5 V as a cable), USB Drive, and
  `esp_restart` (a shutdown handler: boost off, cable back). After a failure the screen says why and the speaker plays.
- **Other readers of STATUS1.** The battery page and `HalGPIO::isUsbConnected` (PlusBatteryLogic.h `inputFromStatus1`)
  already count VBUS_STAT 7 as OTG, not a cable; the standby and the USB hold in HalPowerManager.cpp now do too.
- **Build (2026-12-05, test build):** Plus flash 89.6% (7,396,310 B), static RAM 36.3%; esp_usb_enum's `enum.c.o`
  linked, the prebuilt one not (firmware.map); stamp `PLUS-WRITES:gauge=0;charger=otg;...`.
- **Memory.** USB host and the transfers take internal DMA RAM (the HCD's buffers, ~1 KB enumeration buffer, 4 x
  ~0.8 KB transfers at 48 kHz stereo); the ring and the resampler's output are in PSRAM, its coefficients (8 KB) in
  the default heap (PSRAM above 256 B on this env). The log prints internal free / largest block when the host is up
  and when streaming starts.

To try on the unit, in order (a test build, `CROSSINK_SERIAL_INPUT`; the console goes away at step 2, so read the log
up to "the serial console stops here" and use the screen after):

1. **5 V on the port first**, nothing plugged in: Sound output > USB-C earbuds with no cable; measure VBUS on a
   USB-C breakout (or a USB power meter) at ~5 V; it lasts 10 s, then "No earbuds found" and the boost goes off
   (VBUS back to 0). Before that, with the PC cable in, the row must refuse ("Unplug the charger or PC cable
   first"); and with a charger (no data) too - check that the gauge current refusal catches it.
2. **Enumeration**: a known UAC1 dongle (a C-Media one) plugged in before tapping: the screen shows its name and
   "48000 Hz, 16-bit, 2 ch". Then a UAC2 one (Apple's USB-C dongle or similar). Unplug -> "Unplugged: back to the
   speaker"; plug the PC cable back -> the COM port returns (if it does not without a restart, note it).
3. **Sound**: read aloud, an audiobook, an AI answer through the earbuds; volume keys; level (-14 dB cap). Listen
   for clicks during page refreshes (the panel's PSRAM traffic against the transfer callbacks).
4. Sleep while playing, wake: no boost left (charger CTRL3 bit 6 clear: `CMD:BOARD` shows the charger registers);
   battery drain while playing (gauge current in the log).



The two side keys are Up/Down (TCA9555 P1.0/P1.1). In a book they turn pages, or step the speaker volume by 10%
with Settings > Controls > Side buttons > "Side keys in a book: Volume" (`plusSideButtons`,
`ReaderButtonShortcuts`; no toast yet). The quick panel (top-edge swipe) has a volume slider with -/+; Settings >
System > Device > Speaker volume holds the value. The AI screens use Up/Down as volume keys too.

### AI on the Plus

Ask AI (text; Gemini, ChatGPT, Claude) reads its answers aloud through cloud TTS; the voice assistant (Apps >
AI assistant, or Ask AI > "Talk to the assistant about this page") talks through xiaozhi, Gemini Live, OpenAI
Realtime or Claude with a borrowed voice. Both share one system prompt (`AiSystemPrompt` in `lib/AiCore`): no length
cap, full diacritics, no greeting, CJK only romanised (the UI fonts have no CJK). Tried 2026-12-03:

- **xiaozhi reads a book.** xiaozhi.me holds its own role prompt; the device only gives MCP tools, so tool
  descriptions and results carry the reading rules. `get_current_page` returns the open page; with part "next" the
  EPUB's text from right after the page's last words (`aitools::loadAfterPage`), then part by part into the next
  chapters. xiaozhi calls "next" by itself and read three minutes on without a word from the user. Until 48ac64b7b the
  device never answered xiaozhi's MCP messages at all (a branch-order bug), so no tool ever worked with xiaozhi.
- **Weak Wi-Fi.** A voice send over 5 s ends the session with "The network is too slow" (one frame once took 3.5 s
  and the session then sat ~50 s, looking frozen). Gaps of up to ~10 s inside an answer came from the xiaozhi server.
- **Answers read aloud** redraw the page at most every 3 s while speaking (each refresh stalls audio and network
  ~0.7 s) and send the queued sentences in one TTS request. Not yet judged by ear.
- Gemini quotas: `gemini-flash-latest` answered 503 (overloaded) at times; `gemini-flash-lite-latest` worked. Live
  (voice) models are a separate list; flash-lite is not one.
- Test builds (`CROSSINK_SERIAL_INPUT`) log each tool call and what xiaozhi heard and said (`[VDIAG]` lines).
- **Device tools** (`AiDeviceTools` in `lib/AiCore`, the same list for xiaozhi MCP, Gemini Live and ChatGPT
  Realtime; run on the app task by `AiAssistantActivity::runTool`, code in `aitools::` and the pure parts in
  `lib/AiCore/ai_tool_text.*`): get_current_page, get_time, get_weather, get_selection, add_note, and since
  feat/assistant-tools (5 December, not yet tried in a session) `lookup_word` (the dictionary the reader uses for
  the last book, else any installed one; stem variants and alternate forms; the entry as ~700 bytes of plain
  text), `pomodoro` (start with minutes / pause / stop / status of Desk's timer, now one shared instance
  `desk::sharedPomodoro()` that keeps running when Desk closes - only Desk's page tells when a round ends),
  `list_books` (filter all / reading / unread / finished, query, limit 20 up to 40; numbered lines with author,
  progress and state; unread / finished stop after 4 s on a large library) and `open_book` (by title, folded and
  scored by `AiTitleScore`, or by its number in the last list; opens once the answer has been spoken).
  Integer arguments are taken as text too ("25").

### Ask AI on less quota (PLAN 105, 106; branch feat/plan-ai, 2026-12-06, built, NOT yet tried with keys or on a unit)

- **Answer voice** (Settings > System > AI, `AiConfig::AnswerVoice`, NVS `ai/avoice`): Automatic (default: the
  reader's voices when `READ_ALOUD.prepare` finds them for the AI language), On the reader, AI service. The reader's
  voice is `src/ai/ai_local_voice.*`: `READ_ALOUD` driven from `AiAnswerActivity::loop`, sentences cut with
  `SentenceSplitter`, Vietnamese / English by `detectFromText` on the first ~300 bytes (else the AI language),
  voice and size from the Read aloud settings (`ReadAloudReader::voiceFor`). Missing voices with "On the reader":
  the answer says so and the AI service's voice reads it when it can. A kept (cached) answer is read only by the
  reader's voice.
- **Kept answers** (`lib/AiCore/ai_cache.*`, `src/ai/ai_answer_cache.*`): key = FNV-1a 64 of vendor, model, system
  prompt (holds the language) and the question (holds the book, the page or passage, the task, a typed question);
  `/.crosspoint/ai-cache/index.txt` ("key bytes", oldest first) + `<key>.txt` ("AIC1", vendor, model, answer); 200
  answers / 1 MB, oldest dropped.
- **Quota errors** (`AiClassifyError`): 429 with quota words (Gemini "exceeded your current quota", OpenAI
  insufficient_quota) / 402 / Anthropic "credit balance" = quota; other 429 = rate; 5xx, 529, "high demand" = busy.
  `AiProvider::LastErrorKind` -> `AiTextJob::Snapshot::errorKind`; the answer screen offers "Ask <next AI>" (Gemini,
  ChatGPT, Claude, custom, xiaozhi). Quota answers are not retried by the provider any more; rate / busy still twice.
- **OpenAI-compatible service** (`AiVendor::kCustom`, index 4: NVS `k4`/`m4`/`l4`, base URL `curl`): plain Chat
  Completions at `<base>/chat/completions`, no reasoning_effort, OpenRouter gets `X-OpenRouter-Title`. Presets from
  the services' docs on 2026-12-06: Groq `https://api.groq.com/openai/v1` (llama-3.3-70b-versatile, openai/gpt-oss-120b,
  openai/gpt-oss-20b, llama-3.1-8b-instant), OpenRouter `https://openrouter.ai/api/v1` (openrouter/free: 50 requests a
  day free), Cerebras `https://api.cerebras.ai/v1` (gpt-oss-120b, qwen-3.8-27b). The old NVS key "tprov" stored 4 for
  "follow the provider"; it is read once and "tp" (255 = follow) written from then on.
- **xiaozhi in writing** (`src/ai/ai_xiaozhi_text.*`, CROSSINK_AI_VOICE): one WebSocket session per question; waits up
  to 3 s for the server's tools/list, sends `AiXiaozhiTaskText` with XzDetect (passages up to 600 bytes inline, else
  "read it with self.reader.get_selection"; page tasks "read it with self.reader.get_current_page"), answers those two
  MCP calls from `AiTaskContext` (the reader fills it in `askAi`), collects "tts sentence_start" texts, drops audio,
  ends 1.5 s after "tts stop" (30 s idle / 120 s total time-outs). Not activated: says to open the AI assistant once.
  Recap stays vendor-only. xiaozhi's own voice is not played for these answers ("AI service" voice = none for
  xiaozhi); the reader's voice can read them.
- To try on the unit: a Gemini free key until 429 (message + "Ask ..." button), Groq / OpenRouter / Cerebras keys via
  the key page, xiaozhi typed tasks (does the server call get_current_page / get_selection? are the answers whole?),
  the same task twice (second instant, "Saved answer"), Answer voice On the reader with and without /voices/.

### Panel VCOM (measured 2026-12-03; read from the BLE chip since feat/plus-vcom-ble-chip; the owner's chip V1.00 has no record)

- Where it is: the vendor (CloudZao/Metalio-E-INK4-Plus, MIT, "Copyright (c) 2025 Shenzhen Xinzhi Future Technology
  Co., Ltd.") writes each unit's VCOM at the factory into the external Bluetooth/audio chip ("ble_chip"; a fork calls
  it BH1098), not into ESP32 flash and not into the TPS65185. Needs BLE chip firmware >= 1.08.
- What this firmware does today: `chooseVcom` (BoardConfig MetalioPlusLogic.h) takes an NVS key `metalio_hw/vcom_mv`,
  else a programmed TPS65185 value, else `VCOM_FALLBACK_MV` 1700. On the owner's unit `CMD:BOARD` (test builds,
  src/network/UsbSerialFileTransfer.cpp) printed TPS regs 0x7D/0x00 (1250 mV, the reset value: never programmed)
  and "vcom set mv=1700 source=fallback". The 16 MB backup's NVS holds Wi-Fi, vendor settings and PHY RF calibration
  (`cal_data`), no VCOM key.
- Vendor read protocol (read only): UART1, ESP TX GPIO39 / RX GPIO38, 115200 8N1, AT text lines ending "\r\n" -
  the same link `src/platform/PlusAudio` already opens. Enter mode 1 (`AT+RX=2`, `AT+MODE=1`, wait for a line with
  "SET MODE 1", up to 12 s), optionally `AT+GVER=1` (reply `AT+GVER=V...`, display only), then `AT+RDATA=470`
  (timeout 1800 ms). Reply `AT+RDATA=470,V1|<negative mV>|<panel code>`, e.g. `V1|-1380|E0470A14-AF_TEST`. Valid
  only if: the prefix matches, starts with `V1|`, mV parses fully and lies in -3000..-1000 in 10 mV steps, panel code
  <= 79 chars of [A-Za-z0-9_-], and re-joining gives back the record exactly. Old chip firmware times out or says
  ERROR. Vendor files: main/.../panel_calibration_storage.cc (slot 470, validation), bluetooth_audio.cc (mode 1,
  GVER), panel_vcom.cc (background read each boot), epd_refresh.cc (priority: record, then the 3 legacy "black
  depth" levels 1200/1600/2000, then 1200; a new value applies after the running waveform, panel power off first).
- Never send: `AT+WDATA=470,...`, `AT+FLUSHDATA=1` (they overwrite the factory record), the USB `@VCOM
  {"cmd":"panel.set"...}` factory protocol, any slot but 470, any AT command but RX/MODE/GVER/RDATA.
- Plan (owner approved 2026-12-03): `VcomSource::BleChip` ("ble_chip", valid 1000-3000 step 10) outranking Stored
  (nvs_key) > Factory (tps) > Fallback 1700; `setBleChipVcomMv()` in BoardMetalioPlus (RAM; the next panel power-up
  applies it - `BoardMetalioPlus.cpp` loads `currentVcom()` at each power-on); a read-only
  `plusaudio::readPanelCalibration()` run once in a background task after boot (sharing PlusAudio's session lock with
  AI and read aloud); cache the value in NVS so the next boot's first frame is right (check PlusNvsGuard allows the
  write); `CMD:BOARD` prints mv, source, panel code and BT version; host tests for the record parser and for the
  command list containing no WDATA/FLUSHDATA; keep the vendor's MIT notice on ported code.
- Done (2026-12-03, feat/plus-vcom-ble-chip, built, not yet run on the unit):
  - MetalioPlusLogic.h: `VcomSource::BleChip` ("ble_chip"), `parseBleChipVcomRecord` (the vendor's checks; a
    canonical mV without a leading zero stands for the re-join check), `bleChipCommandAllowed` over
    `BLE_CHIP_COMMANDS` (AT+RX=2, AT+MODE=1, AT+GVER=1, AT+RDATA=470 - nothing else), a 6-argument `chooseVcom`
    with the chip's value first. Host tests in BoardConfig/test/host/test_metalio_plus.cpp `bleChipVcom()`.
  - BoardMetalioPlus: `setBleChipVcomMv()` / `bleChipVcomMv()` (one atomic word; `currentVcom()` at each power-up).
  - `plusaudio::readPanelCalibration()` (src/platform/PlusAudio.cpp) on the shared UART1 session: mode 1 when not yet
    confirmed (4 tries), AT+GVER=1, AT+RDATA=470 waiting for "AT+RDATA=470," (an echo has no comma). `Session::Send`
    refuses any line off the list.
  - src/platform/PlusVcom: `loadCached()` before `display.begin()` (NVS "plus_vcom": `mv` u16, `panel` str),
    `startRead()` at the end of setup() (task "plus_vcom", internal stack, writes the cache only when the value or
    code changed; a failed read keeps the cached value), `reportLines()` after `boardLines` in `CMD:BOARD`:
    `vcom cache mv=.. panel=..` and `vcom ble_chip mv=.. panel=.. chip=.. cache=saved|unchanged|failed` or
    `vcom ble_chip none (<error>)`.
  - To check on the unit: `CMD:BOARD` ~15 s after boot (the owner's inkdesk unit answered "AT ERROR" on 2026-11-27,
    i.e. maybe no record: then `none (chip said ERROR)` and 1700 fallback stays); a reboot shows the cached value
    with `source=ble_chip` before the read finishes; AI/read aloud opened in the first seconds may find the UART
    busy (their 3 s lock wait).
- Tried on the owner's unit (2026-12-03, home PC, COM9, test build of feat/plus-vcom-ble-chip, MAC 1c:29:04:d5:3a:be,
  full backup `C:\Users\quang\plus-backup\plus-backup-2026-12-03.bin`): `CMD:BOARD` 22 s after boot printed
  `vcom ble_chip none (chip said ERROR) chip=V1.00` and `vcom cache mv=0`; VCOM stays `1700 source=fallback`. The BLE
  chip runs firmware V1.00, older than the 1.08 the vendor needs for the record, so this unit has no factory VCOM to
  read (as inkdesk's "AT ERROR" of 2026-11-27). Mode 1 and AT+GVER work. Updating the chip's firmware is the vendor's
  tool, not ours; the read stays for units that have a record.
- Note: `BoardConfig/test/host/run_metalio_plus.sh` and `BoardMetalioPlus/test/host/run.sh` did not build at the
  time (`FrontlightDuty.h` gone from the SDK; `gpio_set_pull_mode` missing from the stubs). Fixed on 2026-12-04
  (937c19cb0: the two frontlight tests dropped, the stubs completed); both scripts pass.

#### Can the BLE chip be brought to 1.08? (researched 2026-12-04: no public way)

- The chip is a **BH1098G** (thebitsworld/inkdesk notes, mzhBIT/MyPaperS31's README and code). vsfteam/vsf.demo has an
  IAR flashloader for "BH1098" and calls its core ARMv8.1-M, so it is probably SWD-programmable; its maker was not
  found.
- CloudZao publishes no BH1098G firmware and no update tool: its app sends only AT+RX / AT+MODE / AT+GVER (plus the
  factory VCOM tool's WDATA/FLUSHDATA/RDATA), and the only chip it updates itself is the FT6336U touch controller.
  Issue CloudZao/Metalio-E-INK4-Plus#4 asked for the BH1098G documentation; the owner answered that the 1098 hardware
  material is not open ("暂不开源"). Without a 1.08 image an SWD flash is pointless and risks the audio path. Left:
  asking Metalio/CloudZao support.
- An upgrade would not give this unit a VCOM anyway: the record is not measured by the chip. tools/vcom/README.md:
  the factory operator scans or types **the value printed on the panel's label** (e.g. `E0470A14-AF_TEST -1.38`),
  the tool sends `@VCOM {"cmd":"panel.set",...}` over USB, the firmware writes slot 470 (WDATA, FLUSHDATA, RDATA)
  and the page uploads board_model / MAC / vcom_mv to a server whose address is not public. A V1.00 chip could never
  store it, so slot 470 would be empty after an upgrade.
- Ways to this unit's VCOM, best first:
  1. Read the label on the panel's FPC / back (needs the case opened), then store it in ESP NVS (`plus_vcom`, which
     `plus_vcom::loadCached()` already applies as `ble_chip`; a test-build `CMD:VCOM...` to write it, marked as
     "from the label", is the missing piece). Owner: later.
  2. Measure it with the TPS65185 (below).
  3. Judge by eye at a few values (below).

#### Measuring VCOM with the TPS65185 kick-back routine (built 2026-12-04: `measureVcomKickback`, `CMD:VCOMMEASURE`, Panel VCOM's "Measure automatically")

- Principle: when a pixel's TFT turns off, its voltage drops by a kick-back through the gate-drain capacitance; the
  right VCOM is the offset that cancels it (the label value is that, measured at the factory). TPS65185 datasheet
  SLVSAQ8G §8.3.7.1: WAKEUP + PWRUP high (rails up); VCOM2 HiZ bit (VCOM pin floating); drive the panel with the
  "Null waveform" (every frame "no change", gates still scanning); set VCOM2 ACQ; wait for INT1 ACQC (nINT low);
  read VCOM[8:0] x 10 mV. VCOM2 AVG[1:0] averages 1/2/4/8 conversions. The result is not stored; PROG (VCOM2 bit 6)
  would burn it into the TPS EEPROM - never set it. TI gives no accuracy figure and no rule for the offset between
  the reading and the VCOM to use.
- Code to start from: inkdesk-metalio components/metalio_bsp/bus/tps65185.c `tps_vcom_kickback_start()` (INT1 read,
  VCOM2 = 0xA0 = ACQ|HiZ) and `tps_vcom_kickback_rdy()` (INT1 == 0x02 -> VCOM1/2 & 0x1FF x 10), from epdiy; never
  used on the Plus.
- Plan: a test-build `CMD:VCOMMEASURE`: panelPowerOn, VCOM2 HiZ + AVG 8x, scan null frames through EpdiyLcd (the new
  part: a frame push with constant "no change" data), ACQ, poll ACQC, read, panelPowerOff, restore the VCOM in use;
  about 5 runs, print each, the mean, the spread and the TPS temperature; ignore results outside 1000-3000 mV. Trust it
  if runs agree within ~30 mV.

#### Judging VCOM by eye

- Do not sweep 1.0-3.0 V in 10 mV steps (201 values): 10 mV is the chip's resolution, not a visible step (roughly
  50-100 mV is needed), and a wrong VCOM shows as DC imbalance that builds up over many refreshes (ghosting, image
  retention) - a far-off value left running can leave retention that is slow to clear, so try each value briefly and
  go back to 1700.
- Larger VCOM: deeper black but greyer white and more ghosting (the founder's 1700-3000 trial: 3000 gave the same
  black as 1700 with more ghosting, 2026-11-13).
- Way: narrow the range first (measurement or label), then 100 mV steps around it (or 1200 / 1500 / 1800 / 2100
  blind), each with the same test (clean pass, 16-level grey ramp, checkerboard <-> solid black/white a few times,
  ~20 page turns, photo at a fixed angle and light), then 20-50 mV around the best. Needs `CMD:VCOM:<mV>` (test
  builds, `setVcomMvCommand`, RAM only) and a fixed test screen.

#### Calibration on the unit (2026-12-04, tried on the owner's Plus)

- Tried over serial the same evening: "Measure automatically" gave 1680 mV at 29 C, was saved, and was still in use
  after a reboot (`CMD:BOARD`: source `nvs_key`).

- Settings > Display > Screen calibration > Panel VCOM (Plus only, beside Reset; `PlusVcomActivity`): the VCOM in
  use and its source, "Measure automatically" (5 kick-back runs via `plus_vcom::measure`, under the RenderLock;
  kept when >= 4 of 5 answer, spread <= 30 mV, 1200-3000 mV, mean rounded to 10 mV), the number from the panel's
  label (keyboard, 1200-3000 in 10 mV steps), Back to default.
- NVS `plus_vcom`: `cal_mv` (u16), `cal_kind` (1 measured, 2 entered), `cal_temp` (i8, thermistor at the measurement;
  absent when unknown). `plus_vcom::loadCached()` hands `cal_mv` to `setVcomMv` (source Stored) before
  `display.begin()`: order is serial command > BLE-chip record > calibration > TPS factory > 1700. Back to default
  erases the keys and calls `setVcomMv(0)` (ignored by `chooseVcom`).
- Temperature is recorded, not compensated: every e0470 waveform has one 0-50 C range, and there is one data point
  (1680 mV at 28 C). Measure again in other weather before building a VCOM-by-temperature table.

### Ghosting: the page-turn waveform and the clean pass (owner's report and code reading, 2026-12-04; history - fixed by GL16V / GC16 48, see "Uneven text")

- Owner's report on the unit (VCOM 1700 fallback): ghosting after only 2-3 page turns, gone only with a full
  refresh. Leaving a book for Home: the dark chart bars of Today and the black "Hôm nay" tab show the book's text in
  white inside them (photo 2026-12-04 00:01). Opening a book from Home: the chart's black columns stay as ghosts on
  the page. The reader's periodic "full refresh" does not remove them; it looks like the text lines being blacked
  over rather than one whole-screen black flash.
- How the Plus refreshes (freeink-sdk EpdiyLcd):
  - Fast / TextTurn (every page turn, and every screen drawn with FAST_REFRESH) = `E0470_A3_WAVEFORM`: GL16 type, 34
    phases, built at boot from the potential Φ (e0470_epaper_waveform.h), **the whole to == from diagonal held**: a
    pixel whose level does not change is not driven at all (no flash, DC-balanced by the Φ gate), and a changed
    pixel goes straight to its new level without passing both rails. `E0470_PHI_K 4` (pushes past each rail) is
    "set by hand, to be settled".
  - Half = `MODE_GC16` on `E0470_CLEAN_WAVEFORM` (50 phases, every pixel through both rails) but through
    `epd_hl_update_screen` -> `epd_hl_update_area`, which marks only the **lines and columns whose framebuffer
    changed** (epdiy highlevel.c `epd_difference_image_cropped`, dirty_lines / dirty_columns). Full uses
    `epd_hl_update_screen_full`, which marks every line and column.
  - The reader's periodic clean is `HALF_REFRESH` every `SETTINGS.getRefreshFrequency()` pages (default
    REFRESH_15). `ActivityManager::goHome()` defaults `initialRefreshMode` to `FAST_REFRESH`, and InkHomeActivity
    draws its first frame with it.
  - No temperature compensation: a single 0-50 °C table, `panelTemperature()` falls back to 20 °C.
- Why the photo looks as it does:
  - Book -> Home with A3: in the chart bars and the tab, the book's white background pixels are driven to dark
    fresh, its black text pixels are held (already dark, not re-driven, their black relaxed) -> the old text shows
    lighter inside the dark areas. Home -> book: A3 takes the dark bars back to white incompletely -> bar ghosts.
  - Periodic Half: rows whose framebuffer did not change (blank rows, margins, gaps between paragraphs) are never
    driven, so ghosts there survive every clean pass; only the changed text rows get the GC16 flash, which is the
    "text lines blacked over" the owner sees.
  - Ghosting after 2-3 turns inside a book: A3's held diagonal plus a possibly short k; VCOM may add to it (the
    1700-3000 trial showed VCOM changes the amount of ghosting).
- Proposed fixes (Plus only, owner has not chosen yet):
  1. Half = the clean table over the whole panel (`full` true for Half in EpdiyLcd.cpp pushFrame / drawGray, as Full):
     the periodic clean becomes one whole-screen flash (~0.55 s) that clears every ghost; Desk's half refreshes too.
  2. Screen changes into and out of a reader use the clean pass: goHome from a reader activity with HALF_REFRESH on
     the Plus; check the reader's first frame (EpubReaderActivity already uses HALF_REFRESH at line ~8361).
  3. Page turns keep A3 (no flash). Later, with measurements: a lower Refresh frequency as the default on the Plus,
     a black->black top-up in A3 (conflicts with the Φ DC balance; needs the rail case R1 settled), trying k with
     `e0470_a3_probe_black_extra(j)`, VCOM 1200/1400/1700/2000 with `CMD:VCOM:<mV>`, and the TPS temperature.
  Workaround meanwhile: Settings > Refresh frequency to its lowest (it only cleans changed rows until fix 1).

#### Done on feat/plus-clean-refresh (2026-12-04, test build tried on the owner's unit over serial)

- Owner chose fixes 1-3 plus the kick-back measurement. What changed:
  1. EpdiyLcd `pushFrame`: Half runs the clean table over the whole panel (as Full). EpdiyLcd host tests updated.
  2. `ActivityManager::goHome`: leaving a reader (Reader / EpubReader / TxtReader / XtcReader) on the Plus, Home's
     first frame is HALF_REFRESH. The book's first page was already a clean (the reader's counter starts at 0).
  3. Automatic clean: every push is weighed against the glass (`changeWeightPermille`: sum of |to - from| over the
     panel, per-mille of the panel going black <-> white once); an A3 push turns into the clean pass when the residue
     since the last clean reaches the budget (`epdiyLcdSetAutoClean`). src/platform/PlusClean: the budget comes from
     Settings > Refresh frequency (N pages x 140), `getRefreshFrequency()` returns "never" on the Plus so the reader's
     own every-N clean does not land right after the driver's; Lua apps suspend it; `[EPDD]` log line per push (test
     builds); `CMD:CLEAN[:budget,big]`.
  4. Kick-back: `EpdiyLcd epdiyLcdHoldPower/epdiyLcdPushNull` (epd_push_pixels colour 2 = null data),
     `BoardMetalioPlus measureVcomKickback` (`kickbackVcom2`, host test: never PROG, always HiZ), `CMD:VCOMMEASURE[:N]`,
     and `CMD:VCOM:<mV>` (RAM, until restart) to try values by eye.
  5. Temperature: the TPS65185 thermistor read at every panel power-off (`readThermistor`, `panelTemperatureC`,
     EpdiyLcd's getTemperature hook) and logged; the waveform still has one 0-50 C range, so it changes no drive.
- Measured on the unit (COM9, 2026-12-04):
  - Kick-back: **1680 mV**, 5 runs out of 5 the same (VCOM1 0xA8, ACQC after 6 null scans), thermistor 28 C. The
    register held 1700 (0xAA) before, so it is a real reading. The 1700 fallback is 20 mV off: VCOM is not what
    causes the ghosting. Not yet compared with the panel label.
  - Thermistor: 28-30 C, changing between boots - the board has a thermistor fitted.
  - Weights: a text page turn 93-228 (about 140 on average); book -> Home 193-244; opening a book 123-148 (a loading
    frame by A3, then the first page clean). No single-push threshold separates a dense page from a screen change, so
    `kBigPermille` is 0 (off) and screen changes ask for the clean themselves.
  - First build without the reader change: going Home cleaned twice in a row (the driver's automatic clean, then the
    reader's own every-N clean). After it, one clean per transition.
  - The reader still forces a clean on the page after an image / grey page (EpubReaderActivity: "grayscale pages force
    the next ordinary page onto the HALF ghost-cleanup path", #2190); with Half over the whole panel that is now a
    whole-screen flash on such books. Not changed.
- Owner's verdict on that build (2026-12-04): better, Home <-> book clearly so, but (a) moving between menus/tabs still
  left the stats chart bars' ghost, (b) in a book some stretches of text came out fainter than the rest.
- Second round, same branch:
  - (a) Tab switches weigh 84-193 per push, moving a menu cursor 0-2. Outside a book (EpdiyLcd
    `epdiyLcdSetBigCleanGate`, PlusClean's gate = `!activityManager.isReaderActivity()`) one push of 100 or more
    is the clean pass. Some tabs come as two pushes (the tab bar 84, then the page 122-193); at 60 that flashed twice,
    at 100 once. Inside a book the gate is shut (a dense page weighs as much as a screen change).
  - (b) Cause: A3 holds black -> black, so letters of the new page that overlap the old page's black are not driven
    and stay at a relaxed black beside freshly driven letters. Experiment `e0470_a3_set_black_topup(n)`: the 0 -> 0
    cell gets n white then n black pushes (net 0: gate_phi and gate_unique still pass; host test test_g1 "black
    top-up"); `CMD:A3TOPUP:<n>` changes it until restart. On by default (n = 2, `kA3BlackTopup`) in this branch for the
    owner to judge; it costs no phases (A3 stays 34). It also re-presses black in the changed rows of menus.
  - Measured on the unit: one clean per tab switch, none extra in a book, temperature 31-33 C.
- Owner's verdict (2026-12-04, third report): text still uneven. Clearest with the menus that slide up from the bottom
  or down from the top: when one closes, the text it had covered is darker than the text it had not; turning a page
  gives darker and fainter letters side by side. Reading: freshly driven black is deep, black driven earlier has
  faded back - the push does not go deep enough past the black rail, and the black relaxes after the rails drop.
  Tenor (thebitsworld/reader, do/lam_tuoi.md, do/chon_chu.md) runs the same A3 with a clean every 6 turns and on
  chapter change, and cleans when a box opens over the page; it has a bench black extra (rows to 0 only, not
  DC-balanced) but no fix for fading. No public notes on dpReader31's refresh.
- Third round: `e0470_set_black_depth(d)` - Φ(0) = P(0) + d (the black counterpart of k, which only moves the white
  side: Φ(15) = -k, Φ(0) stayed 18 for every k). Rows to 0 push d more black, rows from 0 d more white (through Φ), the
  clean pass follows Φ: every cell still nets Φ(to) - Φ(from), both gates pass (host test test_g1 "black depth").
  Lengths: A3 stays 34 phases for d 0-8 (its longest row is not a row to black), the clean pass 50 + ~2 per step
  (d 4: 56, clean array capacity 64). On by default at d = 4 (`kBlackDepth`, Φ(0) 18 -> 22), with the top-up n = 2;
  `CMD:BLACKDEPTH:<n>`. On the unit: page turn ~0.75-0.8 s, clean ~1.27 s (start to end, conversion included).
- Owner (fourth report): still darker and fainter text. Fourth round: closing a menu over the book (any activity
  popped back onto a reader activity: ActivityManager's pop path -> `plus_clean::cleanNext()` ->
  `epdiyLcdCleanNext()`) makes the page's next push the clean pass, as Tenor cleans when a box opens over the page;
  black depth 8 (Φ(0) 26, the builder's limit; clean 64 phases) and top-up n = 4. On the unit: menu open by A3, menu
  close one clean (~1.5 s), page turn ~0.8 s, clean ~1.4-1.5 s. Not yet judged by eye. If page turns still mix dark
  and faint letters, the next step is measuring (Tenor's L* method with a fixed camera) rather than more guessing:
  fade over minutes after one push, A3 vs clean, top-up off/on.
- Owner: still uneven. Decisive test (owner's photos, 2026-12-04, same page 145/179): Refresh frequency 1 page (a
  clean every turn) gave even text; 15 pages after 12-13 A3 turns (no menu opened) gave lighter patches (the top
  third) and darker ones, and lighter lines where the justification spread the words. So A3 itself: it takes a pixel
  straight to its level, and the black reached depends on the pixel's history (white, old glyph, grey edge, how
  often); black depth and top-up only trim it. The menu guess of the previous round was wrong.
- Fifth round (owner chose A and B):
  - A: Refresh frequency gains 2 and 3 pages (`REFRESH_2 = 6`, `REFRESH_3 = 7` appended; Plus budget 280 / 420).
  - B: `E0470_A3R_WAVEFORM` (e0470 `e0470_a3r_build`): every changed pixel runs the clean pass's row (through the
    far rail first, then to its level), unchanged pixels are held; run class, both gates, as long as the clean pass;
    host test test_g1 "A3R". Settings > Display > Page turn (Plus, `plusPageTurn`): Fast (A3) / Even ink (A3R,
    default on this branch). A3R only while the screen is a book's page (`epdiyLcdSetPageTurnResetGate`, PlusClean
    `onBookPage`: EpubReader / TxtReader / XtcReader / Reader): a first build ran it for every fast push and menus
    took 1.2-1.5 s per cursor move.
  - On the unit: page turn by A3R 1.4-1.5 s (A3 0.8 s), menu open in a book 0.77 s (A3), menu close one clean,
    Home and tabs 0.6-0.8 s. Not yet judged by eye. Flash 94.3%.

### Uneven text: what the vendor and other public firmwares do (research 2026-12-04; steps 1-2 built)

Owner's report the same morning: A3R page turns still leave unevenly dark text, and even a full refresh is often not
evenly black. Owner approved building steps 1 and 2 below as one test build with a switch between A3/A3R and GL16.

Result (2026-12-04, branch feat/plus-gl16-pageturn 3e7fff5fe, on the owner's unit): steps 1 and 2 built as a third
Page turn choice "Vendor GL16" (`plusPageTurn` 2: `E0470_GL16V_WAVEFORM` for book pages, `E0470_FULL_WAVEFORM` GC16 48
for every clean / full refresh). Owner's verdict after reading with it: "much better, even" - clearly ahead of A3R.
Then menus and tab switches on GL16V too, without the clean on a screen change: owner saw smooth tab switches and
no ghost. Decided the same day (65380c2a7): GL16V for every partial push and GC16 48 for every clean / full refresh
are the only drive; A3R, the A3 black top-up, the black depth, CMD:A3TOPUP / CMD:BLACKDEPTH and Settings > Display >
Page turn are gone; the big-push clean (kBigPermille) is 0 and a menu closing over the book no longer cleans. The
residue budget (Refresh frequency) and Home after a book still clean with GC16. The self-built A3 / clean tables stay
in e0470 for its host tests and the bench door only. Steps 3-5 below are still open, not needed so far.

Where we differ (code read, not measured):
- Page turns run A3/A3R and the clean pass runs `E0470_CLEAN_WAVEFORM`, both self-built from the potential model
  (`EpdiyLcd/src/e0470/e0470_epaper_waveform.c` ~283-420); the clean table drives only 1 tick past each rail
  (`E0470_CLEAN_PAST 1`). Only pixels that change are driven, so a stroke landing on last page's black gets no new
  black drive and fades over 12-13 turns (the owner's clean-every-page test). The black "top-up" drives n white then
  n black ticks (net zero), which is weak.
- 2-bit glyph greys map to 0/6/8/15 (`EpdiyLcd.cpp` ~779-785): 6 and 8 sit close and their real darkness depends on
  waveform accuracy, temperature, VCOM and history - thin fonts are mostly edge pixels, so they show it most. A
  secondary cause: the black cores fade too without an equalising drive.
- Real manufacturer tables are already in the repo, unused: `EpdiyLcd/src/e0470/waveforms/gc16.h`, `gl16.h`,
  `gray8_gl16.h` (built as `E0470_FULL_WAVEFORM` / `E0470_GRAY8_WAVEFORM`).

Vendor firmware (CloudZao/Metalio-E-INK4-Plus, MIT, ESP-IDF):
- Real 25 C tables (`my_waveform.c`: GC16/GL16 48 ticks, DU 20, trimmed 36/37-tick variants, `e0470_gray8_gl16`).
- `MODE_EQUALIZE_BLACK` on every ordinary draw (`epd_refresh.cc:357-359`; `lut.c:537-544` `equalize_black_phase`):
  every pixel whose target is pure black (0), black->black included, gets the white->black transition's black drive,
  over the whole screen.
- Black->black always gets extra black: DU +4 final ticks (`complete_du_build`, `short_du_build`); GL16 to black
  drops the white drives and adds 4 black ticks (`lut.c:461-473` `gl16_changed_phase`); white->white +1 white tick
  (`gl16_white_tick`).
- AA reader text on the gray8 table (`epd_refresh.cc:234-240`).
- Page turn: DU wipe strip then GL, or GL16 + equalize black; full GC16 after N partials AND >= 60 s
  (`epd_refresh.cc:673-676`, `config.h:132`); GC16 to white before a new screen (`FullRefreshBeforeFrame`).
- One temperature band 0-50 C (as ours). VCOM from the BLE chip record, else 1200 mV. Reading font MiSans 40 px
  (~9.7 pt at 297 PPI, a fairly heavy sans).

Mikeung/metalio-4plus-firmware (MIT app code, ESP-IDF 6.1, epdiy 2.1.3 LGPL, Vietnamese UI, 0.9.1, updated 2026-12-03;
its own table: otadata 0xf000, ota_0 0x20000):
- Tables byte-identical to the vendor's (`work-gd1/panel/waveform_stock.h`), assembled in `main/metalio_waveform.c:13-60`.
- Page turn = GL16 trimmed to 37 ticks (`wf_trim`, ported from FreeInk's `my_waveform_trim`) then
  `wf_gl16_clean_diff` (`metalio_waveform.c:166-234`, after bartiprime's `gl16_changed_phase`): 0->0 drops white drives
  and keeps 4 black ticks at the end (equalise black inside the table); every transition to black drives black only,
  white->black keeps the full 18 black drives; grey held at the same level is not driven (covers do not flash);
  white->white +1 white tick (`wf_gl16_white_tick`, :153). Menus DU 20 ticks (:244), typing DU-8 (:309), both keep 4
  black ticks for 0->0. Call sites: `tiles_skel_main.c:1261-1265`, `display_epd.c:325-327`.
- Full GC16 48 ticks every 10 turns (`reader.h:37` `READER_FULL_REFRESH_EVERY 10`, user-settable, 0 = off;
  `reader.c:1006-1022`) and `epd_clear()` + GC16 on the first draw after wake (`display_epd.c:192-208`).
- Fixed 25 C (`display_epd.c:30`), fixed VCOM 1200 mV (`panel_power.h:25`, `panel_power.c:389-394`).
- Text: stb_truetype 16 greys; the weight setting multiplies grey coverage x1.5-1.9 (`WEIGHT_GAIN16 {16,24,24,30}`)
  and widens horizontal strokes by ~glyph height/40 or /22 px, like FreeType/Kindle emboldening
  (`ttf_font.c:119-128`, `:441-456`).

Other sources from its credits:
- FreeInk SDK branch `feat/metalio-eink4-plus` (MIT, our SDK's upstream): `libs/hardware/BoardMetalioEInk4Plus/src/
  waveform/` (`my_waveform.c`, `my_waveform_trim.c`, `my_gray8_gc16.h`, `my_gray8_gl16.h`, `LICENSE.gray8` - read its
  licence first). Our vendored SDK does not have this branch: the most direct thing to bring over.
- bartiprime/metalio-crosspoint-public (MIT, CrossPoint on the Metalio, closest architecture): `gl16_changed_phase`,
  `idf/components/metalio_driver/display/` (`highlevel.c`, `epd_board_metalio_eink4_plus.c`, `builtin_waveforms.c`).
- chopper1026/mogo-e4p (ideas only: non-commercial since v0.3.3-rc93): a "normalize" pass re-driving the whole
  screen after a panel over text closes (`main/book/reader_present.c:138-147`); refresh policy by purpose
  (`main/display/display_refresh_policy.c`: READER_TEXT / BODY / CLEANUP / RESTORE / NORMALIZE); periodic GC16 48.
- epdiy upstream / LilyGo T5 4.7" (ED047 family): ghosting cleared with `epd_clear()` / `epd_clear_area_cycles`;
  `epd_hl_update_screen` drives changed pixels only - the weakness the vendor's equalise black fixes.
- Tenor: same A3 model, clean every 6 pages and on dialogs, no black-fade fix.

Fix plan, in order (all sources agree on 1-2):
1. Page turns on the real GL16 trimmed to 37 ticks + the clean_diff edits (0->0 four black ticks, transitions to black
   drive black only, white->black full 18, grey held undriven, white->white +1). From FreeInk's waveform branch and
   Mikeung/bartiprime's edits (MIT). Expected: even black between pages, faster than A3R. Add a setting/test command to
   switch A3/A3R <-> GL16 for an A/B on the same page after ~15 turns (photos, fixed angle and light).
2. Full refresh on the real GC16 48 ticks every N turns (default 10, vendor also >= 60 s) and on wake, replacing the
   self-built clean table.
3. AA text edges: the gray8 table (check `LICENSE.gray8`), or wider grey levels than 6/8 measured by L*, plus a
   Kindle-style weight (coverage gain + stroke widening) when drawing .cpfont glyphs.
4. Whole-screen equalise black as the vendor's `MODE_EQUALIZE_BLACK` if 1 is not enough (DC imbalance: pair it with
   periodic GC16).
5. VCOM 1200 vs 1700 A/B (vendor and Mikeung default 1200; the owner's measured kick-back is 1680).
Quick owner-side checks that need no build: Bookerly (on the Plus card in /.fonts/Bookerly, 8-40 pt), a heavier
"Độ đậm chữ", and text anti-aliasing off - if AA off evens the text clearly, the grey edges are the larger share and 3
moves up.

### Images at 16 levels (2026-12-09; built, tried in the simulator only)

The owner's request: images in 16 greys on the Plus, text unchanged. Before this, every image went up as 4 tones
(0, 6, 8, 15): the renderer draws 2-bit planes on every reader, and `epdiyLcdDrawGray` maps them to those levels.

- The renderer keeps each image pixel's own level (0..15) beside the 2-bit value it draws, in a one-byte-a-pixel
  frame in PSRAM (1216 x 684 = 831,744 B, `GfxRenderer::enableGray16`, on at boot on the Plus only). Only the MSB
  pass of a grey frame writes it; a B/W `clearScreen` and each grey push clear it.
- Where the levels come from: BMPs (`drawBitmap`: the row's luminance after the tone adjustment, `Bitmap::readNextRow`'s
  new `lum`), JPEG, PNG and GIF (the luminance each decoder quantizes, `DirectPixelWriter::writePixel`'s `gray`).
  8-bit grey goes to 16 levels with a 4x4 ordered dither (`GfxRenderer::gray16Level`; n x 17 gives n exactly).
- Book images: the grey passes only replay the cache the B/W pass wrote, so on the Plus that cache keeps both values,
  one byte a pixel (`_g16_v1.pxc` beside the old `_gray_v4.pxc`, 4x its size). The optimizer's bundled 2-bit caches
  are not used there, and the PNG tone mapper is skipped (it gives no luminance).
- `displayGrayBuffer` hands the frame to `src/platform/PlusGray16` and on to `epdiyLcdSetGrayOverlay`. After composing
  the 4 tones, `epdiyLcdDrawGray` lays a pixel's level only where the page still has the tone of the 2-bit value the
  image drew there, so text or a box drawn over an image stays. When a laid level differs from the glass, a page
  turn (A3) becomes the clean pass (Full): A3 moves a pixel from where the glass is, the rails give the true tone.
  So a page or screen whose image is new flashes once; one whose image is already on the glass does not.
- The strip grey pass is off while it is on (`supportsStripGrayscale`): the Plus's driver has none; this keeps the
  simulator on the device's path.
- The simulator shows 4 tones. With `CROSSPOINT_SIM_GRAY16_DIR` set it writes each overlay as
  `g16-<ms>.pgm` (the raw bytes, physical frame) for a check: Vạn Quyển's screens both ways, its sleep screen, and
  the JPEG / PNG test books (`test/epubs/test_jpeg_images.epub`, `test_mixed_images.epub`) came out as expected.
- Vạn Quyển's Plus art is now 4-bit (`scripts/generate_vanquyen_art.py`): the backgrounds from inkdex's 4-bit
  Metalio art, the beasts' 256 and 128 px from their 4-bit Metalio sprites.
- Not seen on a unit: how the 16 levels look on this glass, whether the levels need a curve (they map linearly;
  G1 measured level 6 at about 59% ink and 3 at 91%), and the clean flash on every new image.

### Page turn animation (branch feat/page-anim, 2026-12-05; not yet seen on a unit)

Owner's choice: a quick wipe on a page turn, the new page coming in from the right edge on a forward turn and from the
left on a turn back, ending on exactly the page and the quality of a plain turn. Settings > Reader > Page turn
animation (`plusPageAnimation`, Plus only, default on).

- Why not several partial pushes: every epdiy update scans all 684 panel rows in every phase (lines outside the area
  go out undriven, `render_lcd.c`; cutting the frame short broke the gate reset, see the note in `render.c`), so a
  push of a strip costs as much as a push of the page: three GL16V pushes would take ~2.5 s, and the pixels of each
  strip would be driven by a separate push.
- What is built: one GL16V push whose bands start one after another. `epd_set_stagger()` (epdiy core) splits the panel
  into 2-4 bands of rows or columns; band b runs the same table `offset[b]` frames after the first, its 1 KB LUT built
  each frame for its own phase (`prepare_context_for_next_frame`), and a band before or past its run goes out
  undriven (`lcd_calculate_frame`: a held row band is a zero line, column bands are looked up piece by piece, edges on
  16 px). EpdiyLcd `epdiyLcdWipeNext()` arms it for the next `epdiyLcdDraw` / `epdiyLcdDrawGray`; it runs only when
  that push is a GL16V turn (not the clean pass, not a blind push), and is spent either way. The readers
  (EpubReaderActivity `renderContents`, TxtReaderActivity `render`) arm it through `plus_page_wipe::Scope` for the
  render that follows a turn only; the scope withdraws it when the page is up.
- Layout (`src/platform/PlusPageWipe.cpp`): the page's x runs along the panel's rows in portrait (Portrait: row = 683 -
  x, PortraitInverted: row = x) and along its columns in landscape, so a portrait wipe is 3 bands of rows, a landscape
  one 3 bands of columns; the band holding the edge the turn starts from goes first.
- Cleans and ghosting: each pixel still runs its own GL16V row once, in order (the virtual panel checks the page and
  every pixel's net against a plain turn, test_virtual_panel `wipe`), so the push weighs the same against the clean
  budget (test_power `pageWipe`), and a clean pass, when the budget asks for one, runs plain. No extra push, no extra
  clean.
- Timing (estimate from the unit's numbers: A3 34 phases ~0.78 s, the clean 56 phases ~1.27 s, so ~22 ms a phase):
  `kBands` 3, `kStepPhases` 6 - the bands start 0 / ~130 / ~265 ms into the turn, the turn grows from 37 to 49 phases
  (~0.85 s -> ~1.1 s). `[EPDD]` (test builds) prints `wipe=<added phases>`.
- On the virtual panel a text page's first drive comes at phase 16 of GL16V (the first 16 phases hold every B/W pair),
  so the first band starts to change ~0.35 s into the turn and the next ones 6 and 12 phases later.
- To judge on the unit: whether the sweep reads as a wipe (each band's change shows over the second half of its run
  and the bands overlap), whether 0.26 s more per turn is acceptable, and
  band seams after many turns (there should be none: the drive per pixel is unchanged). Knobs: `kBands` (2-4) and
  `kStepPhases` (1-20, at most 60 phases added).

### Screen sweep (2026-12-18, in v2.15.1, off by default; not yet seen on a unit)

Owner's wish (like DPReader): every screen change comes up as one sweep down the screen instead of all at once.
Settings > Display > Screen transition (`plusScreenAnimation`, Plus only, default off until seen on a unit).

- Same mechanism as the page-turn wipe above, with more and narrower bands: `EPD_STAGGER_MAX_BANDS` went from 4 to 16
  (render.c allocates 1 KB of internal RAM a band, grown to the most bands asked so far: 16 KB once the sweep has run).
- `src/platform/PlusScreenWipe`: ActivityManager calls `screenChanged()` when a new activity becomes current (push or
  replace) and when a pop returns to the one below; the render task wraps `render()` in a `RenderScope` that arms the
  sweep for that render's first push and withdraws it after the render. The screen's y runs along the panel's columns
  in portrait (Portrait from column 0, PortraitInverted from the last) and along its rows in landscape
  (LandscapeCounterClockwise from row 0, LandscapeClockwise from the last), so the sweep always starts at the top.
- Shape: `kBands` 16, `kStepPhases` 2: the bottom band starts 30 phases (~0.66 s at ~22 ms a phase) after the top one,
  a screen change grows from ~0.78 s to ~1.45 s (estimate). A text page's first drive comes at phase 16 of GL16V, so each
  band visibly changes over the second half of its run and ~8 bands are changing at once: a soft front moving down.
  Test builds change it until restart with `CMD:SWEEP:<bands>,<step>` (bands 0: off; `CMD:SWEEP` prints the shape and
  the last push's added phases).
- Diagonal (2026-12-18, branch feat/plus-sweep-diagonal; the owner found top to bottom "very jerky" on v2.16.0 and
  asked for a diagonal): `EpdStagger::shear` makes column bands lean - a pixel's place along the bands is its column
  (flipped with `flip_cols`) plus shift(row) = row x shear / height rounded down to 16 px (row flipped with
  `flip_rows`), so render_lcd.c moves each line's band edges by that shift and the pieces stay on 16 px.
  `EpdiyLcdWipeAxis::Diagonal` sets shear = the panel's width (corner to corner) and the span the bands split to width
  + 1200; PlusScreenWipe picks the flips so the sweep starts at the screen's top-left corner in every orientation.
- Smoother, and right to left (2026-12-18, same branch; the owner: the sweep "came up in steps", and asked for a vertical
  front moving from the right): `EPD_STAGGER_MAX_BANDS` 48; the sweep runs 32 bands 1 phase apart (as long as 16 x 2,
  the front moves on every phase by half as much; 32 KB of internal RAM for the band LUTs once it has run). The setting
  is a list: Off / Top to bottom / Diagonal / Right to left (1 = 2.16.0's "on"). Right to left starts at the screen's
  largest x: panel row 0 in Portrait, the last row in PortraitInverted, column 0 in LandscapeClockwise, the last column
  in LandscapeCounterClockwise. `CMD:SWEEP:<bands>,<step>[,<direction>]`, direction 0 = the setting's, 1-3 as the
  setting; bands up to 48.
- A clean pass (Half / Full, the residue budget, a blind push) runs plain; a reader page turn arms its own wipe inside
  the render and replaces the sweep. Host tests: test_power (16 bands, edges on 16 px, a 75-phase shape refused),
  test_virtual_panel (16 column bands 2 apart and 12 row bands 3 apart: the page reached, each pixel's net, band order;
  a band with nothing to change - the bottom margin - is never driven).

### Bluetooth headphones, USB-C audio, 4G, camera (research and first build 2026-12-04)

- **Bluetooth headphones (built, not yet tried on a unit).** The BH1098G's mode 2 sends the ESP's I2S audio to a
  headset (A2DP; vendor `docs/ble_chip-audio-protocol.en.md` in CloudZao/Metalio-E-INK4-Plus): `AT+TX=1`, 700 ms,
  `AT+MODE=2` ("SET MODE 2"), `AT+INQUIRING` (`INQUIRING START`, `AT+BT:<12 hex><name>` per device, `INQ COMPLETE`),
  `AT+CONNECT=<12 hex>` (`CONNECTING`, `CONNECT SUCCESS`, `SLC CONNECT SUCCESS`, `REMOTE DISCON`, `RECONNECT`,
  `CONNECT TIMEOUT`), music with `AT+BTSCO=0` + `AT+PP=1` once per link (`AT+PP` toggles: a second one pauses). Other
  modes: 3 = Bluetooth sink (a phone plays through the Plus), 4 low power, 5 Bluetooth mic + HID, 6 USB voice/HID (no
  entry command documented). The vendor firmware ships headphones (Settings > Bluetooth); EchoPoint
  (hva-org/echopoint `feat/metalio-eink4-plus`, MIT) too, with the lessons we follow: 2 s between mode switches, scan
  20 s, connect 15 s, one `AT+PP=1` per link. Audio stays 16 kHz mono: fine for speech, weak for music.
  Ours: `src/platform/PlusHeadset` (task owning the AT port while mode 2 is in use; back to mode 1 on REMOTE DISCON,
  a failed connect or the user's choice; saved headset in NVS `plus_hs`, reconnected at boot after the panel record),
  `src/platform/PlusBtUart.h` (session shared with PlusAudio, chip mode tracked), `lib/MetalioBtModule` (EchoPoint's
  parser), Settings > System > Device > Bluetooth headphones, test builds `CMD:BTHS [SCAN|CONNECT <addr>|SPEAKER]` with
  the chip's lines logged as `[BTHS]`. First check on the unit: does the owner's V1.00 chip answer `AT+TX=1` /
  `AT+MODE=2` / `AT+INQUIRING`, and does the I2S clock run in mode 2 (read aloud through the headphones). Unknown: the
  microphone in mode 2 (the assistant may need the speaker).
  Tried 2026-12-05 (v2.4.0, owner): the V1.00 chip scans and connects headphones, but Read aloud then reports the
  speaker missing (no I2S clock seen by PlusAudio in mode 2, or it stalls).
  Fixed 2026-12-05 (fix/plus-bt-headphones-audio): in mode 2 the chip drives no I2S clock at all (`CMD:AUDIO PINS`:
  BCLK/WS still, low under the ESP's pull-down, so undriven), unlike mode 1 (WS at 16 kHz). The ESP is the master
  there, at 48 kHz (16 kHz came out "fast-forwarded" in the headphones), the 16 kHz queue stretched linearly; the
  stream is closed before every mode command so the ESP and the chip never drive BCLK/WS together. Music commands
  follow the vendor (AT+BTSCO=0, 200 ms, AT+PP=1, after "SLC CONNECT SUCCESS"). Heard on the owner's unit with
  SOUNDPEATS PearlClip Pro; read aloud still has gaps and the earbuds sounded uneven.
  Rates and formats tried by ear the same afternoon (tone `CMD:AUDIO TONE`, then read aloud): 16 kHz fast and high
  (a tone sounds whole, speech "fast-forwarded"), 32 kHz crackles, 44.1 kHz right pitch but a steady hiss, 48 kHz the
  same plus a regular drop - the chip reads at its own rate near 44.1 kHz and its clock and the ESP's are not locked.
  16-bit slots (BCLK 32 x rate) no better; the device held next to the earbuds no better (not the radio). TX underruns
  were real with 4 x 240 frames at 44.1/48 kHz (20 ms of DMA); 10 x 10 ms gives 0, but the hiss stayed. `AT+SAMPLE=`
  (vendor docs, "mode 1") had no effect: no answer in mode 2, "AT ERROR" in mode 1. The vendor, EchoPoint, bartiprime
  and Mikeung are all I2S slaves (32-bit stereo Philips) in every mode, so on their units the chip clocks mode 2; on
  this V1.00 chip it does not. Default now 44.1 kHz, 32-bit, TX only.
  Chip that went silent: the answer to the role command alternates ("AT+TX=0", "AT+TX=1", ...; AT+RX=2 the same).
  After "=1" the mode command is never acknowledged, and after "=1" + AT+MODE=2 the chip answered nothing more, even
  after a reboot, until its power was cut (the vendor's BT reset: TCA9555 P1.4 - 4G + Bluetooth + amplifier rail -
  low 3 s with the motor on to drain it, then 80 ms; `CMD:AUDIO CHIPRESET` in test builds). PlusHeadset now sends the
  role command again until the chip answers "=0"; tried on the unit, both modes switch every time.
  **Superseded the same evening: EchoPoint's way, the ESP a slave in mode 2 too.** EchoPoint (flashed on the owner's unit
  for comparison) played clean ("clock ok (step 0)" right after AT+BTSCO=0 / AT+PP=1): the V1.00 chip does clock mode 2.
  PlusAudio is the I2S slave at 16 kHz in both modes (mode 2 TX only, 6 x 240 frames), the master/resample code, RATE/
  BITS and the role resend are gone, the music commands go out at once on "CONNECT SUCCESS" (20 ms apart, EchoPoint's
  BtModuleProtocol unchanged). Heard on the unit: a 5 s tone **clean** (owner: "sạch, rõ"). What was learnt on the way:
  - The chip clocks mode 2 only while the headset's A2DP stream plays, and AT+PP=1 toggles it: sent every ~6 s, BCLK
    went off, on, off (`CMD:AUDIO PINS`, new `CMD:BTHS PLAY`). Whether a link starts playing after the first AT+PP=1
    varies; the clean runs printed "AT+AVRCP=2" after it.
  - The chip relinks its last headset by itself after AT+TX=1 ("RECONNECT DEVICE NAME:<name>"); PlusHeadset then sends
    no AT+CONNECT (one on top gave links without a clock - but so did later runs without it, so not proven the cause).
  - "AT+TX=1" answers no longer led to a silent chip once the role command was sent once.
  - PlusHeadset looks for the clock (`plusaudio::clockRunning`, BCLK edges, no reconfiguring) every second for 8 s after
    each AT+PP=1, then sends one more (2 at most); PlusAudio's open() without a clock asks it (`ensureClock`) and tries
    once more 1.8 s later. Sent every 1.5 s, the toggles never started the clock.
  Open (stopped by the owner, 2026-12-05 night): after the owner took the earbuds off for a while, no AT+PP=1 started
  the clock any more - not after `CMD:AUDIO CHIPRESET`, a scan, the earbuds worn again or a tap on them, and the chip
  printed nothing for AT+PP=1. Next: put the earbuds through their case (power them off), connect, and watch the
  "[BTHS] ! I2S clock running, N ms after AT+PP=1" line; if a headset can refuse to stream, a "press play on the
  headphones" hint may be needed.
  Tried the same night with the earbuds through their case (10 s closed, then worn): no clock either way - the chip's
  own relink, `CHIPRESET` + connect, `CHIPRESET` + scan (the order of the clean run). BCLK stays high (`CMD:AUDIO PINS`:
  0 edges, high every sample) after each of three `CMD:BTHS PLAY`. What still differs from the one clean run with a
  log: there the chip answered AT+TX=1 with "AT+TX=0", then "SET MODE 2", and after AT+PP=1 "AT+AVRCP=2"; now it answers
  "AT+TX=1", sends no "SET MODE 2" and nothing after AT+PP=1 - it seems to keep TX=1 across `CHIPRESET` and
  AT+RX=2, and the headset seems to give HFP (SLC) but no AVRCP/A2DP. The 8 s clock watch never once saw a clock, so it
  is not yet proven on a running clock either. Next ideas: another headset; the earbuds' pairing cleared and paired
  fresh (scan + AT+CONNECT, no relink); EchoPoint flashed again to see whether it plays in this state (the owner saw
  it refuse headphones in a book before).
  EchoPoint flashed again in that state (plus-2.2.0-echo.2 full image; NVS saved first to
  C:/Users/quang/plus-backup/nvs-before-echopoint-2.bin): its Settings connects the SOUNDPEATS, but an audiobook says
  "no audio output" and its log has `[ERR] [AUD] Connect got no reply` twice. So both firmwares fail the same way now:
  the state is in the chip or the headset, not in our port.
  Paired from scratch (our build flashed back with that NVS): the earbuds reset (case button held ~10 s, then 2 s for
  pairing mode). The chip still relinks with its old key and gets "REMOTE DISCON" over and over (dozens a second); no
  documented AT command clears the chip's pairing. With the earbuds out of the case a scan found them
  ("AT+BT:94c5e960ac84SOUNDPEATS PearlClip Pro") and AT+CONNECT paired fresh: CONNECT SUCCESS, SLC CONNECT SUCCESS -
  and again no clock and no "AT+AVRCP" after three AT+PP=1 (BCLK high). A fresh pairing does not bring the stream back.
  EchoPoint's author says headphones are hard to connect there too: a few resets and it works some of the time. Tried
  that way (earbuds worn): 9 rounds of `CMD:BTHS SPEAKER` + `CMD:AUDIO CHIPRESET` + `CMD:BTHS CONNECT`, plus play
  toggles. 5 rounds failed to link (the chip's empty "RECONNECT DEVICE NAME:", then our 15 s fallback to the speaker),
  4 linked (one with the clean run's "AT+TX=0" / "SET MODE 2" replies) - none clocked I2S, none sent "AT+AVRCP". So
  far 2 clean plays in roughly 20 tries over the evening. Open question for the author: which BLE chip firmware their
  unit has (the owner's answers V1.00) and how often it plays.
  Retry rounds (owner's choice the same night, c5eecb785): while headphones are wanted (connect or the boot reconnect,
  until "Use the speaker", Forget, a scan or giving up), a link that fails or gives no clock after the AT+PP=1 watch
  starts a round in PlusHeadset: speaker mode, `plusaudio::resetChipPower()` (~3 s, the motor buzzes), headset mode,
  connect. 5 rounds at most, counted again after each clock seen, then the speaker and "No sound from the headphones:
  try again or use the speaker". Sound output shows "No sound yet: retrying (n/5)" ("Use the speaker" cancels), so does
  the audiobook player's output row. `plusaudio::open()` waits for the rounds outside its lock and opens on what they
  end with; `cancelOpen()` from the audiobook and read aloud stops. The clock watch is now checked on a running clock:
  `CMD:AUDIO CLOCK` says "running" in mode 1 where `CMD:AUDIO PINS` counts ~8-9k BCLK edges. A chip reset under a
  panel refresh starved IDLE0 in epd_prep (task watchdog reset): epd_poweron runs before the scan lock, so
  resetChipPower() now also holds the render lock. Tried on the unit (earbuds worn, boot reconnect): all 5 rounds ran,
  no reset, the screen counted them, back to the speaker - but no round linked: after a reset the chip relinks with no
  name ("RECONNECT DEVICE NAME:") and AT+CONNECT ends in CONNECT TIMEOUT, while every scan that night linked (the chip's
  relink finishing during AT+INQUIRING) - and still no clock either way. If rounds are kept, a scan instead of
  AT+CONNECT inside a round is the next thing to try.
  EchoPoint counted (owner's request, plus-2.2.0-echo.2 full-flashed without a backup, driven over serial with its
  `CMD:TAP`/`CMD:KEY`/`CMD:SCREENSHOT`; script in the session scratchpad, eploop.py): each attempt = Audio Output to
  Speaker and back to Headphones (connects the saved headset), Test Sound (EchoPoint's wake steps: wait, then drop the
  link and connect again), read "Audio clock" in its Module Log. Attempt 1 (by hand) and 2: linked, "no clock after all
  steps". Attempt 3: "clock ok (step 2)", "stream start: clock ok", "test tone played" - the clock came 1.6 s after
  AT+PP=1 on a link made by AT+CONNECT ("CONNECTING" then "CONNECT SUCCESS" 0.1 s later); the failed ones linked through
  the chip's own relink ("RECONNECT DEVICE NAME" then "CONNECT SUCCESS"). The owner was not wearing the earbuds then.
  One success in three is a small sample. 20 more without stopping: clock and tone at attempts 2, 3, 8 and 11 (4 of 20;
  5 of 22 over both runs, ~1 in 4-5). Every success came at EchoPoint's step 2 (link dropped by headset mode again, then
  AT+CONNECT) and every one shows the chip answering that AT+CONNECT itself: "< CONNECTING", "< CONNECT SUCCESS" 0.1-0.3
  s later, AT+BTSCO=0 + AT+PP=1 at once, "SLC CONNECT SUCCESS", clock ~1.6 s after AT+PP=1. Every failure checked (4,
  15, run 1's 1) shows AT+CONNECT with no "CONNECTING": ~6.6 s later the chip's own relink ("RECONNECT DEVICE NAME"),
  then "CONNECT SUCCESS" and the same music commands - and no clock. So the link to want is the one the chip makes for
  AT+CONNECT; its own relink links but never streamed here. PlusHeadset does the opposite today (waits for the relink
  instead of sending AT+CONNECT), and its rounds' AT+CONNECT after a power reset ended in CONNECT TIMEOUT.
  Changed that way the same night (plus-test-answered, our NVS restored): only a link the chip answers AT+CONNECT
  for ("CONNECTING") gets the music commands; a link it makes by itself, or an AT+CONNECT unanswered after 4 s, starts
  a round = EchoPoint's step 2 (AT+TX=1, AT+MODE=2 again, AT+CONNECT; no power reset, ~5 s a round), 5 rounds. On the
  unit, earbuds worn: boot reconnect, 6 AT+CONNECT, none answered. `CMD:BTHS CONNECT`: the first AT+CONNECT was
  answered ("RECONNECT DEVICE NAME:" 0.5 s before it, then "CONNECTING" and "CONNECT SUCCESS" together, AT+BTSCO=0 +
  AT+PP=1, "DISC SCO", "SLC CONNECT SUCCESS") and still no clock in 8 s, nor after two more AT+PP=1; the 5 rounds after
  it: 3 unanswered, 2 chip relinks (dropped). So "CONNECTING" alone does not mean a stream: 1 answered link in 12 tries
  here, and it did not play. EchoPoint probes the clock by writing I2S frames and never sends a lone AT+PP=1 (it
  toggles); ours counts BCLK edges and sends AT+PP=1 again after 8 s.
  Owner then asked for EchoPoint exactly (80525a657, plus-test-echo): AT+PP=1 once per link on "CONNECT SUCCESS" (never
  a lone one; "CONNECTING"/"RECONNECT" make the next link send its own), EchoPoint's wake steps after it (step 0: clock
  on BCLK once AT+PP=1 is 300 ms old; step 1: 1.5 s later again; step 2: headset-mode commands again + AT+CONNECT, up to
  25 s for the new link, then look), PlusAudio's no-clock call starts them instead of sending AT+PP=1; a round = one
  EchoPoint try (speaker mode, headset mode, AT+CONNECT, wake steps), 5 rounds. A link while a round's speaker step
  runs is ignored (round 3 of the first run got one and its music upset the wake steps). On the unit, earbuds worn,
  boot reconnect: clock at round 5 (first run) and round 4 (second run, with the fix); the owner heard the audiobook
  through the earbuds. Both successes look like EchoPoint's: a live link dropped by the headset-mode commands, then
  AT+CONNECT answered "CONNECTING", "CONNECT SUCCESS" 0.5 s later, clock at step 0. Tries where the chip had no link
  before the mode commands left AT+CONNECT unanswered (CONNECT TIMEOUT or the chip's relink ~6.6 s later). Names: a
  headset connected by address alone (serial) was saved nameless; the name now comes from scan lines (`AT+BT:` +
  name) and a non-empty "RECONNECT DEVICE NAME:", and a save never replaces a name with none. Later in the second run
  the headset dropped the link ("REMOTE DISCON", "SLC CONNECT TIMEOUT") and the rounds started again, as designed.
- **The S31's own Bluetooth** has BR/EDR and LE Audio in silicon (esp-idf `soc_caps.h` for esp32s31), but the prebuilt
  Arduino libs enable NimBLE only; A2DP there means a framework rebuild (Bluedroid) and much internal RAM. Not pursued.
- **USB-C audio (plays on the owner's unit since 2026-12-06).** See "USB-C earbuds" below.
- **4G (not built).** The board is wired for an "NT26" Cat.1 module (Eigencomm `AT+EC*` commands): UART GPIO58 TX /
  59 RX at 3 Mbaud with UHCI DMA as Ethernet frames (vendor `uart_eth_modem`, not PPP), MRDY GPIO60, SRDY GPIO3, power
  TCA P1.4 (shared with Bluetooth and the amplifier), reset TCA P1.2 (shared with touch), two SIMs. The vendor's global
  build is Wi-Fi only ("International variants are Wi-Fi only"): an international unit probably has no module. Owner:
  later; check for a SIM tray first.
- **Camera (not built).** GC2145 DVP at SCCB 0x3C: D0-D7 GPIO46-53, PCLK 54, MCLK 55 (20 MHz), VSYNC 56, HREF 57, power
  TCA P0.5 (`PIN_CAM_SCREEN_POWER`); the vendor probes PID 0x2145 and turns it off when absent. Our S31 libs have
  `esp_driver_cam` (DVP) and `esp_cam_sensor`. A probe (P0.5 on, MCLK on 55, read 0xF0/0xF1 = 0x21/0x45) tells whether
  the unit has one. Owner: later.

### Battery page and charger state (built 2026-12-05, branch feat/battery; read-only, not yet tried on a unit)

Settings > System > Device > Battery (`PlusBatteryActivity`, also in the Plus simulator with sample values): charge
level (+ mAh left), status (charging / fully charged / plugged in, not charging / on battery, with the charger's input
and phase), voltage, current (into / drawn from the battery), temperature, health (FullChargeCapacity over
DesignCapacity, "holds N of M mAh"), charge cycles, time to full or time left when the gauge reports one. Read every
5 s while the page is open, repainted only when a text changed. Test builds print the same registers as one
`BOARD battery ...` line on `CMD:BOARD`.

- Registers, all read-only (`lib/PlusBattery/PlusBatteryLogic.h`, reads in `src/platform/PlusBattery.cpp` under
  `metalio_plus::i2cLock`): BQ27220 0x55 standard commands 0x06 Temperature (0.1 K), 0x08 Voltage, 0x0A
  BatteryStatus (FC bit 9), 0x0C Current, 0x10 RemainingCapacity, 0x12 FullChargeCapacity, 0x14 AverageCurrent,
  0x16 TimeToEmpty, 0x18 TimeToFull (0xFFFF = none), 0x2A CycleCount, 0x2C StateOfCharge, 0x3C DesignCapacity;
  CX25601N 0x6B REG 0x1E STATUS1 only: CHG_STAT [4:3] (0 idle/done, 1 pre-charge/CC, 2 CV, 3 top-off), VBUS_STAT
  [2:0] (0 none, 1 SDP, 2 CDP, 3 DCP, 4 unknown adapter, 5 non-standard, 6 adapter, 7 OTG), from the vendor's
  cx25601n.cc. The part is not a BQ25601 register for register (no REG08); bits 7:5 of 0x1E are unknown, so they
  are ignored. Nothing else of the charger is read (some charger status registers clear on read).
- VBUS_STAT is not trustworthy: the vendor firmware turns the charger's D+/D- detection off, after which it reads 0
  with a cable in (inkdesk-metalio docs/battery-soc-and-charge.md 4.1 and 5; seen here in USB Drive). So the gauge's
  Current() decides first (> +5 mA = charging), and a current inside +-5 mA while awake counts as "plugged in" (full
  when BatteryStatus FC is set or SoC >= 95). `HalGPIO::isUsbConnected()` (the reader status bar's bolt, sleep holds)
  now = VBUS_STAT 1-6 (OTG no longer counts) or charge current from the gauge, read at most every 5 s while VBUS_STAT
  reads none. A full battery on a cable with VBUS_STAT 0 still reads as unplugged there (no signal shows it).
- Battery percent (status line, Today, sleep screens, Desk): StateOfCharge, as before this branch (BatteryMonitor's
  BQ27220 path, every 30 s). New: when SoC does not answer, reads above 100, or reads 0 on a cell above 3,600 mV
  (a gauge that has not measured since the cell was connected), the vendor's voltage curve is shown instead (its
  measured 1 A discharge of the 2,000 mAh cell, a point every 10%; 3,300-4,300 mV linear while charging).
- Caveat: the vendor firmware never uses the gauge's SoC ("uncalibrated, distorts") and never configures the gauge,
  which then runs on TI's defaults (Design Capacity 3,000 mAh for a 2,000 mAh cell, default EDVs). DesignCapacity on
  the page tells: 3000 means the defaults, and health / time left / SoC near empty are off by that much. Writing the
  data memory (`FREEINK_PLUS_GAUGE_WRITE`) stays off.
- Seen on the owner's unit (2026-12-05, v2.4.0 + main): level 100%, "1835 mAh left", 4.3 V, health 100%. At 100%
  the capacity left is the full-charge capacity, and health 100% puts DesignCapacity at about the same 1835 mAh - so
  this gauge is not on TI's 3,000 mAh default (sized for the ~1,870 mAh the vendor measured); SoC can be trusted.
  Health 100% may only mean the gauge has not learned the cell's ageing yet. The state line shows charging and
  discharging, and the reader's status bar draws the battery with a bolt on a cable.
- To check on the unit: the page's values against `CMD:BOARD`; status with a wall charger, a PC port, unplugged, and
  at 100%; whether VBUS_STAT reads 0 with a cable in outside USB Drive on the owner's unit; the bolt in the reader's
  status bar on a cable.

### Battery history, capacity learning and where 1,871 mAh comes from (2026-12-08/09, v2.5.5 / v2.5.6)

- Correction to the 2026-12-05 note above: on 2026-12-08 the owner's page read 100%, 1871 mAh left, health
  "1871 of 1871 mAh" - DesignCapacity is 1871, not ~1835 (1835 was a RemainingCapacity).
- Where 1,871 comes from. The vendor (CloudZao/Metalio-E-INK4-Plus `docs/battery-soc-and-charge.md`,
  `main/boards/metalio-e-ink4-plus/config.h` `BOARD_BATTERY_DISCHARGE_MV`) measured the 424860-2000 cell at ~1 A down
  to 3.3 V: 1,870.7 mAh came out, and its voltage -> percent table is normalised to that. The vendor firmware never
  writes the gauge and never reads its SoC ("未标定易失真": uncalibrated, distorts). Tenor (thebitsworld/reader, WSL
  clone `~/tenor-reader` at c23923024) has a one-time loader under `FREEINK_PLUS_GAUGE_DC` (its N504, a founder
  exception of 26/11; `lib/hal/Bq27220Capacity.cpp`, test `test/gauge_plus_nap`): it writes Design Capacity 1871 only
  when the gauge holds TI's 3,000 default, and Learned FCC 1871 only when FCC is more than 25% above it, then exits
  CONFIG UPDATE and seals. The owner ran Tenor once, so the gauge's 1871/1871 most likely came from that loader -
  meaning the rest of its data memory (EDVs, profile) is still TI's default. The BQ27220 keeps data memory in RAM:
  a cell disconnect would bring the 3,000 defaults back. This firmware still never writes the gauge.
- Capacity learning (TI SLUUBD4A 1.1.3, 2.27; the TRM PDF text was extracted with pypdf - WebFetch returns raw PDF
  bytes): FCC is relearned after a qualified discharge from RM >= FCC - Near Full (200 mAh default) down to EDV2
  (Battery Low % 7% default; EDV_CMP on in the default Gauging Configuration 0x102A, Fixed EDV2 3,501 mV) with no
  charge of 10 mAh, at most 256 mAh of estimated self-discharge, temperature above Learning Low Temp, and a current of
  at least 3C/32 when EDV2 is reached (C = DesignCapacity: ~176 mA here, more than reading draws - turn the frontlight
  up and Wi-Fi on near 10%). One update moves FCC at most -256 / +512 mAh. OperationStatus 0x3A (a standard command,
  answers sealed): bit 3 EDV2, bit 4 VDQ (this discharge qualifies so far), bit 10 CFGUPDATE. The battery page's
  "Capacity learning" row (`plus_battery::learningState`, host-tested) shows them; never tried on a unit yet.
- Battery history (`src/platform/PlusBatteryHistory`, `lib/PlusBattery/BatteryHistory.h`, host test
  BatteryHistoryTest): `/.crosspoint/battery-history.csv` lines `t,soc,mah,ev,charging` (ev a = awake every 5 min,
  s = before sleep, w = boot after a standby, b = cold boot; Desk tick boots write none), trimmed past 96 KB to the
  last 48 KB. Gaps: after a non-sleep sample at most 6 min counts as screen on, the rest standby; s -> w is standby;
  s -> b is standby up to the "Standby before power off" setting, the rest off (a guess: changing the setting
  re-labels old gaps). A level rise of 2 or more is charging. "Since last full charge" starts at the end of the last
  charge that reached 95% (a charge going on now is the cycle's end; top-ups below 95% stay inside the cycle and are
  not counted as used). The chart spans that cycle, at least 6 h, plus the gauge's TimeToEmpty as a dotted line to 0%.
  The Plus simulator's gauge stub reads "charging": to see the "since" rows, patch its sample values in
  `src/platform/PlusBattery.cpp` locally (current negative, `status1` 0, a TimeToEmpty) and put a fake history in
  the simulator's `fs_/.crosspoint/`. Path in the simulator (403x720 tap space): Settings tab (370,700), System
  (200,475), Power & battery (200,222), Battery (200,167).
- Sleep screen ghost (PLAN 117, v2.5.6): the sleep screen's clean pass ran GC16 from the screen before it and left
  its ghost. `epdiyLcdWhiteFirstNext()` (armed in SleepActivity::onEnter) makes that pass run `epd_clear()` first,
  as a blind push does, and draw from white; enterDeepSleep waits 1 s more after the sleep screen (the push is
  synchronous - a margin the owner asked for). Not yet judged on the unit.

### Web flasher (built 2026-12-04, branch feat/flash-site, merged into main; not yet run against a unit)

- Done: `site/flash.html` (+ `site/js/flash-core.js`, `site/js/flasher.js`), esptool-js 0.7.1 vendored in
  `site/vendor/esptool-js`, published with the rest of `site/` by `.github/workflows/pages.yml`. Owner's choices
  (2026-12-04): both Full install and Update; the backup is optional (on by default, skipping it needs a "my
  responsibility" tick) because VCOM is in the BLE chip, so Full install may blank nvs; Restore and Back up only too.
- Full install writes one image 0x2000-0x10000 (bootloader, nvs blank, table, otadata seq 1 -> ota_0, phy_init
  blank) and the app at 0x10000; 0x0-0x2000 is never written. Update needs the 0x8000 sector's MD5 to be ours.
  Writes in ROM download mode (no stub; esptool-js `readFlash` is stub-only, so backups run the stub, and a write
  after a backup goes through the stub). RTC WDT quieted as flash_plus.py; the super-watchdog is not touched yet.
  Through the ROM, writes go uncompressed: esptool-js sends FLASH_DEFL_BEGIN without the ROM's "encrypted" word on
  chips it does not know (S31: "Failed to enter compressed flash mode ... status 1,5", 2026-12-04).
  Two more esptool-js gaps found on the owner's unit the same night (full install from vendor 2.0.88, now working):
  it keeps the stub's 16 KB FLASH_WRITE_SIZE without a stub (the ROM wants 0x400: "status 1,5"), and never sends
  SPI_SET_PARAMS, so the ROM refused to erase past its default flash size ("status 1,6" at 0x10000); the flasher
  sets both. RTS hard reset leaves the unit in the ROM loader over USB-Serial/JTAG: the flasher restarts it with
  the LP watchdog as esptool does for the S31 (`plusWatchdogReset`), and the done message says to hold Power 10 s
  if the screen has not changed. A full install of 6.9 MB through the ROM took 142 s.
  Every write is checked with SPI_FLASH_MD5 (the ROM answers in ASCII hex; `normaliseMd5`).
- Release assets: release.yml's `build-metalio-plus` job (PlatformIO Core 6.2.0 from PyPI, Python 3.14, the
  default core dir on its own runner) attaches `firmware-metalio-plus.bin` (stable releases only, with the
  versioned and -latest copies), `metalio-plus-bootloader.bin` and `metalio-plus-partitions.bin`; pages.yml copies
  them next to the site. A failed Plus build leaves them out without stopping the release. Until the first release
  with them, the page takes the three files from the user's disk.
- To check on a unit: Back up only (time, file matches flash_plus.py's backup), Update on the owner's unit, then a
  Full install on a unit restored to stock from its backup, then Restore.

Research notes from before the build:

- Feasible: esptool-js 0.7.1 (npm, Apache-2.0, 2026-11-02) has the ESP32-S31 target (chip id 32, detection by
  GET_SECURITY_INFO) and its stub. Studied: dpReader31 (dephia31.github.io/dpReader31; esptool-js bundle; full 16 MB
  image from 0x0 or erase-all, no backup; its own non-commercial licence - read only), WeeOS
  (weetronic.com/weeos/metalio; own loader, mandatory 16 MB backup with a "saved it" tick, disables LP_WDT and the
  super-watchdog, reset sequence through DTR/RTS (1,1), erases the whole chip, table at 0x10000; closed source),
  Espressif's S31 page (dev boards only). Metalio publishes no stock image or recovery tool: the only way back to
  stock is the unit's own 16 MB backup (or building CloudZao's source and flashing it per flash_args).
- Shape: docs/flash/ on this repo's docs site, pinned esptool-js; images from Releases (needs a CI job building
  pokemon-metalio-plus; `firmware-metalio-plus.bin` is already the OTA asset name). Flows: Update (two-slot table by
  MD5 of the table's 0xc00 bytes at 0x8000, ours = d631bd00100de780783b64209c0900fe - the whole sector's MD5 failed on the owner's unit, 2026-12-04; a Tenor unit is the same table) writes otadata +
  ota_0; First install (stock with nvs at 0x9000) after a mandatory backup writes bootloader, table, otadata, app,
  never 0x9000-0xd000; Restore checks the MAC. Checks as flash_plus.py (security info, board tag, PLUS-WRITES stamp)
  plus disabling the super-watchdog (flash_plus.py only quiets RTC WDT config0 - add it there too).
- Open owner questions: support dpReader/WeeOS units (warn instead of refuse now that VCOM is not in nvs)? First
  version Update only, or First install too? Add the Plus CI job now? A "back to stock" (restore) button?

### Flashing and the first test

`scripts/metalio_plus/flash_plus.py` (Windows or Linux, esptool >= 5.4 and pyserial) does the cable work. It
writes only `ota_0` and otadata, never the bootloader, the table or NVS, and refuses a unit whose MAC does not
match its backup or whose table is not `partitions_metalio_plus.csv`.

1. Find the port: the Plus shows as a USB serial device with VID 303A (`COM7` style on Windows,
   `/dev/ttyACM0` on Linux). Unplug every other ESP32 reader first.
2. `python scripts/metalio_plus/flash_plus.py --port COM7 info` - prints the MAC.
3. `python scripts/metalio_plus/flash_plus.py --port COM7 backup plus-<mac>.bin` - the whole 16 MB, verified;
   keep it with its `.sha256` outside the repo. Without its stub esptool reads slowly: expect a long wait.
4. Build (`pio run -e pokemon-metalio-plus`) and
   `python scripts/metalio_plus/flash_plus.py --port COM7 flash <build>/.pio/build/pokemon-metalio-plus --backup plus-<mac>.bin`.
5. `python scripts/metalio_plus/flash_plus.py --port COM7 log plus-log.txt` right away, cable still in.

Checks on the unit, in this order (stop at the first failure and keep the log):

| # | Check | Look for in the log |
| --- | --- | --- |
| 1 | It boots: the boot screen and then Home draw, sharp, no negative image, no streaks | panel power-up lines without `PWR_GOOD` failures |
| 2 | Touch: tap a Home row, swipe a list; the cover keys Home / Back / Next | `[touch] Plus ...` lines only for repairs |
| 3 | Volume keys move the selection; Power short press sleeps | |
| 4 | SD card: Library lists books, a book opens and pages turn | no `SDMMC mount failed` |
| 5 | Battery %, charging icon with the cable in and out | |
| 6 | Frontlight: on, brightness, warm/cool | |
| 7 | Pokemon: reading time credits, a battle screen, the art | |
| 8 | A Lua app from Applications | |
| 9 | Wi-Fi joins, clock syncs (Settings) | no NVS write errors (`nvs.net80211` is read-only) |
| 10 | Sleep on battery (cable out): Power wakes it to the page in about 1 s, no black/white flash | `Plus standby report ... result=1` |
| 11 | Sleep with the cable in: stays awake with the panel off; Power restarts it | `Plus: USB holds the unit up` |

Going back: `flash_plus.py ... restore plus-<mac>.bin` writes the backup back whole (same unit only), or flash a
thebitsworld/reader build the same way it was installed.

**Flash only an idle unit.** The Plus has no switched SD rail: a reset (esptool's, after a flash) while the card is
busy can leave it answering nothing (`send_if_cond returned 0x109`, "SD card error" at every boot) until the card is
taken out and put back (2026-12-03, flashed while the owner was using the reader). Bring it to Home first, and stop
any `flash_plus.py log` capture: it holds the port ("Access is denied").

## The device

The E-INK4 Plus is the 4.7" sibling of the 3.97" Metalio E-Ink 4, made by
Shenzhen CloudZao. Its firmware is open source (MIT):
[CloudZao/Metalio-E-INK4-Plus](https://github.com/CloudZao/Metalio-E-INK4-Plus).
Hardware, from that README and shop listings:

| | Metalio E-INK4 Plus |
| --- | --- |
| SoC | ESP32-S31 (RISC-V, 320 MHz high-performance core + low-power core) |
| Flash / PSRAM | 16 MB flash; Octal PSRAM at 200 MHz (size not published, see below) |
| Panel | ED047TC2, 4.7", 1216x684 native (684x1216 portrait), 297 PPI, 16 greys |
| Panel drive | **Parallel 8-bit, no controller**: EPDiy + TPS65185 PMIC |
| Touch | FT6336U capacitive, plus virtual keys on the cover glass |
| Front light | Cool + warm channels |
| Audio | I2S mic and speaker through an external Bluetooth audio chip (UART AT) |
| Sensors | SC7A20H 3-axis accelerometer, PCF8563 RTC, BQ27220 fuel gauge |
| Storage | microSD (SDMMC 4-bit), 16 GB card included |
| Battery | 2000 mAh |
| Size / weight | 122 x 71 x 7.8 mm, about 100 g |
| Price | about US$99-106 |

Its SDK target is ESP-IDF v6.1 with `esp32s31`; it is a different chip from the
ESP32-S3 in the X4 Pro, so S3 binaries do not run on it. CrossPoint does not
support it yet ([crosspoint-reader#3648](https://github.com/crosspoint-reader/crosspoint-reader/issues/3648));
the 3.97" E-Ink 4 (ESP32-S3, SPI panel) is supported.

**PSRAM size.** Neither the README nor `sdkconfig.defaults.esp32s31` states it
(ESP-IDF detects it at boot). Shops list the module as "S31-NRV16"; in
Espressif's module names (e.g. ESP32-S31-WROOM-1-N16R16V) R16 means 16 MB PSRAM,
so 16 MB is likely but unconfirmed. **Settings > About** on the device shows it,
as does the boot log.

### Compared with the X4 Pro

| | Metalio E-INK4 Plus | Xteink X4 Pro |
| --- | --- | --- |
| Screen | 4.7", 1216x684, 297 PPI | 4.3", 800x480, ~219 PPI |
| Panel drive | Parallel, CPU drives the raw panel (EPDiy) | SPI to a controller (UC8279 / SSD1677 / UC8179) |
| SoC | ESP32-S31, 320 MHz RISC-V | ESP32-S3, 240 MHz Xtensa LX7 x2 |
| PSRAM | Octal, likely 16 MB | 8 MB |
| Battery | 2000 mAh | 1100 mAh |
| Size / weight | 122 x 71 x 7.8 mm, ~100 g | 111 x 69 x 5.95 mm, 72 g |
| Extras | Mic, speaker, accelerometer, cool/warm light | Magnetic back, pogo charging |

## Why the panel matters for the Game Boy

On the X4 Pro every speed-up in this fork works *around* the UC8279 controller:
it only accepts image planes and a waveform table, takes no RAM writes during a
refresh, and has a fixed ~36 ms overhead per scan. That is why the D presets top
out at 4-5 updates a second and pulse drive at about 10 scans a second
([Game Boy screen speed](gameboy-vs-ink-boy.md), and the pulse notes in
`CLAUDE.md`).

The E-INK4 Plus has no controller. The CPU clocks the panel's source and gate
lines itself through EPDiy, so it decides the voltage of every pixel on every
scan. This is the situation PaperBoy and Caster were designed for.

### Reference designs

- **Caster / Glider** (Wenting Zhang, Modos): an open-source FPGA e-ink
  controller that scans parallel panels at up to 60 Hz with per-pixel state, so
  a pixel starts changing on the next frame instead of waiting for a whole-screen
  waveform. Runs on a Spartan-6 with DDR3; 60 Hz is the *scan* rate - each pixel
  still needs several scans to settle, so motion shows trails.
  [Glider](https://github.com/Modos-Labs/Glider), [Caster](https://github.com/Modos-Labs/Caster).
- **PaperBoy** (same author): a Game Boy on a raw parallel panel with per-pixel
  counters. [gitlab.com/zephray/paperboy](https://gitlab.com/zephray/paperboy).
- **InkBoy** ([kuslota/InkBoy](https://github.com/kuslota/InkBoy), MIT; not the
  same project as Ink-boy, which this fork's Game Boy screen started from): about
  30 updates a second on a Waveshare ESP32-S3 board with a 200x200 SSD1681 panel.
  It borrows PaperBoy's idea but has to squeeze it through the controller: a
  per-pixel pulse budget, a one-frame waveform (~14-20 ms a scan), the panel
  supply left on between scans, 20 MHz SPI, and the per-pixel planner split over
  both cores. See its
  [How it works](https://github.com/kuslota/InkBoy/blob/main/docs/how-it-works.md).
  Its pulse budgets resemble this fork's Pulse 8x3; the difference is a 200x200
  panel with a one-frame waveform versus a UC8279 with ~36 ms fixed per scan.

### What a port could reach (estimate)

- **Planning cost.** InkBoy plans 40,000 panel pixels per scan and needs both
  cores for grayscale. On the E-INK4 Plus the per-pixel state can be kept at
  Game Boy resolution (160x144 = 23,040 pixels) and each pixel expanded to a 4x4
  block (640x576) only while writing a scan line. Planning then costs less than
  InkBoy's.
- **Bus time.** 8-bit parallel carries four 2-bit pixels per clock. A full
  1216x684 scan is about 208,000 clocks, roughly 10 ms at 20 MHz before line
  overhead - well inside a 33 ms slot.
- **CPU.** One 320 MHz RISC-V core for the emulator (Pokémon Red needs ~6 ms per
  frame on the X4 Pro's 240 MHz LX7), the other for planning and scanning.

So **about 30 scans a second, InkBoy-style, looks reachable**; a full-screen
60 Hz Caster-style scan with per-pixel state at panel resolution (~830,000
pixels, ~50 million updates a second) does not, without FPGA-like hardware.
As everywhere on e-ink, 30 scans a second means 30 pictures handed to the panel,
not 30 fully settled frames.

### What it would take

- Replace EPDiy's whole-screen waveform loop with a per-pixel pulse scan for the
  game area (the rest of the panel held), tuned for the ED047TC2: pulse
  budgets, voltages and a periodic cleaning refresh. InkBoy's tables are for a
  different panel and cannot be copied as they are.
- Port the firmware to ESP-IDF v6.1 / `esp32s31`, or run the emulator inside
  CloudZao's firmware, which already brings up the panel, touch, SD card and
  power management.
- **Risk:** InkBoy warns that custom waveforms and high refresh rates may cause
  permanent image retention or panel damage, and long-term panel life is not
  validated. The same applies here.

## Sources

- [CloudZao/Metalio-E-INK4-Plus](https://github.com/CloudZao/Metalio-E-INK4-Plus)
  and its [`sdkconfig.defaults.esp32s31`](https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/main/sdkconfig.defaults.esp32s31)
- [GoGameGeek listing](https://gogamegeek.com/products/metalio-e-ink-4-plus-aluminum-alloy-e-ink-reader-4-7-inch),
  [LitNxt listing](https://www.litnxt.com/products/metalio-e-ink4-ai-e-reader-e-ink-touchscreen)
- [Xteink X4 Pro product page](https://www.xteink.com/nl/products/xteink-x4-pro-pocket-e-reader)
- [ESP32-S31 vs ESP32-S3](https://esp32.co.uk/esp32-s31-vs-esp32-s3-is-s31-the-new-s3/),
  [CNX Software on the ESP32-S31](https://www.cnx-software.com/?p=167703)
- [EPDiy](https://github.com/vroland/epdiy)
- [Modos Paper Monitor](https://crowdsupply.com/modos-tech/modos-paper-monitor)
