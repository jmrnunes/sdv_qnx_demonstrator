#!/bin/bash
# Builds and runs the safety core's native test on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: a folder under the temporary directory, so nothing lands in the repository)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_core}"); mkdir -p "$OUT"
LINK="$HERE/../../sdv_common_components/link"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
COMMON="$HERE/../../esp32/common"
INJECTION="$HERE/../../injection"
g++ $STRICT -I"$LINK" -I"$COMMON" -I"$INJECTION" -o "$OUT/core_selftest" core_selftest.cpp control_logic.cpp frame_checker.cpp safety_core.cpp vehicle_state.cpp "$COMMON/sim_signals.cpp" "$COMMON/sim_node.cpp" "$COMMON/relay_rx.cpp" "$INJECTION/injector.cpp" "$INJECTION/runner.cpp" "$INJECTION/console.cpp" "$LINK/frame.cpp"
"$OUT/core_selftest"
