# S06: a crude cluster on the host, a crude infotainment in the Linux guest, and touch

Status: **works in a first test** (2026-11-13). Looks are deliberately crude; the point was to see the paths work.

Note (2026-11-19, [S12](S12_conversion_to_cpp.md)): the C files named below were converted to C++ and moved: the infotainment and the attitude application to `qnx/hypervisor/ui/guest/` (`infotainment.cpp`, `attitude.cpp`, `music.cpp`, `lx_ui.cpp`), the cluster scene to `ui/cluster/`, the cluster app and the viewer to `host/`, the drawing code to `ui/common/`. This study describes what was built and measured at the time, with the C names.
Risk register: R2 (Linux guest and shared memory), R4 (the two screens), and the plan's split of cluster and infotainment.
Follows [S04](S04_display_ownership_under_the_hypervisor.md) (who owns the screens) and
[S05](S05_linux_guest_on_the_pi4_hypervisor.md) (the Linux guest).

## Hypothesis

The cluster can run as an ordinary program on the QNX host and draw on the 7 inch panel, while a program in the Linux
guest draws an infotainment screen into shared memory that the host shows on the 10.1 inch panel, and the host can pass
the panel's touch events back to the guest, which parses them correctly.

## Test

- `qnx/hypervisor/ui/`: a tiny software renderer (`ui_draw.h`: rectangles, lines, arcs, a hand-drawn 5x7 font), the two
  scenes (`cluster_ui.h`, `infotainment_ui.h`), `cluster_app.c` (QNX host, Screen window on a display, random data: a speed
  that eases towards random targets, a draining battery, random gear and warning lights, blinking turn signals),
  `lx_ui.c` (Linux guest, static aarch64 program) and `selftest.c` (draws the scenes to image files on the laptop, so
  they can be looked at without the Pi). The scenes were looked at on the laptop before going to the Pi.
- Frames go guest to host through a shared region as in S04. Touch goes the other way through a second shared region that
  the guest creates (`tests/shm_touch.h`: a ring of 256 events, host writes `head`, guest writes `tail`).
- Host side: the host image now starts the USB HID server (`io-hid -dusb`) and `mtouch` after Screen, with a touch
  configuration written by `make_host_ifs.sh` for the 10.1 inch panel's controller (USB 222a:0001, range 0 to 16384,
  from S03). The viewer `tests/shm_show` forwards the touch events of its window into the ring. `tests/touch_probe`
  prints every Screen event that reaches a window (a diagnostic).
- The Linux guest's `init` runs the S05 experiment, then a 3 s probe of the C library's `memcpy` into the shared region, then
  starts `lx_ui`. Needs an aarch64 Linux cross compiler on the build machine (Ubuntu package `gcc-aarch64-linux-gnu` with
  `libc6-dev-arm64-cross`); `ui/build_ui.sh` skips `lx_ui` with a note if it is missing.
- Everything was built from a clean copy of `qnx/` and run on the Pi 4, with the cluster on the 7 inch panel, the viewer on
  the 10.1 inch panel and the Linux guest running together.

## Result

Observed by Jorge on the panels: the cluster ("colors are right, it is good enough for this first test"), the Linux
infotainment on the 10.1 inch panel ("it displays"), and **touch working** after the fixes below.

| What | Measured |
|---|---|
| Cluster alone on the 7 inch panel | 60 fps, render 2.9 ms, copy and post 13.8 ms per frame |
| Cluster with the Linux guest, viewer and touch running | 43 to 60 fps, render up to 7 ms (CPU contention; not looked into further) |
| Linux guest drawing the infotainment | draw 5 to 7 ms per frame (1280 x 800, software, one CPU) |
| Copy of a 4 MB frame into the shared region through the `/dev/mem` mapping | **`memcpy` (C library): no fault, 19 ms (29 fps cap)**; my own loop of 64-bit stores: 31 to 35 ms |
| Frame rate reaching the panel | 24 to 27 fps with the 64-bit loop, 30 fps target not met; the copy is the bottleneck |
| Touch path | panel, HID server, `mtouch`, Screen window events, ring, Linux: works; Jorge touched buttons and the slider and the Linux UI reacted |

### Problems found and what solved them

| # | Problem | Cause | Solution | How we know |
|---|---|---|---|---|
| 1 | The viewer never forwarded a touch event | In the viewer, `screen_get_event` was called with a timeout of 0 and the loop stopped at the first event that was not a touch event | A 1 ms timeout (which also serves as the loop's idle wait) and skipping unrelated events | `tests/touch_probe` on the same window showed touch events (types 100 to 102, positions inside 1280 x 800) arriving, so the stack below the viewer worked; after the change the viewer forwarded events. Two other changes were made in the same step (below), so this was not isolated from them |
| 2 | The host saw zeros where the guest had written the ring header | Not established. My hypothesis (the host's cached mapping, see 3) fits; the guest also now rewrites the header each frame, so the two were not separated | | The header was read as zeros with `hd` before; after the changes the viewer opened the ring |
| 3 | The guest counted 50 sequence gaps in the touch events (events whose number did not follow the previous one), with the host's ring mapped cached | Hypothesis, not isolated: the host's cached mapping of a ring that the guest reads and writes through a device mapping, so a guest read can see the new `head` before the new event data (or old data) | The host maps the touch ring uncached (`PROT_NOCACHE`) | After the change the gap counter rose by one (the sequence restart when the viewer reconnected) over 1152 further events. A held finger cannot reorder events, so the gaps are not a counting effect. One before and one after run; the only intended difference was the mapping, but the viewer was also restarted |

Note on counters: the readout "events parsed" counts every event, and a resting finger sends moves at about 100 per second, so the number climbs while a button is held; that is expected and is not a button action. A first comparison of the guest's count (572) with the host's forwarded count (415) is **not** evidence of a fault: the two logs print every 2 s and were read while touching continued, so they were sampled at different moments. The later comparison (1152 and 1152) was read when touching had stopped.

| 4 | Linux reading a 16-byte event from device memory could compile to a wide load | R2's alignment risk | Fields are read one 32-bit value at a time; the name written to the factory page with 32-bit stores | Not triggered; written as a precaution |

Other observations: the HID server lists two touch controllers, the 10.1 inch panel's (ILITEK) and a second one
(vendor 0x1a86, "USB2IIC_CTP_CONTROL"), which is probably the 7 inch panel's; not investigated. A `dd` to `/dev/mem`
fails (S05) but a mapping works.

What was not checked: touch accuracy at the corners, two fingers, latency from touch to the Linux UI changing,
touch on the 7 inch panel, longer runs, the colours of the infotainment scene (only the cluster's were confirmed), and
a Linux guest that restarts while the viewer runs (the viewer reopens the frame region, not the touch ring).

## Decision

Keep the split: the cluster on the host, the infotainment in the Linux guest with frames through shared memory and touch back
through a ring. The copy into the shared region (19 ms per 4 MB frame with `memcpy`) limits the guest to roughly 25 to 30
frames per second at full screen; if more is needed, update only the parts of the screen that change.
Working rule, from one before-and-after run: a shared region that a guest accesses through a device mapping is mapped uncached on the host.

## Superseded by

Nothing yet.

## Later test

- Corner accuracy and multi-touch; touch latency.
- Dirty-rectangle updates to cut the copy; the cluster's frame rate with everything running.
- The real cluster and infotainment content, and the real vehicle data in place of random numbers.
- A guest that restarts: reopening the touch ring in the viewer.
