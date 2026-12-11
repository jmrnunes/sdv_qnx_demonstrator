#!/bin/bash
# Builds and runs the native test of the gateway's failsafe (the remote's demands turned into the drive command) on the laptop under the project's strict flags.
# Usage: build_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_gateway}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -I../common -I../../config -I../../sdv_common_components/link -o "$OUT/failsafe_selftest" selftest/failsafe_selftest.cpp ../common/failsafe_relay.cpp ../common/sim_signals.cpp ../../sdv_common_components/link/frame.cpp
"$OUT/failsafe_selftest"
