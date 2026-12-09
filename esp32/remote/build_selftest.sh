#!/bin/bash
# Builds and runs the native test of the remote's controls on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_remote}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -Isrc -o "$OUT/controls_selftest" selftest/controls_selftest.cpp src/control_mapping.cpp src/joystick.cpp
"$OUT/controls_selftest"
