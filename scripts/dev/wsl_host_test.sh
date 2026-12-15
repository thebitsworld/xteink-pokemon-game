#!/bin/bash
# Run one host test binary in WSL against the Windows working copy's uncommitted changes, without committing them:
# the clone goes to the newest committed main, the files git reports as changed in the Windows copy are copied over
# it, then the target is built and run.
#
#   bash scripts/dev/wsl_host_test.sh [target] [gtest filter]
#   e.g. bash scripts/dev/wsl_host_test.sh LibraryBuilderTest '*Partial*'
#
# The changed-file list comes from the Windows side (its git sees CRLF files as unchanged; WSL's would list all):
# run it from Git Bash as
#   git diff --name-only > /tmp/changed.txt   (any path WSL can read: pass it as CHANGED=...)
#   MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -- env CHANGED=/mnt/c/.../changed.txt bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl_host_test.sh
# The test build directory (test/build) must have been configured once (CLAUDE.md "Building and testing").
set -u
MAIN=${XPG_MAIN:-$HOME/xpg-main}
WIN=${WIN_REPO:-/mnt/c/projects/xteink-pokemon-game}
TARGET=${1:-LibraryBuilderTest}
FILTER=${2:-*}
export PATH=$HOME/.platformio/penv/bin:$HOME/.platformio/packages/tool-cmake/bin:/usr/local/bin:/usr/bin:/bin
cd "$MAIN" || exit 1
git checkout -q -- . && git clean -fdq src lib test && git fetch -q origin && git checkout -q --detach origin/main
git log --oneline -1
if [ -n "${CHANGED:-}" ]; then
  for f in $(tr -d '\r' < "$CHANGED"); do tr -d '\r' < "$WIN/$f" > "$f"; done
  git status --short | head -20
fi
cd test
cmake --build build -j8 --target "$TARGET" 2>&1 | grep -E "error|warning|Built target $TARGET" | head -30
BIN=$(find build -type f -name "$TARGET" -perm -u+x | head -1)
"$BIN" --gtest_filter="$FILTER" 2>&1 | grep -vE "^\[ +(RUN|OK) " | tail -40
