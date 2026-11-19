#!/bin/bash
# Cross-compile the shared-memory test programs for the QNX target (needs the SDP environment).
# Usage: build_tests.sh <out_dir>
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v qcc >/dev/null || { echo "source <sdp>/qnxsdp-env.sh first"; exit 1; }
for p in shm_guest shm_host shm_latest; do
  qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -o "$OUT/$p" "$HERE/$p.c"
done
qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -o "$OUT/shm_show" "$HERE/shm_show.c" -lscreen
qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -o "$OUT/touch_probe" "$HERE/touch_probe.c" -lscreen
ls -la "$OUT"
