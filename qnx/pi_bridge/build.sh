#!/bin/bash
# Builds the Pi bridge test program for the QNX host (aarch64). Usage: build.sh <out_dir>   Needs the SDP environment (q++): source <sdp>/qnxsdp-env.sh
# Built with the flags of the measured run of 2026-12-10 (S17), not the core's strict set.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the Pi bridge"; exit 1; }
cd "$HERE"
LINK=../../sdv_common_components/link; COMMON=../../esp32/common
q++ -Vgcc_ntoaarch64le -std=gnu++17 -O2 -Wall -I"$LINK" -I"$COMMON" -I../../config -o "$OUT/pi_bridge" \
    pi_bridge.cpp "$LINK/frame.cpp" "$COMMON/failsafe_relay.cpp" "$COMMON/sim_signals.cpp"
