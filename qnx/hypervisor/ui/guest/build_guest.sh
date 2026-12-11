#!/bin/bash
# Build the Linux guest's user interface (C++17, docs/studies/S12). Usage: build_guest.sh <out_dir>
#   infotainment_selftest   native, draws a scene into a PPM file for looking at on the laptop (and for comparing with earlier renders)
#   rear_selftest   native, checks the rear-steering mode: the law, the damper, the settings only in P (prints PASS or FAIL, exits 1 on a failure)
#   spectrum_selftest  native, checks the visualiser's analyser (synthetic sounds) or prints statistics for a track (S13)
#   audio_selftest  native, decodes a .wav or .mp3 track through the audio player's source and writes the PCM to a file (S11)
#   lx_ui      for the Linux guest (needs aarch64-linux-gnu-g++, package g++-aarch64-linux-gnu; skipped with a note if it is not installed)
# The Roboto font files in ../third_party/ are turned into C arrays (<out_dir>/gen/font_data.h) that the programs carry inside. The
# third-party rasteriser and MP3 decoder are compiled as C on their own (../common/stb_impl.c, mp3_impl.c); everything else is held to the strict warnings below, as errors.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT/gen"
TOOLS="$HERE/../../tools"
python3 "$TOOLS/font_to_header.py" "$HERE/../third_party/Roboto-Regular.ttf" "$OUT/gen/roboto_regular.h" roboto_regular
python3 "$TOOLS/font_to_header.py" "$HERE/../third_party/Roboto-Medium.ttf" "$OUT/gen/roboto_medium.h" roboto_medium
printf '#include "roboto_regular.h"\n#include "roboto_medium.h"\n' > "$OUT/gen/font_data.h"
# SDV_BUILD=development adds the Logs application (logs.hpp); the default, production, has none of its code. <out_dir>/ui_build says which was built.
SDV_BUILD=${SDV_BUILD:-production}
case "$SDV_BUILD" in production | development) ;; *) echo "SDV_BUILD must be production or development, not '$SDV_BUILD'"; exit 1 ;; esac
STRICT="-std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wdouble-promotion -Wold-style-cast -Werror"
UI="../common/canvas.cpp ../common/font.cpp fonts.cpp attitude.cpp vehicle_reader.cpp cruise_app.cpp rear_app.cpp music.cpp infotainment.cpp"
if [ "$SDV_BUILD" = development ]; then STRICT="$STRICT -DSDV_LOG_APP"; UI="$UI logs.cpp log_reader.cpp"; fi
echo "$SDV_BUILD" > "$OUT/ui_build"
AUDIO="audio_player.cpp pcm_source.cpp spectrum.cpp"
CONFIG="$HERE/../../../../config"
STRICT="$STRICT -I$CONFIG"   # the cruise view knows the range of speeds it may propose
cd "$HERE"
gcc -O2 -c ../common/stb_impl.c -o "$OUT/stb_native.o"
gcc -O2 -c mp3_impl.c -o "$OUT/mp3_native.o"
g++ $STRICT -I"$OUT/gen" -o "$OUT/infotainment_selftest" selftest.cpp $UI "$OUT/stb_native.o"
g++ $STRICT -I"$OUT/gen" -o "$OUT/rear_selftest" rear_selftest.cpp rear_app.cpp ../common/canvas.cpp ../common/font.cpp fonts.cpp "$OUT/stb_native.o"
g++ $STRICT -o "$OUT/audio_selftest" audio_selftest.cpp pcm_source.cpp "$OUT/mp3_native.o"
g++ $STRICT -o "$OUT/spectrum_selftest" spectrum_selftest.cpp spectrum.cpp pcm_source.cpp "$OUT/mp3_native.o"
if command -v aarch64-linux-gnu-g++ >/dev/null; then
  aarch64-linux-gnu-gcc -O2 -c ../common/stb_impl.c -o "$OUT/stb_guest.o"
  aarch64-linux-gnu-gcc -O2 -c mp3_impl.c -o "$OUT/mp3_guest.o"
  aarch64-linux-gnu-g++ -static $STRICT -pthread -I"$OUT/gen" -o "$OUT/lx_ui" lx_ui.cpp shared_memory.cpp $AUDIO $UI "$OUT/stb_guest.o" "$OUT/mp3_guest.o"
else echo "lx_ui not built (needs aarch64-linux-gnu-g++: sudo apt install g++-aarch64-linux-gnu)"; fi
