# sims.sh <name>: the three simulators of ~/b9-<name>, copied to ~/sims/<name>
. "$(dirname "$0")/env.sh"; cd ~/b9-$1; mkdir -p .pio ~/sims/$1; [ -e .pio/libdeps ] || cp -a ~/xpg-main/.pio/libdeps .pio/libdeps
# The copied links name the clone they come from: without this an edited SDK library is taken from there.
sed -i "s#\"cwd\": \"[^\"]*\"#\"cwd\": \"$PWD\"#" .pio/libdeps/*/*.pio-link
unset CMAKE_CXX_COMPILER_LAUNCHER CMAKE_C_COMPILER_LAUNCHER; s=$(date +%s)
for e in pokemon-simulator-X3 pokemon-x4-pro-simulator pokemon-metalio-plus-simulator; do
nice pio run -e $e -j 7 > ~/logs/sim-$1-$e.log 2>&1; echo "$e rc=$? $(( $(date +%s)-s ))s"; grep -E "error:|undefined ref|Error:" ~/logs/sim-$1-$e.log | head -5; cp .pio/build/$e/program ~/sims/$1/$e; done
