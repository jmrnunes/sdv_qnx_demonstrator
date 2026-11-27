#!/bin/ksh
# Host supervisor for the demonstrator scene (docs/studies/S07): started at boot by /scripts/graphics_start.sh, after Screen
# and the touch service are up. Starts the cluster (7 inch panel), the viewer for the Linux guest's frames and touch (10.1 inch
# panel) and the Linux guest, and starts each of them again a second after it exits. Last of all it starts the sound (S11): io-snd
# for the USB dongle and audio_sink, which plays what the guest puts in the audio ring. Everything is logged in /tmp:
# /tmp/demo.log (starts and exits), /tmp/cluster.log, /tmp/viewer.log, /tmp/linux.log (the guest's console), /tmp/iosnd.log, /tmp/audio.log.
# Create /boot/no-demo on the card to switch this off (for example to start things by hand). Creating /tmp/demo.stop makes the
# supervisors and the watchdog stop after the processes they run have exited (remove it again before restarting).
export LD_LIBRARY_PATH=/proc/boot:/usr/lib/graphics/drm-rpi5
# Programs in /tmp/dev (RAM) are used before the ones in the image: tools/push_cluster.sh puts a new cluster_app there.
export PATH=/tmp/dev:$PATH
LOG=/tmp/demo.log
LX=/boot/guests/linux-guest
[ -f /boot/no-demo ] && { echo "$(date): demo disabled by /boot/no-demo" >> $LOG; exit 0; }
[ -f $LX/Image ] || { echo "$(date): no Linux guest in $LX, starting the cluster only" >> $LOG; LX=; }
# The cluster runs above everything else (QNX default priority is 10) and on CPU 0: this is the configuration that was measured in
# S07 (what mattered most there was not the CPU but Screen's composition, see make_host_ifs.sh). Pinning the guest and the viewer
# to CPUs was tried and did not help, so they are not pinned. This QNX accepts a runmask of one CPU or of all of them, nothing in
# between. /boot/demo.local can override every one of these (<name>_PRIO, <name>_CPU, <name>_RUNMASK).
cluster_PRIO=25
cluster_CPU=0
# The cluster shows the vehicle state that the safety core publishes (/scripts/vehicle_chain.sh), and NO LINK while there is none. Set cluster_MODE= (empty) in
# /boot/demo.local for random data that needs no vehicle.
cluster_MODE=live
waitfor /dev/screen/command 20
rm -f /dev/shmem/QVMSHM-*

# run "$@" for ever, logging each start and exit. Before every start /boot/demo.local, if present, is read; it may set
# <name>_PRIO, <name>_CPU or <name>_RUNMASK for name cluster, viewer or linux (scheduling priority, the one CPU it runs on, a
# runmask). The Linux guest is a shell function that uses $PRIOCMD for its qvm itself; the others are started through it.
supervise() {
    name=$1; shift
    while :; do
        [ -f /tmp/demo.stop ] && return
        [ -f /boot/demo.local ] && . /boot/demo.local
        eval prio=\$${name}_PRIO; eval cpu=\$${name}_CPU; eval mask=\$${name}_RUNMASK
        opts=; [ -n "$prio" ] && opts="$opts -p $prio"; [ -n "$cpu" ] && opts="$opts -C $cpu"; [ -n "$mask" ] && opts="$opts -R $mask"
        PRIOCMD=; [ -n "$opts" ] && PRIOCMD="on$opts"
        echo "$(date): start $name (${PRIOCMD:-no priority or CPU settings})" >> $LOG
        if [ "$name" = linux ]; then "$@" >> /tmp/$name.log 2>&1; else $PRIOCMD "$@" >> /tmp/$name.log 2>&1; fi
        echo "$(date): $name exited with status $?" >> $LOG
        sleep 1
    done
}

# The Linux guest: qvm writes the device tree it would give the guest (dry run), fdt_gicv2 turns its interrupt controller
# into the GICv2 the Pi 4 has (S05), and the guest is started with that tree.
linux_guest() {
    cd $LX || return 1
    rm -f /dev/shmem/QVMSHM-lx*
    qvm @linux_guest.qvmconf set fdt-dump-file /tmp/gen.dtb dryrun < /dev/null > /tmp/dryrun.log 2>&1 || return 1
    fdt_gicv2 /tmp/gen.dtb /tmp/gen-v2.dtb || return 1
    sed 's#^load Image$#load Image\nfdt load /tmp/gen-v2.dtb#' linux_guest.qvmconf > /tmp/run.qvmconf
    $PRIOCMD qvm @/tmp/run.qvmconf set fdt-merge-strategy replace < /dev/null
}

# The process ids of the Linux guest's qvm (the one started with /tmp/run.qvmconf). Any other qvm on the board, for example a
# guest that runs a safety function, is not the Linux guest and is never touched by the watchdog: `slay qvm` would kill them all
# (measured in docs/studies/S14, placement B).
linux_qvm_pids() {
    pidin -F "%a %N" | grep qvm | while read p n; do grep -q run.qvmconf /proc/$p/cmdline 2>/dev/null && echo $p; done
}

# Kills the Linux guest's qvm and only that one, so that the supervisor starts it again. Says so in the log if it finds none.
kill_linux_guest() {
    pids=$(linux_qvm_pids)
    if [ -z "$pids" ]; then echo "$(date): watchdog: no qvm of the Linux guest found, nothing killed" >> $LOG; return; fi
    kill -KILL $pids
}

# Watchdog for the Linux guest: the supervisor only notices a guest that exits. If the guest hangs or its kernel panics, qvm
# keeps running but no new frames appear; kill that qvm so that it is started again. WD_STALE seconds without a new frame
# (default 8) once frames had been seen, or WD_BOOT seconds without any frame since the last start (default 60). Can be set
# in /boot/demo.local like the priorities.
watchdog() {
    last=; age=0; noframes=0
    while :; do
        sleep 2
        [ -f /tmp/demo.stop ] && return
        [ -f /boot/demo.local ] && . /boot/demo.local
        cur=$(shm_latest QVMSHM-lxfb 2>/dev/null)
        if [ -z "$cur" ]; then
            last=; age=0; noframes=$((noframes + 2))
            if [ $noframes -ge ${WD_BOOT:-60} ]; then
                echo "$(date): watchdog: no frame from the Linux guest for $noframes s, restarting it" >> $LOG
                kill_linux_guest; noframes=0
            fi
            continue
        fi
        noframes=0
        if [ "$cur" = "$last" ]; then age=$((age + 2)); else age=0; last=$cur; fi
        if [ $age -ge ${WD_STALE:-8} ]; then
            echo "$(date): watchdog: frame counter stuck at $cur for $age s, restarting the Linux guest" >> $LOG
            kill_linux_guest; age=0; last=
        fi
    done
}

# The processor temperature for the cluster's bar: the cluster app reads /tmp/soc_temp, a line like temp=64.7'C.
soc_temp() {
    while :; do
        [ -f /tmp/demo.stop ] && return
        vcgencmd measure_temp > /tmp/soc_temp.new 2>/dev/null && mv /tmp/soc_temp.new /tmp/soc_temp
        sleep 5
    done
}

# Sound (S11). Started last and in the background, after SOUND_DELAY seconds (default 15, can be set in /boot/demo.local) so that
# it does not compete with the start of the scene, and nothing in the scene waits for it: with no dongle, or if io-snd fails, the
# scene runs as before, only without sound. io-snd puts itself in the background and returns; audio_sink is supervised like the
# others (names audio_PRIO, audio_CPU, audio_RUNMASK in /boot/demo.local; it runs at the default priority, below the cluster) and
# waits by itself for the region that the guest creates. The folder of the driver .so files is added to the library path for
# these two only.
sound() {
    [ -f /boot/demo.local ] && . /boot/demo.local
    sleep ${SOUND_DELAY:-15}
    [ -f /tmp/demo.stop ] && return
    export LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/lib/dll
    echo "$(date): start io-snd" >> $LOG
    io-snd -c /etc/system/config/sound/io_snd_usb.conf >> /tmp/iosnd.log 2>&1 < /dev/null
    echo "$(date): io-snd returned with status $?" >> $LOG
    supervise audio audio_sink QVMSHM-lxaudio
}

soc_temp &
[ -f /boot/demo.local ] && . /boot/demo.local
supervise cluster cluster_app 1 0 $cluster_MODE &
[ -n "$LX" ] && supervise viewer shm_show QVMSHM-lxfb 0 0 QVMSHM-lxtouch &
[ -n "$LX" ] && supervise linux linux_guest &
[ -n "$LX" ] && watchdog &
[ -n "$LX" ] && sound &
