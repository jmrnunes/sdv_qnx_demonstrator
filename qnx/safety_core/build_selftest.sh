#!/bin/bash
# Builds and runs the safety core's native test on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: a folder under the temporary directory, so nothing lands in the repository)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_core}"); mkdir -p "$OUT"
LINK="$HERE/../../sdv_common_components/link"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -I"$LINK" -o "$OUT/core_selftest" core_selftest.cpp frame_checker.cpp safety_core.cpp vehicle_state.cpp "$LINK/frame.cpp"
"$OUT/core_selftest"
