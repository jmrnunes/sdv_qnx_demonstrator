#!/bin/bash
# Builds and runs the fault agent's native test on the laptop under the project's strict flags. Usage: build_selftest.sh [out_dir] (default: a folder under the temporary directory, so nothing lands in the repository)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:-${TMPDIR:-/tmp}/sdv_build_agent}"); mkdir -p "$OUT"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
cd "$HERE"
g++ $STRICT -I../../injection -I../../config -o "$OUT/agent_selftest" agent_selftest.cpp agent_logic.cpp
"$OUT/agent_selftest"
