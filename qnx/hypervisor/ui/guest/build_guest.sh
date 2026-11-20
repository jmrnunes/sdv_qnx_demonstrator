#!/bin/bash
# Build the Linux guest's user interface (C++17, docs/studies/S12). Usage: build_guest.sh <out_dir>
#   infotainment_selftest   native, draws a scene into a PPM file for looking at on the laptop (and for comparing with earlier renders)
#   lx_ui      for the Linux guest (needs aarch64-linux-gnu-g++, package g++-aarch64-linux-gnu; skipped with a note if it is not installed)
# The Roboto font files in ../third_party/ are turned into C arrays (<out_dir>/gen/font_data.h) that the programs carry inside. The
# third-party rasteriser is compiled as C on its own (../common/stb_impl.c); everything else is held to the strict warnings below, as errors.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT/gen"
TOOLS="$HERE/../../tools"
python3 "$TOOLS/font_to_header.py" "$HERE/../third_party/Roboto-Regular.ttf" "$OUT/gen/roboto_regular.h" roboto_regular
python3 "$TOOLS/font_to_header.py" "$HERE/../third_party/Roboto-Medium.ttf" "$OUT/gen/roboto_medium.h" roboto_medium
printf '#include "roboto_regular.h"\n#include "roboto_medium.h"\n' > "$OUT/gen/font_data.h"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
UI="../common/canvas.cpp ../common/font.cpp fonts.cpp attitude.cpp music.cpp infotainment.cpp"
cd "$HERE"
gcc -O2 -c ../common/stb_impl.c -o "$OUT/stb_native.o"
g++ $STRICT -I"$OUT/gen" -o "$OUT/infotainment_selftest" selftest.cpp $UI "$OUT/stb_native.o"
if command -v aarch64-linux-gnu-g++ >/dev/null; then
  aarch64-linux-gnu-gcc -O2 -c ../common/stb_impl.c -o "$OUT/stb_guest.o"
  aarch64-linux-gnu-g++ -static $STRICT -pthread -I"$OUT/gen" -o "$OUT/lx_ui" lx_ui.cpp shared_memory.cpp audio_player.cpp $UI "$OUT/stb_guest.o"
else echo "lx_ui not built (needs aarch64-linux-gnu-g++: sudo apt install g++-aarch64-linux-gnu)"; fi
