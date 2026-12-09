#!/bin/bash
# Screenshots of Vạn Quyển in a simulator, as PNG.
#
# usage: scripts/vanquyen_shots.sh <out dir> [env] [input script] [screenshot script]
#   env      default pokemon-simulator-X3 (build it first: pio run -e <env>)
#   input    "<ms>:<KEY>;..." (BACK CONFIRM LEFT RIGHT UP DOWN POWER SLEEP QUIT); default walks every page
#   shots    "<ms>:out/<name>.bmp;..."; default one per page
# Environment:
#   VQ_ART=<dir>       the art pack's vanquyen/ folder (default ~/vq-art/vanquyen; without it, text only)
#   VQ_PY=<python>     a Python with Pillow for BMP -> PNG (default ~/.venv-tests/bin/python)
#   VQ_SETTINGS=<json> crossink-settings.json (default Vietnamese, UTC+7, the game on)
#   and every VQ_* of scripts/vanquyen_test_save.py (VQ_SECT, VQ_CONG_HIEN, VQ_BI_TICH, VQ_ROOTS...).
# The game opens with UP, CONFIRM at 3-4 s (the Vạn Quyển card on Hôm nay); CONFIRM at 8 s closes the
# welcome message; LEFT from Động phủ reaches Tông môn, RIGHT Tu luyện.
set -e
OUT=$(realpath -m "$1"); ENV=${2:-pokemon-simulator-X3}
REPO=$(cd "$(dirname "$0")/.." && pwd)
D=$(mktemp -d)
mkdir -p "$D/fs_/.crosspoint" "$D/out" "$OUT"
ART=${VQ_ART:-$HOME/vq-art/vanquyen}
[ -d "$ART" ] && cp -r "$ART" "$D/fs_/vanquyen"
echo "${VQ_SETTINGS:-{\"vanQuyenEnabled\":1,\"language\":\"VI\",\"clockUtcOffsetQ\":76,\"sleepScreen\":13\}}" | sed 's/\}/}/' \
  > "$D/fs_/.crosspoint/crossink-settings.json"
TODAY=$(( ($(date +%s) + 7*3600) / 86400 ))
VQ_BEASTS=${VQ_BEASTS:-1} VQ_CO_DUYEN=${VQ_CO_DUYEN:-0} python3 "$REPO/scripts/vanquyen_test_save.py" \
  "$D/fs_/.crosspoint/vanquyen.bin" "$TODAY" > /dev/null
IN="3000:UP;4000:CONFIRM;8000:CONFIRM;11000:RIGHT;14000:RIGHT;17000:RIGHT;20000:RIGHT;23000:RIGHT;26000:QUIT"
SH="10500:out/1.bmp;13500:out/2.bmp;16500:out/3.bmp;19500:out/4.bmp;22500:out/5.bmp;25500:out/6.bmp"
cd "$D"
export SDL_VIDEODRIVER=offscreen CROSSINK_SIMULATOR_PSRAM_TOTAL=8388608
export CROSSPOINT_SIM_INPUT_SCRIPT="${3:-$IN}" CROSSPOINT_SIM_SCREENSHOTS="${4:-$SH}"
timeout 120 "$REPO/.pio/build/$ENV/program" > out/run.log 2>&1 || true
cd out
for f in *.bmp; do
  "${VQ_PY:-$HOME/.venv-tests/bin/python}" -c "import sys;from PIL import Image;Image.open(sys.argv[1]).save(sys.argv[2])" \
    "$f" "$OUT/${f%.bmp}.png"
done
rm -rf "$D"
ls "$OUT"
