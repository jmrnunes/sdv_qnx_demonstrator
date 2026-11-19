#!/bin/bash
# Take a screenshot of one of the Pi's panels and save it as a PNG on this machine (docs/studies/S08).
# Usage: tools/panel_screenshot.sh <pi_address> <display: 1 = 10.1 inch, 2 = 7 inch> <out.png>
# Asks for the Pi's login password (user qnxuser) and then the root password for `su`; the SDP's documented defaults apply to the
# image. The screenshot tool needs root: Screen refuses a context to a normal user. Needs ssh and python3 with PIL here.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
PI=${1:?Pi address}; DISPLAY_ID=${2:?display 1 or 2}; OUT=${3:?output png}
SSHOPT="-o UserKnownHostsFile=/dev/null -o StrictHostKeyChecking=no -o LogLevel=ERROR"   # the host key changes at every boot of this image
REMOTE=/tmp/panel$DISPLAY_ID.bmp
ssh -t $SSHOPT qnxuser@"$PI" "su root -c 'LD_LIBRARY_PATH=/proc/boot:/usr/lib/graphics/drm-rpi5 /bin/screenshot -display=$DISPLAY_ID -file=$REMOTE; chmod 644 $REMOTE'" > /dev/null
TMP=$(mktemp --suffix=.bmp); trap 'rm -f "$TMP"' EXIT
ssh $SSHOPT qnxuser@"$PI" "cat $REMOTE" > "$TMP"          # not scp: it stalled on files of this size on the Pi
python3 "$HERE/bmp_to_png.py" "$TMP" "$OUT"
echo "saved $OUT"
