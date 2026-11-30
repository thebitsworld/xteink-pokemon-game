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
pio run -e simulator
.pio/build/simulator/program
```

Use the X4 Pro environment to enable its touch, frontlight, and Home-key behavior:

```sh
pio run -e x4-pro-simulator -t run_simulator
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

The `H` mapping is active only in `x4-pro-simulator` (and the X4 Pro based envs below).

## Metalio E-INK4 Plus

```sh
pio run -e pokemon-metalio-plus-simulator -t run_simulator
```

The simulator library has no Metalio Plus profile, so this env runs on its X4 Pro one (touch, frontlight,
Home key) and `scripts/simulator_metalio_plus.py` patches the env's copy of the library for the Plus panel:
1216x684, so the Ink UI picks its 297 PPI theme. App flags follow `pokemon-metalio-plus` (Ink UI and its large
fonts, Pokémon, Lua apps; no Game Boy, no USB Drive).

Not simulated: the Plus hardware code (`FREEINK_DEVICE_METALIO_PLUS` stays off), so no standby or glass
record, and the cover and volume keys are the X4 Pro keys above. The device name reads `xteink_x4_pro`. If
the unpinned simulator library changes the lines the script patches, the build stops and names the patch.

## Cache Note

On first open of an EPUB, an **Indexing...** popup appears while the section cache is built in `.crosspoint/`.

If rendering looks stale after a code change, delete `./fs_/.crosspoint/` to clear simulator caches.
