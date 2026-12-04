---
title: Simulator
nav_order: 15
---

# Development Device Simulator

CrossInk can run in the [CrossPoint simulator](https://github.com/uxjulia/crosspoint-simulator), which renders the e-ink display in an SDL2 window. Use it for quick sanity checks without flashing firmware every time.

## Platform Support

The simulator supports macOS and Linux. Its native MD5 shim uses CommonCrypto on macOS and OpenSSL on Linux.

Native Windows is not supported. Use WSL and follow the Linux instructions.

## Prerequisites

```sh
# macOS
brew install sdl2

# Linux (Debian/Ubuntu)
sudo apt install libsdl2-dev libssl-dev
```

## Setup

Place EPUB books in `./fs_/books/` relative to the project root. That maps to the SD-card `/books/` path on device.

## Build And Run

```sh
pio run -e pokemon-simulator-X3
.pio/build/pokemon-simulator-X3/program
```

Use the X4 Pro environment to enable its touch, frontlight, and Home-key behavior:

```sh
pio run -e pokemon-x4-pro-simulator -t run_simulator
```

## Keyboard Controls

| Key | Action |
| --- | --- |
| Up / Down | Page back / forward (side buttons) |
| Left / Right | Left / right front buttons |
| Return | Confirm / Select |
| Escape | Back |
| P | Power |
| H | X4 Pro Home key (tap to go Home; hold for 700 ms to toggle the reader menu) |

The `H` mapping is active only in `pokemon-x4-pro-simulator` (and the X4 Pro based envs below).

## Metalio E-INK4 Plus

```sh
pio run -e pokemon-metalio-plus-simulator -t run_simulator
```

This env uses our fork of the simulator library,
[thebitsworld/crossink-simulator](https://github.com/thebitsworld/crossink-simulator), pinned to a commit in
`simulator-base`'s `custom_simulator_lib` (every simulator env uses it since 2026-12-04). Its `SIMULATOR_DEVICE_METALIO_PLUS` profile
gives the Plus's 1216x684 panel, so the Ink UI picks its 297 PPI theme, and the `metalio_plus` board: touch, cover
Home key, warm/cool frontlight, RTC, no USB Drive. The window opens in portrait (as the unit is held) and shrinks
to fit a shorter screen; clicks still land on panel pixels. App flags follow `pokemon-metalio-plus` (Ink UI and its
large fonts, Pokémon, Lua apps; no Game Boy).

| Key | Metalio Plus key |
| --- | --- |
| Up / Down | Volume + / − |
| Return | BOOT (Confirm) |
| Escape | Cover Back |
| Right | Cover Next |
| H | Cover Home (tap; hold 700 ms for the reader menu) |
| P | Power |
| Mouse | Touch, tap and swipe |

Left does nothing: the Plus has no Left key. The firmware reads `H` straight from the keyboard, so the input
script's `HOME` event does not reach it (as on the X4 Pro simulator).

Not simulated: the Plus hardware code (`FREEINK_DEVICE_METALIO_PLUS` stays off), so no standby or glass record.
To change the profile, commit to the fork, then move the pin in `platformio.ini` to that commit.

## Cache Note

On first open of an EPUB, an **Indexing...** popup appears while the section cache is built in `.crosspoint/`.

If rendering looks stale after a code change, delete `./fs_/.crosspoint/` to clear simulator caches.
