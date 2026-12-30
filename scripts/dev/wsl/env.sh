# Sourced by the other scripts, inside WSL.
export WIN_HOME="${WIN_HOME:-$(ls -d /mnt/c/Users/*/wsl 2>/dev/null | head -1 | xargs -r dirname)}"
export PATH="$HOME/.venv-pio/bin:$HOME/.local/bin:/usr/local/bin:/usr/bin:/bin"
export CCACHE_DIR=$HOME/.ccache CCACHE_BASEDIR=$HOME CCACHE_NOHASHDIR=1 CMAKE_CXX_COMPILER_LAUNCHER=ccache CMAKE_C_COMPILER_LAUNCHER=ccache
export TMPDIR=/dev/shm/dev-tmp; mkdir -p ~/logs ~/.cache $TMPDIR
FC=(); for d in ~/deps/*-src; do n=$(basename $d -src); FC+=("-DFETCHCONTENT_SOURCE_DIR_${n^^}=$d"); done
