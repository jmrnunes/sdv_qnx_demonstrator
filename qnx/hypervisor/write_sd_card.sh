#!/bin/bash
# Write a fresh Raspberry Pi 4 SD card for the hypervisor host. DESTROYS everything on the card.
# Needs root. Usage:
#   sudo QSTI_IMG=<path to the unpacked quickstart rpi4.img> ./write_sd_card.sh <device> [--yes]
# Without --yes it only checks the device and prints what it would do.
# HOST_IFS defaults to build/host/ifs-rpi4-hyp.bin, GUEST_DIR to build/guest and LINUX_DIR to build/linux-guest (optional:
# copied only if it exists), next to this script.
# The firmware files (start4.elf, fixup4.dat, the Pi 4 device tree, config.txt) come from the first (FAT)
# partition of the quickstart image in the SDP: <sdp>/images/rpi4, after running unpack_rpi4_image.sh there.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
DEV=${1:?device, e.g. /dev/sdX}; GO=${2:-}
IFS_FILE=$(realpath "${HOST_IFS:-$HERE/build/host/ifs-rpi4-hyp.bin}"); GUEST_DIR=$(realpath "${GUEST_DIR:-$HERE/build/guest}"); LINUX_DIR=${LINUX_DIR:-$HERE/build/linux-guest}
QSTI=$(realpath "${QSTI_IMG:?set QSTI_IMG to the unpacked quickstart rpi4.img}")
[ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
[ -b "$DEV" ] || { echo "$DEV is not a block device"; exit 1; }
NAME=$(basename "$DEV")
RM=$(cat /sys/block/$NAME/removable); SIZE=$(( $(cat /sys/block/$NAME/size) * 512 / 1000000000 ))
ROOTDEV=$(lsblk -no PKNAME "$(findmnt -no SOURCE /)" 2>/dev/null || true)
echo "device $DEV: removable=$RM size=${SIZE} GB, root disk=$ROOTDEV"
[ "$RM" = 1 ] || { echo "refusing: not a removable device"; exit 1; }
[ "$NAME" != "$ROOTDEV" ] || { echo "refusing: it is the root disk"; exit 1; }
[ "$SIZE" -ge 8 ] && [ "$SIZE" -le 130 ] || { echo "refusing: size outside 8..130 GB"; exit 1; }
if lsblk -no MOUNTPOINTS "$DEV" | grep -q .; then echo "refusing: a partition is mounted"; exit 1; fi
[ -f "$IFS_FILE" ] && [ -f "$QSTI" ] && [ -f "$GUEST_DIR/qnx800-guest-1.ifs" ] && [ -f "$GUEST_DIR/guest1.qvmconf" ] || { echo "missing input file"; exit 1; }
lsblk -o NAME,SIZE,FSTYPE "$DEV"
[ "$GO" = "--yes" ] || { echo "dry run: would repartition $DEV (one 512 MiB FAT32 partition), copy the firmware, $IFS_FILE as qnx_sdp.ifs and the guest files from $GUEST_DIR into guests/qnx-guest. Add --yes."; exit 0; }
WORK=$(mktemp -d); trap 'umount "$WORK/q" "$WORK/b" 2>/dev/null || true; rmdir "$WORK/q" "$WORK/b" "$WORK" 2>/dev/null || true' EXIT
mkdir "$WORK/q" "$WORK/b"
# the quickstart image's first partition starts at sector 4 and has 1638400 sectors (checked with fdisk -l)
mount -o loop,ro,offset=$((4*512)),sizelimit=$((1638400*512)) "$QSTI" "$WORK/q"
for f in start4.elf fixup4.dat bcm2711-rpi-4-b.dtb config.txt; do [ -f "$WORK/q/$f" ] || { echo "$f missing in the quickstart image"; exit 1; }; done
wipefs -a "$DEV" >/dev/null
printf 'label: dos\n2048,1048576,c,*\n' | sfdisk "$DEV" >/dev/null
partprobe "$DEV"; sleep 1
P=${DEV}1; [ -b "$P" ] || P=${DEV}p1
mkfs.vfat -F 32 -n QNXBOOT "$P" >/dev/null
mount "$P" "$WORK/b"
cp "$WORK/q/start4.elf" "$WORK/q/fixup4.dat" "$WORK/q/bcm2711-rpi-4-b.dtb" "$WORK/q/config.txt" "$WORK/b/"
cp "$IFS_FILE" "$WORK/b/qnx_sdp.ifs"
mkdir -p "$WORK/b/guests/qnx-guest"; cp "$GUEST_DIR"/*.ifs "$GUEST_DIR"/*.qvmconf "$WORK/b/guests/qnx-guest/"   # not the .build/.log files of the build
if [ -f "$LINUX_DIR/Image" ]; then mkdir -p "$WORK/b/guests/linux-guest"; cp "$LINUX_DIR/Image" "$LINUX_DIR/initramfs.cpio.gz" "$LINUX_DIR/linux_guest.qvmconf" "$WORK/b/guests/linux-guest/"; echo "Linux guest copied from $LINUX_DIR"; else echo "no Linux guest in $LINUX_DIR (run linux-guest/make_linux_guest.sh)"; fi
sync
echo "--- card boot partition:"; ls -la "$WORK/b"; echo "--- config.txt:"; cat "$WORK/b/config.txt"
cmp "$IFS_FILE" "$WORK/b/qnx_sdp.ifs" && for g in "$GUEST_DIR"/*.ifs "$GUEST_DIR"/*.qvmconf; do cmp "$g" "$WORK/b/guests/qnx-guest/$(basename "$g")"; done && echo "files on the card equal the built files"; [ -f "$LINUX_DIR/Image" ] && cmp "$LINUX_DIR/Image" "$WORK/b/guests/linux-guest/Image" && cmp "$LINUX_DIR/initramfs.cpio.gz" "$WORK/b/guests/linux-guest/initramfs.cpio.gz" && echo "the Linux guest files equal too"
umount "$WORK/b" "$WORK/q"; sync; echo done
