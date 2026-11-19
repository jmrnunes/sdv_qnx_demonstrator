# S07: the scene starts by itself, the cluster is protected from the guests, and guest faults are recovered

Status: **works in first tests** (2026-11-18). The soak is running (results below when done); the read-only data path (R3) is not done.
Risk register: R1 (recovery after a hang), R2/R3 (shared memory), and the freedom-from-interference argument for the
cluster. Follows [S06](S06_crude_cluster_and_linux_infotainment_with_touch.md).

## Hypothesis

A small supervisor on the QNX host can bring up the whole scene at boot with no manual step (cluster, viewer, Linux guest),
keep the cluster at 60 frames per second whatever the guests do, and recover from a killed or hung guest by itself.

## Test

- `qnx/hypervisor/host/demo.sh` is in the host image and is started at boot after Screen and the touch service. It starts the
  cluster, the viewer (with touch) and the Linux guest, starts each again a second after it exits, and logs in `/tmp`
  (`demo.log` and one log per component). `/boot/no-demo` on the card switches it off; `/boot/demo.local` can set the
  priorities and the watchdog times without a rebuild.
- The Linux guest's device tree is made on the Pi at each start: `qvm ... dryrun` dumps the tree, `fdt_gicv2` (a C program,
  `linux-guest/fdt_gicv2.c`, the same rewrite as `fdt.py` and checked against it on the laptop: same tree) changes the
  interrupt controller to a GICv2 (S05), and the guest starts with it. No laptop step.
- A watchdog in the supervisor reads the frame counter of the guest's frame region (`tests/shm_latest`); if it does not advance for
  8 s (or no frame appears within 60 s of a start) it kills `qvm`, and the supervisor starts it again.
- Everything was built from a clean copy of `qnx/` and put on the Pi's card (checksums compared), then the Pi was restarted.

## Result

**Boot to scene.** After a restart the supervisor started the cluster, the viewer and the Linux guest at 15 s, and the Linux
guest's UI was running about 20 s later, with nothing typed. Jorge's visual check of the panels for this run: see below.

**Interference.** The first measurement with the Linux guest running its UI (about 28 frames per second into shared memory)
and the viewer copying its frames: the cluster ran at 40 to 42 frames per second (render 7 ms, against 3 ms alone). Freezing
parts of the scene with SIGSTOP showed where it came from:

| Frozen | Cluster frames per second | Cluster render time |
|---|---|---|
| nothing | 40 to 42 | 7.0 ms |
| Linux guest | 60 | 3.0 ms |
| the viewer (guest running) | 60 | 5.9 ms |
| guest and viewer | 60 | 3.0 ms |

*Scheduling priority and CPU.* A cluster priority of 25 (everything else at the QNX default 10, set with `on -p`) gave 60 frames
per second in one run (59.5 to 60) with the Linux guest and the viewer running, and 58.5 to 60 with a second guest added. But
the same configuration started at boot ran at 41 to 42 for as long as it was left alone, while a cluster restarted by the
supervisor afterwards ran at 60 (three restarts, three times 60). Pinning the cluster to one CPU at a time (`on -C`): CPU 0 gave 60,
CPUs 1, 2 and 3 gave about 41, unpinned 53 to 54. Pinning the guest and the viewer as well gave 54 to 57. A run left for 3.6 hours (cluster
on CPU 0, priority 25, nothing else pinned; the board was untouched meanwhile) showed the cluster's rate wandering between
32 and 60 frames per second over minutes. A first Screen window opened and closed before the cluster did not change the
slow state, so it was not a first-window effect. So priority and CPU choice did not make the cluster's rate predictable.

*Screen's composition.* In the slow states the cluster's own drawing took 7 ms but the "post" step (handing the frame to Screen)
took 16 to 24 ms, against 9 to 10 ms at best: the cluster was waiting on Screen. The config used `force-composition = true`
(the GPU composes every window). With `force-composition = false` (windows go to hardware planes where possible), measured
on the running scene after restarting Screen, and again after a clean build with that setting:

| | with GPU composition | with hardware planes |
|---|---|---|
| Cluster render | 7.0 ms | 2.5 to 2.8 ms |
| Cluster frames per second | 32 to 60, wandering | 57 to 60, steady (59.82 Hz is the 7 inch panel's refresh) |
| Linux UI draw and copy | 5.8 and 37 ms | 2.7 and 25 ms |
| Linux UI and viewer frames per second | 23 | 30 (the target) |

My reading, supported by this and by the freeze table, not proven by a direct measurement of Screen's internals: the cluster's
window and the viewer's window shared Screen's GPU composition path and slowed each other. The reason a restarted cluster was
faster than the boot-time one was not found; it is moot with hardware planes. The image now has hardware planes, the cluster at
priority 25 on CPU 0 (the tested configuration), and the guest and viewer unpinned. In the first three minutes of a boot of that image:
cluster 58.5 to 60, Linux UI 30, viewer 30, no restarts.

**Soak, first run (image with hardware planes, 2026-11-18, about 70 minutes so far).** One status line per minute (`/tmp/soak.log`,
scratch logger) plus the cluster's own log every 2 s:

| What | Observed |
|---|---|
| Restarts of any component | none (the supervisor logged its 3 starts only) |
| Free memory | 1090 to 1097 MB of 2048 MB, flat |
| Linux UI | 30.0 frames per second in every sample |
| Touch (Jorge touched for about a minute after 40 minutes) | Linux parsed 964 events, the host forwarded 964, 0 sequence gaps, 0 dropped |
| Cluster | 60 frames per second most of the time, **with dips to 30 frames per second lasting 20 to 45 s, starting at 7.8, 16.7, 25.6, 34.5, 43.5 minutes and again at about 52 and 61**: a period of about 8.9 minutes; each dip recovers through 40 to 50 frames per second |

The dips halve the cluster's rate and the viewer's posting at the same time (both spend about 30 ms in the post step), so the display
path stalls for both windows. Checked, and **not** the cause: thermal throttling or under-voltage (`vcgencmd`, run on the Pi, shows
63 to 66 degrees, the ARM clock at 1500 MHz and `throttled=0x0` before and during a dip; the sticky flag shows none since boot);
CPU saturation (during a dip every CPU is 60 to 75 percent idle by `hogs`; `cluster_app` falls to 3 percent only because it runs at half
rate, and `shm_show` falls below 3 percent); a logged event (the system log has nothing at those times); a component restart.
The cause is **not known**. The test that separates "display path alone" from "interaction with the guest" (the cluster running alone for
more than two periods) is described in the next paragraph when done.

**The dips: what was tried (2026-11-18).** The dips need the viewer and/or the Linux guest: the cluster alone for 17.3 minutes (two predicted
dip times) never fell below 60.0 frames per second (render 1.2 to 2.0 ms, post 14.7 to 15.5 ms). Not the cause, checked: temperature or clock
(`vcgencmd`: 63 to 66 degrees, 1500 MHz, `throttled=0x0` during a dip); CPU saturation (60 to 75 percent idle during a dip); a logged event.
Tried and **not supported**: a beat between the guest's fixed 30 frames per second and the panel's refresh. With the Linux UI at 24
frames per second (a `lxfps=24` setting on the kernel command line) the dips did not go away: 52 s at 9.6 minutes after the cluster started
(lowest 35.7), 28 s at 11.8 (lowest 48.1), besides the disturbances while the guest booted and restarted. The dips come about 7 to 8 minutes after
the guest starts, then about every 8.9 minutes at 30 frames per second. The cause is unknown. Candidates not yet tested: the Linux guest
with its UI stopped (idle guest), the QNX picture guest instead of Linux, the viewer's window on the other display, and a periodic effect in the
guest or in `qvm`.

**The dips: two more tests (2026-11-18).** Both used the full image with the final cluster and the Linux guest at 30 frames per second; the card was
restored afterwards.
- *Idle guest:* the guest booted and ran, but its `init` did not start the UI (so no frames were written, the viewer showed its "unavailable" picture) and the
  watchdog was off. The cluster held 60.0 frames per second in all 842 intervals of 2 s (28.9 minutes, about three of the earlier dip times).
- *Viewer off:* the guest drew at 30 frames per second as usual, but the viewer was replaced by a sleep, so nobody read or posted the frames. The cluster held
  60.0 in all 852 intervals (28.4 minutes).
- So the dips need the guest drawing and the viewer showing its frames at the same time; neither alone is enough. The mechanism is not known. Not yet
  tried: the viewer's window on the other display, or the cluster on the other one. After S09's UI and a faster copy the cluster dipped once (about 30 s) two
  minutes after the guest started, so the timing is not a fixed nine minutes.

**Faults** (times from the Pi's logs; the supervisor and watchdog as above):

| Fault | Unavailable picture shown | Frames from the new guest | Total |
|---|---|---|---|
| guest killed (process dies) | 1.3 s after the kill (0.5 s is the viewer's timeout) | 7 s after the kill | about 7 s |
| guest hung (SIGSTOP; process alive, frames stop) | 1.3 s after the hang | 16 s after the hang | about 16 s (8 s watchdog, polling every 2 s, about 6 s for the guest to boot) |

In both cases the viewer reopened the frame region and then the touch ring by name (the touch ring part was added for this
test). Over the whole run (boot, kill, hang, two restarts, 93 intervals of 2 s) the cluster's lowest rate was 59.5 frames per
second and its highest render time 7.5 ms.

### Problems found and what solved them

| # | Problem | Cause | Solution | How we know |
|---|---|---|---|---|
| 1 | The Pi did not answer SSH although it answered ping | DHCP gave the Pi a new address (192.168.1.3); the old one belonged to another device | Read the address on the UART (`ifconfig genet0`); the helper scripts read it from one file | `ifconfig` on the UART; SSH worked at the new address |
| 2 | The UART output was garbled when read | A capture process (`cat /dev/ttyUSB0`) from an earlier session was still attached and took half of the bytes | Stopped it by process number | Output was clean afterwards |
| 3 | The cluster dropped to 32 to 42 frames per second with the guests running, in a wandering, unpredictable way | The cluster's and the viewer's windows slowed each other in Screen's GPU composition (hypothesis, see above); priority and CPU pinning did not fix it | `force-composition = false` in the Screen configuration (patched in `make_host_ifs.sh`); the cluster also at priority 25 on CPU 0 | Freeze table, pinning runs, 3.6 h record, and the before-and-after table above |
| 4 | A hung guest was never restarted | The supervisor reacts to a process exit only | Watchdog on the frame counter | Hang test above |
| 5 | The viewer did not reconnect the touch after a guest restart | It reopened the frame region only | Reopen the touch ring when the frame region is reopened | Log lines after the kill and the hang |
| 6 | `make_host_ifs.sh` used a variable that was never set | Found by the clean-copy build | Defined | Clean build |

## Decision

Keep the supervisor, hardware-plane output, the cluster priority and the watchdog. Limit to remember: a cluster at priority 25 that
never blocked would starve lower-priority services; this one blocks at each frame's post. Time limits of the watchdog (8 s) and the restart
(about 7 s) are first values, not requirements.

## Superseded by

Nothing yet.

## Later test

- The read-only shared data path (R3), a soak of hours, a guest that panics (not only killed or frozen), and the same tests with the
  real cluster and infotainment.
- Memory bandwidth contention as a separate cause; the restart of the cluster and the viewer themselves (killed).
