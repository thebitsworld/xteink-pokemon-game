#!/bin/bash
# Run smoke-test routes on a simulator already built in the WSL clone ~/xpg-main (wsl_build_sims.sh), one after the
# other, printing each route's result and its last errors. "" is the base route.
#   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/sim_smoke_routes.sh \
#       pokemon-simulator-X3 "" --dictionary --lua-apps
cd ~/xpg-main || exit 1
export SDL_VIDEODRIVER=offscreen
env=$1; shift
for f in "$@"; do
  echo "== ${f:-base}"
  timeout 400 python3 scripts/run_simulator_smoke_test.py --no-build --env "$env" $f > /tmp/smoke_out.log 2>&1
  echo "rc=$?"
  grep -E "\[ERR\] \[SMOKE\]|passed|PASS|Smoke test (passed|failed)" /tmp/smoke_out.log | tail -4
done
