#!/bin/bash
# Linux laptop: host tests, the three simulators, then the smoke routes four at a time (about 30 minutes).
# Run in the worktree to check. Logs and simulator programs: OUT (default test/build/check-all).
# X3 --pokemon is left out: it needs images/pokemon, which is not on this machine.
cd "$(git rev-parse --show-toplevel)" || exit 1
export PATH="$HOME/.venv-pio/bin:$PATH" OUT="${OUT:-$PWD/test/build/check-all}"
mkdir -p "$OUT"
exec 9>"$HOME/.cache/xteink-build.lock"; flock 9
echo "start $(date +%T) $(git rev-parse --short HEAD)"
cmake -S test -B test/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE=/usr/bin/python3 > "$OUT/cmake.log" 2>&1
nice ninja -C test/build -k 0 -j7 > "$OUT/host.log" 2>&1; echo "host build $?"
(cd test/build && ctest -j6 --output-on-failure > "$OUT/ctest.log" 2>&1); grep -E 'tests passed|\*\*\*Failed|\*\*\*Timeout' "$OUT/ctest.log"
X=pokemon-simulator-X3 P=pokemon-x4-pro-simulator M=pokemon-metalio-plus-simulator
nice pio run -j7 -e $X -e $P -e $M > "$OUT/sim.log" 2>&1; echo "simulator build $?"; grep "error:" "$OUT/sim.log" | head
for e in $X $P $M; do cp ".pio/build/$e/program" "$OUT/$e" || echo "no $e"; done
one() {
  e=$1; shift; n=$(echo "$e$*" | tr -d ' ')
  timeout 900 python3 scripts/run_simulator_smoke_test.py --no-build --env "$e" "$@" > "$OUT/smoke-$n.log" 2>&1
  echo "smoke $e $*: $?"; grep -E '\[ERR\] \[SMOKE\]' "$OUT/smoke-$n.log" | tail -1 | cut -c1-200
}
export -f one
printf '%s\n' "$X" "$P" "$M" "$X --home-navigation" "$X --lua-apps" "$X --release-notes" "$P --lua-apps" \
  "$X --toc-folding" "$P --toc-folding" "$X --charging-layout" "$P --charging-layout" "$P --page-ahead" "$P --page-turns 4" "$P --clipping-selection" "$P --image-display" "$P --bookmarks" \
  "$M --page-ahead" "$M --page-turns 4" | xargs -P4 -I{} bash -c 'one {}'
echo "done $(date +%T)"
