#!/bin/bash
# Build the UI programs. Usage: build_ui.sh <out_dir>
#   cluster_app          for the QNX host (needs the SDP environment; qcc)
#   selftest             native, draws the scenes into PPM files for looking at on the laptop
#   lx_ui                for the Linux guest (needs aarch64-linux-gnu-gcc; skipped with a note if it is not installed)
# The Roboto font files in third_party/ are turned into C arrays (<out_dir>/gen/font_data.h) that the programs carry inside.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT/gen"
TOOLS="$HERE/../tools"
python3 "$TOOLS/font_to_header.py" "$HERE/third_party/Roboto-Regular.ttf" "$OUT/gen/roboto_regular.h" roboto_regular
python3 "$TOOLS/font_to_header.py" "$HERE/third_party/Roboto-Medium.ttf" "$OUT/gen/roboto_medium.h" roboto_medium
printf '#include "roboto_regular.h"\n#include "roboto_medium.h"\n' > "$OUT/gen/font_data.h"
gcc -O2 -Wall -Wextra -I"$OUT/gen" -o "$OUT/selftest" "$HERE/selftest.c" -lm
if command -v qcc >/dev/null; then
  qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -I"$OUT/gen" -o "$OUT/cluster_app" "$HERE/cluster_app.c" -lscreen -lm
else echo "no qcc: source <sdp>/qnxsdp-env.sh to build cluster_app"; fi
if command -v aarch64-linux-gnu-gcc >/dev/null && [ -f "$HERE/lx_ui.c" ]; then
  aarch64-linux-gnu-gcc -static -O2 -Wall -Wextra -I"$OUT/gen" -o "$OUT/lx_ui" "$HERE/lx_ui.c" -lm -pthread
else echo "lx_ui not built (needs aarch64-linux-gnu-gcc and lx_ui.c)"; fi
ls -la "$OUT"
