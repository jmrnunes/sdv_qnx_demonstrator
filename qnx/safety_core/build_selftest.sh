#!/bin/bash
# Builds and runs the safety core's native test on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: a folder under the temporary directory, so nothing lands in the repository)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_core}"); mkdir -p "$OUT"
LINK="$HERE/../../sdv_common_components/link"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
COMMON="$HERE/../../esp32/common"
INJECTION="$HERE/../../injection"
# -DSDV_FAULT_INJECTION: the development build of the core, which the whole list of tests needs; the agent's decisions are part of the loop
AGENT="$HERE/../fault_agent"
CONFIG="$HERE/../../config"
python3 "$CONFIG/generate_calibration.py" --check
g++ $STRICT -DSDV_FAULT_INJECTION -I"$CONFIG" -I"$LINK" -I"$COMMON" -I"$INJECTION" -I"$AGENT" -o "$OUT/core_selftest" core_selftest.cpp state_text.cpp assist.cpp body_controls.cpp cruise.cpp rear_steer.cpp stability.cpp emergency_brake.cpp control_logic.cpp frame_checker.cpp safety_core.cpp vehicle_state.cpp "$COMMON/sim_signals.cpp" "$COMMON/sim_node.cpp" "$COMMON/injected_values.cpp" "$COMMON/inject_station.cpp" "$COMMON/driving_run.cpp" "$COMMON/relay_rx.cpp" "$INJECTION/injector.cpp" "$INJECTION/runner.cpp" "$INJECTION/judge.cpp" "$AGENT/agent_logic.cpp" "$LINK/frame.cpp"
"$OUT/core_selftest"
