#!/bin/ksh
# The vehicle chain on the QNX host (qnx/hypervisor/README.md): started at boot by /scripts/board_startup.sh once the SD card is mounted on /boot (the USB stack is
# already up), independently of the screens and of the demonstration scene. It starts the serial driver for the radio gateway, the safety core (whenever the
# gateway's port exists) and the auditor, and starts the core and the auditor again a second after they exit. An image of a development build also holds the fault
# agent, the test program that carries out the faults inside the Pi (qnx/fault_agent), which is then started and restarted in the same way.
# Logs in /tmp: chain.log (starts and exits), serusb.log, safety_core.log, auditor.log (the auditor's record), auditor.out (its errors). The auditor's flaw files
# go to /boot/flaws/boot_<n> on the card, one directory per boot.
# Create /boot/no-vehicle on the card to switch this off (for example to start things by hand). Creating /tmp/chain.stop makes the supervisors stop after the
# processes they run have exited (remove it again before restarting).
export LD_LIBRARY_PATH=/proc/boot
# Programs in /tmp/dev (RAM) are used before the ones in the image, to try a new build without writing the card.
export PATH=/tmp/dev:$PATH
LOG=/tmp/chain.log
PORT=/dev/serusb1      # what devc-serusb creates for the gateway's CP210x chip
CORE_PRIO=50           # above the auditor, the cluster (25) and the default priority (10), as measured in docs/studies/S14
AUDITOR_PRIO=40        # below the core
# The auditor is held in limits (qnx/auditor/README.md): locked to one processor, so that if it runs away it cannot starve the drivers and the hardware watchdog's
# feeder on the others, and not root. The user needs no account; the log in /tmp and the card (a FAT file system) are writable to it.
AUDITOR_CPU=3
AUDITOR_USER=60:60

log() { echo "$(date): $*" >> $LOG; }
[ -f /boot/no-vehicle ] && { log "vehicle chain disabled by /boot/no-vehicle"; exit 0; }

# The directory for this boot's flaw files. The board keeps no time across a restart and the auditor names a file by the time since boot, so each boot needs its
# own directory or a later one could overwrite an earlier file. An empty last directory is used again. Prints nothing if the card cannot be written.
flaw_dir() {
    n=1
    while [ -e /boot/flaws/boot_$n ]; do n=$((n + 1)); done
    last=/boot/flaws/boot_$((n - 1))
    if [ $n -gt 1 ] && [ -z "$(ls $last)" ]; then echo $last; return; fi
    mkdir -p /boot/flaws/boot_$n 2>> $LOG && echo /boot/flaws/boot_$n
}

core() {
    while [ ! -f /tmp/chain.stop ]; do
        if [ -e $PORT ]; then
            log "start safety_core on $PORT"
            safety_core $PORT $CORE_PRIO >> /tmp/safety_core.log 2>&1
            log "safety_core exited with status $?"
        fi
        sleep 1
    done
}

auditing() {
    dir=$(flaw_dir)
    [ -n "$dir" ] || log "no flaw directory on the card: the auditor writes its log only"
    while [ ! -f /tmp/chain.stop ]; do
        log "start auditor ${dir:+with flaw files in $dir}"
        on -C $AUDITOR_CPU -u $AUDITOR_USER auditor /tmp/auditor.log $AUDITOR_PRIO 0 $dir >> /tmp/auditor.out 2>&1
        log "auditor exited with status $?"
        sleep 1
    done
}

faults() {
    while [ ! -f /tmp/chain.stop ]; do
        log "start fault_agent (development build)"
        fault_agent >> /tmp/fault_agent.log 2>&1
        log "fault_agent exited with status $?"
        sleep 1
    done
}

devc-serusb -b115200 -d vid=0x10c4,did=0xea60 >> /tmp/serusb.log 2>&1 &
core &
auditing &
command -v fault_agent > /dev/null && faults &
