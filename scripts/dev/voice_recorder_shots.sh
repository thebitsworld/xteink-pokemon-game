#!/bin/bash
# Screenshots of the voice recorder (PLAN 128) in the Metalio Plus simulator, one language:
#   XPG_MAIN=<clone with the simulator built> bash scripts/dev/voice_recorder_shots.sh <EN|VI> <out dir>
# <out>/empty: Applications, the empty list, recording, the saved one, playing, paused, the delete question, Power stops.
# <out>/list: a card with recordings, one of them cut by a power loss, one a file that does not play.
# <out>/full: a card that is full after 6 s.
# <out>/reminder: a reminder that comes up while it records; Power then stops and saves under the alert.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
LANG_CODE=$1 OUT=$2
SAMPLES=$(mktemp -d)
python3 - "$SAMPLES" <<'PY'
import os, struct, sys, time
def wav(name, seconds, ago, header=True):
    data = seconds * 32000
    path = os.path.join(sys.argv[1], name)
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + (data if header else 0)) + b"WAVEfmt " +
                struct.pack("<IHHIIHH", 16, 1, 1, 16000, 32000, 2, 16) + b"data" + struct.pack("<I", data if header else 0))
        f.truncate(44 + data)
    os.utime(path, (time.time() - ago,) * 2)
wav("0001.wav", 45, 900000)
wav("2026-12-24 19-05.wav", 1834, 600000)
wav("2026-12-27 08-30.wav", 312, 350000)
wav("2026-12-27 08-30 (2).wav", 58, 349000, header=False)
wav("Họp nhóm.wav", 4521, 200000)
wav("2026-12-30 21-12.wav", 27, 80000)
with open(os.path.join(sys.argv[1], "song.wav"), "wb") as f: f.write(b"not a recording")
os.utime(os.path.join(sys.argv[1], "song.wav"), (time.time() - 990000,) * 2)
PY
export SETTINGS_JSON="{\"language\":\"$LANG_CODE\",\"clockUtcOffsetQ\":76,\"clockDateHasBeenSynced\":1}"
APPS=${APPS:-"7000:LEFT;11000:LEFT"}
TILE=${TILE:-0.5,0.41}
RECORD=${RECORD:-0.5,0.95}
ROW=${ROW:-0.4,0.12}
shots() { ROUTE=$2 SHOTLIST=$3 bash "$HERE/sim_ui_shots.sh" pokemon-metalio-plus-simulator "$OUT/$1"; }

shots empty "$APPS;16000:TAP:$TILE;19000:TAP:$RECORD;33000:TAP:$RECORD;37000:TAP:$ROW;40000:TAP:${PLAY:-0.38,0.29};48000:TAP:${PLAY:-0.38,0.29};51000:TAP:${DELETE:-0.4,0.675};54000:BACK;57000:BACK;60000:TAP:$RECORD;66000:POWER;72000:QUIT" \
  "15000:01-applications;18500:02-empty;31500:03-recording;36500:04-saved;39500:05-one;46500:06-playing;50500:07-paused;53500:08-delete;71000:09-power"
CARD_COPY="$SAMPLES:/recordings" shots list "$APPS;16000:TAP:$TILE;22000:QUIT" "20000:10-list"
CROSSINK_SIM_REC_FULL_BYTES=192044 shots full "$APPS;16000:TAP:$TILE;19000:TAP:$RECORD;32000:QUIT" "31000:11-card-full"
NOW=$(date +%s) DUE=$(((NOW + 95) / 60 * 60)) AT=$(((DUE - NOW) * 1000))
printf '%s reminder Uống nước\n' "$(TZ=UTC-7 date -d "@$DUE" "+%H:%M %Y-%m-%d")" > "$SAMPLES/reminders.txt"
CARD_COPY="$SAMPLES/reminders.txt:/.crosspoint/reminders.txt" shots reminder \
  "$APPS;16000:TAP:$TILE;19000:TAP:$RECORD;$((AT + 7000)):POWER;$((AT + 11000)):BACK;$((AT + 16000)):QUIT" \
  "$((AT + 5000)):12-reminder;$((AT + 15000)):13-after-reminder"
rm -rf "$SAMPLES"
