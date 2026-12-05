# Calibration

One table holds what depends on the vehicle: [`config/vehicle_calibration.json`](../../config/vehicle_calibration.json). Every entry has a value, a unit, how to
obtain it, and a status: `measured` or `guess`. **Today only the three measurements of the model are measured (scale 12, wheelbase 0.35 m, width 0.23 m); every
other value is a guess.** The safety core prints that count when it starts. A guess is good enough for tests on injected data. It is not good enough to drive.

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
| rear angle from the core to the rear servo | the vehicle's own calibration, not in the table yet. Nothing measures the rear angle; a potentiometer could be added later |

Axes of the motion sensor: x forward, y left, z up. Rates follow the right-hand rule about those axes; the yaw rate and the steering angles are positive to the left.
The signs of the roll and pitch angles are **not decided**. Proposed, and what the injector board and the attitude screen do today: roll positive right side down,
pitch positive nose up. A pitch rate about y is positive nose down, the opposite sign to that pitch angle.

## What to measure, in order

| Step | Values | How |
|---|---|---|
| 1. Sensor at rest | gyroscope and accelerometer offsets; noise on all axes | on a level surface, then tilted by hand: the motion acceleration must stay near zero. The noise bounds `stability.accel_gate_mps2`, `stability.yaw_floor_radps` and `stability.frozen_samples` |
| 2. Wheels lifted | directions and servo travel: `steering.rear_max_deg`, `steering.response_s` | command left, look. Turn the lifted vehicle by hand to the left with the wheels running above the minimum speed: the rear wheels must steer left |
| 3. Slow circles on a tiled floor | `steering.wheel_table` | at several wheel positions, left and right separately: front angle = atan(2 × wheelbase / circle diameter), diameter at the middle of the rear axle |
| 4. Straight runs | `brake.full_decel_mps2`, `aeb.reaction_s`, `aeb.margin_m`, `aeb.confirm_samples`, `aeb.warn_distance_factor`, `aeb.warn_lead_s` | full brake from speed; distance sensors against a wall |
| 5. Hard turns | `stability.grip_lat_max_mps2`, `stability.min_speed_mps` | the largest lateral acceleration reached on the test surface |
| 6. Cruise control, driving | `cruise.*` | on the truck, with the real speed sensor; the gains suit only the made-up model today |
| 7. Tuning, driving | thresholds and gains (`stability.*`) | start small; record motion data and replay what was wrongly detected |
