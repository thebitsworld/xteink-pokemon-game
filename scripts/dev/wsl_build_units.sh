#!/bin/bash
# Build reader images in WSL from a clean clone of this repo (CLAUDE.md: native Windows builds fail, and a long-lived
# working tree carries stale sdkconfig / CRLF trouble). Each clone's `origin` should point at the Windows working copy
# (/mnt/c/projects/xteink-pokemon-game), so local commits build without a push.
#
#   bash scripts/dev/wsl_build_units.sh [x4pro] [x3] [plus] [x4classic]   (no argument: x4pro x3 plus)
#   REF=<branch> builds that branch of the working copy instead of main.
#   EXTRA_FLAGS="-D..." adds build flags (a debug build).
#
# Images land in $FW_OUT as firmware-x4-pro-<hash>/, firmware-x3-x4-<hash>.bin/.elf and firmware-plus-<hash>/.
# X4 Pro and Plus are test builds (CROSSINK_SERIAL_INPUT: CMD:TAP / CMD:KEY / CMD:SCREENSHOT over USB serial); set
# SERIAL_INPUT=0 for a release-like build. Then flash:
#   X4 Pro: python -m esptool --port COM5 write-flash 0x10000 <dir>/firmware.bin
#           python -m esptool --port COM5 erase-region 0xe000 0x2000
#   Plus:   python scripts/metalio_plus/flash_plus.py --port COM7 flash <dir> --backup <your backup .bin>
#   X3:     copy the .bin to the card's root, update from the reader.
# Run it from Git Bash as: MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl_build_units.sh
set -u
MAIN=${XPG_MAIN:-$HOME/xpg-main}         # clone for X4 Pro and X3 (PlatformIO in ~/.platformio)
PLUS=${XPG_PLUS:-$HOME/xpg-plus}         # clone for the Plus (Core 6.2.0 in ~/.platformio-s31, ~/.venv-pio620)
FW_OUT=${FW_OUT:-/mnt/c/Users/VuTQ/firmware-test}
SERIAL_INPUT=${SERIAL_INPUT:-1}
UNITS=${*:-x4pro x3 plus}
FLAGS=""
[ "$SERIAL_INPUT" = 1 ] && FLAGS="-DCROSSINK_SERIAL_INPUT=1"
FLAGS="$FLAGS ${EXTRA_FLAGS:-}"  # e.g. EXTRA_FLAGS="-DFREEINK_BLE_HID_SCAN_DEBUG=1"
mkdir -p "$FW_OUT"

checkout() {  # $1 = clone: the newest main of the Windows working copy, nothing left of earlier builds
  cd "$1" || exit 1
  git checkout -q -- . && git clean -fdq src lib && git fetch -q origin && git checkout -q --detach "origin/${REF:-main}"
  git log --oneline -1
}

for unit in $UNITS; do
  case $unit in
    x4pro)
      checkout "$MAIN"; H=$(git rev-parse --short=9 HEAD)
      PATH=$HOME/.platformio/penv/bin:/usr/bin:/bin PLATFORMIO_BUILD_FLAGS="$FLAGS" \
        pio run -e pokemon-x4-pro > /tmp/x4p.log 2>&1; echo "x4pro rc=$?"
      grep -E " error|undefined reference|Flash: \[" /tmp/x4p.log | tail -3
      mkdir -p "$FW_OUT/firmware-x4-pro-$H"
      cp .pio/build/pokemon-x4-pro/firmware.bin .pio/build/pokemon-x4-pro/firmware.elf "$FW_OUT/firmware-x4-pro-$H/"
      ;;
    x4classic)
      checkout "$MAIN"; H=$(git rev-parse --short=9 HEAD)
      PATH=$HOME/.platformio/penv/bin:/usr/bin:/bin pio run -e pokemon-x4-classic > /tmp/x4c.log 2>&1
      echo "x4classic rc=$?"
      grep -E " error|undefined reference|RAM:|Flash: \[" /tmp/x4c.log | tail -3
      mkdir -p "$FW_OUT/firmware-x4-classic-$H"
      cp .pio/build/pokemon-x4-classic/firmware.bin .pio/build/pokemon-x4-classic/firmware.elf \
        "$FW_OUT/firmware-x4-classic-$H/"
      ;;
    x3)
      checkout "$MAIN"; H=$(git rev-parse --short=9 HEAD)
      PATH=$HOME/.platformio/penv/bin:/usr/bin:/bin pio run -e pokemon-x3 > /tmp/x3.log 2>&1; echo "x3 rc=$?"
      grep -E " error|undefined reference|Flash: \[" /tmp/x3.log | tail -3
      cp .pio/build/pokemon-x3/firmware.bin "$FW_OUT/firmware-x3-x4-$H.bin"
      cp .pio/build/pokemon-x3/firmware.elf "$FW_OUT/firmware-x3-x4-$H.elf"  # decodes the X3's crash_report.txt
      ;;
    plus)
      checkout "$PLUS"; H=$(git rev-parse --short=9 HEAD)
      PATH=/usr/bin:/bin PLATFORMIO_CORE_DIR=$HOME/.platformio-s31 PLATFORMIO_BUILD_FLAGS="$FLAGS" \
        "$HOME/.venv-pio620/bin/pio" run -e pokemon-metalio-plus > /tmp/plus.log 2>&1; echo "plus rc=$?"
      grep -E " error|undefined reference|RAM:|Flash: \[" /tmp/plus.log | tail -3
      D="$FW_OUT/firmware-plus-$H"; mkdir -p "$D"
      B=.pio/build/pokemon-metalio-plus
      cp $B/firmware.bin $B/firmware.elf $B/partitions.bin $B/bootloader.bin "$D/"
      ;;
    *) echo "unknown unit: $unit (x4pro, x3, plus, x4classic)"; exit 2 ;;
  esac
done
echo "ALLDONE $(git -C "$MAIN" rev-parse --short=9 HEAD)"
