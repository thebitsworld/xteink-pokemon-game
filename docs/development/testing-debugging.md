---
title: Testing & Debugging
parent: Development
nav_order: 4
---

# Testing and Debugging

CrossInk runs on real hardware, so debugging usually combines local build checks, simulator checks, and on-device logs.

## Local checks

Make sure `clang-format` 21+ is installed and available in `PATH` before running the formatting step.
If needed, see [Getting Started](./getting-started.md).

```sh
./bin/clang-format-fix
pio check --fail-on-defect low --fail-on-defect medium --fail-on-defect high
pio run -e pokemon-simulator-X3
pio run -e pokemon-x3
```

`pio run` without `-e` builds `default_envs` from `platformio.ini`: `pokemon-x3`, `pokemon-x4-pro` and `pokemon-x4-classic`. The Metalio Plus (`pokemon-metalio-plus`) needs PlatformIO Core 6.2.0 and its own core dir; see [the port notes](./metalio-e-ink4-plus.md). Prefer explicit environments while iterating, and run builds one at a time.

## Host tests and simulator smoke routes

```sh
cd test && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j8 && cd build && ctest -j8
python3 scripts/run_simulator_smoke_test.py --no-build --env pokemon-simulator-X3 [--pokemon|--lua-apps|--home-navigation]
python3 scripts/run_simulator_smoke_test.py --no-build --env pokemon-x4-pro-simulator [--pokemon|--lua-apps]
```

Every host test passes as of 2026-12-04 (ctest 2851/2851). The vendored SDK has its own host scripts for the
Metalio Plus: `freeink-sdk/libs/display/EpdiyLcd/test/host/run.sh`,
`freeink-sdk/libs/hardware/BoardConfig/test/host/run_metalio_plus.sh` and
`freeink-sdk/libs/hardware/BoardMetalioPlus/test/host/run.sh`; all three pass. A firmware `pio run` may delete the
simulator build dirs: rebuild a simulator before running it. After a UI change, run the smoke routes: they assert on
activity names and focus orders.

## Flash and monitor

Flash firmware:

```sh
pio run -e pokemon-x3 --target upload
```

Open serial monitor:

```sh
pio device monitor
```

Optional enhanced monitor:

```sh
python3 -m pip install pyserial colorama matplotlib
python3 scripts/debugging_monitor.py
```

## Driving a reader over USB serial

Test builds (`PLATFORMIO_BUILD_FLAGS=-DCROSSINK_SERIAL_INPUT=1`, X4 Pro and Metalio Plus) take keys, taps, swipes and
screenshot requests over the serial port: `scripts/dev/serial_input.py` (one script of steps, e.g.
`"RIGHT:900;wait:3000;tap:240,400;swipe:X1,Y1,X2,Y2;shot:name"`) and `scripts/dev/serial_drive.py` (keeps one port open and
the log). From Git Bash set `MSYS_NO_PATHCONV=1` before passing SD paths such as `/.crosspoint/...`.

## Touch keyboard diagnostic capture

On the keyboard diagnostic branch, closing a touch keyboard prints three `KBD`
summary lines. Counts and timings are collected in memory while typing; no typed
text, key values, coordinates, or passwords are logged by this diagnostic.

1. Build and flash the diagnostic revision, then connect the X4 Pro with a USB
   data cable. Leave USB Drive mode closed so the firmware serial port is available.
2. In a terminal in the firmware checkout, run `pio device list`. Find the device's
   USB serial port (on macOS, usually `/dev/cu.usbmodem...`).
3. Start capture, replacing `PORT` with that port:

   ```sh
   pio device monitor -e pokemon-x4-pro --port PORT --baud 115200 --filter log2file
   ```

   The monitor prints the saved log path under `logs/device-monitor-*.log`.
4. Open an empty text keyboard, such as Library search. Tap `1234567890` twice
   with one thumb: 20 taps total. Wait a second and close the keyboard using the
   device's Home key. The three `KBD` lines appear when the keyboard exits.
5. Repeat once slowly and once at the speed that loses letters, using a fresh
   keyboard session each time. Record the displayed text for each run. Avoid
   corrections during the test so insertion counts can be compared with 20.
6. Press Ctrl+C to end capture. Send the saved log and the displayed text from
   both runs. No cache reset is required.

`contacts` and `multi` count observed contact sequences and transitions into
multiple contacts. `releases` counts the HAL's exposed release events;
`sdk_taps` and `mapped_taps` show taps accepted by each routing layer.
`actions` counts dispatched touch key actions, including controls;
`long_actions` is their long-press subset. `insertions` counts successful text
insert operations (a URL snippet is one operation).

`max_loop_gap_ms` measures the largest gap between keyboard loop calls;
`max_draw_ms` measures CPU drawing, and `max_display_ms` measures the display
submission/wait. These are observations from the firmware polling path, not a
trace of every controller frame: a contact never sampled by the firmware cannot
appear in the counters. Simulator compilation cannot verify hardware timing.

## Panel trials on a reader

Changes to how the panel is driven that nobody has judged on a real screen are off behind the hidden setting
`panelTrials` (`src/util/PanelTrials.h`, `PanelDriver::Trial`). With the reader off, put `"panelTrials": N` in
`/.crosspoint/crossink-settings.json` and restart. Try one value at a time and compare with 0.

- **1** (X4 Pro, X4 Classic with a UC8179 or UC8279 panel): Desk on battery for an hour, then a font download or an SD
  update. Leftover digits, faded surroundings, block edges, a clean Home afterwards; Desk again in Night Mode.
- **2** (X4 Pro, same panels): 30 pages, menus, then a picture. Old text left after a clean refresh, grays in the picture.
- **4** (X4 or X4 Pro with a UC8179, or a UC8279 other than 0x67-0x69): 30 pages with text anti-aliasing off. Ghosting,
  gray backgrounds.
- **8** (X3 with a UC8279d, `-u` on Desk's `drawn` log line): **short tests only, set it back to 0 afterwards.** Awake,
  open and leave a gray picture ten times, and in a book go text page, picture page, next page. Look for the picture's
  ghost, and for text of the page before the picture. Leaving takes one refresh instead of two, but the drive that page
  left on a pixel is not paid back when the next page differs there: in the driver's tables, net frames for black,
  picture, white are 0 without the trial and +26 with it; for white, picture, black, white +26 and -26.
- **16** (X4 Pro, X3): sleep from a dense text page to a cover or a custom image. Is the old page gone, and is the extra
  flash acceptable? Does not need 2.

## Useful bug report contents

- Firmware version and build environment
- Exact steps to reproduce
- Expected vs actual behavior
- Serial logs from boot through failure
- Whether issue reproduces after clearing the affected book cache or using **Clear Reading Cache**

## Common troubleshooting references

- [Common Issues](../troubleshooting.md)
