#!/bin/bash
# One heavy build at a time on the Linux laptop, for every worktree. Usage: linux_locked.sh <worktree> <command...>
export PATH="$HOME/.venv-pio/bin:$PATH"
cd "$1" || exit 1; shift
exec flock "$HOME/.cache/xteink-build.lock" nice "$@"
