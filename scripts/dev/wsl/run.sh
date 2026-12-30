#!/bin/bash
# Windows (Git Bash): run a script of this folder on a worktree, uncommitted edits included.
#   run.sh <name> <script> [args]   e.g. run.sh content t.sh 'CoverImageRef' CoverImageRefTest
# <name>: worktree C:/projects/xpg-b9-<name>, sent to ~/b9-<name> in the WSL distro xteink-build (setup.sh makes it).
# Git on Windows lists what differs from HEAD and only that is sent: reading a CRLF checkout through /mnt/c is slow.
#   t.sh <ctest regex> <targets>   build some host tests, run the matching ones
#   host.sh                        every host test
#   asan.sh <target> <gtest filter>  one test under AddressSanitizer
#   sims.sh, smoke.sh, check.sh    the three simulators, the smoke routes, both
# fw.sh is called inside WSL: fw.sh <branch> plus x3 x4pro x4classic (images in <Windows home>/firmware-builds).
N=$1; shift; W=/c/projects/xpg-b9-$N; T=$HOME/wsl/sync-$N; mkdir -p "$T"
HERE=$(cd "$(dirname "$0")" && pwd | sed 's#^/\([a-z]\)/#/mnt/\1/#')
cd "$W" || exit 1; git rev-parse HEAD > "$T/head"
git worktree list --porcelain | sed -n '1s#^worktree \([A-Za-z]\):#/mnt/\L\1#p' > "$T/main"
{ git diff --name-only --diff-filter=d HEAD; git ls-files -o --exclude-standard; } 2>/dev/null | sort -u > "$T/files"
git diff --name-only --diff-filter=D HEAD 2>/dev/null > "$T/deleted"
tar cf "$T/changed.tar" -T "$T/files"
printf '%s\n' "$@" > "$T/args"
export MSYS_NO_PATHCONV=1
exec wsl -d xteink-build -u dev -- bash "$HERE/in.sh" "$N"
