#!/bin/bash
# Watch the Library's background scan of a big card in a simulator: a fresh SD card (no index), the Library tab
# opened, screenshots at fixed times, the scan log and the LIBSCAN / LIBIDX lines at the end.
#
#   bash scripts/dev/sim_library_scan.sh [env] [books dir]
#   env:       pokemon-simulator-X3 (default) | pokemon-x4-pro-simulator | pokemon-metalio-plus-simulator
#   books dir: a folder of books linked as the card's /books (default ~/libtest; made with 3,000 TXT books in 6
#              folders when missing)
# Options by environment: OUT=<dir> for screenshots and logs (default /tmp/sim_library_scan_<env>),
# METADATA=1 turns "Use book metadata" on, EPUBS=<dir> copies that folder's EPUBs into /books/epub too.
# The simulator must be built first (pio run -e <env> in $XPG_MAIN); a firmware pio run may delete simulator builds.
# Screenshots are BMPs at the panel's size; the scan log says when each index of the first books was installed
# ("install ok") and how long the walk waited for input, screens and covers.
set -u
MAIN=${XPG_MAIN:-$HOME/xpg-main}
ENV=${1:-pokemon-simulator-X3}
BOOKS=${2:-$HOME/libtest}
OUT=${OUT:-/tmp/sim_library_scan_$ENV}
rm -rf "$OUT"; mkdir -p "$OUT"
if [ ! -d "$BOOKS" ]; then
  for f in $(seq 1 6); do
    mkdir -p "$BOOKS/folder$f"
    for i in $(seq 1 500); do echo "book $f $i" > "$BOOKS/folder$f/Sách thử $f-$i.txt"; done
  done
fi
CARD=$(mktemp -d); mkdir -p "$CARD/fs_/.crosspoint" "$CARD/fs_/books"
ln -s "$BOOKS" "$CARD/fs_/books/main"
if [ -n "${EPUBS:-}" ]; then mkdir -p "$CARD/fs_/books/epub"; cp "$EPUBS"/*.epub "$CARD/fs_/books/epub/"; fi
META=${METADATA:-0}
echo "{\"language\":\"VI\",\"libraryUseMetadata\":$META}" > "$CARD/fs_/.crosspoint/crossink-settings.json"
echo '{"releaseNotesSeen":3}' > "$CARD/fs_/.crosspoint/state.json"
SHOTS=""
for t in 4000 8000 12000 20000 30000 45000 60000 90000 120000; do SHOTS="$SHOTS;$t:$OUT/s$t.bmp"; done
cd "$CARD"
# 3000:RIGHT opens the Library tab from Today on a button reader.
SDL_VIDEODRIVER=offscreen CROSSPOINT_SIM_INPUT_SCRIPT="3000:RIGHT;125000:QUIT" CROSSPOINT_SIM_SCREENSHOTS="${SHOTS#;}" \
  CROSSINK_SIMULATOR_PSRAM_TOTAL=8388608 timeout 150 "$MAIN/.pio/build/$ENV/program" > "$OUT/run.log" 2>&1
cp fs_/.crosspoint/library-scan-log.txt "$OUT/" 2>/dev/null
grep -E "LIBIDX|LIBSCAN" "$OUT/run.log" | grep -v "progress t=" | head -40
cd /; rm -rf "$CARD"
echo "screenshots and logs: $OUT"
