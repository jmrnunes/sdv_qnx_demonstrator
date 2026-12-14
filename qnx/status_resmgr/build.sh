#!/bin/bash
# Builds the status resource manager for the QNX host (aarch64). Usage: build.sh <out_dir>   Needs the SDP environment (q++): source <sdp>/qnxsdp-env.sh
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the status resource manager"; exit 1; }
STRICT="-std=gnu++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror"
cd "$HERE"
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/status_resmgr" main.cpp ../safety_core/state_text.cpp ../safety_core/vehicle_state.cpp
