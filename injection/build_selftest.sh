#!/bin/bash
# Builds and runs the injector's native tests (the judge and the frame faults; the console and the report) on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: a folder under the temporary directory, so nothing lands in the repository)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_injection}"); mkdir -p "$OUT"
LINK="$HERE/../sdv_common_components/link"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
python3 ../config/generate_calibration.py --check
g++ $STRICT -I"$LINK" -I../config -o "$OUT/judge_selftest" judge_selftest.cpp judge.cpp injector.cpp "$LINK/frame.cpp"
"$OUT/judge_selftest"
g++ $STRICT -I"$LINK" -I../config -o "$OUT/console_selftest" console_selftest.cpp console.cpp screen.cpp report.cpp runner.cpp judge.cpp injector.cpp "$LINK/frame.cpp"
"$OUT/console_selftest"
