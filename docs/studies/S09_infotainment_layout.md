# S09: the infotainment layout: a constant column, an application bar and a music application

Status: **first version drawn, checked on the laptop with scripted touches, and seen and used on the 10.1 inch panel: the author touched it and reported that touch works and the knob feels good** (2026-11-19). Accuracy, latency and a long run have not been measured.

Note (2026-11-19, [S12](S12_conversion_to_cpp.md)): the C files named below were converted to C++ and moved: the infotainment and the attitude application to `qnx/hypervisor/ui/guest/` (`infotainment.cpp`, `attitude.cpp`, `music.cpp`, `lx_ui.cpp`), the cluster scene to `ui/cluster/`, the cluster app and the viewer to `host/`, the drawing code to `ui/common/`. This study describes what was built and measured at the time, with the C names.
Risk register: none directly; follows [S06](S06_crude_cluster_and_linux_infotainment_with_touch.md) (a crude infotainment) and implements the first version of
[the infotainment design](../architecture/infotainment_design.md).

## Hypothesis

The layout agreed with the author (a constant full-height column, an application bar, a main area with a music application) can be drawn
and operated by touch from the Linux guest at the same frame rate as the crude screen, with the cluster unaffected.

## Test

- `qnx/hypervisor/ui/infotainment_ui.h` was rewritten. `info_bg()` draws the static parts once (column background and pictograms, the bar
  with labelled placeholders for the application icons); `info_dyn()` draws the changing parts on a copy of it every frame; `info_touch()`
  takes one touch event and updates the state (the logic has no drawing in it, so it can be run without a screen); `info_tick()` advances
  the animations. `lx_ui.c` uses them in place of the old buttons and slider. `selftest.c` draws six scenes into picture files (home,
  music playing, music scrolled, the open-applications list, a placeholder application, and a scripted run of touches).
- The column: a drawn volume knob with a level ring (green, then yellow, then red towards the maximum), turned by dragging around it; home,
  back, open applications (white outlines); the hazard button (red) at the bottom, which shows its state and flashes when on but sends nothing (since 2026-12-11 it asks the safety core: infotainment_design.md section 3).
  Nothing in the main area or the bar can draw over the column (it is drawn last, and applications are only given the area to its right).
- Music: a scrolling list of twelve placeholder tracks (drag to scroll, tap to select and play) and an animation of bars that swell when
  playing and settle when paused, driven by made-up data (no sound path exists yet). The other applications are placeholders.
- Scripted touches (`selftest info out.ppm 5`) gave the expected state at each step: a drag of 250 px scrolled the list by 225 px and
  selected nothing (the first 14 px of movement are ignored, then the list follows the finger); a tap at y 200 selected track 4 and started it;
  dragging the knob from its top to its right moved the volume from 0.50 to 0.83; a press on the hazard button turned it on; the open-applications
  press listed the two applications opened; *back* closed the list and, pressed again, went home.
- Deployed to the Pi as a new initramfs (the guest's UI program is inside it; the cluster and the viewer were not changed). The scene
  restarted cleanly and the 10.1 inch panel was captured with the screenshot tool: it matches the laptop's picture.

## Result

- It works as designed on the laptop and shows correctly on the panel (home screen with its animation).
- **Frame rate, first measurement:** with the loop of 64-bit stores the guest's UI reached about **28 fps** at the 30 it asks for. Drawing a frame took
  about 7.5 ms (it copies the whole static background first, then draws) and copying the 4 MB frame into the shared memory about 28 ms; together
  more than the 33 ms a frame has. The copy goes through the guest's mapping of the shared memory as device memory (S05, S06).
- **`memcpy` instead of the loop** (S06 had measured 19 ms against 31 to 35 ms, but the guest's `init` still used the loop): copy **17.2 ms**, steady, **30.0 fps**,
  cluster 60 fps.
- **Copying only what changed** (`copy_changed` in `lx_ui.c`): the guest keeps a local copy of what each of the two slots holds and writes to the
  slot only the stretch of each row that differs, widened to whole 64-byte units so every access keeps the alignment of the whole-frame copy
  (device memory faults on unaligned accesses). Copy **5 to 7 ms, about 20 % of the frame on the home screen**, 30.0 fps, draw 5.3 to 5.9 ms.
  A test aid (`verify`, an extra argument of `lx_ui`) reads the slot back every 50th frame and compares it with the frame just drawn: **152 frames, 0 mismatches**
  (home screen only; the music screen and touching were not run under it). The first two frames are copied in full, because what the region holds at the start is not assumed.
  This is now the default (`init` starts the UI with `memcpy`; `full` as an extra argument gives the whole-frame copy for comparison).
- **The cluster's dips are still there.** With the faster UI the cluster went to about 30 fps once, for about 30 s, about two minutes after the guest
  started (earlier episodes began about nine minutes after the start), and then returned to 60. The copy change is therefore not what causes them. They need the guest
  drawing and the viewer showing its frames, as shown by the two follow-up tests in S07 (idle guest: none in 29 min; viewer off: none in 28 min).
- Touching the screen by hand on the panel: the author reported that touch works and that the knob feels good (2026-11-19; a judgement, not a measurement).
- Not yet tried: measured touch accuracy and latency, a long run, and a capture of every scene on the panel.

## Open

- The cluster's dips: the cause is narrowed to the guest drawing and the viewer showing together; the mechanism is not known (see the result above).
- Audio (the knob controls nothing), the hazard button's path, the application list, the home screen's content and the real icons are open (see the design note).
