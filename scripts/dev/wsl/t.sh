# t.sh <name> <ctest regex> <ninja targets...>: sync a worktree, build only those targets, run matching tests
N=$1; R=$2; shift 2; s=$(date +%s)
[ -f test/build/build.ninja ] || true
cmake -S test -B test/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE=/usr/bin/python3 "${FC[@]}" > /tmp/cm-$N.log 2>&1 || { tail -20 /tmp/cm-$N.log; exit 1; }
nice ninja -C test/build -k 0 -j6 "$@" > ~/logs/t-$N.log 2>&1; echo "build $? $(( $(date +%s)-s ))s"; grep -E "error|FAILED" ~/logs/t-$N.log | head -20
(cd test/build && ctest -j8 --output-on-failure -R "$R" > ~/logs/tc-$N.log 2>&1); grep -E "tests passed|Failure|Expected|Actual|Which|trace|\*\*\*" ~/logs/tc-$N.log | head -${H:-40}; echo "$(( $(date +%s)-s ))s"
