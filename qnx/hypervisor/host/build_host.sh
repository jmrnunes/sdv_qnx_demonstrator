#!/bin/bash
# Build the programs that run on the QNX host (C++17, docs/studies/S12). Usage: build_host.sh <out_dir> <font_gen_dir>
#   cluster_app   the instrument cluster (docs/studies/S06, S08); with `live` it shows the state the safety core publishes (qnx/safety_core)
#   shm_show      the viewer: shows the Linux guest's frames in a Screen window and forwards the touch (S04, S06, S07)
#   shm_host, shm_guest, touch_probe   the frame test of S04 (shm_guest runs in the QNX guest) and the touch probe of S06
#   log_view      shows the Linux guest the auditor's record (development builds only)
#   vehicle_view  copies the vehicle's motion and cruise control from the safety core's region to the Linux guest's, and passes on what the guest proposes
#   shm_latest    the number of the newest frame in a shared frame region, for the supervisor's watchdog (S07)
#   audio_sink    plays the sound the Linux guest sends through the shared audio ring (S11)
#   warning_player   sounds the driver warnings and has the music lowered while it does (docs/architecture/driver_warnings.md)
#   jitter, hog   the wake-up jitter test and the CPU load of docs/studies/S14 (run as processes on the host or inside a QNX guest)
#   latency_feeder, latency_core, latency_reader, latency_bridge, latency_core_guest   the end-to-end latency test of S14, placement A
#                 (feeder, core, reader on the host) and B (bridge and reader on the host, latency_core_guest in a QNX guest)
# <font_gen_dir> holds font_data.h made by ui/build_ui.sh from ui/third_party/. Needs the SDP environment (q++). The third-party
# rasteriser is compiled as C on its own; everything else is held to the strict warnings below, as errors.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); GEN=$(realpath "${2:?directory of font_data.h}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the host programs"; exit 1; }
cd "$HERE"
STRICT="-std=gnu++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror"
qcc -Vgcc_ntoaarch64le -O2 -c ../ui/common/stb_impl.c -o "$OUT/stb.o"
COMMON="../ui/common/canvas.cpp ../ui/common/font.cpp $OUT/stb.o"
q++ -Vgcc_ntoaarch64le $STRICT -I"$GEN" -o "$OUT/cluster_app" cluster_app.cpp live_source.cpp driver_warnings.cpp ../../safety_core/vehicle_state.cpp screen_window.cpp ../ui/cluster/cluster_scene.cpp $COMMON -lscreen
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/shm_show" shm_show.cpp mapped_region.cpp screen_window.cpp -lscreen
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/shm_latest" shm_latest.cpp mapped_region.cpp
q++ -Vgcc_ntoaarch64le $STRICT -I../../../config -I../../../sdv_common_components/link -o "$OUT/vehicle_view" vehicle_view.cpp guest_view.cpp cruise_proposals.cpp hazard_proposals.cpp rear_proposals.cpp mapped_region.cpp ../../safety_core/vehicle_state.cpp
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/audio_sink" audio_sink.cpp mapped_region.cpp pcm_player.cpp duck_shm.cpp
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/warning_player" warning_player.cpp driver_warnings.cpp warning_sounds.cpp pcm_player.cpp duck_shm.cpp ../../safety_core/vehicle_state.cpp
# what shows the Linux guest the auditor's record, for its Logs application: development builds only (SDV_BUILD, ../build.sh)
rm -f "$OUT/log_view"
if [ "${SDV_BUILD:-production}" = development ]; then
  q++ -Vgcc_ntoaarch64le $STRICT -I../../../config -o "$OUT/log_view" log_view.cpp log_board.cpp test_requests.cpp mapped_region.cpp ../../auditor/auditor.cpp ../../safety_core/vehicle_state.cpp
fi
# the shared-memory frame test and the touch probe (docs/studies/S04, S06); shm_guest runs in the QNX guest
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/shm_host" ../tests/shm_host.cpp mapped_region.cpp
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/shm_guest" ../tests/shm_guest.cpp
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/touch_probe" ../tests/touch_probe.cpp screen_window.cpp -lscreen
# the timing tests of docs/studies/S14 (not part of the safety core, not put into the host image)
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/jitter" ../tests/jitter.cpp
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/hog" ../tests/hog.cpp
LINK=../../../sdv_common_components/link; LAT=../tests/latency
q++ -Vgcc_ntoaarch64le $STRICT -I"$LINK" -o "$OUT/latency_feeder" $LAT/latency_feeder.cpp "$LINK/frame.cpp"
q++ -Vgcc_ntoaarch64le $STRICT -I"$LINK" -o "$OUT/latency_core" $LAT/latency_core.cpp "$LINK/frame.cpp"
q++ -Vgcc_ntoaarch64le $STRICT -I"$LINK" -o "$OUT/latency_core_guest" $LAT/latency_core_guest.cpp "$LINK/frame.cpp"
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/latency_reader" $LAT/latency_reader.cpp mapped_region.cpp
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/latency_bridge" $LAT/latency_bridge.cpp mapped_region.cpp
