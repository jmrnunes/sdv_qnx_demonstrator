#!/bin/bash
# Builds the fault agent for the QNX host (aarch64): a test program of development builds (README.md). Usage: build.sh <out_dir>   Needs the SDP environment (q++).
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the fault agent"; exit 1; }
STRICT="-std=gnu++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror"
cd "$HERE"
q++ -Vgcc_ntoaarch64le $STRICT -D_QNX_SOURCE -I../safety_core -I../../injection -I../../config -o "$OUT/fault_agent" main.cpp agent_logic.cpp other_faults.cpp linux_attack.cpp ../safety_core/vehicle_state.cpp
