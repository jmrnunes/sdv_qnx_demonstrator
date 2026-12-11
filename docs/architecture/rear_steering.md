# Rear steering from the infotainment

Status: **being built on the branch `rear_steering` (2026-12-11), in steps, each committed when its tests pass.** Step 1, the link from the infotainment to the
safety core and its latency, is built, and measured on the Pi (section 4). Step 2, the core applying the angle with the stability control overriding it, is
built and tested on the laptop, not yet on the Pi; the guest still asks for an angle of 0 until the application exists (step 3). Every number below is a guess
unless it says measured.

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
