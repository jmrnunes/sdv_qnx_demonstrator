# S14: where the safety core runs, host or guest: timing

Status: **plan; first rough measurement and the placement A campaign done (2026-11-21); both placements have a 30-minute campaign (A: 3 conditions; B: 4); the plan's one-hour and overnight runs and the 8 GB board are not done.**
Risk register: R10 (the safety core's time budget on the Pi); [decision log](../decisions.md), placement of the safety core, the guardian and the cluster, and
[partition_guardian.md](../architecture/partition_guardian.md) section 2.

**Decision (2026-11-21, by the owner): the safety core runs as a process on the QNX host.** The results below are the evidence; their limits are stated in each section and in Open. The study stays open for the longer runs, the 8 GB board and the vehicle's hardware.

## Question

The safety core can run as a process on the QNX host or inside a QNX guest. Which placement gives the smaller and more predictable delay
between a vehicle frame arriving and the vehicle state being available to the cluster, and what does each placement add to the worst case?
The answer is meant as evidence for the placement decision. It is also meant as a baseline: the same method can be repeated on the hardware
of a real vehicle, which will not be a Pi 4.

Why timing matters: the decision to brake is automatic, so the time from "obstacle detected" to "brake commanded" has a worst case that the
stopping margin must cover. Jitter is part of that worst case. At 100 km/h the vehicle moves 27.8 mm per millisecond.

A second reason is detection time. Each safety function has a fault tolerant time interval, the time from a fault to the point where it can cause
harm, and the time to detect the fault plus the time to react must fit inside it. Anything that delays the core's processing delays detection
and takes from the margin left for the reaction. The limit of this argument: detection is bounded mostly by the message rate and the timeouts
(noticing a missing or stale frame takes at least one message period, 10 ms at 100 Hz), and those are still TBD in the vehicle API. The
placement matters for detection when the timeouts are tight, within a few milliseconds, because the worst-case wake-up delay is a fixed cost on
every detection and every reaction. The study therefore reports the worst case of the delay, not only its typical value, and the timeouts
chosen later are compared with it.

## What is not decided here

The maximum allowed time from detection to brake is a requirement that does not exist yet. This study measures; it does not set a limit. When
the requirement is written, the results are compared with it. No limit is assumed in the plan below.

## First rough measurement (2026-11-21, Pi 4 with 2 GB)

What was measured: how late a periodic task wakes up (period 10 ms, `qnx/hypervisor/tests/jitter.cpp`), as a process on the host and as a
process in a QNX guest, with the Linux demonstration guest running. `hog.cpp` loads a CPU. Single runs of 20 s (2000 wake-ups each). The QNX
clock period is 1 ms and cannot be changed on this system (`ClockPeriod`: not supported), so the mean lateness contains a constant part;
the spread (maximum minus minimum) is the figure to compare.

| Where | Load | Priority | Spread | Latest wake-up over its target, max |
|---|---|---|---|---|
| Host process | demonstration only | 50 | about 55 µs | 705 µs |
| Host process | demonstration only | 10 | about 140 µs | 522 µs |
| Host process | 4 hogs at priority 10 | 50 | about 154 µs | 1078 µs |
| Host process | 4 hogs at priority 10 | 10 | about 5 ms | 6052 µs |
| QNX guest | demonstration only | 50 | about 620 µs | 862 µs |
| QNX guest | demonstration only | 10 | about 1660 µs | 2539 µs |
| QNX guest | 4 hogs on the host | 50 | about 755 µs | 854 µs |
| QNX guest, hypervisor at priority 50 | 4 hogs on the host | 50 | about 1074 µs | 1262 µs |
| QNX guest | 4 hogs inside the guest | 50 | about 750 to 1700 µs (three runs) | 2579 µs |

Reading, and its limits:

- The host process showed much less jitter than the guest in these runs (tens to a few hundred microseconds against 0.6 to 1.7 ms).
- Load on the host did not make the guest clearly worse, so the guest's jitter seems to come from virtualisation itself. This is not tested.
- On the host the priority decided the result: a task at the priority of the hogs lost badly.
- A priority-50 task in a one-CPU guest still lost time against hogs inside the guest. The cause is not known.
- The runs are short and single; the guest figures vary between runs. They are orders of magnitude, not results to quote as numbers.
- Only the wake-up of a periodic task was measured. It is not the delay of a frame through the core.
- At 100 km/h the spreads above are 1.5 to 4.3 mm for the host and 17 to 47 mm for the guest, with 113 mm for the largest single wake-up
  seen (4.07 ms in a guest run). These are small against the other delays of the chain (sensor update interval, radio, USB, actuation),
  which have to be bounded too.

The result files are in `~/claude_tmp_files/qnx-hackathon-v1/placement_measure/` (not in the repository).

## Plan: end-to-end measurement

**What is measured.** The time from a frame being read from the gateway's USB device to the vehicle state being readable by a consumer (the
cluster process, standing for any reader of the shared region), in each placement. Both ends are timestamped on the Pi with the cycle
counter (`ClockCycles`), which does not depend on the 1 ms tick. The measurement code is in a test build and is not part of the safety core.

**Placements.**

- **A, the core as a host process.** The core reads the gateway through `devc-serusb` and writes the shared region.
- **B, the core as a QNX guest.** The gateway's USB device cannot be assumed to pass through to a guest on the Pi 4 (not verified). If it
  cannot, the host forwards the bytes to the guest through shared memory, and the extra hop is part of what is measured. If it can, that is
  recorded as a result. In either case the heartbeat the gateway sees must be generated inside the core (see
  [partition_guardian.md](../architecture/partition_guardian.md)).

**Input.** The second ESP32 sends dummy vehicle frames through the gateway at the planned message rate (rate to be taken from the vehicle API,
not chosen here), so that the stream is the real one up to the core.

**Conditions**, each in both placements and each for a long run:

1. Nothing else running except what the placement needs.
2. The demonstration as it runs today (cluster, viewer, sound, Linux guest).
3. The demonstration plus CPU load in the Linux guest and plus CPU load among the non-safety processes on the host.
4. The Linux guest hung (stopped), and the Linux guest restarting, to see what a guest failure does to the core's timing.

**Duration.** At least one hour per condition, and one overnight run per placement under condition 3. The point is the maximum, and rare
events appear late; short runs under-report it.

**Recorded for every run.** The commit of the repository and the hash of the images, the priority and CPU settings of every process and of
the `qvm` process, the clock period, the board (2 GB or 8 GB) and its temperature, the frame rate and the load programs used.

**Reported.** Minimum, mean, p99, p99.9, p99.99 and maximum of the delay, the number of frames over a chosen threshold, and the count of
frames lost or delayed by more than one message period. The maximum is the figure that goes into the safety argument.

**Repeated on the 8 GB board** when it is back, and on the hardware of a real vehicle later, with the same procedure and the same
programs, so the results can be compared.

**Not covered by this study.** The processor and memory cost of each placement, the restart time of a guest, and the passing of the touch
and sound paths. Memory and restart time are listed as open points in the partition guardian note.

## Placement A results (2026-11-21, Pi 4 with 2 GB, core as a host process)

Setup: stand-in programs on the Pi (`qnx/hypervisor/tests/latency/`), not the real safety core and not the gateway: a feeder sends 100 frames
per second to a core stand-in, which checks the counter and publishes to a shared region; a reader stands for the cluster. The delay from
the feeder's timestamp to the reader seeing the frame is measured with `ClockCycles`. The USB and serial hop is **not** in this chain.
Feeder, core and reader at priority 50. Three runs of 1800 s each (180000 frames), one after the other, with the Linux demonstration guest
running in all three.

| Condition | Frames | Lost | Over 1 ms | p99 | p99.99 | Maximum |
|---|---|---|---|---|---|---|
| Demonstration only | 180000 | 0 | 0 | 62 µs | 82 µs | 151 µs |
| Demonstration plus 4 CPU hogs on the host (priority 10) | 180000 | 0 | 5 | 67 µs | 163 µs | 49013 µs |
| Demonstration, Linux guest stopped for 30 s every 240 s (6 times) | 180000 | 0 | 0 | 70 µs | 96 µs | 175 µs |

Delay figures are the total (frame sent to frame seen). The mean was 23 to 25 µs in all three runs. The core's own processing was at most 117 µs.

Reading, and its limits:

- No frame was lost, repeated or rejected in any run, and no stamp was inconsistent.
- The five frames over 1 ms in the hogs run all occurred within the first 300 s of the run. The largest, 49 ms, was frame 1, the start of the
  run. The other four were not identified (the reader keeps only the frame of the maximum), so it is **not shown** that they were start-up
  effects. The later 25 minutes had none. This run needs to be repeated, with the late frames logged, before the 49 ms is called a start-up
  artefact.
- With the guest stopped, the maximum did not rise above the plain run (175 µs against 151 µs). The guest's watchdog restarted it after each
  stop (the process id of the guest's `qvm` changed every cycle; that this was a restart was not checked directly).
- The hogs ran at priority 10 under a core at priority 50, so this shows the effect of priority on the host, as in the first measurement.
  It says nothing about a core at the same priority as the load.
- Limits: 100 Hz is a stand-in rate, one run per condition, 30 minutes each (the plan asks for an hour and an overnight run), no condition
  without the demonstration, no temperature recorded, one board.
- The figures are about the host placement only. Placement B has not been measured (see Open).

Results and run logs: `~/claude_tmp_files/qnx-hackathon-v1/placement_measure/campaign_A_2026-11-21/` (not in the repository).

## Placement B: the shared-memory problem (2026-11-21)

Setup: the host's bridge copies the frame bytes into a ring in a region that the QNX guest created through the shmem device; the guest core
reads the ring, decodes and publishes into a second region; a reader on the host reads it. The host maps the guest's regions uncached.
The first attempts showed the guest seeing the host's writes seconds late, or not at all.

Test: the same guest program built twice, differing only in the guest's mapping of the regions (`MAP_PHYS` with default attributes,
"cached", against `MAP_PHYS` with `PROT_NOCACHE`, "nocache"). Each image prints which mapping it uses. Six runs of 20 s at 100 Hz, alternating,
on the Pi 4 with 2 GB, with the Linux demonstration guest running.

| Guest mapping | Run | Clock exchange answered | Frames through the guest core |
|---|---|---|---|
| cached | 1 | 2 of 2000 | none (the bridge gave up) |
| cached | 2 | 5 of 2000 | none |
| cached | 3 | 296 of 2000 | 1997 of 2000, 3 gaps, 4 rejected; the bridge waited for ring space 16.9 million times |
| nocache | 1, 2, 3 | 2000 of 2000 (round trip 0.5 µs) | 2000 of 2000, no gaps, no rejects |

What this shows: with the default (cached) mapping in the guest, the guest does not see the host's writes in time, repeatably; with
`PROT_NOCACHE` it sees them at once, repeatably. The guest's mapping attribute is what decides the outcome in this setup, because it is the only
thing that differed. That the cause is a stale copy in the guest's cache of memory the host writes through an uncached mapping is the
reading that fits, and it was not tested directly (for example by flushing the cache in the guest).
The earlier report that the nocache mapping "saw nothing" was not reproduced; a stale guest image or a leftover guest from an earlier run
is the likely reason, but this was not shown.

Nocache runs, delay frame sent to frame seen, including the bridge hop (200 to 2000 frames, so only a first look): mean 59 to 68 µs, p99 272 to
638 µs, maximum 772 µs, 2.9 ms and 7.8 ms in the three runs. The host placement (placement A, 30-minute runs) had a mean of 23 to 25 µs and a
maximum of 175 µs. These runs are 20 s each and cannot be compared on the maximum; the B campaign has to be run for that.

The audio, touch and frame regions of the demonstration already map the shared memory uncached on the host side for the same reason
(`host/mapped_region.hpp`). The Linux guest maps through `/dev/mem` with `O_SYNC`, which is not cached either.

Results and logs: `~/claude_tmp_files/qnx-hackathon-v1/placement_measure/b_diag/` (not in the repository).

## Placement B campaign (2026-11-21)

Same setup, rate, duration and load programs as placement A; the stand-ins are the bridge on the host and the core in a QNX guest created through the
shmem device (uncached guest mapping, previous section). Feeder, bridge and reader at priority 50, guest core at priority 50, the guest's `qvm`
process at priority 10 unless stated. The first two conditions ran first; the other two after the demonstration's watchdog was restricted to the Linux guest's own process (below). The delay includes the bridge hop. 1800 s at 100 Hz each, with the Linux demonstration guest running.

| Condition | Frames | Lost | Over 1 ms | Mean | p99 | p99.99 | Maximum |
|---|---|---|---|---|---|---|---|
| Demonstration only | 180000 | 0 | 214 | 69 µs | 427 µs | 2.2 ms | 4.25 ms |
| Demonstration plus 4 CPU hogs on the host (priority 10) | 180000 | 0 | 84060 | 1.48 ms | 6.9 ms | 9.0 ms | 23.3 ms (frame 1) |
| Linux guest stopped for 30 s every 240 s (6 times) | 180000 | 0 | 98 | 51 µs | 298 µs | 1.9 ms | 3.23 ms |
| Hogs, `qvm` at priority 50 | 180000 | 0 | 3393 | 59 µs | 1.03 ms | 1.08 ms | 1.15 ms |

Placement A, same conditions (previous campaign): over 1 ms 0, 5 and 0, mean 23 to 25 µs, p99 62 to 70 µs, maximum 151 µs, 49 ms (frame 1 of the hogs run) and 175 µs.

Reading, and its limits:

- No frame was lost, repeated or rejected in the two valid runs, and the guest's counter offset stayed constant (drift 0.0 µs).
- With the demonstration only, the guest placement is slower and more variable than the host placement: mean 69 µs against 25 µs, maximum 4.25 ms
  against 151 µs. The core's own processing was at most 755 µs; most of the delay is before the core reads the byte (the bridge and the
  wake-up of the guest's virtual CPU). Why it takes that long was not measured.
- With four hogs at the priority of the guest's `qvm`, the guest placement degrades badly (mean 1.5 ms, p99 6.9 ms). The same hogs did not
  harm the host placement, where the core runs above them. The `qvm` process at priority 10 competes with the hogs for the processor; the run with
  `qvm` at priority 50 would show whether that is all of it, and has not been run.
- With the guest's `qvm` at priority 50, above the hogs, the guest placement recovers: mean 59 µs (1.5 ms with `qvm` at 10), maximum 1.15 ms
  (23 ms). The delay of the late frames (1.9 % of them) sits in a narrow band just above 1 ms (p99 1.03 ms, maximum 1.15 ms). That is
  consistent with a wake-up waiting for the next 1 ms clock tick, which was not tested. So the priority of `qvm` decides how the guest placement
  behaves under load on the host; at the priority of the load it is not usable, above it the worst case is about 1 ms in this run.
- With the Linux guest stopped six times for 30 s, no frame was lost or rejected in the core guest, and the maximum (3.2 ms) was in line
  with the demonstration-only run (4.25 ms): a stopped neighbour guest did not show up in the core guest's timing here. After each stop the
  demonstration's watchdog restarted the Linux guest.
- The first attempt at this condition failed for a reason that is a finding in itself. The demonstration's watchdog restarted the Linux guest with
  `slay -f -s KILL qvm`, which kills **every** `qvm` process by name, including the guest that holds the core: the core guest stopped receiving
  at the moment the watchdog acted (10:36:22 on the board's clock) and the bridge waited for ring space for the rest of that run, which was
  discarded. A supervisor that restarts a guest must act on that guest by process id, and must not be able to kill the guest of the safety core;
  the same applies to the guardian. `qnx/hypervisor/host/demo.sh` now finds the Linux guest's `qvm` by its configuration file and kills only
  that one (`kill_linux_guest`). The change is not in the host image yet; on the board it was applied for these two runs as a test copy of the
  watchdog. In these runs the log of the demonstration shows the watchdog, at times, finding no Linux `qvm` to kill while the guest was between
  exit and restart, and doing nothing, as intended.
- Before this fix, after the first attempt the Linux guest went into a loop (killed again every 60 s before it showed a frame) for over 30
  minutes. That is the demonstration's behaviour and was not analysed.
- Single runs of 30 minutes, 100 Hz stand-in rate, one board.

Results and logs: `~/claude_tmp_files/qnx-hackathon-v1/placement_measure/campaign_B_2026-11-21/` (not in the repository).

## Method notes

The method of measuring interference between partitions with controlled load on the other partitions follows the idea of SP-IMPact
([arXiv 2501.16245](https://arxiv.org/pdf/2501.16245)), which targets a different hypervisor; the programs here are written for this
project.

## Open

- Placement B (the core as a guest): the campaign ran. Open: the longer runs, the 8 GB board, and why the guest placement is slower than the host one
  with no load (the bridge hop and the guest's wake-up were not separated). The guest-to-host clock offset is about 33 hours (the guest counter has
  its own zero), measured by an exchange through the ring with an uncertainty of 0.2 µs and no drift over a run.
- Placement A has no run with the load at the same priority as the core (hogs and core both at 10).
- Repeat the hogs run with the late frames logged, to identify the five frames over 1 ms.
- The requirement for the detection-to-brake time, from which a pass or fail is judged.
- Whether the gateway's USB device can be passed to a guest.
- Why a priority-50 task in a one-CPU guest loses time against hogs inside the guest.
- A tool to load the Linux guest's CPU for condition 3 (the guest image has no such program yet).
