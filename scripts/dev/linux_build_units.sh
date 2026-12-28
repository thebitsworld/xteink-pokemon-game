#!/bin/bash
# Linux laptop: firmware images, one at a time (28-40 minutes each on a full build). Run in the worktree to build.
# Usage: linux_build_units.sh [plus] [x3] [x4pro] [x4classic]   (none = all four)
# Images and logs: OUT (default ~/.cache/xteink-firmware/<commit>). Extra flags: PLATFORMIO_BUILD_FLAGS.
# S3_CORE: PlatformIO core folder for the S3 readers, kept apart so their builds do not change the C3 packages.
cd "$(git rev-parse --show-toplevel)" || exit 1
OUT="${OUT:-$HOME/.cache/xteink-firmware/$(git rev-parse --short HEAD)}"
S3_CORE="${S3_CORE:-$(dirname "$(git rev-parse --path-format=absolute --git-common-dir)")/.worktrees/system/.pio/s3-core}"
mkdir -p "$OUT"; bad=0
exec 9>"$HOME/.cache/xteink-build.lock"; flock 9
for u in ${@:-plus x3 x4pro x4classic}; do
  P="$HOME/.venv-pio/bin/pio" C="$S3_CORE"
  case $u in
    plus) e=pokemon-metalio-plus P="$HOME/.venv-pio620/bin/pio" C="$HOME/.platformio-s31" ;;
    x3) e=pokemon-x3 C="$HOME/.platformio" ;;
    x4pro) e=pokemon-x4-pro ;;
    x4classic) e=pokemon-x4-classic ;;
    *) echo "unknown reader $u"; exit 2 ;;
  esac
  [ -d "$C" ] || { echo "$e: no core folder $C"; bad=1; continue; }
  PATH="$(dirname "$P"):$PATH" PLATFORMIO_CORE_DIR="$C" nice "$P" run -j7 -e $e > "$OUT/$e.log" 2>&1; r=$?
  echo "== $e exit $r $(date +%T)"; [ $r = 0 ] || bad=1
  grep -E 'Flash cache audit|Flash: \[|RAM:  |error:' "$OUT/$e.log" | head
  # The next env's run may wipe this build folder. The ELF is needed to decode a crash.
  [ $r = 0 ] && mkdir -p "$OUT/$e" && cp .pio/build/$e/*.bin .pio/build/$e/firmware.elf "$OUT/$e/"
done
echo "images: $OUT"; exit $bad
