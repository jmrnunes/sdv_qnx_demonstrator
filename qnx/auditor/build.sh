#!/bin/bash
# Builds the auditor for the QNX host (aarch64). Usage: [SDV_BUILD=development] build.sh <out_dir>   Needs the SDP environment (q++): source <sdp>/qnxsdp-env.sh
# Only a development build can be made to run away (runaway.hpp), to test the limits it is started in.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the auditor"; exit 1; }
STRICT="-std=gnu++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror"
cd "$HERE"
SDV_BUILD=${SDV_BUILD:-production}
case "$SDV_BUILD" in production | development) ;; *) echo "SDV_BUILD must be production or development, not '$SDV_BUILD'"; exit 1 ;; esac
HOOKS=(); HOOK_SOURCES=()
if [ "$SDV_BUILD" = development ]; then HOOKS=(-DSDV_FAULT_INJECTION); HOOK_SOURCES=(runaway.cpp); fi
q++ -Vgcc_ntoaarch64le $STRICT "${HOOKS[@]}" -o "$OUT/auditor" main.cpp auditor.cpp flaw_recorder.cpp guardian_listener.cpp "${HOOK_SOURCES[@]}" ../safety_core/vehicle_state.cpp
if [ "$SDV_BUILD" = production ] && grep -aq runaway "$OUT/auditor"; then echo "production auditor contains the runaway"; exit 1; fi
