#!/bin/bash
# Build the host side of the guest's audio (docs/studies/S11) for the QNX target. Usage: build_audio.sh <out_dir>
# Needs the SDP environment (qcc). The guest side is part of lx_ui (ui/lx_audio.h, built by ui/build_ui.sh).
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v qcc >/dev/null || { echo "source <sdp>/qnxsdp-env.sh first"; exit 1; }
qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -o "$OUT/audio_sink" "$HERE/audio_sink.c"
ls -la "$OUT"
