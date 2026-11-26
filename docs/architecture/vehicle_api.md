# Vehicle interface (draft)

Status: draft, 2026-11-04. The generic software is developed as a safety element out of
context (README section 8). It does not know a particular vehicle. It knows an
**interface** to the vehicle: a set of signals it receives and commands it sends, with
assumed properties. This document is that interface. The RC truck is one implementation
of it; a real vehicle would be another.

What is written here is an **assumption about the context**. Each row gets an
assumption identifier, goes into the assumptions register, and is validated when the
software is integrated into a real vehicle. Values that depend on the vehicle (ranges,
rates, delays) are configuration, and the entries marked TBD come from the safety
requirements.

## The boundary

The safety core has one receiver: the gateway board on the Pi 4. Everything the vehicle
and the remote send reaches the safety core as messages over that link, and every
command goes out the same way. So the item's interface is the **message set on the
gateway link**. The tables below list the signals those messages carry.

The radio, the gateway board and the ESP32s on the vehicle and the remote are treated
together as one channel that the safety core does **not** trust (a black channel). Every
message carries a unit identifier, a counter, the sender's timestamp and a check
value, and the safety core checks each one itself. The gateway can then be a simple relay. Its failures are
detected by the same checks.

The gateway board is an **adapter** and belongs to the environment, not to the item.
For the demonstrator it is an ESP32 with the radio link. For a test in a real vehicle,
such as a modified kart, it could be a board that reads the vehicle's CAN bus, and for tests without hardware it
could be a bridge to a simulator. The
message set and the end-to-end checks stay the same, so the software does not change.

**Hardware below this interface** (sensors, actuators and mechanics) is outside the item's analyses (HARA assumption A-083, 2026-11-26): it is assumed to meet the
interface, or to report that it cannot where there is a signal for it (there is none for the steering position, A-015), and its internal failures belong to the vehicle
supplier's analysis. What reaches the safety core (a value that is missing, old or wrong) is still the item's to handle, and no hazardous event is removed by this
boundary.

How the document is used:
- The **hazard analysis** looks at what the item does with these signals and commands.
  Applying the failure-mode catalogue (no, wrong, late, early, stuck, corrupt, repeated,
  lost, extra, blocked) to each row is a systematic way to list malfunction candidates.
- The **failure analysis** takes the "assumed failures" column as the failures of the
  context that the software has to tolerate, and the software's checks for them become
  requirements.

## 1. From the vehicle to the software

| Signal | Meaning | Range, unit | Update and age | Quality information | Assumed failures to tolerate | ID |
|---|---|---|---|---|---|---|
| Corner distance (four corners) | distance to the nearest obstacle at each corner | TBD | TBD | valid flag per corner | stuck at the last value, no echo, noise, a blind zone close to the vehicle, slow refresh | A-010 |
| Speed | speed of the vehicle | TBD | TBD | valid flag | stalled, wrong, aliased when the shaft turns too fast between samples | A-011 |
| Direction of motion | forward, reverse or standstill | enumeration | with the speed | valid flag | wrong sign near standstill | A-012 |
| Acceleration and angular rate | motion of the vehicle body | TBD | TBD | valid flag | stuck, drift, noise | A-013 |
| Energy level | battery state of charge, estimated | percent | TBD | valid flag | reads low under load, so only an estimate | A-014 |
| Steering position | none: steering is open loop | not available | not available | not available | a stuck or wrong steering actuator cannot be detected from this interface | A-015 |
| Applied command echo | the command the vehicle says it applied | as the commands | TBD | counter | not applied, applied late, wrong | A-016 |
| Link status | the link between software and vehicle is up | boolean | TBD | counter | lost, late, repeated, corrupted, from another unit | A-017 |
| Vehicle safe state active | the vehicle has reached its own safe state | boolean | TBD | counter | wrong, stuck | A-018 |

## 2. From the driver to the software

| Signal | Meaning | Range, unit | Update and age | Quality information | Assumed failures to tolerate | ID |
|---|---|---|---|---|---|---|
| Throttle and brake demand | what the driver asks for | percent, one control | TBD | valid flag, counter | stuck at an end, noisy, contact fault | A-020 |
| Steering demand | what the driver asks for | normalised range | TBD | valid flag, counter | stuck, noisy, centre offset | A-021 |
| Steering trim | an offset to the steering centre | limited to a small share of the range | TBD | valid flag | stuck at an end, jumps | A-022 |
| Gear request | park, reverse, neutral, drive | enumeration | on change | valid flag | out of range, bounce between positions | A-023 |
| Driver events | blinkers, cruise control, horn | events | on change | counter | bounce, stuck, lost | A-024 |
| Redundant channels of the driver demands | a second, independent measurement of each demand that can cause a hazard (throttle and brake, steering), so the item can cross-check the two | as the demand | with the demand | both values, or an agreement flag | one channel stuck, drifting or disagreeing; both failing alike through a shared supply or reference | A-025 |

## 3. From the software to the vehicle

| Command | Meaning | Range, unit | Rate | Assumed behaviour of the vehicle | ID |
|---|---|---|---|---|---|
| Throttle demand | drive torque request | percent | TBD | applied within a bounded delay, or not applied | A-030 |
| Brake demand | braking request | percent | TBD | applied within a bounded delay, or not applied | A-031 |
| Gear | park, reverse, neutral, drive | enumeration | on change | the vehicle refuses a change it cannot make safely | A-032 |
| Steering demand | steering angle request, front and rear | normalised range | TBD | applied within a bounded delay, open loop | A-033 |
| Lights | blinkers, brake, presence, fog, beams | bit set | TBD | applied, or the vehicle falls back to its safe state | A-034 |
| Horn | audible warning to the outside | on or off | on change | applied | A-035 |
| Heartbeat and mode flag | tells the vehicle that the safety core is alive, and can request the direct mode when the safety core detects its own fault | boolean and counter | TBD | the vehicle falls back to the direct mode when the heartbeat stops | A-037 |
| Unit identifier, counter and check value | identify the unit, detect repeats and corruption | n/a | with every message | checked by the receiver | A-036 |
| Test tag | identifies the injection that is active at the sender while a test runs, and is zero otherwise; it exists only so that logs can be matched to injections | width open | with every message | covered by the check value; the item records it in its log and never uses it in a decision; it is not a command and never enables anything | A-039 |
| Sender timestamp | milliseconds since the sender started; lets the receiver order messages, estimate how old a reading is, notice that a sender restarted, and line up logs | 32 bits, wraps after about 49 days | with every message | covered by the check value; monotonic and at the sender's own rate, a backward jump means the sender restarted; the receiver uses its own clock for timeouts and uses this value only for ordering, age and log alignment | A-038 |

## 4. What the rest of the chain is assumed to do

| Behaviour | Assumption | ID |
|---|---|---|
| Loss of the remote, or of everything | the vehicle reaches its safe state: hazard lights, flashing brake lights, minimum lights, motor off | A-040 |
| Loss of the gateway or of the safety core, with the remote still alive | the remote and the vehicle communicate directly, as a fail-safe. The vehicle shows hazards and flashing brake lights, limits what the driver can do (limits TBD), and the safety core's functions, such as emergency braking, the gear interlock and the trim limit, are not available | A-045 |
| A stuck vehicle task | the vehicle cuts the motor without depending on a serial bus | A-041 |
| Power loss | the motor is off; what the Park lock does is for the hazard analysis to decide | A-042 |
| Which unit it obeys | only the unit with the matching identifier | A-043 |
| The gateway board and its transport (radio, or a CAN bus) | they relay messages unchanged or not at all; if they drop, delay, repeat or corrupt a message, the safety core's end-to-end checks detect it | A-044 |

## 5. Open points

- The ranges, rates and ages marked TBD, from the safety requirements.
- The limits of the direct mode, the time after which the vehicle enters it, and how it
  returns to the normal mode.
- Whether the steering demand has a separate rear value or one value from which the
  vehicle derives the rear angle.
- Which of the quality signals the item must check itself and which it can trust.
- The redundant channels of A-025 exist in a real vehicle but not in the RC truck stand-in,
  which has one sensor per demand. The item's cross-check is therefore not exercised on
  the stand-in. This is a design choice (2026-11-05); the failure analysis rows FM-003
  and FM-004 record it.
- The timestamp: the exact width and wrap rule, and the plausibility limits on its rate.
  Each sender (the vehicle, the remote) has its own clock, so the receiver keeps an offset
  per sender.
- The scale of the truck model against the notional full-size vehicle. It is assumed to be
  1:10 and has to be measured (length, wheelbase, track width). Distances and speeds are
  converted by one configuration value; time is not scaled. This is a functional stand-in,
  not a model with similar vehicle dynamics. The truck's top speed is limited to 12 km/h by
  the vehicle's own firmware, independent of the safety core; at 1:10 that corresponds to
  120 km/h, and the normal running speed of 5 to 8 km/h to 50 to 80 km/h.
