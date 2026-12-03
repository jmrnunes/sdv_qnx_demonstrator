#!/bin/bash
# Builds and runs the core watch's native test on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: under the temporary directory)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_watch}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -o "$OUT/watch_selftest" watch_selftest.cpp watch_logic.cpp
"$OUT/watch_selftest"
