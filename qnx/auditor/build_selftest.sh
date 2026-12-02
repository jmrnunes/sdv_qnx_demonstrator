#!/bin/bash
# Builds and runs the auditor's native test on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_auditor}"); mkdir -p "$OUT"
LINK="$HERE/../../sdv_common_components/link"; COMMON="$HERE/../../esp32/common"; CORE="$HERE/../safety_core"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -I"$LINK" -I"$COMMON" -I"$CORE" -I"$HERE/../../config" -o "$OUT/auditor_selftest" auditor_selftest.cpp auditor.cpp flaw_recorder.cpp "$CORE/vehicle_state.cpp" "$CORE/safety_core.cpp" "$CORE/frame_checker.cpp" \
    "$CORE/control_logic.cpp" "$COMMON/sim_signals.cpp" "$LINK/frame.cpp"
"$OUT/auditor_selftest"
