#!/bin/sh
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-metalio-plus.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror \
  -I../../include -I../../../FrontlightManager/include \
  test_metalio_plus.cpp -o "$BUILD_DIR/test_metalio_plus"
"$BUILD_DIR/test_metalio_plus"
