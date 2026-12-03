#!/bin/bash
# Builds and runs the native test of the cluster's live data mapping under the strict flags. Usage: build_live_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_live}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -o "$OUT/live_source_selftest" live_source_selftest.cpp live_source.cpp guest_view.cpp ../ui/guest/vehicle_reader.cpp ../../safety_core/vehicle_state.cpp 2>&1 | head -30
"$OUT/live_source_selftest"
# the record for the guest's Logs application (development builds only): from the auditor's lines to what the screen holds
g++ $STRICT -I../../../config -o "$OUT/log_selftest" log_selftest.cpp log_board.cpp ../ui/guest/log_reader.cpp ../../auditor/auditor.cpp ../../safety_core/vehicle_state.cpp
"$OUT/log_selftest"
