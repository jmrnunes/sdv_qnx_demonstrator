#!/bin/bash
# Builds the safety core for the QNX host (aarch64). Usage: [SDV_BUILD=development] build.sh <out_dir>   Needs the SDP environment (q++): source <sdp>/qnxsdp-env.sh
# SDV_BUILD is production (the default) or development. Only a development build contains the fault injection's test code (-DSDV_FAULT_INJECTION): the core copies
# the test code into its region and reports the fault agent's note in its commands, and the fault agent is built beside it (../fault_agent).
set -euo pipefail
HERE=$(dirname "$(realpath "$0")"); OUT=$(realpath -m "${1:?output directory}"); mkdir -p "$OUT"
command -v q++ >/dev/null || { echo "no q++: source <sdp>/qnxsdp-env.sh to build the safety core"; exit 1; }
SDV_BUILD=${SDV_BUILD:-production}
case "$SDV_BUILD" in production | development) ;; *) echo "SDV_BUILD must be production or development, not '$SDV_BUILD'"; exit 1 ;; esac
LINK="$HERE/../../sdv_common_components/link"
COMMON="$HERE/../../esp32/common"
STRICT="-std=gnu++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror"
HOOKS=(); HOOK_SOURCES=()
if [ "$SDV_BUILD" = development ]; then
  HOOKS=(-DSDV_FAULT_INJECTION -I"$HERE/../fault_agent" -I"$COMMON"); HOOK_SOURCES=(fault_echo.cpp request_relay.cpp)
fi
cd "$HERE"
rm -f "$OUT/fault_agent"   # never leave a development program beside a production build
python3 "$HERE/../../config/generate_calibration.py" --check
q++ -Vgcc_ntoaarch64le $STRICT "${HOOKS[@]}" -I"$LINK" -I"$HERE/../../config" -o "$OUT/safety_core" main.cpp assist.cpp body_controls.cpp cruise.cpp cruise_port.cpp hazard_port.cpp rear_port.cpp rear_steer.cpp stability.cpp emergency_brake.cpp control_logic.cpp frame_checker.cpp safety_core.cpp vehicle_state.cpp "${HOOK_SOURCES[@]}" "$LINK/frame.cpp"
q++ -Vgcc_ntoaarch64le $STRICT -o "$OUT/state_dump" state_dump.cpp state_text.cpp vehicle_state.cpp
q++ -Vgcc_ntoaarch64le $STRICT -I"$LINK" -I"$COMMON" -I"$HERE/../../config" -o "$OUT/sim_source" sim_source.cpp "$COMMON/sim_signals.cpp" "$LINK/frame.cpp"
if [ "$SDV_BUILD" = development ]; then
  "$HERE/../fault_agent/build.sh" "$OUT"
  grep -aq sdv_fault_report "$OUT/safety_core" || { echo "development build without the fault report"; exit 1; }
else
  ! grep -aq -e sdv_fault_report -e "development build" "$OUT/safety_core" || { echo "production build contains fault injection code"; exit 1; }
fi
echo "safety core: $SDV_BUILD build"
