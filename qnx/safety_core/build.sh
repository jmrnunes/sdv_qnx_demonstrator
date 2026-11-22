#!/bin/bash
# Builds the safety core for the QNX host (aarch64). Usage: build.sh <out_dir>   Needs the SDP environment (q++): source <sdp>/qnxsdp-env.sh
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the safety core"; exit 1; }
LINK="$HERE/../../sdv_common_components/link"
COMMON="$HERE/../../esp32/common"
STRICT="-std=gnu++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror"
cd "$HERE"
q++ -Vgcc_ntoaarch64le $STRICT -I"$LINK" -o "$OUT/safety_core" main.cpp control_logic.cpp frame_checker.cpp safety_core.cpp vehicle_state.cpp "$LINK/frame.cpp"
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/state_dump" state_dump.cpp vehicle_state.cpp
q++ -Vgcc_ntoaarch64le $STRICT -I"$LINK" -I"$COMMON" -o "$OUT/sim_source" sim_source.cpp "$COMMON/sim_signals.cpp" "$LINK/frame.cpp"
