#!/bin/bash
# Builds and runs the native test of the cluster's live data mapping under the strict flags. Usage: build_live_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_live}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
gcc -O2 -c ../ui/common/stb_impl.c -o "$OUT/stb.o"
g++ $STRICT -I../../../sdv_common_components/link -o "$OUT/live_source_selftest" live_source_selftest.cpp live_source.cpp driver_warnings.cpp guest_view.cpp ../../safety_core/control_logic.cpp ../../safety_core/frame_checker.cpp ../../../sdv_common_components/link/frame.cpp cruise_proposals.cpp hazard_proposals.cpp rear_proposals.cpp ../ui/guest/vehicle_reader.cpp ../ui/guest/cruise_app.cpp ../ui/guest/rear_app.cpp ../ui/common/canvas.cpp ../ui/common/font.cpp "$OUT/stb.o" ../../safety_core/vehicle_state.cpp -I../../../config 2>&1 | head -30
"$OUT/live_source_selftest"
# the record for the guest's Logs application (development builds only): from the auditor's lines to what the screen holds
g++ $STRICT -I../../../config -o "$OUT/log_selftest" log_selftest.cpp log_board.cpp test_requests.cpp ../ui/guest/log_reader.cpp ../ui/guest/logs.cpp ../ui/common/canvas.cpp ../ui/common/font.cpp "$OUT/stb.o" ../../auditor/auditor.cpp ../../safety_core/vehicle_state.cpp
"$OUT/log_selftest"
# the driver warnings: what is told and shown, the sounds and when they are due, and the rule that keeps the music out of their way
g++ $STRICT -o "$OUT/warning_selftest" warning_selftest.cpp driver_warnings.cpp warning_sounds.cpp ../../safety_core/vehicle_state.cpp
"$OUT/warning_selftest" ${WAV_DIR:+"$WAV_DIR"}
