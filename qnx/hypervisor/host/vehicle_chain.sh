#!/bin/ksh
# The vehicle chain on the QNX host (qnx/hypervisor/README.md): started at boot by /scripts/board_startup.sh once the SD card is mounted on /boot (the USB stack is
# already up), independently of the screens and of the demonstration scene. It starts the serial driver for the radio gateway and starts it again if its process
# is gone, the safety core whenever the gateway's port exists, the core watch, which ends a core that stops commanding, and the auditor; it starts the core again as soon as it exits (after a second if it had only just
# started) and the auditor a second after it exits. An image of a development build also holds the fault
# agent, the test program that carries out the faults inside the Pi (qnx/fault_agent), which is then started and restarted in the same way.
# Logs in /tmp: chain.log (starts and exits), serusb.log, safety_core.log, core_watch.log, auditor.log (the auditor's record), auditor.out (its errors). The auditor's flaw files
# go to /boot/flaws/boot_<n> on the card, one directory per boot.
# Create /boot/no-vehicle on the card to switch this off (for example to start things by hand). Creating /tmp/chain.stop makes the supervisors stop after the
# processes they run have exited (remove it again before restarting).
export LD_LIBRARY_PATH=/proc/boot
# Programs in /tmp/dev (RAM) are used before the ones in the image, to try a new build without writing the card.
export PATH=/tmp/dev:$PATH
LOG=/tmp/chain.log
PORT=/dev/serusb1      # what devc-serusb creates for the gateway's CP210x chip
CORE_PRIO=50           # above the auditor, the cluster (25) and the default priority (10), as measured in docs/studies/S14
CORE_SETTLED=5         # seconds: a core that ran this long is started again at once; one that ended sooner, after a second, so that a core that cannot
                       # start does not take the processor with it
PORT_LOOK=0.1          # seconds between looks for the port and for the serial driver's process
AUDITOR_PRIO=40        # below the core
WATCH_PRIO=53          # the core watch (qnx/core_watch): above the core and on its processor, so that a core that loops cannot keep it from running
DRIVER_PRIO=52         # the serial driver, like the USB stack below it (make_host_ifs.sh): above the core, or a program busy just below the core still stops
                       # the data on its way to it (docs/architecture/fault_injection.md, test 21)
# One processor is reserved for the safety path, the core and its drivers; everything else is kept to the others, the cluster of processors that the start-up
# declares (make_host_ifs.sh, which has the same two values and starts the USB stack on SAFETY_CPU).
SAFETY_CPU=3
OTHERS_CPUS=0x7
# The auditor is held in limits (qnx/auditor/README.md): locked to one processor, so that if it runs away it cannot starve what runs on the others, and not
# root. The user needs no account; the log in /tmp and the card (a FAT file system) are writable to it.
AUDITOR_CPU=2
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
            started=$SECONDS
            on -C $SAFETY_CPU safety_core $PORT $CORE_PRIO >> /tmp/safety_core.log 2>&1
            log "safety_core exited with status $?"
            [ $((SECONDS - started)) -ge $CORE_SETTLED ] || sleep 1
        else
            sleep $PORT_LOOK
        fi
    done
}

# The serial driver, started and started again if its process is gone: without it there is no port and so no link. Its port also disappears while the gateway is
# unplugged, with the driver running; it is only started when no process of it exists.
driver() {
    while [ ! -f /tmp/chain.stop ]; do
        if [ ! -e $PORT ] && [ -z "$(slay -p devc-serusb)" ]; then
            log "start devc-serusb"
            on -C $SAFETY_CPU devc-serusb -b115200 -d vid=0x10c4,did=0xea60,priority=$DRIVER_PRIO >> /tmp/serusb.log 2>&1 &
            waitfor $PORT 3
        fi
        sleep $PORT_LOOK
    done
}

# Ends a core that has stopped commanding without ending; core() then starts a new one.
watching() {
    while [ ! -f /tmp/chain.stop ]; do
        log "start core_watch"
        on -C $SAFETY_CPU core_watch $WATCH_PRIO >> /tmp/core_watch.log 2>&1
        log "core_watch exited with status $?"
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
        on -R $OTHERS_CPUS fault_agent >> /tmp/fault_agent.log 2>&1   # it stands in for other software, so it is kept off the core's processor like it
        log "fault_agent exited with status $?"
        sleep 1
    done
}

driver &
core &
watching &
auditing &
command -v fault_agent > /dev/null && faults &
