# Rear steering from the infotainment

Status: **being built on the branch `rear_steering` (2026-12-11), in steps, each committed when its tests pass.** Step 1, the link from the infotainment to the
safety core and its latency, is built and tested on the laptop; nothing is applied to the wheels yet. Every number below is a guess unless it says measured.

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

1. The truck's motion frame (front angle, counter) reaches the core, which publishes it in its region.
2. `vehicle_view` on the host copies the front angle, its frame's counter and the gear into the guest's region, 30 times a second (`tests/shm_vehicle.h`).
3. The guest computes the rear angle and writes one 32-bit word: the lower 16 bits of the motion counter it used, and the angle in 0.1 degree.
4. `vehicle_view` passes on a new word whose angle is within the rear's range (the front wheels' largest angle, 21.7 degrees), numbered by the host, at most one
   every 20 ms, into the object `/sdv_rear_request` (`qnx/safety_core/rear_request.hpp`).
5. The core reads it every command cycle (`rear_port`, `rear_steer`) and puts the angle into the drive command's rear angle; the truck turns it into the rear servo
   (unchanged firmware).

## 4. The link's latency (step 1)

The core remembers when each of the last 64 motion samples arrived. For each request it takes the sample the angle was computed from and measures the time from
its arrival to the core taking the angle: the round trip through Linux (risk R17 in [risks.md](../plan/risks.md)). It counts the requests, those missing in the
host's numbers, those without a known sample and those older than 100 ms, and publishes them in its region (`rear`, region version 13); `state_dump` prints them.
For this step the guest answers every new motion sample with an angle of 0, which the core receives and does not apply.

Measured on the Pi: not yet.
