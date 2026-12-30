# fw.sh <branch> <units...>: firmware images one at a time, from ~/xpg-main (C3, S3) and ~/xpg-plus (Plus)
. "$(dirname "$0")/env.sh"; unset CMAKE_CXX_COMPILER_LAUNCHER CMAKE_C_COMPILER_LAUNCHER; export TMPDIR=/tmp
B=$1; shift
[ -d ~/.platformio-s3 ] || cp -a ~/.platformio ~/.platformio-s3
for u in "$@"; do
 T=~/xpg-main P=~/.venv-pio/bin/pio C=~/.platformio-s3
 case $u in plus) e=pokemon-metalio-plus T=~/xpg-plus P=~/.venv-pio620/bin/pio C=~/.platformio-s31;; x3) e=pokemon-x3 C=~/.platformio;; x4pro) e=pokemon-x4-pro;; x4classic) e=pokemon-x4-classic;; esac
 cd $T && git fetch -q origin && git checkout -q -f --detach origin/$B; h=$(git rev-parse --short HEAD); O=$WIN_HOME/firmware-builds/$B-$h; O=${O/trial\//}; mkdir -p $O/$e; s=$(date +%s)
 PATH="$(dirname $P):$PATH" PLATFORMIO_CORE_DIR=$C nice $P run -j${J:-6} -e $e > ~/logs/fw-$e.log 2>&1; r=$?
 echo "== $e exit $r $(( $(date +%s)-s ))s $h"; grep -E 'Flash cache audit|Flash: \[|RAM:  |error:|Error:' ~/logs/fw-$e.log | head
 [ $r = 0 ] && cp .pio/build/$e/*.bin .pio/build/$e/firmware.elf $O/$e/; cp ~/logs/fw-$e.log $O/$e.log
done
