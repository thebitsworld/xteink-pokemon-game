#!/bin/bash
# Screenshots of every Lua app in a simulator with a calibrated (inset) screen, and a check for ink drawn outside the
# safe area (PLAN 134: apps that do not read get_metrics().safe_*).
#
#   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/sim_lua_app_shots.sh \
#       <env> <out dir> [app id ...]
#   env: pokemon-x4-pro-simulator | pokemon-metalio-plus-simulator | pokemon-simulator-X3
#   app ids: folders of apps/ (default: all of them)
# Options: INSET=<px> calibrated edge on every side (default 16, max 32); NOBUILD=1 reuses the last build;
# KEYS="ms:KEY;..." input after the app opens (default: Confirm twice, a shot after each);
# PY=<python with Pillow> (default ~/.venv-tests/bin/python); SRC=<apps dir> (default the built tree's apps/);
# REF=<branch> builds that branch of the working copy instead of main (its apps/ too, unless SRC is given).
#
# It builds the simulator in $XPG_MAIN (~/xpg-main) at the Windows copy's main with sim_open_app.patch applied (the
# simulator then opens /.crosspoint/apps/$CROSSINK_SIM_OPEN_APP 3 s after boot); the clone is reset afterwards.
# Output: <out>/<app>-<n>.png and <out>/report.csv (app, shot, ink pixels in the top / right / bottom / left band).
set -u
MAIN=${XPG_MAIN:-$HOME/xpg-main}
ENV=$1
OUT=$(realpath -m "$2")
shift 2
REPO=/mnt/c/projects/xteink-pokemon-game
REF=${REF:-main}
PY=${PY:-$HOME/.venv-tests/bin/python}
INSET=${INSET:-16}
KEYS=${KEYS:-"8000:CONFIRM;11500:CONFIRM"}
SHOTS_AT=${SHOTS_AT:-"7000:1;11000:2;15000:3"}
# The apps of the built tree (the branch's), unless SRC is given.
SRC=${SRC:-$MAIN/apps}
APPS=("$@")
if [ ${#APPS[@]} -eq 0 ]; then
  for d in "$SRC"/*/; do [ -f "$d/main.lua" ] && APPS+=("$(basename "$d")"); done
fi

if [ "${NOBUILD:-0}" != 1 ]; then
  cd "$MAIN" || exit 1
  git checkout -q -- . && git clean -fdq src lib && git fetch -q origin && git checkout -q --detach "origin/$REF"
  git log --oneline -1
  git apply scripts/dev/sim_open_app.patch || exit 1
  export PATH=$HOME/.platformio/penv/bin:$HOME/.platformio/packages/tool-cmake/bin:/usr/bin:/bin
  pio run -e "$ENV" > "/tmp/sim_apps_$ENV.log" 2>&1; rc=$?
  git checkout -q -- src
  echo "build $ENV rc=$rc"; [ $rc = 0 ] || { grep -E " error" "/tmp/sim_apps_$ENV.log" | head; exit 1; }
fi

rm -rf "$OUT"; mkdir -p "$OUT"
echo "app,shot,top,right,bottom,left" > "$OUT/report.csv"
for app in "${APPS[@]}"; do
  CARD=$(mktemp -d); mkdir -p "$CARD/fs_/.crosspoint/apps" "$CARD/shots"
  cp -r "$SRC/$app" "$CARD/fs_/.crosspoint/apps/$app"
  echo '{"language":"VI","clockUtcOffsetQ":76}' > "$CARD/fs_/.crosspoint/crossink-settings.json"
  echo '{"releaseNotesSeen":5,"welcomeStep":255}' > "$CARD/fs_/.crosspoint/state.json"
  # Screen Calibration record v2: 'S' 'C' 2, edges T R B L, two corner insets, XOR checksum.
  "$PY" -c "import sys
i=int(sys.argv[2]); r=[83,67,2,i,i,i,i,0,0]; c=0
for b in r: c^=b
open(sys.argv[1],'wb').write(bytes(r+[c]))" "$CARD/cal.nvs" "$INSET"
  SHOTS=""
  for s in ${SHOTS_AT//;/ }; do SHOTS="$SHOTS;${s%%:*}:$CARD/shots/$app-${s#*:}.bmp"; done
  last=$(echo "$KEYS;$SHOTS_AT" | tr ';' '\n' | cut -d: -f1 | sort -n | tail -1)
  (cd "$CARD" && SDL_VIDEODRIVER=offscreen CROSSINK_SIM_OPEN_APP="$app" CROSSINK_CALIBRATION_PATH="$CARD/cal.nvs" \
    CROSSPOINT_SIM_INPUT_SCRIPT="$KEYS;$((last + 1000)):QUIT" CROSSPOINT_SIM_SCREENSHOTS="${SHOTS#;}" \
    CROSSINK_SIMULATOR_PSRAM_TOTAL=8388608 timeout 60 "$MAIN/.pio/build/$ENV/program" > "$OUT/$app.log" 2>&1)
  for f in "$CARD"/shots/*.bmp; do
    [ -f "$f" ] || continue
    n=$(basename "$f" .bmp)
    "$PY" - "$f" "$OUT/$n.png" "$INSET" "$app" "${n##*-}" >> "$OUT/report.csv" <<'EOF'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("L")
img.save(sys.argv[2])
w, h = img.size
i = int(sys.argv[3])
px = img.load()
def ink(x0, y0, x1, y1):
    return sum(1 for y in range(y0, y1) for x in range(x0, x1) if px[x, y] < 128)
print(f"{sys.argv[4]},{sys.argv[5]},{ink(0, 0, w, i)},{ink(w - i, 0, w, h)},{ink(0, h - i, w, h)},{ink(0, 0, i, h)}")
EOF
  done
  grep -q -iE "lua error|LUA_ERR|traceback" "$OUT/$app.log" && echo "$app: Lua error (see $app.log)"
  rm -rf "$CARD"
done
echo "== apps with ink outside the safe area (top,right,bottom,left):"
awk -F, 'NR > 1 && ($3 + $4 + $5 + $6) > 0 {print}' "$OUT/report.csv"
