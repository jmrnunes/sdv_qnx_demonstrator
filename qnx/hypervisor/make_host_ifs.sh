#!/bin/bash
# Build the hypervisor host image (an IFS) for the Raspberry Pi 4 from the SDP's own BSP build file.
# Nothing from the BSP is copied into this repository: the stock build file is patched here, at build time.
# Usage: make_host_ifs.sh <pi4_bsp_dir> <out_dir> [hostbin_dir [tools_dir [safety_dir]]]
#   safety_dir (built by safety_core/build.sh, core_watch/build.sh, auditor/build.sh, guardian/build.sh and status_resmgr/build.sh): puts safety_core, state_dump,
#   core_watch, auditor, guardian and status_resmgr (and fault_agent, if a development build made it)
#   in /bin of the image, with host/vehicle_chain.sh,
#   which starts the gateway's serial driver, the core and the auditor at boot.
#   tools_dir: fdt_gicv2 (built by build.sh) for /bin; with it the image also carries host/demo.sh, which starts the whole scene at boot.
#   hostbin_dir (built by host/build_host.sh): puts cluster_app, shm_show, shm_latest, audio_sink, warning_player, shm_host and touch_probe in /bin of the image (docs/studies/S04, S06, S07, S11, S12).
#   The image also carries the SDP's sound server io-snd, its USB driver, mixer and splitter libraries, libasound, aplay and the SDP's io_snd_usb.conf, for the guest's audio (S11).
#   needs the SDP environment (source <sdp>/qnxsdp-env.sh) and a Pi 4 BSP on which `make` was already run.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
BSP=$(realpath "${1:?Pi 4 BSP directory}"); OUT=$(realpath -m "${2:?output directory}"); HOSTBIN=${3:-}; TOOLS=${4:-}; SAFETY=${5:-}
mkdir -p "$OUT"
SRC="$BSP/images/rpi4.build"; BUILD="$OUT/rpi4-hyp.build"
[ -f "$SRC" ] || { echo "$SRC not found"; exit 1; }
[ -f "$BSP/install/aarch64le/boot/sys/startup-bcm2711-rpi4" ] || { echo "run make in the BSP first"; exit 1; }

# One processor is reserved for the safety path (the safety core, the gateway's serial driver and the USB stack below it): everything else that this project
# starts is kept to the others, so that a program of it with a wrong priority, however high, cannot take the core's processor (docs/architecture/fault_injection.md,
# test 22). QNX 8 binds a program to one processor, to all, or to a cluster declared at start-up: OTHERS_CPUS is that cluster. The same two values are in
# host/vehicle_chain.sh.
SAFETY_CPU=3
OTHERS_CPUS=0x7
# 1. Switch the hypervisor on in startup (the host runs at EL1; same option as QNX's Pi 4 sample) and declare the cluster of the other processors.
sed "s|^\(    startup-bcm2711-rpi4 .*\)\$|\1 -Q enable,el1-host -c others:$OTHERS_CPUS|" "$SRC" > "$BUILD"
grep -q -- "-Q enable,el1-host -c others:$OTHERS_CPUS" "$BUILD" || { echo "startup line not patched"; exit 1; }
# 2. The stock line loads the kernel module gicv2; QNX's sample does not. The guest was only run without it.
sed -i 's|^    \[module=gicv2\] PATH=|    PATH=|' "$BUILD"
! grep -q 'module=gicv2' "$BUILD" || { echo "gicv2 module line not removed"; exit 1; }
# 2b. The USB stack runs above the safety core and on its processor. As the BSP starts it, its interrupt pulses and workers are below the core, and any program
#     busy just below the core stopped the gateway's data for as long as it ran (docs/architecture/fault_injection.md, test 21). -P is the server's priority,
#     prio= the priority of the controller's interrupt handling; the serial driver on top has its own (host/vehicle_chain.sh). All three were needed.
USB_PRIO=52
sed -i "s|^\\( *\\)io-usb-otg -t memory=below1G -d bcm2711-xhci pindex=0,memory=below1G$|\\1on -C $SAFETY_CPU io-usb-otg -P $USB_PRIO -t memory=below1G -d bcm2711-xhci pindex=0,memory=below1G,prio=$USB_PRIO \\&|" "$BUILD"
[ "$(grep -c "on -C $SAFETY_CPU io-usb-otg -P $USB_PRIO .*,prio=$USB_PRIO &$" "$BUILD")" = 1 ] || { echo "USB stack line not patched"; exit 1; }
# 3a. Screen configuration for the two panels: the SDP's two-HDMI file with the two video modes set
#     (display 1 = 10.1 inch 1280 x 800, display 2 = 7 inch 1024 x 600). Patched here, not copied into the repo.
GFX="$QNX_TARGET/aarch64le/usr/lib/graphics/drm-rpi5"
[ -f "$GFX/graphics-rpi5-2xhdmi.conf" ] || { echo "$GFX/graphics-rpi5-2xhdmi.conf not found (QNX_TARGET set?)"; exit 1; }
awk '/begin display 1/{d=1} /begin display 2/{d=2} /video-mode/ && d==1 {sub(/=.*/,"= 1280 x 800 @ 60")} /video-mode/ && d==2 {sub(/=.*/,"= 1024 x 600 @ 60")} {print}' \
  "$GFX/graphics-rpi5-2xhdmi.conf" > "$OUT/graphics-2xhdmi.conf"
# Windows go to hardware planes instead of being composed by the GPU: with GPU composition the cluster and the viewer's window
# slowed each other down (cluster 32 to 60 frames per second, docs/studies/S07); with planes it holds about 58.
sed -i 's/force-composition = true/force-composition = false/' "$OUT/graphics-2xhdmi.conf"
[ "$(grep -c 'force-composition = false' "$OUT/graphics-2xhdmi.conf")" = 2 ] || { echo "force-composition not patched"; exit 1; }
[ "$(grep -c 'video-mode' "$OUT/graphics-2xhdmi.conf")" = 2 ] && grep -q '1280 x 800' "$OUT/graphics-2xhdmi.conf" && grep -q '1024 x 600' "$OUT/graphics-2xhdmi.conf" \
  || { echo "screen configuration not patched"; exit 1; }
# 3b. Touch for the 10.1 inch panel (ILITEK controller, USB 222a:0001, coordinate range 0 to 16384, S03): the mtouch service
#     reads it through the HID server and hands it to Screen display 1. Own configuration files, written here.
cat > "$OUT/mtouch.conf" <<'CONF'
begin mtouch
  driver = hid
  options = vid=0x222a,did=0x0001,verbose=0,width=16384,height=16384,max_touchpoints=1
  display = 1
end mtouch
CONF
printf '1280x800:mode=scale\n1024x600:mode=scale\n' > "$OUT/scaling.conf"
# 3c. Sound (S11): the SDP's own configuration file for a USB sound dongle is used where it is, not copied into the repository.
SNDCONF="$QNX_TARGET/etc/system/config/sound/io_snd_usb.conf"
[ -f "$SNDCONF" ] || { echo "$SNDCONF not found (QNX_TARGET set?)"; exit 1; }
# 3. Add the hypervisor and the virtual devices. The guest images are NOT put inside this image: mkifs rewrites
#    the physical address of an ELF file it packs, and qvm then cannot place the guest (see docs/studies/S01).
#    They live on the SD card's FAT partition, which a startup script mounts at /boot.
cat >> "$BUILD" <<EOF

################################################################################################
## Hypervisor (added by make_host_ifs.sh)
################################################################################################
[uid=0 gid=0 perms=0755] /sbin/qvm=qvm
[+optional uid=0 gid=0 perms=0755] /bin/qvm-check=qvm-check
[uid=0 gid=0 perms=0755] /bin/vpctl=vpctl
/lib/dll/vdev-pl011.so=vdev-pl011.so
/lib/dll/vdev-shmem.so=vdev-shmem.so
/lib/dll/vdev-virtio-console.so=vdev-virtio-console.so
/lib/dll/vdev-wdt-sp805.so=vdev-wdt-sp805.so
/lib/dll/vdev-smmu.so=vdev-smmu.so
[uid=0 gid=0 type=dir dperms=0755] /boot
[uid=0 gid=0 type=dir dperms=0755] /scripts
# The stock customize_startup.sh runs /scripts/board_startup.sh when it exists, after the SD driver is up.
[uid=0 gid=0 perms=0755] /scripts/board_startup.sh = {
#!/bin/ksh
waitfor /dev/sd0t12 10
mount -t dos /dev/sd0t12 /boot && echo "FAT boot partition mounted on /boot (guests are in /boot/guests)"
# the vehicle chain first (gateway driver, safety core, auditor), if the image was built with it: it does not wait for the screens
[ -x /scripts/vehicle_chain.sh ] && /scripts/vehicle_chain.sh &
# the screens, the cluster, the guest and the sound stay off the safety path's processor, and so does whatever they start
on -R $OTHERS_CPUS ksh /scripts/graphics_start.sh
}

################################################################################################
## Graphics: display driver, Screen and test tools (docs/studies/S04). The same driver and two-HDMI
## configuration that ran both panels on this Pi 4 in S03 (the SDP's Pi 5 pair; why it works on a Pi 4
## was not investigated). Display 1 = HDMI-A-1, display 2 = HDMI-A-2.
################################################################################################
[uid=0 gid=0 perms=0755] /sbin/screen=screen
[uid=0 gid=0 perms=0755] /sbin/drm-rpi5=drm-rpi5
[uid=0 gid=0 perms=0755] /bin/drm_modetest=drm_modetest
[uid=0 gid=0 perms=0755] /bin/gles2-gears=gles2-gears
[uid=0 gid=0 perms=0755] /bin/vcgencmd=vcgencmd
[uid=0 gid=0 perms=0755] /bin/screenshot=screenshot
libEGL.so.1
libGLESv2.so.1
libWFD.so.1
libdrm.so.1
libdrm.so.2
libgbm.so.1
dri_gbm.so
screen-gles2blt.so
screen-stdbuf.so
screen-sw.so
libmemobj.so.1
libscreen.so.1
libscrmem.so.1
[type=dir dperms=0755] /usr/lib/graphics/drm-rpi5
/usr/lib/graphics/drm-rpi5/gpu_rpi5.so=$GFX/gpu_rpi5.so
/usr/lib/graphics/drm-rpi5/EGL-mesa.so=$GFX/EGL-mesa.so
/usr/lib/graphics/drm-rpi5/GLESv2-mesa.so=$GFX/GLESv2-mesa.so
/usr/lib/graphics/drm-rpi5/v3d_dri.so=$GFX/v3d_dri.so
/usr/lib/graphics/drm-rpi5/libwfdcfg-rpi5.so=$GFX/libwfdcfg-rpi5.so
/usr/lib/graphics/drm-rpi5/libWFDrpi5.so=$GFX/libWFDrpi5.so
/usr/lib/graphics/drm-rpi5/screen-alloc-rpi5.so=$GFX/screen-alloc-rpi5.so
/usr/lib/graphics/drm-rpi5/broadcom_icd.json=$GFX/broadcom_icd.json
/usr/lib/graphics/drm-rpi5/graphics.conf=$OUT/graphics-2xhdmi.conf
[uid=0 gid=0 perms=0755] /scripts/graphics_start.sh = {
#!/bin/ksh
export GRAPHICS_ROOT=/usr/lib/graphics/drm-rpi5
export LD_LIBRARY_PATH=/proc/boot:/usr/lib/graphics/drm-rpi5
drm-rpi5 -u 36:36 > /tmp/drm.log 2>&1 &
sleep 2
screen -u 36:36 -c /usr/lib/graphics/drm-rpi5/graphics.conf > /tmp/screen.log 2>&1 &
sleep 2
# touch: HID server on USB, then mtouch (needs Screen running)
io-hid -dusb > /tmp/iohid.log 2>&1 &
waitfor /dev/io-hid/io-hid 10
mtouch -c /etc/system/config/mtouch.conf > /tmp/mtouch.log 2>&1 &
# the scene (cluster, viewer, Linux guest), if the image was built with it
[ -x /scripts/demo.sh ] && /scripts/demo.sh &
}
[uid=0 gid=0 perms=0755] /sbin/io-hid=io-hid
[uid=0 gid=0 perms=0755] /sbin/hidview=hidview
[uid=0 gid=0 perms=0755] /sbin/mtouch=mtouch
/lib/dll/devh-usb.so=devh-usb.so
libinputevents.so.1
libkalman.so.1
libmtouch-calib.so.1
libmtouch-hid.so
/etc/system/config/mtouch.conf=$OUT/mtouch.conf
/etc/system/config/scaling.conf=$OUT/scaling.conf

################################################################################################
## Sound for the Linux guest's audio (docs/studies/S11): io-snd with the USB dongle's driver, the software mixer and the input
## splitter that the SDP's USB configuration switches on (without the mixer io-snd exits at once), and aplay, which
## audio_sink starts to play the guest's PCM. Started by /scripts/demo.sh; the libraries they need besides
## libasound (libusbdi, libslog2, libsecpol, libgcc_s, libc, libm) are already in the BSP's image.
################################################################################################
[uid=0 gid=0 perms=0755] /sbin/io-snd=io-snd
[uid=0 gid=0 perms=0755] /bin/aplay=aplay
/lib/dll/sndrv-ctrl-usb.so=sndrv-ctrl-usb.so
/lib/dll/snd-swmix.so=snd-swmix.so
/lib/dll/snd-splitter.so=snd-splitter.so
libasound.so.5
/etc/system/config/sound/io_snd_usb.conf=$SNDCONF

################################################################################################
## Serial port over USB for the radio gateway (an ESP32 board with a CP210x USB-serial chip, USB 10c4:ea60;
## docs/architecture/link_frame.md). devc-serusb has a built-in CP210x module and talks to the USB stack that
## usb_start.sh already runs (io-usb-otg); its libraries (libusbdi, libsecpol, libc, libgcc_s) are in the BSP's image.
## Started at boot by /scripts/vehicle_chain.sh; it creates /dev/serusb1.
################################################################################################
[uid=0 gid=0 perms=0755] /sbin/devc-serusb=devc-serusb
EOF
# mkifs writes .sym files (symbols of QNX binaries) into the current directory: run it in the output folder
cd "$OUT"
if [ -n "$HOSTBIN" ]; then
  # in the image, not on the SD card: the FAT partition has no execute permission
  for t in cluster_app shm_show shm_latest audio_sink warning_player vehicle_view shm_host touch_probe; do
    [ -x "$HOSTBIN/$t" ] || { echo "$HOSTBIN/$t not found"; exit 1; }
    printf '\n[uid=0 gid=0 perms=0755] /bin/%s=%s\n' "$t" "$(realpath "$HOSTBIN")/$t" >> "$BUILD"
  done
  if [ -x "$HOSTBIN/log_view" ]; then   # development builds only (host/build_host.sh)
    printf '\n[uid=0 gid=0 perms=0755] /bin/log_view=%s\n' "$(realpath "$HOSTBIN")/log_view" >> "$BUILD"
  fi
fi
if [ -n "$TOOLS" ]; then
  [ -x "$TOOLS/fdt_gicv2" ] || { echo "$TOOLS/fdt_gicv2 not found"; exit 1; }
  printf '\n[uid=0 gid=0 perms=0755] /bin/fdt_gicv2=%s\n[uid=0 gid=0 perms=0755] /scripts/demo.sh=%s\n' "$(realpath "$TOOLS")/fdt_gicv2" "$HERE/host/demo.sh" >> "$BUILD"
fi
if [ -n "$SAFETY" ]; then
  extra=""   # the fault agent, which only a development build of the safety programs holds (../safety_core/build.sh)
  [ -e "$SAFETY/fault_agent" ] && extra=fault_agent
  for t in safety_core state_dump core_watch auditor guardian status_resmgr $extra; do
    [ -x "$SAFETY/$t" ] || { echo "$SAFETY/$t not found"; exit 1; }
    printf '\n[uid=0 gid=0 perms=0755] /bin/%s=%s\n' "$t" "$(realpath "$SAFETY")/$t" >> "$BUILD"
  done
  printf '\n[uid=0 gid=0 perms=0755] /scripts/vehicle_chain.sh=%s\n' "$HERE/host/vehicle_chain.sh" >> "$BUILD"
fi
mkifs -v -r"$BSP/install" "$BUILD" "$OUT/ifs-rpi4-hyp.bin" > "$OUT/mkifs.log" 2>&1 \
  || { tail -20 "$OUT/mkifs.log"; exit 1; }
echo "built $OUT/ifs-rpi4-hyp.bin"
