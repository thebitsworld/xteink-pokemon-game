#!/bin/bash
# Screenshots of the main screens in a simulator, for checking the UI at another text size (or any UI change):
# Today, Library, Pokémon, Apps, Settings, a Settings page, a book and its menu.
#
#   bash scripts/dev/sim_ui_shots.sh <env> <out dir> [font step]
#   env:       pokemon-simulator-X3 (buttons) | pokemon-x4-pro-simulator | pokemon-metalio-plus-simulator (touch)
#   font step: every UI text that many sizes up (+1) or down (-1) (CROSSINK_UI_FONT_STEP, simulator only); default 0
# Options by environment: BOOKS=<dir> of books for the card's /books (default the Windows copy's books/),
# PY=<python with Pillow> to turn the BMPs into PNGs (default ~/.venv-tests/bin/python), SETTINGS_JSON=<the card's
# crossink-settings.json> (default Vietnamese, UTC+7).
# Build the simulator first (pio run -e <env> in $XPG_MAIN); a firmware pio run may delete simulator builds.
set -u
MAIN=${XPG_MAIN:-$HOME/xpg-main}
ENV=$1
OUT=$(realpath -m "$2")
STEP=${3:-0}
BOOKS=${BOOKS:-/mnt/c/projects/xteink-pokemon-game/books}
PY=${PY:-$HOME/.venv-tests/bin/python}
rm -rf "$OUT"; mkdir -p "$OUT"
CARD=$(mktemp -d); mkdir -p "$CARD/fs_/.crosspoint" "$CARD/fs_/books" "$CARD/shots"
cp "$BOOKS"/*.epub "$CARD/fs_/books/" 2>/dev/null
DEFAULT_SETTINGS='{"language":"VI","clockUtcOffsetQ":76}'
echo "${SETTINGS_JSON:-$DEFAULT_SETTINGS}" > "$CARD/fs_/.crosspoint/crossink-settings.json"
echo '{"releaseNotesSeen":3}' > "$CARD/fs_/.crosspoint/state.json"

if [ "$ENV" = pokemon-simulator-X3 ]; then
  # Buttons: Left / Right change tab (Settings is left of Today), Confirm opens, Back closes.
  IN="6000:RIGHT;10000:RIGHT;14000:RIGHT;18000:LEFT;18800:LEFT;19600:LEFT;20400:LEFT;24000:CONFIRM;28000:BACK"
  IN="$IN;30000:RIGHT;34000:CONFIRM;41000:CONFIRM;46000:BACK;47500:BACK;49000:BACK;51000:LEFT;56000:QUIT"
  SH="5000:01-today;9000:02-library;13000:03-pokemon;17000:04-apps;23000:05-settings;27000:06-settings-page"
  SH="$SH;33000:07-library-again;40000:08-book;45000:09-book-menu;55000:10-today-reading"
else
  # Touch: the tab bar along the bottom (fractions of the screen), the first category / book near the top.
  Y=0.975
  IN="6000:TAP:0.3,$Y;10000:TAP:0.5,$Y;14000:TAP:0.7,$Y;18000:TAP:0.9,$Y;22000:TAP:0.5,0.22;26000:BACK"
  IN="$IN;28000:TAP:0.3,$Y;32000:TAP:0.17,0.3;39000:CONFIRM;44000:BACK;45500:BACK;47000:BACK;49000:TAP:0.1,$Y"
  IN="$IN;54000:QUIT"
  SH="5000:01-today;9000:02-library;13000:03-pokemon;17000:04-apps;21000:05-settings;25000:06-settings-page"
  SH="$SH;31000:07-library-again;38000:08-book;43000:09-book-menu;53000:10-today-reading"
fi
SHOTS=""
for s in ${SH//;/ }; do SHOTS="$SHOTS;${s%%:*}:$CARD/shots/${s#*:}.bmp"; done
cd "$CARD"
SDL_VIDEODRIVER=offscreen CROSSPOINT_SIM_INPUT_SCRIPT="$IN" CROSSPOINT_SIM_SCREENSHOTS="${SHOTS#;}" \
  CROSSINK_SIMULATOR_PSRAM_TOTAL=8388608 CROSSINK_UI_FONT_STEP="$STEP" \
  timeout 120 "$MAIN/.pio/build/$ENV/program" > "$OUT/run.log" 2>&1
for f in shots/*.bmp; do
  [ -f "$f" ] || continue
  n=$(basename "$f" .bmp)
  "$PY" -c "import sys;from PIL import Image;Image.open(sys.argv[1]).save(sys.argv[2])" "$f" "$OUT/$n.png"
done
cd /; rm -rf "$CARD"
ls "$OUT"
