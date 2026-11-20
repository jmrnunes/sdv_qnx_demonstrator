# S08: the cluster's look, adapted from a reference picture

Status: **first version drawn and viewed on the laptop; not yet seen on the panel** (2026-11-18).

Note (2026-11-19, [S12](S12_conversion_to_cpp.md)): the C files named below were converted to C++ and moved: the infotainment and the attitude application to `qnx/hypervisor/ui/guest/` (`infotainment.cpp`, `attitude.cpp`, `music.cpp`, `lx_ui.cpp`), the cluster scene to `ui/cluster/`, the cluster app and the viewer to `host/`, the drawing code to `ui/common/`. This study describes what was built and measured at the time, with the C names.
Risk register: none directly; follows [S06](S06_crude_cluster_and_linux_infotainment_with_touch.md) (a crude cluster).

## Hypothesis

A cluster scene in the style of a reference picture (two round gauges, a centre column, a row of warning icons) can be drawn in
software for the 7 inch panel (1024 x 600) with smooth edges, and still be cheap enough to run at the panel's refresh rate.

## Test

- The reference is a picture of an instrument cluster that the project author generated and supplied (a car-style cluster: a
  speedometer and a tachometer with a red zone, an information area, a car seen from behind on a road, the gear selector P R N D, a
  fuel and a coolant bar, an odometer and a row of warning icons). It is not stored in the repository. Everything in the scene is
  drawn for this project; the car photo, the licence plate and any marks of the reference were not reproduced.
- `qnx/hypervisor/ui/cluster_ui.h` was rewritten. The static parts (gauge rings and haze, ticks and numbers, the red zone, the
  panel, the road, the bar frames, dim warning icons) are drawn once into a background with anti-aliased primitives added to
  `ui_draw.h` (lines, ring segments, discs, triangles). Each frame copies the background and draws what changes: two needles,
  the numbers, the bar fills, the range and trip text, the gear highlight, the message, the turn arrows and the lit warning icons.
- Adaptation to this vehicle: the left gauge is speed (0 to 240 km/h); the right gauge is **motor rpm** (0 to 8 thousand, red zone from
  6.5), as in the reference. The author decided to keep it as rpm: a gearbox and motor may be added later. In the random data the rpm
  follows the speed (the gearbox is not modelled); a real source for it does not exist in the plan yet. The fuel bar is the battery
  level with the estimated range (the author confirmed that the INA219 measures the battery voltage, hence the level); the coolant
  bar of the reference shows the **processor temperature of the computer** (suggested by the author instead of a motor temperature, for which
  the plan has no sensor): `host/demo.sh` writes `vcgencmd measure_temp` to `/tmp/soc_temp` every 5 s, the cluster app reads it about every
  2 s, and the bar runs from 30 degrees (empty) to 85 (full, where the firmware throttles), blue, amber from 70, red from 80. The warning row has ABS, obstacle, system fault, BRAKE,
  battery and link icons. A green **low beam** icon (a lamp with sloping beams) and a deep blue **high beam** icon (the same lamp with straight beams; the
  first, darker blue was too dark to see) were added at the author's request (he spotted the low beam indicator in the reference and
  identified it; I had seen it without recognising it, and the high beam was his addition). Placement, specified by the author: side by side,
  centred on the point where the horizontal line through the middle of the gear selector meets the vertical line through the middle of the
  left turn arrow, so the low beam at (296, 446) and the high beam at (344, 446), the pair centred on x = 320 (my first reading was a mirror image
  on the right; he corrected it). The vehicle has both signals: the front LED channel 3 is the low beam (dimmed, the front presence light) and
  channel 4 is the high beam. In the random data one of off, low and high is chosen at a time.
- Information area: the grey rectangle in the reference is only a marker, made by the author, for where text will go; it is plain black here, with
  no panel or border, and the status message is written in it.
- Needles (pointed out by the author, checked against the reference at 2x zoom): in the reference a needle is a short, thin segment with a
  faint glow lying over the band of numbers and ticks (about 0.5 to 0.9 of the dial radius); it does not start at the centre and does not
  touch the digital readout. The first draft here had needles from the centre; the scene now draws them from 0.55 to 0.9 of the radius, a thin core
  with a soft glow.
- The scene was rendered on the laptop (`ui/selftest`) to an image and compared with the reference by eye, in two rounds.

## Result

**Seeing the real panel, and a colour error of mine (2026-11-18).** The SDP's `screenshot` tool, added to the host image, captures what Screen
composes for a panel. Its first captures looked red-blue swapped (a lit green arrow drawn (120, 235, 40) came out (40, 235, 120)). I wrongly
concluded that the tool had the channels backwards and made my converter swap them back, because the author had earlier said the colours on the panel
looked right. That was wrong, and the tool was telling the truth: the author then reported a **blue speed needle** (drawn red) and warning icons that
were not yellow (drawn amber), which is what red-blue swapped output looks like. Cause: the pixel macro `RGB()` in `ui/ui_draw.h` put red in the low
byte, while a Screen window of format RGBA8888 shows 0xAARRGGBB words (bytes B, G, R, A) correctly (the viewer's "unavailable" picture, written as
0xff400000, had always been shown correctly, as dark red). Everything drawn with the macro, including the infotainment frames from the Linux guest,
was therefore displayed with red and blue swapped. My own S03 spike tool has a `-s` option to swap red and blue "if the colour bars come out wrong":
the same issue, met before. Fix: the macro and `fb_blend` now use 0xAARRGGBB, the laptop self test writes its images accordingly, and
`tools/bmp_to_png.py` takes the capture as it is. Check: a capture of the 7 inch panel with no swapping shows a red speed needle, blue haze, a
red zone and yellow-amber icons as drawn; the earlier laptop renders looked right only because the self test used the same wrong order as the macro.
Lesson: a capture tool and a person looking at the panel are evidence; my reading of an earlier remark ("colours are right") was not. The Linux
guest's `lx_ui` has to be rebuilt into its initramfs before the 10.1 inch panel shows the infotainment colours right.
The speed needle is a **light blue (110, 185, 255)** because the author asked for it (the reference's is red; I first answered his request with
red, as drawn, and he repeated it: it is blue by his choice). Other changes the same day, from the author looking at the panel: the captions (BATTERY, CPU TEMP, RANGE, TRIP) were too dark to read on the
panel and are lighter and larger; the warning icons use a yellow-amber (255, 196, 0).

The capture also confirmed the scene as drawn: needles, black information area, CPU temperature bar and the two beam icons. The readout digits were too
big and are now half size (scale 5 instead of 10 in the old font). File transfer: `scp` of the 2.4 MB capture stalled on this Pi; `ssh ... cat`
took half a second.

**Full image deployed (2026-11-18).** Built from a clean copy of `qnx/`, checksums equal on the Pi, the Pi restarted: the supervisor started the cluster, the viewer
and the Linux guest by itself. Captures of the real panels with the screenshot tool built into the image: the 7 inch cluster (smooth fonts, light-blue
speed needle, readable captions, "CPU TEMP 64\260C" from the live reading) and the 10.1 inch infotainment drawn by the Linux guest (smooth font, mixed-case
labels, correct colours, 30 frames per second, draw time 4.5 to 5 ms, copy 24 ms). The cluster's one-time background takes 141 ms; its per-frame render
about 3.3 ms. The `/tmp/dev` override of `tools/push_cluster.sh` was checked with a wrapper that left a marker file (the scripts themselves, which ask for
passwords, were not run end to end).

## Decision

Open until seen on the panel and measured. 

## Superseded by

Nothing yet.

## Later test

- Render time and frame rate on the Pi 4 with the real scene running; the look on the 7 inch panel.
- Real icons instead of the hand-drawn shapes (an SVG rasteriser such as `nanosvg`, or an open icon set with a permissive licence).
- Real signals: speed, battery level from the INA219, warnings from the vehicle interface. Only the temperature bar is real so far (the
  processor temperature, read with `vcgencmd`, checked on the laptop render only: not yet on the Pi). A possible addition, not done: light the
  system-fault icon from the firmware's throttle and under-voltage flags (`vcgencmd get_throttled`).
