#!/bin/sh
# Metalio Plus touch (FT6336U) through the real InputManager, on the recording bus of BoardMetalioPlus's host test.
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-plus-touch.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 "$@" \
  -Iplus_stubs -I../../../BoardMetalioPlus/test/host/stubs -I../../include -I../../../BoardConfig/include \
  test_plus_touch.cpp ../../src/InputManager.cpp -o "$BUILD_DIR/test_plus_touch"
"$BUILD_DIR/test_plus_touch"
