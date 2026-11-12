# S04: who owns the screens when a guest runs the infotainment

Status: **hypothesis; steps 1 to 4 pass in short runs** (2026-11-12). Only what the Result section
says was observed on the Pi.
Risk register: R4 (two screens under QNX), R2/R3 (shared memory between host and guest).

## Hypothesis

The Pi 4 has one GPU and one display pipeline, and the SDP has no virtual GPU, so only one
operating system can own the screens. The best arrangement is:

- The **QNX host owns the GPU and both screens**. The instrument cluster is a QNX process on the
  host, drawing on the 7 inch panel (Screen display 2) with the real GPU.
- The **Linux guest owns the infotainment content, not the pixels**. It renders its UI in software
  into a framebuffer in memory shared with the host; a host process shows that framebuffer on
  the 10.1 inch panel (Screen display 1) and sends touch events back to the guest.

Why this arrangement: it needs only what the SDP offers; the safety-relevant cluster does not
depend on the guest, so a guest crash cannot blank it (a freedom-from-interference argument that
can be demonstrated); and it uses the shared memory that R2/R3 need anyway.

Not yet known: whether passing the display hardware through to a guest works on the Pi 4 at all.
That alternative (the guest owns a screen) is not planned; it is tried only if this one fails
and time allows.

## Test

Planned, in this order (each step is only started when the one before gives a result):

1. Host image with the Pi 4 graphics stack: show a test pattern on the screens (R4 baseline). **Done.**
2. Shared memory between a guest and the host through the hypervisor; the host maps it and reads
   what the guest writes. **Done.**
3. A guest process fills a framebuffer-sized region; the host shows it in a window. Measure frames
   per second, CPU load on host and guest, and memory use, at the real size of the infotainment
   screen (1280 x 800) and at a smaller size. **Done for the 10.1 inch panel: the frames are shown at 30 to 60 frames per second (see Result).**
4. Kill the guest while the cluster is shown; check the cluster is unaffected and the host can
   show "infotainment unavailable". **Done (see Result).**

## Result

Hardware and software as in [S01](S01_hypervisor_boot_and_first_guest.md). Scripts in
[`qnx/hypervisor/`](../../qnx/hypervisor/README.md): graphics in `make_host_ifs.sh`, guest image in
`make_guest_ifs.sh`, test programs in `tests/`.

**Step 1, graphics under the hypervisor host: passed, 2026-11-12.** The host image carries the display
driver, Screen and `gles2-gears`. `gles2-gears` ran on display 1 (10.1 inch) and on display 2 (7 inch)
at the same time, about 60 frames per second each as reported by the program; Jorge saw the gears on both
panels. The configuration is the SDP's two-HDMI one with the two video modes set (1280 x 800 and
1024 x 600); it is the same driver and configuration that ran both panels on the plain QNX image in
[S03](S03_display_ultrawide_vs_two_screens.md). Run as `qnxuser`, `gles2-gears` crashes: the graphics device
files belong to group 36 and `qnxuser` is not in it (not fixed; run as root for now).

Problems met and solved, in order:

| # | Problem | Cause | Solution |
|---|---|---|---|
| 1 | Screen: "Can't open 'dri' library!" | `libgbm` loads a file named `dri_gbm.so`, which was not in the host image | add `dri_gbm.so` to the image (found by reading the strings of `libgbm.so.1`) |
| 2 | Screen: `screen-gles2blt.so` cannot be found | the configuration's `blit-config = gles2blt` loads it by name | add it (and the two sibling Screen libraries) to the image |

**Step 2, shared memory between a guest and the host: passed, 2026-11-12.** The guest's configuration has
`vdev shmem` with `loc 0x1c050000` and `intr gic:38` (MMIO, no PCI in this guest). A guest program writes the
region name and size to the factory page; the vdev creates the region, and the host sees it as
`/dev/shmem/QVMSHM-<name>` (opened with `shm_open("/QVMSHM-<name>")`). The control page prefixes the region in
both views.

**Step 3, frames from the guest to the host, measured; showing them in a window not done yet.** The guest
writes 1280 x 800 x 4 byte frames into two slots at 60 frames per second for 25 s; a host program copies each
new frame into a local buffer (as a display process would) and checks it:

| Run | Result |
|---|---|
| One buffer, guest writing as fast as it can (about 190 frames per second) | the host read 116 frames per second and 2895 of 2901 were torn: expected, the writer and the reader overlap. This is a flaw of the test layout, not of the sharing |
| Two slots, guest paced at 60 frames per second | 1497 frames read in 25 s (59.9 per second), **0 torn, 0 missed**, mean copy 3.49 ms, longest 6.03 ms |

A "torn" frame is one where the pixels do not all belong to the same frame number, or where the writer came back
to the slot during the copy.

Repeated with files built from a clean copy of `qnx/` (empty folder, only the SDP environment, `build.sh`, 26 s),
put on the card in the layout the SD card script uses (checksums equal on both sides): 1498 frames read in
25 s, 0 torn, 0 missed, mean copy 1.53 ms, longest 3.57 ms. The copy time differed between the two runs
(3.49 ms and 1.53 ms); the reason was not looked into. The SD card script itself has not been run.

**Step 3, the frames shown on the 10.1 inch panel (2026-11-12).** The host viewer `tests/shm_show` copies each new
frame from the shared region into a Screen window buffer on display 1 and posts it; the guest draws colour bars and
a moving white box at 60 frames per second. `gles2-gears` ran on the 7 inch panel (display 2) at the same time in
the runs marked "gears". Jorge looked at both panels during runs 1 and 2: the picture on the 10.1 inch panel looked
smooth and the gears kept turning on the 7 inch panel. Runs 3 and 4 were read from the log only; the colours of the
bars were not checked against the intended order.

| Run | Frames shown per second | Copy into the window buffer | `screen_post_window` | Skipped |
|---|---|---|---|---|
| 1, gears, 150 s | 47.5 average (37 early, 60 at the end) | 8.8 ms mean, 17.5 ms longest | not timed | 1812 |
| 2, gears, started right after a restart | 30.0 steady | 5.8 ms | not timed | 842 after 30 s |
| 3, gears, 16 s | 59.7 | 7.3 ms | 9.4 ms (longest 91.9) | 5 |
| 4, no gears, 16 s | 59.8 | 5.0 ms | 11.7 ms (longest 31.4) | 3 |

Reading (an inference from these numbers, not tested): the viewer loop is paced by the panel's refresh,
because copy plus post is about one frame period (16.7 ms) in runs 3 and 4. When the copy takes longer (as in runs
1 and 2) a refresh is missed and the rate drops to 30. The copy is slower with the gears running (7.3 ms
against 5.0 ms), which fits competition for memory bandwidth; that was not isolated. Why run 2 stayed at 30 fps and
the others did not was not found. The copy into the window buffer (5 to 12 ms for 4 MB) is slower than into ordinary
memory (1.5 ms, shm_host), so it is the part to improve if more headroom is needed.

**Step 4, the guest killed while the cluster runs (2026-11-12, two runs).** The cluster stand-in is `gles2-gears` on the
7 inch panel (a host process, not a real cluster). The viewer shows the guest's frames on the 10.1 inch panel. The
guest process (`qvm`) is killed with `slay -f qvm` 40 s into the run and started again 15 s later; the viewer
shows a dark red picture with a white cross when no new frame has arrived for 0.5 s (`tests/shm_show`, `STALE_S`).
Jorge watched both panels in both runs: bars and moving box, then the dark red picture with the cross, then (second
run) the bars and the box again, and the gears never stopped.

| What | Run 1 | Run 2 |
|---|---|---|
| Kill to the unavailable picture | 504 ms after the last frame (the 0.5 s timeout; the kill time itself is known to 1 s) | 502 ms |
| After the guest was started again | **the viewer did not resume** (see the problem below) | reopened the region by name and showed frames again, frame number 6, 0.5 s after the start event (the event time has 1 s resolution) |
| Gears, frame rate per 5 s interval | 72 intervals, lowest 59.8, highest 60.03 | 35 intervals, lowest 59.1, highest 60.01 |

The gears' rate is an average over 5 s: a stutter shorter than that would not show in it. Nothing else (touch,
sound, two guests) was running.

Problem found in run 1: after the restart the viewer stayed on the unavailable picture although the new guest was
writing frames (a separate reader of the same name, `shm_host`, read 60 frames per second from it). Fix: when no frame
arrives, the viewer opens the region by name again every 0.5 s and accepts it if its frame number differs from the last
one it saw. With that, run 2 resumed. My explanation is that the host's region object is replaced when the guest
process is started again, so the viewer was still holding the old one; I did not check this directly (for example by
comparing the objects before and after). The fix works in either case.

What this does not show: the return path for touch events was not tried; the interrupt
(`intr`) was never used, the reader polls; the sizes are those of the 10.1 inch panel only.

## Decision

Kept as the working hypothesis, now with short-run evidence for each part: the host drives both panels, a guest's
frames reach a panel at 30 to 60 frames per second, and killing the guest does not disturb the host's own display
process; the host can replace the guest's picture with an "unavailable" one in about half a second (the timeout
chosen) and recovers when a guest returns. Not shown: a real cluster and a real infotainment guest (Linux), load
from both at once, touch back to the guest, long runs, and how the copy into the window buffer behaves with the
whole demonstrator running.

## Superseded by

Nothing yet.

## Later test

- A Linux guest in place of the QNX one (risk R2): its software renderer, the frame size and rate it can reach.
- Faster copy into the window buffer, if the demonstrator needs more headroom.
- Touch events from the host to the guest.
- Pass-through of display hardware to a guest, if time allows.
