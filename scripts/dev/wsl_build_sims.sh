#!/bin/bash
# Build simulators in the WSL clone ~/xpg-main at the newest main of the Windows working copy (its origin), for
# sim_ui_shots.sh / sim_library_scan.sh. One env after the other. REF=<branch> builds that branch instead of main.
#
#   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl_build_sims.sh \
#       pokemon-simulator-X3 pokemon-x4-pro-simulator pokemon-metalio-plus-simulator
set -u
cd "${XPG_MAIN:-$HOME/xpg-main}" || exit 1
git checkout -q -- . && git clean -fdq src lib && git fetch -q origin && git checkout -q --detach "origin/${REF:-main}"
git log --oneline -1
export PATH=$HOME/.platformio/penv/bin:$HOME/.platformio/packages/tool-cmake/bin:/usr/bin:/bin
for env in "$@"; do
  pio run -e "$env" > "/tmp/sim_$env.log" 2>&1; echo "$env rc=$?"
  grep -E " error|undefined reference" "/tmp/sim_$env.log" | head -5
done
