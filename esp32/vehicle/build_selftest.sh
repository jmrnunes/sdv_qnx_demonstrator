#!/bin/bash
# Builds and runs the native tests of the vehicle board's fuel gauge, distance filter, attitude estimate, steering curve, link counters, speed arithmetic, brake and throttle inertia on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_vehicle}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -Isrc -o "$OUT/battery_selftest" selftest/battery_selftest.cpp src/battery_gauge.cpp
"$OUT/battery_selftest"
g++ $STRICT -Isrc -o "$OUT/range_selftest" selftest/range_selftest.cpp
"$OUT/range_selftest"
g++ $STRICT -Isrc -o "$OUT/attitude_selftest" selftest/attitude_selftest.cpp src/attitude.cpp
"$OUT/attitude_selftest"
g++ $STRICT -Isrc -I../common -I../../config -I../../sdv_common_components/link -o "$OUT/steering_selftest" selftest/steering_selftest.cpp ../common/sim_signals.cpp ../../sdv_common_components/link/frame.cpp
"$OUT/steering_selftest"
g++ $STRICT -I../common -o "$OUT/link_stats_selftest" selftest/link_stats_selftest.cpp ../common/link_stats.cpp
"$OUT/link_stats_selftest"
g++ $STRICT -Isrc -o "$OUT/speed_selftest" selftest/speed_selftest.cpp
"$OUT/speed_selftest"
g++ $STRICT -Isrc -o "$OUT/brake_selftest" selftest/brake_selftest.cpp src/brake_control.cpp
"$OUT/brake_selftest"
g++ $STRICT -Isrc -o "$OUT/coast_selftest" selftest/coast_selftest.cpp
"$OUT/coast_selftest"
