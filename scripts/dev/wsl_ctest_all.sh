#!/bin/bash
# Every host test (ctest) in the WSL clone at the Windows working copy's newest main.
#   REF=<branch> tests that branch instead of main.
#   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl_ctest_all.sh
# The test build (test/build) must have been configured once (CLAUDE.md "Building and testing"); the Python tests
# need ~/.venv-tests (Pillow for PokemonEffectArtTest).
set -u
MAIN=${XPG_MAIN:-$HOME/xpg-main}
export PATH=$HOME/.venv-tests/bin:$HOME/.platformio/penv/bin:$HOME/.platformio/packages/tool-cmake/bin:/usr/local/bin:/usr/bin:/bin
cd "$MAIN" || exit 1
git checkout -q -- . && git clean -fdq src lib test && git fetch -q origin && git checkout -q --detach "origin/${REF:-main}"
git log --oneline -1
cd test
cmake --build build -j8 > /tmp/ctest_build.log 2>&1; echo "build rc=$?"
grep -E "error:" /tmp/ctest_build.log | head -10
cd build && ctest -j8 --output-on-failure > /tmp/ctest_run.log 2>&1; echo "ctest rc=$?"
grep -E "tests passed|tests failed|\(Failed\)|\(SEGFAULT\)|\(Timeout\)|Not Run" /tmp/ctest_run.log | head -30
