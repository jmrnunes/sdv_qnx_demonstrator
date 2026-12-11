# Rear-steering stability control

Status: **first version, 2026-12-02. On injected data it behaves as specified on the laptop; on the Pi over the radio a slide that builds up is corrected in
0.34 to 0.37 s against a limit of 0.39 s ([fault_injection.md](fault_injection.md) section 5). No vehicle, parameters mostly guesses
([calibration.md](calibration.md)). It is not shown to stabilise any vehicle.** Code: `qnx/safety_core/stability.*`. Design by the author (design notes of
2026-11-28), with the changes of section 3.

## 1. What it does

It compares what the vehicle should do, from its speed and front steering angle (kinematic bicycle model, no tyre slip), with what its motion sensor reports.

- **Inputs:** speed and its direction; motion data with gravity removed (acceleration x, y, z; rates about x, y, z); the front steering angle the vehicle
  applied; the rally-mode button of the remote.
- **Outputs:** a rear wheel angle in 0.1 degree, positive left; a brake request; its state; "unavailable", so the driver can be told.
- **Cycle:** with the core's command: at once on new motion data, otherwise every 30 ms.

| State | When | Effect |
|---|---|---|
| normal | the vehicle follows the demand | rear straight |
| low speed | below the minimum speed, or reversing | rear straight |
| oversteer | yaw beyond the demand, the acceleration turned off the expected direction, or the sideslip growing | rear wheels correct (PI on the yaw error, with terms on slip rate and direction error) |
| understeer | much less acceleration than expected, same direction, less yaw than asked | brake request, throttle removed |
| implausible | a wheel speed that falls impossibly fast, jumps up without acceleration, or reads standing while the vehicle moves; far more acceleration than expected | rear straight, unavailable (not for the last) |
| sensor fault | data missing, older than the limit, frozen, out of range or marked invalid | rear straight, unavailable |
| oscillating | its own output changed sides too often | switched off for a while, unavailable |

The minimum speed is 35 km/h full-size (`stability.min_speed_mps` 9.72 m/s since 2026-12-11; it was 43.2 km/h). "Rear straight" above means: the angle of the
infotainment's rear-steering mode if it asks for one, otherwise straight. In oversteer and understeer, and until its own angle has come back to the centre, this
control's angle overrides that request; its model takes the angle actually sent ([rear_steering.md](rear_steering.md) section 5).

Priority: sensor fault, switched off, wheel lock, low speed, then the comparison. In rally mode the thresholds are wider, so a steady slide is left alone.

**Rally mode is set aside** (author, 2026-12-02): the code and test 29 stay as they are, no control on the remote sets it, and it is not developed further for now.
It departs from the design notes in one point: the threshold on the sideslip's growth is widened like the others, where the notes would keep a fast-growing slide
corrected. No test shows that a spin is corrected in rally mode.

## 2. Against flutter

- A condition must hold for a confirmation time to be believed, and calm for a dwell time to end a correction; thresholds to end are below those to start.
- A correction keeps the side it began on until it has ended.
- The yaw rate is judged against what the wheels as they are should give, the rear correction included, so the correction is not taken for a new fault. The
  acceleration is judged against the driver's demand alone.
- The rear command is limited in angle and in rate, and returns to straight more slowly than it moves out.

## 3. Changes to the design notes

| Change | Why |
|---|---|
| a locked wheel is looked for before the low-speed test | a locked wheel reads as standing still, so the notes' order reported "low speed" |
| driving straight, any unwanted yaw counts | "in the turn direction" is undefined there |
| the slip-rate term is subtracted | with a positive gain added, it steers the rear the wrong way in oversteer |
| a term on the direction error was added | a steady slide has no yaw error, so it was detected and hardly corrected |
| a frozen sensor: the same reading several times in a row while moving | the notes had no rule |
| gravity removal and scaling moved to the vehicle; the core receives full-size motion acceleration | decided 2026-12-02: the vehicle sends full-size values |
| the front angle comes from the vehicle, not from a table in the core | decided 2026-12-02; angle and motion then arrive together |
| understeer is judged against the yaw the wheels ask for, the correction target against the grip limit | with the target used for both, running wide at the grip limit was not seen |
| the anti-flutter rules of section 2 and the oscillation switch-off | found necessary in the tests; FM-046 |

## 4. Limits

- Every threshold and gain is a guess.
- Accelerations at full size are about 12 times the model's; thresholds tuned on the model do not carry over to a real truck.
- No measurement of the rear angle: a rear servo that sticks is not detected.
- The expected response is the kinematic one with one time constant; the radio delay of the rear command is not modelled.
- The tests use a simulated vehicle that follows its wheels exactly and faults laid on top of it. They show the logic, not vehicle dynamics.
- The cluster shows it since 2026-12-03 (an ESC telltale struck through, and "ESC OFF"), as FM-037 asks; there is no sound.
