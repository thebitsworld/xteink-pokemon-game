---
title: Getting Started
parent: Development
nav_order: 1
---

# Getting Started

This guide helps you build and run this fork of CrossInk (xteink-pokemon-game) locally.

## Prerequisites

- PlatformIO Core (`pio`) or VS Code + PlatformIO IDE
- Python 3.8+
- `clang-format` 21+ in your `PATH` (CI uses clang-format 21)
- USB-C cable
- An Xteink X3, X4, X4 Pro or X4 Classic, or a Metalio E-INK4 Plus, for hardware testing

If `./bin/clang-format-fix` fails with either of these errors, install clang-format 21:

- `clang-format: No such file or directory`
- `.clang-format: error: unknown key 'AlignFunctionDeclarations'`

Examples:

```sh
# Debian/Ubuntu (try this first)
sudo apt-get update && sudo apt-get install -y clang-format-21

# If the package is unavailable, add LLVM apt repo and retry
wget https://apt.llvm.org/llvm.sh
chmod +x llvm.sh
sudo ./llvm.sh 21
sudo apt-get update
sudo apt-get install -y clang-format-21

# macOS (Homebrew)
brew install clang-format
```

Then verify:

```sh
clang-format-21 --version
```

The reported major version must be 21 or newer.

## Clone and initialize

```sh
git clone --recursive https://github.com/thebitsworld/xteink-pokemon-game
cd xteink-pokemon-game
```

If you already cloned without submodules:

```sh
git submodule update --init --recursive
```

## Build

```sh
pio run -e pokemon-simulator-X3 -j1
pio run -e pokemon-x3 -j1
```

Always select one environment and use `-j1`. This fork builds only the `pokemon-*` environments:

| Environment | Device |
| --- | --- |
| `pokemon-x3` | X3 and X4 (one image, `firmware-x3-x4.bin`) |
| `pokemon-x4-pro` | X4 Pro (`pokemon-x4-pro-desk-test` adds Desk's battery loop) |
| `pokemon-x4-classic` | X4 Classic |
| `pokemon-metalio-plus` | Metalio E-INK4 Plus (PlatformIO Core 6.2.0 exactly; see [the port notes](./metalio-e-ink4-plus.md)) |
| `pokemon-simulator-X3`, `pokemon-x4-pro-simulator`, `pokemon-metalio-plus-simulator` | desktop simulators, on the fork thebitsworld/crossink-simulator pinned by commit (`custom_simulator_lib`) |

Upstream's `default`, `simulator`, Sticky, EEGO and Picco environments are not in this fork's `platformio.ini`.
On Windows, build in WSL: native Windows builds fail.

S3 debug builds log errors and info by default. To include verbose debug logs,
set `s3_debug_log_level = 2` under `[crossink]` in `platformio.local.ini`.

### Font download hosting

Font downloads accept a `CROSSINK_FONT_BASE_URL` build environment
variable to use a custom host. When it is unset, font downloads use the matching
versioned GitHub release in `thebitsworld/xteink-pokemon-fonts` (published by
`.github/workflows/release-fonts.yml`), including its individual font files. The
Metalio Plus reads `fonts-plus.json` (16-32 pt) instead of `fonts.json`.

Use an HTTP or HTTPS URL ending in `/`. Firmware appends
`sd-fonts-m<manifest-version>-b<font-version>/fonts.json`, so point the variable
at the parent directory of those versioned folders (the Plus appends `fonts-plus.json`). The catalog's `baseUrl`
should also point at your own font files.

For GitHub release and release-candidate builds, add `CROSSINK_FONT_BASE_URL`
under **Settings → Secrets and variables → Actions → Variables**. For local
builds, export the same environment variable before running PlatformIO.
Language and hyphenation files come from the `xteink-pokemon-languages.zip`
release asset (build with `-DCROSSINK_LANGUAGE_BUNDLE_BASE_URL=...` to take it from another release).

HTTP remains supported for public font hosting. HTTPS font downloads use the
streaming wolfSSL transport already used by other network features, avoiding
the esp_http_client path that has stalled on ESP32-C3 devices. Downloaded font
files are validated by CRC before installation.

## Flash

```sh
pio run -e pokemon-x3 --target upload
```

A USB-locked X3 takes its image from the SD card instead (the site has a guide for locked readers). Flash the Metalio Plus with
`scripts/metalio_plus/flash_plus.py` (it writes only the app slot and otadata, after a verified backup).

## Validation

```sh
./bin/clang-format-fix
pio check -e pokemon-x3 --fail-on-defect low --fail-on-defect medium --fail-on-defect high
pio run -e pokemon-x3 -j1
```

## What to read next

- [Architecture Overview](./architecture.md)
- [Testing and Debugging](./testing-debugging.md)
