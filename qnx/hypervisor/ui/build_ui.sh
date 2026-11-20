#!/bin/bash
# Build the user-interface programs that run on the laptop and in the Linux guest (C++17, docs/studies/S12). Usage: build_ui.sh <out_dir>
#   cluster_selftest, infotainment_selftest   native, draw a scene into a PPM file for looking at on the laptop
#   lx_ui                                     for the Linux guest (guest/build_guest.sh; needs aarch64-linux-gnu-g++, skipped with a note if not installed)
# The Roboto font files in third_party/ are turned into C arrays (<out_dir>/gen/font_data.h) that the programs carry inside. The programs that
# run on the QNX host (cluster_app, shm_show, ...) are built by ../host/build_host.sh, which needs the same gen directory.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT/gen"
TOOLS="$HERE/../tools"
python3 "$TOOLS/font_to_header.py" "$HERE/third_party/Roboto-Regular.ttf" "$OUT/gen/roboto_regular.h" roboto_regular
python3 "$TOOLS/font_to_header.py" "$HERE/third_party/Roboto-Medium.ttf" "$OUT/gen/roboto_medium.h" roboto_medium
printf '#include "roboto_regular.h"\n#include "roboto_medium.h"\n' > "$OUT/gen/font_data.h"
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
gcc -O2 -c "$HERE/common/stb_impl.c" -o "$OUT/stb_native.o"
g++ $STRICT -I"$OUT/gen" -o "$OUT/cluster_selftest" "$HERE/cluster/cluster_selftest.cpp" "$HERE/cluster/cluster_scene.cpp" "$HERE/common/canvas.cpp" "$HERE/common/font.cpp" "$OUT/stb_native.o"
"$HERE/guest/build_guest.sh" "$OUT"
ls -la "$OUT"
