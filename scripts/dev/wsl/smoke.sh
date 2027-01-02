# smoke.sh <name>: every smoke route, four at a time, with the programs in ~/sims/<name>
. "$(dirname "$0")/env.sh"; cd ~/b9-$1; export OUT=~/logs/smoke-$1 SDL_VIDEODRIVER=offscreen; mkdir -p $OUT
X=pokemon-simulator-X3 P=pokemon-x4-pro-simulator M=pokemon-metalio-plus-simulator
one() { e=$1; shift; n=$(echo "$e$*" | tr -d ' '); s=$(date +%s)
 timeout 900 python3 scripts/run_simulator_smoke_test.py --no-build --env "$e" "$@" > "$OUT/$n.log" 2>&1
 echo "smoke $e $*: $? $(( $(date +%s)-s ))s $(grep -E '\[ERR\] \[SMOKE\]' "$OUT/$n.log" | tail -1 | cut -c1-160)"; }
export -f one
printf '%s\n' "$X" "$P" "$M" "$X --home-navigation" "$X --lua-apps" "$X --release-notes" "$X --about" "$P --about" "$X --file-moves" "$X --toc-folding" "$P --toc-folding" "$X --bluetooth-typing" "$P --bluetooth-typing" "$P --lua-apps" "$X --charging-layout" "$P --charging-layout" "$P --page-ahead" "$P --page-turns 4" "$P --clipping-selection" "$X --status-bar-feature" "$P --status-bar-feature" "$P --home-swipe" "$P --context-menu-sync-return library" "$P --context-menu-sync-return library-tab" "$P --file-browser-sync-return" "$P --filename-font-family Smoke" "$P --image-display" "$P --bookmarks" "$M --voice-recorder" "$M --page-ahead" "$M --page-turns 4" | xargs -P${R:-5} -I{} bash -c 'one {}'
