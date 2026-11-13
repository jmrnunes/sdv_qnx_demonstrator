#!/bin/bash
# Build the UI programs. Usage: build_ui.sh <out_dir>
#   cluster_app          for the QNX host (needs the SDP environment; qcc)
#   selftest             native, draws the scenes into PPM files for looking at on the laptop
#   lx_ui                for the Linux guest (needs aarch64-linux-gnu-gcc; skipped with a note if it is not installed)
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
gcc -O2 -Wall -Wextra -o "$OUT/selftest" "$HERE/selftest.c" -lm
if command -v qcc >/dev/null; then
  qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -o "$OUT/cluster_app" "$HERE/cluster_app.c" -lscreen -lm
else echo "no qcc: source <sdp>/qnxsdp-env.sh to build cluster_app"; fi
if command -v aarch64-linux-gnu-gcc >/dev/null && [ -f "$HERE/lx_ui.c" ]; then
  aarch64-linux-gnu-gcc -static -O2 -Wall -Wextra -o "$OUT/lx_ui" "$HERE/lx_ui.c" -lm
else echo "lx_ui not built (needs aarch64-linux-gnu-gcc and lx_ui.c)"; fi
ls -la "$OUT"
