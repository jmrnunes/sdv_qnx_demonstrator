# S16: The vehicle brought up on the truck, one part at a time

Status: step by step on the assembled truck, 2026-12-08 evening to 2026-12-09 night. Each step was added to the one before and the radio's missed frames were counted after the last (S15, item 6).

## Hypothesis

If the vehicle's parts are added one at a time to a radio that is known to be clean, the step that breaks the timing shows itself. It did not show: nothing below changed the missed frames beyond the noise of the radio.

## Test

The test firmware (outside the repository, to be ported) is built from the repository's vehicle parts: the radio, the PWM module (`outputs`), the traction motor (`traction`), the speed sensor, the battery
monitor and fuel gauge (`battery_gauge`), the motion sensor (`motion_measure`, `attitude`), the four ultrasonic corners (`ranger_task`) and the display (`status_screen`). The vehicle sends its
frames as one frame (S15). The safety core is **not** in the loop for these tests: the gateway board runs a stand-in that turns the remote's demands into drive commands at once (steering with the
trim, gear, brake, the joystick's lights as the core's body controls do), as the gateway-takes-over case. The remote runs the real firmware (`esp32/remote`). The wheels were off the ground except where said.

## Result, by part

- **Lights.** All work. Fog lights (channel 5, front and rear on one) are lit by the joystick's press until there is a beeper. The rear light (the brake channel) is a fifth of full while the low beam is on and
  full when braking. The high beam: with the low beam on, a pull back switches it on and the next pull off; with the low beam off it is lit only while the stick is held back (a flash); switching the low beam
  off puts a latched high beam out. Done in the core's `body_controls` (native test), in the remote (the back pull is sent as long as it is held) and in the stand-in.
- **Steering servos.** Front straight at 1625 µs, rear straight at 1625 µs, travel ±500 µs each (`outputs.hpp`). The rear servo is on PCA channel 14 (the Park lock moved to 13), reversed
  (`kRearServoSign`). The servo pulse is rounded to the nearest chip count (one count is 4.88 µs). The remote's steering stays at ±100 % past the ends of its potentiometer (any reading above raw 5000;
  below it is taken for a wire off). The servos are TGY-4016MG: 0.13 to 0.15 s for 60° on the listings, so some of the lag is theirs. The trim authority is 10 % of the range in the core (decisions A-022); 25 % was
  tried in the stand-in only and not changed in the core. The steering angle in degrees is **not calibrated**.
- **Motor.** BTS7960 at 20 kHz, 10-bit. A full pedal gives 40 % duty forward and 30 % in reverse. The motor first turned at 14 to 17 % duty with the wheels in the air, so a pedal just above its dead band gives a start
  duty of 10 % forward and 12 % in reverse, rising in a straight line to the cap (chosen by driving). With the wheels on the ground the start duty will be higher. The pinout's watchdog that cuts the motor with a
  plain GPIO write is **not built**.
- **Speed.** The magnet sensor on bus 1 read every 2 ms by a task; each step unwrapped (valid while the shaft turns less than half a turn between reads; the largest step seen was 259 of 2048 counts). Wheel perimeter 0.34 m
  (measured by hand); 0.385 wheel turns per sensor turn (10 wheel turns under the motor gave 25.96 sensor turns, 4 by hand gave 10.33). A first approximation: to be tuned over 1 to 2 m on the ground. Fastest seen: 22.5 sensor
  turns a second at 40 % duty without load, 2.95 m/s (10.6 km/h) at the wheel, 127 km/h at full size.
- **Battery.** The monitor reads the pack every 100 ms: 8.09 V at rest, 7.88 V at the lowest at full pedal (about 0.2 V). The fuel gauge of the repository (0 % at 6.8 V, 100 % at 8.4 V, averaged over 20 s) feeds the
  battery percentage and the low, limited and empty warnings of the drive part of the frame and caps the motor's throttle. An earlier drop-out of the truck board at 26 % duty is put down to the old battery by its owner; no
  voltage was logged then.
- **Display.** The five lines of the status screen (pack, speed and gear, full-size speed, steering, core's command or "NO COMMAND") are shown; the display is mounted upside down, so it is turned half a turn.
- **Motion sensor.** Axes: y is left, z is up (the truck tipped onto its left side read −0.985 g on y); x forward follows from the right-handed set, not measured. Flat it reads 1.03 g (z about 3 % high) and the gyroscope rests at
  +1.2, +1.9, +0.5 degrees a second: neither is corrected yet. The frame carries the values at full size (docs/architecture/calibration.md, "Scale conversion"): gravity removed, then the accelerations times 12, the speed times 12,
  the front steering angle from the steering table. The gravity estimate takes out the corner (speed times yaw rate) and the change of speed before it follows the reading, so a long corner is not read as a lean
  (`attitude`, native test: 12 checks, 8 of them fail without the correction). On the truck only the rest case has been seen.
- **Distances.** Four corners, one every 25 ms (each every 100 ms), the echo waited for 20 ms (3.4 m at the truck's size, 41 m at full size); the median of five readings per corner, times 12 in the frame. At rest the four
  read between 125 and 1441 mm in the room.

## Decision

Everything above is kept. Open, in the order planned:

1. The one-frame vehicle protocol in the core, the injector, the auditor and the docs (S15); then the gateway and the real core in the loop, driving the truck, and the numbers of S15 compared.
2. The vehicle's drive part still sends the lights mask 0, a rpm of 0 and a made-up motor temperature; the whole drive part is marked simulation only in `link_frame.md`.
3. Calibrations: the steering angle against the servo pulse (front and rear), the speed over a measured distance, the motion sensor's offsets at standstill, the start duty on the ground.
4. The vehicle's own rules: the top-speed limit of 12 km/h, "follow the remote" when the gateway is silent, the motor watchdog, the 10 s blinker timer (core or remote, undecided).
5. The beeper (until then the fog lights), the RGB cabin LED, the Park lock servo (dropped for now).
6. Bring the test firmware into the repository as the vehicle's firmware, and the bench firmware's fault-injection station with it.

## Superseded by

Nothing yet.

## Later test

- The corner and the push cases of the attitude estimate on the ground.
- Which part of the doubled command-to-output delay (1.5 to 3.0 ms mean) comes from the display, the gauge, the motion sensor or the corners.
