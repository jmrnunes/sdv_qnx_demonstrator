# Auditor, version 1

Status: **first version, 2026-11-22; starts at boot in its limits since 2026-12-02 (below).** An observer process on the QNX host (decision and reasoning in [auditor.md](../../docs/architecture/auditor.md)): it maps the vehicle
state region of the safety core read-only, looks at it every 20 ms and writes one line per event to a log. It never writes into the region and never acts.

`auditor <log|-> [priority [seconds [flaw_dir]]]`: the log file (appended, flushed per line) or `-` for standard output; a priority below the core's; a time limit; a directory on the card (it must exist) for the flaw record. A line is the host time in ms, a tab, the kind, a tab, the detail. A
`summary` line every 5 s shows that it is alive. The kinds and their meaning are in auditor.md section 4; the thresholds are in `auditor.hpp` and are its own, not the core's.

## Test

`build_selftest.sh` builds `auditor_selftest` on the laptop under the strict flags (as errors) and runs 42 checks: every kind of event on a region driven by hand (counters, modes, tags, stale and fresh sources, the core's
liveness, a counter going backwards with and without a counted restart, the core and the sender starting again together, the safe state missing and stuck), and the last three with the **real core logic, the simulated vehicle and the auditor
together**: 12 s of normal running gives no finding, then the remote goes silent and the auditor logs the stale remote and the core's change to `remote stale`, and its own check finds no missing safe state and no event is a flaw. The recorder (`flaw_recorder.cpp`) is tested on its own: what is a flaw, the 5 s before it, one file for a burst, closing after 5 s of quiet, the 60 s and 20-file limits. Also run clean under AddressSanitizer and UBSan.
`build.sh <out>` builds `auditor` for the Pi with `q++`.

The safety core now also publishes the last accepted frame's unit, type, counter, sender time and test tag (region version 4), which is what the auditor needs to join its record to an injection record.

## Run on the Pi (2026-11-22)

The auditor beside the core on the real gateway (simulation build, USB port), 75 s, with the core killed for 8 s and started again (log: `pi_link/run_2026-11-22/auditor_pi.log` in the scratch folder, not in the repository).
In normal running it logged `attached` (baseline) and a summary every 5 s, with the ages of the sources at 3 to 94 ms, and nothing else. After the kill it logged, in order: `core_stalled` after 252 ms,
`source_stale` for vehicle, drive and remote at about 510 ms, `safe_state_missing` at about 1 s (a dead core cannot enter a safe state, which is exactly what this check is for) and `source_stale` for the gateway at 2.5 s. After the restart:
`source_fresh` for all four, `core_resumed`, the refusals and the 323 frames missing that the new core saw (the gateway's frames queued in the driver while it was dead), and normal running again.
The `core_restarted` event (the counters going down when the core makes a fresh region) was added after this run, from what the log showed, and is covered by the laptop test; it was seen on the Pi on 2026-11-26, in a run of the boot script.
The auditor's thresholds are the project's, not derived from a fault tolerant time interval.

## Flaw record (2026-11-23)

When a flaw is found, the auditor writes the 5 s before it (its lines and a state line every 100 ms) to `flaw_dir`, and keeps adding until 5 s without another flaw (rules and the list of flaws: [auditor.md](../../docs/architecture/auditor.md) section 5).
Run on the Pi with `/boot/flaws` (the SD card's FAT partition; it survives a reboot): the core killed for 8 s and started again, 70 s. Two files: the first starts 5 s before `core_stalled` and holds it, the three stale sources,
`safe_state_missing` and the gateway going stale (110 lines); the second, from `core_restarted`, starts with the dead core's 5 s (106 lines), because the burst before it had been quiet for more than 5 s. Not tested: a power cut during a write.

## The guardian's actions (2026-12-03)

The auditor reads the partition guardian's region and writes `guest_restarted` and `guest_off` into its record. Neither is a flaw.

**Also by message passing (2026-12-14, branch `qnx_native_ipc`).** A thread of the auditor ([`guardian_listener.cpp`](guardian_listener.cpp)) opens the
guardian's name, registers a pulse event on a private channel (no privilege needed: the auditor runs as an ordinary user) and subscribes; it renews the
subscription every 5 s, and connects again if the guardian has gone. Each notice is written as `guardian_told` (restart, reason, off), beside the
`guest_restarted` read from the region, so each way can be checked against the other; `guardian_subscribed` and `guardian_unsubscribed` mark the link. The
auditor's 20 ms loop only reads what the thread keeps and never waits for the guardian. Checked on the Pi from RAM with a test sender (the guardian's
`NoticeServer`): subscribed within 3 s, both notices recorded; after a 16 s runaway of the auditor the queued notices were read (the newest is written, with
the count of earlier ones not read in time: the first try lost one, fixed by reading the queue before the subscription is renewed); with the sender stopped
(SIGSTOP) for 14 s the summaries stayed 5.02 s apart. **Limit:** a guardian that hangs leaves the listener thread waiting on it (the name's channel holds a
client until the server answers), so `guardian_unsubscribed` comes only once the guardian is gone; the auditor's own checks are not affected.

## The record on the infotainment (2026-12-03)

In a development build the Linux guest's Logs application shows the record ([hypervisor README](../hypervisor/README.md)). Since then the test code is looked at
first in each look, so that in the record a test begins before what is seen of its effect at the same moment.

## Not done

The independent decode of the byte stream, the join to the fault agent's log, the normal log on the card with rotation (only the flaw files go to the card), the auditor's own watchdog, thresholds derived from the fault tolerant time intervals. The host image starts the auditor at boot (`qnx/hypervisor/README.md`; booted from the card on 2026-11-27, no flaw in the first run of 5 h 42 min).

## The test tag in the log (changed 2026-11-27)

In the first fault injection run on the Pi the log showed the tag going to zero and back every second during a test: the auditor compared the tag of whatever frame
the core had accepted last, and the gateway's status frames carry none. It now follows the tag of each unit by itself. The new checks failed before the change and
pass with it; on the Pi a second run of two tests logged one start and one end for each ([fault_injection.md](../../docs/architecture/fault_injection.md)).

## False flaws after a replugged gateway (fixed 2026-11-27)

Seen on the Pi on 2026-11-26. Unplugging the gateway restarts it and the core together. The auditor reported `core_restarted`, which is true, and `counter_backwards` for
each of the four sources, which was false: on a core restart it reset its record of the core's counters but not the last frame counter of each source, and the new core
counts no sender restart. It now drops those too. The new checks failed before the change and pass with it. Repeated on the Pi on
2026-11-27 with the gateway replugged 47 min after the boot, the old core at 144,181 accepted frames: the auditor reported `core_restarted` and no `counter_backwards`. It
also reported `core_stalled` and `safe_state_missing`, both true: no command was written while the port was gone, and the mode the exited core had last published stayed
`normal`.

## Limits and the runaway test (2026-12-02)

The boot script starts the auditor locked to one processor (3 until 2026-12-03, now 2: processor 3 is the safety core's) and as user 60, so that a runaway cannot starve the drivers and the watchdog's feeder
([auditor.md](../../docs/architecture/auditor.md)). `SDV_BUILD=development build.sh` adds `runaway.cpp`: `slay -s SIGUSR1 -f auditor` (as root) makes it loop for
16 s. The production build contains none of it, and the script fails if it does.
