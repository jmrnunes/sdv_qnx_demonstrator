# S10: the attitude application of the infotainment (simulated data)

Status: **drawn and checked on the laptop with scripted touches; on the Pi's card since 2026-11-19; not yet used by hand, and its cost on the Pi not yet measured** (2026-11-19).

Note (2026-11-19, [S12](S12_conversion_to_cpp.md)): the C files named below were converted to C++ and moved: the infotainment and the attitude application to `qnx/hypervisor/ui/guest/` (`infotainment.cpp`, `attitude.cpp`, `music.cpp`, `lx_ui.cpp`), the cluster scene to `ui/cluster/`, the cluster app and the viewer to `host/`, the drawing code to `ui/common/`. This study describes what was built and measured at the time, with the C names.
Risk register: none directly; follows [S09](S09_infotainment_layout.md). The idea is the first of the later features in the README.

## Hypothesis

The vehicle's inclination, acceleration and heading can be shown in two modes (an aircraft-style horizon, and four plain dials) by the Linux guest's software
renderer, at 30 frames per second, with a yellow then a red warning before and at the limit of the scale.

## Test

- `qnx/hypervisor/ui/attitude_ui.h` (included by `infotainment_ui.h`; the data type `att_state_t` is in that file).
- **Scale and warning (decided with the author):** the scale of pitch and roll ends at **45 degrees**; **yellow from 30 degrees, red from 45**; beyond 45 the display stays at its limit.
  The worse of pitch and roll sets the colour. The thresholds are constants (`ATT_WARN`, `ATT_RANGE`) to be set with real values from the vehicle.
- **Aircraft mode:** the horizon is drawn row by row in a window of the frame (sky and ground, the edge smoothed over one pixel, turned by the roll and moved by the pitch at
  6 pixels per degree); a pitch ladder every 5 degrees, turned with the horizon, whose marks at 30 and 45 degrees are yellow and red; a roll scale along the top with a pointer; a fixed vehicle symbol;
  a slip ball for the sideways acceleration; a heading tape along the bottom (8 pixels per degree, N, E, S and W as letters); readouts on the right.
  **The ground changes colour** (brown, then yellow, then red), the box's frame and the readouts follow, and the word TILT or TILT LIMIT appears.
- **Raw mode:** four dials in a row: the compass with a needle, the pitch dial and the roll dial (a 270-degree scale with zero at the top, yellow bands from 30 to 45 and a red end mark, a needle, and a small outline of the
  vehicle seen from the side or from behind that tilts with the value), and the acceleration seen from above (a dot that moves the way the vehicle accelerates, forward is up, rings at 0.2, 0.4 and 0.6 g). The static parts of the
  dials are drawn once into a buffer; each frame copies them and draws the needles, outlines and numbers.
- A button at the top right switches mode: the left half selects aircraft, the right half raw (`info_touch`).
- **The data is simulated** (`att_simulate`): the vehicle is calm at first, tilts more and more, and calms again over about two minutes, and the heading turns at 6 degrees per second, so every colour is seen. The screen says
  "simulated data: no sensor is connected yet". How the real data reaches the Linux guest is open (the README's open questions); the heading from the magnetometer has to be checked on the vehicle before it is relied on.
- Checked on the laptop: six scenes (aircraft calm, yellow, red; raw calm, yellow, red) were drawn and looked at; a scripted touch run opened the application from the bar, switched to raw and back (`selftest info out.ppm 12`).
- Deployed to the Pi as a new initramfs; the guest started cleanly at 30 frames per second with the cluster at 60.

## Result

- It draws as designed on the laptop in all six scenes.
- The cost of the attitude screens on the Pi (draw and copy time per frame in each mode) is **not measured yet**: the guest only draws the application while it is open, and it was not opened since the deploy.

## Open

- Measure both modes on the Pi (the horizon changes a large part of the frame every frame, so the changed-parts copy of S09 gains less here).
- The direction conventions (right roll, nose-up pitch, the dot moving the way the vehicle accelerates) were chosen by me and are untested on a vehicle.
- A real data path, the sensor's calibration, and the thresholds.
