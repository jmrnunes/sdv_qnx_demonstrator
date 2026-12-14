#!/bin/bash
# Build what the hypervisor host on the Pi 4 needs: the host image, the guest files and the test programs
# (build/host, build/guest, build/tests, build/hostbin, build/safety, build/ui).
# Usage: source <sdp>/qnxsdp-env.sh; ./build.sh [build_dir]      (build_dir defaults to ./build, ignored by git)
# Needs: a QNX SDP 8.0 with the Pi 4 BSP, the hypervisor guest BSP and the hypervisor package installed.
# SDV_BUILD=development ./build.sh adds the fault injection's test code (../safety_core/build.sh); the default, production, has none of it.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
BUILD=$(realpath -m "${1:-$HERE/build}")
: "${QNX_TARGET:?source the SDP environment first (qnxsdp-env.sh)}"
SDP=${SDP_ROOT:-$(realpath "$QNX_TARGET/../..")}

one() {  # exactly one file matching a pattern
  local m; m=$(ls $1 2>/dev/null || true)
  [ -n "$m" ] && [ "$(echo "$m" | wc -l)" = 1 ] || { echo "expected exactly one file matching $1"; exit 1; }
  echo "$m"
}
PI_ZIP=$(one "$SDP/bsp/BSP_raspberrypi-bcm2711-rpi4_*.zip")
GUEST_ZIP=$(one "$SDP/bsp/BSP_hyp-guest-arm_*.zip")
export SDV_BUILD=${SDV_BUILD:-production}
echo "build:       $SDV_BUILD"
echo "Pi 4 BSP:    $PI_ZIP"; echo "guest BSP:   $GUEST_ZIP"
for f in sbin/qvm bin/qvm-check; do [ -f "$QNX_TARGET/aarch64le/$f" ] || { echo "hypervisor package missing: $f"; exit 1; }; done

mkdir -p "$BUILD/bsp_rpi4" "$BUILD/guest_bsp" "$BUILD/guest"
unzip -q -o "$PI_ZIP" -d "$BUILD/bsp_rpi4";   (cd "$BUILD/bsp_rpi4" && make > "$BUILD/make_bsp.log" 2>&1)
unzip -q -o "$GUEST_ZIP" -d "$BUILD/guest_bsp"; (cd "$BUILD/guest_bsp" && make > "$BUILD/make_guest.log" 2>&1)
# the Linux guest's infotainment (needs aarch64-linux-gnu-g++; skipped without it) and the native self tests (C++, S12)
"$HERE/ui/build_ui.sh" "$BUILD/ui" > "$BUILD/make_ui.log" 2>&1 || { tail "$BUILD/make_ui.log"; exit 1; }
# the programs that run on the QNX host (the cluster, the viewer for the guest's frames, the audio sink, the shared-memory frame test and the
# touch probe; shm_guest runs in the QNX guest) (C++, docs/studies/S12)
"$HERE/host/build_host.sh" "$BUILD/hostbin" "$BUILD/ui/gen" > "$BUILD/make_hostbin.log" 2>&1 || { tail "$BUILD/make_hostbin.log"; exit 1; }
# the safety core, its watch and the auditor, which run on the host and start at boot (qnx/safety_core, qnx/core_watch, qnx/auditor), and the partition
# guardian and the status resource manager, which the demonstration scene starts (qnx/guardian, qnx/status_resmgr)
{ "$HERE/../safety_core/build.sh" "$BUILD/safety" && "$HERE/../core_watch/build.sh" "$BUILD/safety" && "$HERE/../auditor/build.sh" "$BUILD/safety" && "$HERE/../guardian/build.sh" "$BUILD/safety" && "$HERE/../status_resmgr/build.sh" "$BUILD/safety"; } > "$BUILD/make_safety.log" 2>&1 || { tail "$BUILD/make_safety.log"; exit 1; }
# the guest files for write_sd_card.sh to put on the card: the plain guest image, unchanged ...
cp "$BUILD/guest_bsp/images/guest-1/qnx800-guest-1.ifs" "$HERE/guests/qnx-guest/guest1.qvmconf" "$BUILD/guest/"
# ... and a guest image with the shared-memory test added (built from the guest BSP's build file, patched here)
"$HERE/make_guest_ifs.sh" "$BUILD/guest_bsp" "$BUILD/hostbin" "$BUILD/guest/qnx800-shm.ifs"
# ... and one that draws a picture for 15 minutes, to look at on a panel through tests/shm_show
"$HERE/make_guest_ifs.sh" "$BUILD/guest_bsp" "$BUILD/hostbin" "$BUILD/guest/qnx800-shm-show.ifs" 900 60 1
cp "$HERE/guests/qnx-guest/guest_shm.qvmconf" "$HERE/guests/qnx-guest/guest_shm_show.qvmconf" "$BUILD/guest/"
# the device tree rewrite for the Linux guest, as a tool that runs on the Pi (see linux-guest/fdt_gicv2.c)
mkdir -p "$BUILD/tools"
qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra -D_GNU_SOURCE -o "$BUILD/tools/fdt_gicv2" "$HERE/linux-guest/fdt_gicv2.c" > "$BUILD/make_tools.log" 2>&1 || { tail "$BUILD/make_tools.log"; exit 1; }
"$HERE/make_host_ifs.sh" "$BUILD/bsp_rpi4" "$BUILD/host" "$BUILD/hostbin" "$BUILD/tools" "$BUILD/safety"
echo "next: write the SD card with write_sd_card.sh (see README.md)"
