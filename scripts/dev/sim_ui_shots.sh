#!/bin/bash
# Screenshots of the main screens in a simulator, for checking the UI at another text size (or any UI change):
# Today, Library, Pokémon, Apps, Settings, a Settings page, a book and its menu.
#
#   bash scripts/dev/sim_ui_shots.sh <env> <out dir> [font step]
#   env:       pokemon-simulator-X3 (buttons) | pokemon-x4-pro-simulator | pokemon-metalio-plus-simulator (touch)
#   font step: every UI text that many sizes up (+1) or down (-1) (CROSSINK_UI_FONT_STEP, simulator only); default 0
# Options by environment: BOOKS=<dir> of books for the card's /books (default the Windows copy's books/),
# WEATHER=1 puts a fresh Desk weather report on the card, PY=<python with Pillow> to turn the BMPs into PNGs (default ~/.venv-tests/bin/python), SETTINGS_JSON=<the card's
# crossink-settings.json> (default Vietnamese, UTC+7), STATE_JSON=<the card's state.json> (default: release notes
# seen; '{"releaseNotesSeen":0}' opens What's New at boot), ROUTE / SHOTLIST (below).
# FONTS=<dir> of font family folders copied to the card's /.fonts (e.g. a .ttf family with SETTINGS_JSON's
# "sdFontFamilyName" set to its folder's name).
# ROUTE2 / SHOTLIST2: the same for the process a restart starts (times count from the restart). Check for Updates and
# other network screens restart the reader first; without ROUTE2 the simulator then sits in WifiSelection with no keys
# and no QUIT until the time limit (the "hang" of the 2026-12 audit).
# CROSSPOINT_SIM_WIFI_NETWORKS="name:-50;cafe:-70:open" sets the networks a scan finds.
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
[ -n "${FONTS:-}" ] && cp -r "$FONTS" "$CARD/fs_/.fonts"
DEFAULT_SETTINGS='{"language":"VI","clockUtcOffsetQ":76}'
echo "${SETTINGS_JSON:-$DEFAULT_SETTINGS}" > "$CARD/fs_/.crosspoint/crossink-settings.json"
DEFAULT_STATE='{"releaseNotesSeen":4}'
echo "${STATE_JSON:-$DEFAULT_STATE}" > "$CARD/fs_/.crosspoint/state.json"

# CARD_COPY="<file or folder>:<card path>;..." copies files or folders onto the card (a /quotes.txt, /pokemon art).
for pair in ${CARD_COPY:+${CARD_COPY//;/ }}; do mkdir -p "$CARD/fs_$(dirname "${pair#*:}")"; cp -rp "${pair%%:*}" "$CARD/fs_${pair#*:}"; done

# WEATHER=1: a fresh Desk weather report on the card (Today's weather bar), "Hà Nội", 24°, AQI 62.
if [ "${WEATHER:-0}" = 1 ]; then
  NOW=$(date -u +%s)
  printf '%s 62 18\n{"current":{"time":"2026-12-16T12:00","weather_code":3,"temperature_2m":24,"is_day":1},"hourly":{"time":[],"weather_code":[],"temperature_2m":[]},"daily":{"temperature_2m_max":[27],"temperature_2m_min":[19]}}' "$NOW" \
    > "$CARD/fs_/.crosspoint/desk-weather.json"
  echo '{"city":"Hà Nội"}' > "$CARD/fs_/.crosspoint/desk.json"
fi

# Tabs change with Right / Left on every reader (touch readers have the keys too): Today, Library, Pokémon, then
# Vạn Quyển (its game opens; Back returns to Today), Settings (left of Today), a Settings page, a book and its menu.
IN="6000:RIGHT;10000:RIGHT;14000:RIGHT;18500:BACK;21000:LEFT;25000:CONFIRM;29000:BACK;30500:BACK;33000:RIGHT"
SH="5000:01-today;9000:02-library;13000:03-pokemon;17500:04-vanquyen;24000:05-settings;28000:06-settings-page"
SH="$SH;37000:07-library-again;44000:08-book;49000:09-book-menu;59000:10-today-reading"
if [ "$ENV" = pokemon-simulator-X3 ]; then
  IN="$IN;37500:CONFIRM;45000:CONFIRM;50000:BACK;51500:BACK;53000:BACK;60000:QUIT"
else
  IN="$IN;37500:TAP:0.17,0.3;45000:CONFIRM;50000:BACK;51500:BACK;53000:BACK;60000:QUIT"
fi
# ROUTE / SHOTLIST replace the route and the shots ("ms:KEY;..." and "ms:name;..."), e.g. to open another page.
IN=${ROUTE:-$IN}
SH=${SHOTLIST:-$SH}
SHOTS=""
for s in ${SH//;/ }; do SHOTS="$SHOTS;${s%%:*}:$CARD/shots/${s#*:}.bmp"; done
SHOTS2=""
for s in ${SHOTLIST2:+${SHOTLIST2//;/ }}; do SHOTS2="$SHOTS2;${s%%:*}:$CARD/shots/${s#*:}.bmp"; done
[ -z "${ROUTE2:-}" ] || export CROSSPOINT_SIM_INPUT_SCRIPT_AFTER_REBOOT="$ROUTE2" \
  CROSSPOINT_SIM_SCREENSHOTS_AFTER_REBOOT="${SHOTS2#;}"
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
