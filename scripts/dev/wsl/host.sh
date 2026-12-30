# host.sh <name>: build and run every host test of ~/b9-<name> (xpg-main: that clone)
. "$(dirname "$0")/env.sh"; cd ~/b9-$1 2>/dev/null || cd ~/$1 || exit 1
L=~/logs/$1; mkdir -p $L; s=$(date +%s)
cmake -S test -B test/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE=/usr/bin/python3 "${FC[@]}" > $L/cmake.log 2>&1 || { tail -20 $L/cmake.log; exit 1; }
nice ninja -C test/build -k 0 -j${J:-10} > $L/host.log 2>&1; echo "host build rc=$? $(( $(date +%s)-s ))s"
grep -E "error:|^FAILED" $L/host.log | head -20
(cd test/build && ctest -j10 --output-on-failure > $L/ctest.log 2>&1); echo "ctest rc=$? $(( $(date +%s)-s ))s"
grep -E 'tests passed|\*\*\*(Failed|Timeout|Not Run|Exception)' $L/ctest.log | head -40
