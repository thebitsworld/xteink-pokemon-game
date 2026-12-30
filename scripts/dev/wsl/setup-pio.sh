# As dev, after setup.sh: PlatformIO for the simulators, C3 and S3 (~/.venv-pio) and for the Plus (~/.venv-pio620).
. "$(dirname "$0")/env.sh"
(
cd ~/xpg-main
[ -d ~/.venv-pio ] || uv venv -q --python 3.14 ~/.venv-pio
uv pip install -q --python ~/.venv-pio/bin/python https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip; echo "core rc=$?"; pio --version
for e in pokemon-simulator-X3 pokemon-x3 pokemon-x4-pro; do pio pkg install -e $e > ~/logs/pkg-$e.log 2>&1; echo "pkg $e rc=$?"; tail -2 ~/logs/pkg-$e.log; done
[ -x ~/.platformio/penv/bin/python ] && uv pip install -q --python ~/.platformio/penv/bin/python "pioarduino==6.1.19"; echo "penv rc=$?"
du -sh ~/.platformio
) &
(
cd ~/xpg-plus; export PLATFORMIO_CORE_DIR=$HOME/.platformio-s31
[ -d ~/.venv-pio620 ] || uv venv -q --python 3.14 ~/.venv-pio620
uv pip install -q --python ~/.venv-pio620/bin/python "platformio==6.2.0"; echo "core rc=$?"
~/.venv-pio620/bin/pio pkg install -e pokemon-metalio-plus > ~/logs/pkg-plus.log 2>&1; echo "pkg plus rc=$?"; tail -2 ~/logs/pkg-plus.log; du -sh ~/.platformio-s31
) &
wait
