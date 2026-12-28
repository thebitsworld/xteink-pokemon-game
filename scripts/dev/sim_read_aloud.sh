#!/bin/bash
# Read aloud in the Plus simulator (silent voice), with panel refreshes and the light logged through gdb. For PLAN 218.
# Usage: PROGRAM=<Plus simulator program> BOOK=<epub> sim_read_aloud.sh <new out folder> [route] [shots "ms:name;..."]
# The built-in steps open the book and start the voice; <route> goes on from there (default: Power at 23 s turns the
# screen off, a tap is ignored, Power at 52 s brings the page back). SETTINGS_JSON sets other settings, CH the
# milliseconds a character takes, REM=1 a reminder in 2 minutes, T the time limit in seconds.
set -e
: "${PROGRAM:?set PROGRAM}" "${BOOK:?set BOOK}"
[ -n "$1" ] && [ ! -e "$1" ] || { echo "give an out folder that does not exist yet"; exit 2; }
mkdir -p "$1"; OUT=$(realpath "$1"); PROGRAM=$(realpath "$PROGRAM")
ROUTE=${2:-"23000:P:1200;28000:TAP:0.8,0.5;52000:P:1200;58000:QUIT"}; SHOTS=${3:-"26000:dark;50000:still;57000:back"}
C=$OUT/card; mkdir -p "$C/fs_/.crosspoint" "$C/fs_/books"; cp "$BOOK" "$C/fs_/books/a.epub"
[ -n "$SETTINGS_JSON" ] || SETTINGS_JSON='{"language":"EN","frontlightOn":1,"longPwrBtn":1}'
echo "$SETTINGS_JSON" > "$C/fs_/.crosspoint/crossink-settings.json"
echo '{"releaseNotesSeen":9,"welcomeStep":255}' > "$C/fs_/.crosspoint/state.json"
[ -z "$REM" ] || for z in UTC Asia/Ho_Chi_Minh; do
  echo "$(TZ=$z date -d '+2 min' +%H:%M) daily reminder Tea"
done > "$C/fs_/.crosspoint/reminders.txt"
cat > "$OUT/ra.gdb" <<'G'
set pagination off
handle SIGALRM SIGUSR1 nostop noprint pass
break *'HalDisplay::refreshDisplay(HalDisplay::RefreshMode, bool)'
commands
silent
printf "PANEL mode=%d\n", $esi
continue
end
break *'HalFrontlight::setOn(bool)'
commands
silent
printf "LIGHT %d\n", $esi & 255
continue
end
run
G
SH=; for s in ${SHOTS//;/ }; do SH="$SH;${s%%:*}:$OUT/${s#*:}.bmp"; done
START="5000:RIGHT;10000:TAP:0.17,0.3;14000:CONFIRM;16000:TAP:0.7,0.97;18000:TAP:0.3,0.545"
cd "$C"
SDL_VIDEODRIVER=offscreen CROSSPOINT_SIM_INPUT_SCRIPT="$START;$ROUTE" CROSSPOINT_SIM_SCREENSHOTS="${SH#;}" \
  CROSSINK_SIMULATOR_PSRAM_TOTAL=16777216 CROSSINK_SIM_TTS_CHAR_MS=${CH:-6} \
  timeout "${T:-170}" gdb -q -batch -x "$OUT/ra.gdb" --args "$PROGRAM" > "$OUT/run.log" 2>&1 || echo "exit $?"
grep -aE "PANEL|LIGHT|TTS|Entering|SLP|Quick Lock|REM|rror" "$OUT/run.log" | sed -n '/session open/,$p' | uniq -c | cut -c1-170
