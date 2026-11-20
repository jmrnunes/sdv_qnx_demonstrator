#!/bin/bash
# Build a QNX guest image from the SDP's hypervisor guest BSP build file, with the shared-memory test program
# added and started at boot (docs/studies/S04). Nothing from the BSP is copied into this repository: the BSP's
# build file is patched here, at build time. The image is built here, NOT packed into the host image (S01, problem 1).
# Usage: make_guest_ifs.sh <guest_bsp_dir> <hostbin_dir> <out_file> [seconds [fps [mode]]]
#   needs the SDP environment, a guest BSP on which `make` was already run, and the programs built by host/build_host.sh.
set -euo pipefail
BSP=$(realpath "${1:?guest BSP directory}"); TESTS=$(realpath "${2:?directory with shm_guest}"); OUT=$(realpath -m "${3:?output ifs}")
SECS=${4:-30}; FPS=${5:-60}; MODE=${6:-0}   # mode 0: frames a reader can check, 1: a picture to look at (tests/shm_guest.c)
SRC="$BSP/images/guest-1/qnx800-guest-1.build"; BUILD="$OUT.build"
[ -f "$SRC" ] && [ -x "$TESTS/shm_guest" ] || { echo "guest build file or shm_guest missing"; exit 1; }
# Start the test right after the `random` line of the guest's startup script, so its output goes to the console
# that qvm shows (the guest's startup console), and add the binary.
awk -v secs="$SECS" -v fps="$FPS" -v mode="$MODE" '{print} /^    random[ ]*$/ && !d {print "    /bin/shm_guest 1c050000 38 fb0 1280 800 " secs " " fps " " mode " &"; d=1}' "$SRC" > "$BUILD"
grep -q 'shm_guest 1c050000' "$BUILD" || { echo "startup script not patched"; exit 1; }
printf '\n[uid=0 gid=0 perms=0755] /bin/shm_guest=%s\n' "$TESTS/shm_guest" >> "$BUILD"
# mkifs writes .sym files (symbols of QNX binaries) into the current directory: run it next to the output
cd "$(dirname "$OUT")"
mkifs -v -r"$BSP/install" "$BUILD" "$OUT" > "$OUT.log" 2>&1 || { tail -20 "$OUT.log"; exit 1; }
echo "built $OUT"
