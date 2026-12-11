# Rear steering from the infotainment

Status: **being built on the branch `rear_steering` (2026-12-11), in steps, each committed when its tests pass.** Step 1, the link from the infotainment to the
safety core and its latency, is built, and measured on the Pi (section 4). Step 2, the core applying the angle with the stability control overriding it, is
built and tested on the laptop, not yet on the Pi. Step 3, the infotainment's application, is built and tested on the laptop, not yet on the Pi. Every number
below is a guess unless it says measured.

## 1. What it does (decided by the author, 2026-12-11)

- Below 25 km/h the rear wheels steer **opposite** to the front, for manoeuvrability.
- From 25 to 40 km/h the opposite steering fades in a straight line to none.
- Above 40 km/h the rear wheels are centred.
- How much: a slider in the infotainment's "Rear steering" application, from a third of the front angle to the front angle itself. It can be switched on and
  off, and set, **only in P**. The speed it works from is damped.
- Speeds are full-size, as everywhere in the core (the truck's speed times 12): 25 and 40 km/h are about 2.1 and 3.3 km/h of the truck.

## 2. Who decides

**The infotainment computes the angle; the core takes it as it takes the driver's steering from the remote.** It is a second steering control for the rear,
not a proposal to be judged. A few lost messages do no harm, as with the remote. **The stability control overrides it:** while it acts, its rear angle replaces
the infotainment's. The stability control now acts from 35 km/h (it was 43.2 km/h), so it overlaps the fade from 35 to 40 km/h, and it is told the angle
the infotainment applied, so that it does not take that steering for oversteer.

## 3. The way from Linux to the wheels

1. The remote's steering reaches the core, which publishes it in its region and makes the front's command of it; the truck's motion frames (with their
   counter) reach the core too.
2. `vehicle_view` on the host computes the front angle the core commands for that steering (the same trim rule as the core, then the calibration's steering
   table, as the truck converts it; `host/guest_view.hpp`) and copies it, the newest motion sample's counter and the gear into the guest's region every 5 ms
   (it was 33 ms until 2026-12-11; `tests/shm_vehicle.h`). Until 2026-12-11 the guest was given the front angle the truck reports instead; the truck does not
   measure it, it converts the command it received and reports it a frame and a radio trip later, so the rear lagged the front by those too.
3. The guest computes the rear angle and writes one 32-bit word: the lower 16 bits of the motion counter it goes with, and the angle in 0.1 degree. It
   answers every new sample and every change of the front angle.
4. `vehicle_view` passes on a new word whose angle is within the rear's range (the front wheels' largest angle, 21.7 degrees), numbered by the host, at most one
   every 20 ms, into the object `/sdv_rear_request` (`qnx/safety_core/rear_request.hpp`).
5. The core reads it every command cycle (`rear_port`, `rear_steer`) and puts the angle into the drive command's rear angle; the truck turns it into the rear servo
   (unchanged firmware).

## 4. The link's latency (step 1)

The core remembers when each of the last 64 motion samples arrived. For each request it takes the sample the angle was computed from and measures the time from
its arrival to the core taking the angle: the round trip through Linux (risk R17 in [risks.md](../plan/risks.md)). It counts the requests, those missing in the
host's numbers, those without a known sample and those older than 100 ms, and publishes them in its region (`rear`, region version 13); `state_dump` prints them.
For this step the guest answers every new motion sample with an angle of 0.

**Measured on the Pi, 2026-12-11** (development image of commit c8f462d, truck in P on the stand, two runs of 5 minutes, `state_dump` once a second):

| | Run 1 (truck battery 43 %) | Run 2 (fresh battery) |
|---|---|---|
| requests | 4232 | 8449 (about 28 a second, one per motion sample) |
| age from the motion sample's arrival to the request's, mean | 64 ms | 64 ms |
| older than 100 ms | 1 (105 ms, the worst) | none |
| requests missing | 0.7 % | 1.4 % |
| for comparison: radio frames missing at the core | 2.7 % | 5.5 % |
| for comparison: age of the remote's data, mean (worst) | 16 ms (54 ms) | 18 ms (63 ms) |

The round trip through Linux adds about 45 to 50 ms to the radio's; it loses fewer requests than the radio loses frames. In run 1 the core's command was in
its "vehicle stale" mode in 155 of 305 seconds; in run 2, with the same image, never. Why is not known.

## 5. How the core applies it (step 2)

- `rear_steer` applies the newest request **as asked**, within the rear's range (21.7 degrees), while it is recent: it arrived at most 100 ms ago and was
  computed from a motion sample the core remembers that was at most 100 ms old when the request arrived. Requests come about every 35 ms (section 4), so about
  two lost in a row are bridged.
- With no recent request, and whenever the core's command is not in its normal mode (a safe state), the rear returns to the centre at the stability control's
  return rate (`stability.rear_return_radps`).
- The stability control (`stability.cpp`) is given that angle. While it corrects oversteer or understeer, and until its own angle has come back to the centre,
  **its angle is sent instead**; otherwise the requested one is. Its model of the wheels takes the angle actually sent, so the rear-steering mode's yaw is not
  taken for oversteer.
- `stability.min_speed_mps` is now 9.72 m/s (35 km/h; it was 12 m/s, 43.2 km/h).
- The region's `rear` slot says whether the angle is being applied and which angle the core gives the command; `state_dump` prints it.

## 6. The application (step 3)

`qnx/hypervisor/ui/guest/rear_app.*`, "Rear steering" in the bar of applications (before Logs in a development build).

- **The law:** `rear = -share * fade(speed) * front`, rounded to 0.1 degree; `fade` is 1 up to 25 km/h, a straight line to 0 at 40 km/h, 0 above; `share`
  is the slider, 33 to 100 %. In reverse the speed's size is used, as the host gives it (the law then also steers the rear opposite).
- **The damper:** a first-order low pass with a time constant of 0.5 s (a guess) on the speed, run every frame (30 a second). After a loss of the speed it
  starts again from the first speed heard, not from 0, so that a return of the data at speed cannot ask for full opposite steering.
- **When it sends:** while switched on, for every new motion sample (about 28 a second, section 4) and every change of the front angle, after the speed
  has been heard. Switched off, or
  without data, it sends nothing, and the core brings the rear back to the centre (section 5).
- **Only in P:** the switch and the slider react only while the vehicle reports P; otherwise they are greyed and the screen says so. Switched on, it keeps
  working when the gear leaves P.
- **The view:** the four wheels from above, the front as reported and the rear as the core applies it (green while it applies the request), with the angles,
  the damped speed, how much of the setting the speed leaves, and the core's round trip.
- **Tests:** `rear_selftest` (built by `build_guest.sh`): the law at 0, 20, 25, 32.5, 40 and 50 km/h and the share's limits; the settings only in P; one
  request per sample; the damper on a jump of the speed and after a loss. `infotainment_selftest` scenes 20 and 21 draw the view in P and in D.

## 7. The rear's delay behind the front (2026-12-11)

On the stand the rear followed the front with a delay that could be seen; turned slowly it hardly shows, and the author found it usable for the demonstration
(commit c04bc8b, on the card). Measured then: the request reaches the core 64 ms (mean, 92 at worst) after the motion sample it was computed from; the full
delay at the wheels was not measured. Two changes, each committed on its own so that each can be measured:

- **A** (129a008): `vehicle_view` every 5 ms instead of 33 ms; a value waited up to 33 ms there each way.
- **C** (d17d671): the front angle the guest computes from is the one the core commands for the driver's steering (section 3, step 2), not the angle the truck reports
  a frame and a radio trip later; the guest answers a change of it at once.

Not done: **B**, computing the rear angle in the guest outside its drawing loop (30 frames a second), which would save up to one frame more.

**Measured on the Pi, 2026-12-11**, truck in P on the stand, the author steering back and forth for 90 s with the application on. A read-only probe read the
core's region every 5 ms; the delay is the shift that best lines up the rear angle the core applies with the remote's steering as the core received it
(cross-correlation, 1 ms steps, on the core's publication times). The front's command leaves with the steering at once; the rear's follows by:

| | before (c04bc8b) | after A and C (d17d671) |
|---|---|---|
| rear angle in the command, behind the steering | 121 ms | 30 ms |
| for comparison: the front angle the truck reports, behind the steering | 59 ms | 60 ms |
| core: request age, mean (worst) | 64 ms (92) | 35 ms (91) |

The author: "Now, it looks perfect!" Requests the core did not see rose to about 1 % (30 of 2705): the host now passes up to 50 a second and the core
reads the newest once per command, so some are replaced before it reads them; it only needs the newest.
