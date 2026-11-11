# S03: one ultrawide screen, or two screens

Status: ultrawide idea dropped, 2026-11-09. Two screens chosen.
Risk register: R4 (screen under QNX).

## Hypothesis

One extra-wide touchscreen (2560 x 720, or 2608 x 720) behind the cockpit, split in software into
an instrument cluster and an infotainment area, would give a single cockpit surface with one
display path to look after.

## Test

The wide panel itself was not received, so only the part that does not need it was run:
whether the Pi 4 under QNX SDP 8.0 (Quick Start image, build 2026-06-06) drives a wide, non-16:9
mode, and what Screen does with a mode the display does not list. A 2560 x 1080 HDMI monitor
stood in for the panel. The mode is set with `video-mode` in the Screen configuration file.
Pass criterion, written before the run: the picture fills the display with all four edges visible,
and the mode read back from Screen equals the one requested. The full log is in the spike's notes
(kept outside the repository).

## Result

- The image's default mode is 1920 x 1080; the monitor reported that it was not its proper mode.
- Setting `video-mode = 2560 x 1080 @ 60` worked: Screen reported 2560 x 1080 @ 60 as the
  current mode.
- Screen uses a `video-mode` only when the display lists it; otherwise it falls back, without
  an error, to the display's preferred mode (seen in three runs).
- A mode the display does not list can still be forced: adding a forced mode to the display
  driver's start line (`drm-rpi5 ... -f HDMI-A-1:2560x720M@60`) as well as to the Screen
  configuration made the driver list a user-defined 2560 x 720 mode and Screen ran it. The
  monitor showed it stretched, as it is not natively 2560 x 720.
- Not tested: the real panel's timing and its own list of modes, its touch controller, and two
  windows on one display.

## Decision

Dropped. A cost and benefit assessment by the project owner (2026-11-09) found one ultrawide panel
not worth it, compared with two ordinary screens. The figures and the points weighed are not
recorded here yet.

## Superseded by

Two screens behind one printed surround: a 7 inch 1024 x 600 panel (already owned) as the
cluster and a 10.1 inch 1280 x 800 touchscreen as the infotainment. See the display bullet and the
decision log in the [README](../../README.md).

## Later test

- The forced 2560 x 720 mode is still switched on at every boot on the Pi used for the test. It
  must be undone before the new panels are tested (the original files are kept as backups next to
  the changed ones).
- The ultrawide idea can be revisited if a suitable panel turns up: check its mode list, its
  touch controller and two windows on one display. This was not done.
- For the two-screen choice, still to test: both panels driven from the Pi 4 under QNX, and the
  touch input.
