# Calibration

One table holds what depends on the vehicle: [`config/vehicle_calibration.json`](../../config/vehicle_calibration.json). Every entry has a value, a unit, how to
obtain it, and a status: `measured` or `guess`. **The status of each value is in the table itself**: the three measurements of the model (scale 12, wheelbase 0.35 m,
width 0.23 m) and the steering wheel table (2026-12-09) are measured; the truck's own values (servo middles, wheel perimeter, sensor-to-wheel and
sensor-to-motor ratios, start duties) are in its firmware and listed in [the checklist](../plan/checklist.md); the rest are guesses. The safety core prints that count when it starts. A guess is good enough for tests on injected data. It is not good enough to drive.

## Changing a value

1. Edit the table.
2. `python3 config/generate_calibration.py` writes `config/calibration_values.hpp`, after checking the limits of every value. The build scripts fail if the
   header and the table differ.
3. Rebuild and install both: the Pi image and the injector board. Run all tests again.

The safety core reads no file at run time. The injector's simulated vehicle is built from the same table, and the tests state their faults relative to what the
vehicle should be doing, so a changed value does not by itself change what a test means. One limit: the simulated vehicle reaches 14.4 m/s, so with
`stability.min_speed_mps` above about 13.9 the stability tests are reported as not run.

## Who does what

The vehicle sends **full-size** values: the safety core does no scaling. What turns the model into that is calibration **on the vehicle**, in firmware that does
not exist yet:

| On the vehicle | Notes |
|---|---|
| speed and distances, times the scale | |
| accelerations: gravity removed, then times the scale, in cm/s² | gravity removed **before** scaling, or a tilt is multiplied by 12; the attitude estimate this needs is the vehicle's. Correct it for cornering and speeding up (speed × yaw rate, and the speed's change), or it reads a long curve as a lean |
| yaw, roll and pitch rates, unchanged (0.1 degree/s) | gyroscope offset taken at standstill; accelerometer offset too, as 0.03 g on the model is 0.36 g at full size |
| steering wheel position to front steering: `steering.wheel_table`, then to the front servo | the vehicle reports the front angle it applied |
| rear angle from the core to the rear servo | `steering.wheel_table` read backwards: the rear has the front's linkage and, by eye, turns as much. Nothing measures the rear angle; a potentiometer could be added later |

Axes of the motion sensor: x forward, y left, z up. Rates follow the right-hand rule about those axes; the yaw rate and the steering angles are positive to the left.
The signs of the roll and pitch angles are **not decided**. Proposed, and what the injector board and the attitude screen do today: roll positive right side down,
pitch positive nose up. A pitch rate about y is positive nose down, the opposite sign to that pitch angle.

## Scale conversion

The truck is a 1:12 model of the notional vehicle (`kModelLengthScale` = 12, measured: wheelbase 0.35 m against 4.2 m). **Everything the vehicle sends to the
gateway is the value as if it came from the real vehicle.** The conversion is done on the vehicle; the gateway and the safety core receive full-size values and
do no scaling. Time is not scaled: a second on the truck is a second on the notional vehicle.

| Quantity | Sent as | Why |
|---|---|---|
| lengths and distances (the ultrasonic corners) | times 12 | a length of the model is 12 lengths of the vehicle |
| speed | times 12 | a length per second, and the second is the same |
| acceleration, **gravity removed first** | times 12 | a length per second squared; see below |
| gravity | unchanged, 1 g | gravity is not a property of the model; a tilt stays the same tilt |
| angles (steering, roll, pitch) and angular rates | unchanged | a turn of the model is a turn of the vehicle |
| battery, temperature, gear | unchanged | not geometry |

**Why the acceleration is times 12.** A turn of radius R at speed v has the lateral acceleration v² / R. Scaling the model up multiplies both v and R by 12, so the
acceleration is multiplied by 144 / 12 = 12. A worked case:

| | Speed | Radius | Lateral acceleration |
|---|---|---|---|
| the notional vehicle | 24 km/h = 6.67 m/s | 12 m | 3.70 m/s² = 0.378 g |
| the truck | 2 km/h = 0.556 m/s | 1 m | 0.309 m/s² = 0.0315 g |

The first is exactly 12 times the second. The same relation holds along the vehicle (speeding up and braking).

**Why the gravity is removed before the scale.** The motion sensor measures gravity too, 1 g whichever way the truck points. If it were multiplied by 12 as well,
a tilt of 5 degrees (0.087 g, 0.85 m/s²) would read as 10.3 m/s², and the safety core would take a slope for hard braking. So the vehicle takes the gravity out (a slow
estimate of what stays in the readings), and only what is left is scaled; the tilt is sent as roll and pitch, unchanged.

Where it is done: the speed and the accelerations in `esp32/vehicle/src/motion_measure.cpp` and the vehicle's firmware, the distances where the ultrasonic readings are
turned into the state frame. All of them use `kModelLengthScale` from [`config/calibration_values.hpp`](../../config/calibration_values.hpp), generated from the table
above, so a different model scale is one edit of the table.

## What to measure, in order

| Step | Values | How |
|---|---|---|
| 1. Sensor at rest | gyroscope and accelerometer offsets; noise on all axes | on a level surface, then tilted by hand: the motion acceleration must stay near zero. The noise bounds `stability.accel_gate_mps2`, `stability.yaw_floor_radps` and `stability.frozen_samples` |
| 2. Wheels lifted | directions and servo travel: `steering.rear_max_deg`, `steering.response_s` | command left, look. Turn the lifted vehicle by hand to the left with the wheels running above the minimum speed: the rear wheels must steer left |
| 3. Slow circles on a tiled floor | `steering.wheel_table` | at several wheel positions, left and right separately: front angle = atan(2 × wheelbase / circle diameter), diameter at the middle of the rear axle |
| 4. Straight runs | `brake.full_decel_mps2`, `aeb.reaction_s`, `aeb.margin_m`, `aeb.ease_factor`, `aeb.confirm_samples`, `aeb.clear_s` | full brake from speed; distance sensors against a wall |
| 5. Hard turns | `stability.grip_lat_max_mps2`, `stability.min_speed_mps` | the largest lateral acceleration reached on the test surface |
| 6. Cruise control, driving | `cruise.*` | on the truck, with the real speed sensor; since 2026-12-13 it holds the driver's throttle, so it has no gains |
| 7. Tuning, driving | thresholds and gains (`stability.*`) | start small; record motion data and replay what was wrongly detected |
