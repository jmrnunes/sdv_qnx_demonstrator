# Requests from the non-safety partition (draft)

Status: draft, 2026-11-21. The non-safety partition (the Linux guest, not safety related) may send
**requests** to the safety core. The core takes them as suggestions: it validates each one and decides.
The generic gate is not built. This note records the gate that every request is to go through, and the
requests known so far. One request is built, with a narrow path of its own: cruise control's (2026-12-05,
[cruise_control.md](cruise_control.md)).

The note is written for any non-safety client, not only the infotainment. The infotainment is the first
one. A Linux part that drives the vehicle by itself (self-driving) is the same case with a larger
effect, and it goes through the same gate. Whether such a part is in V1 is not decided (section 5).

Where this fits: README section 5 already says that requests go back to the safety core through a
separate path that the core arbitrates. The vehicle state goes the other way, through the shared region
that the non-safety partition reads and cannot write. The hazard button is a third case, still
undecided ([infotainment_design.md](infotainment_design.md) section 3).

## 1. The principle

A non-safety client is never trusted. Every request it sends needs a safeguard in the safety core,
whatever the request is for and however well the client was made. The safeguard does not depend on the
client being correct, and the core does not need to understand why a request was made, only whether it
is inside what it allows.

## 2. The gate

Every request goes through the same checks, in the core. A request type is not accepted until it has an
entry in the table of section 3 that fills in all of these:

| Part | What the core does |
|---|---|
| Path | The request arrives on a channel that only the core reads, not through the shared vehicle-state region. It carries a counter and a timestamp, like the vehicle frames. |
| Range | The value is clamped to an envelope the core defines. The envelope is safe whatever the request says. |
| Rate | The rate of change, and the rate of requests, are limited. |
| When to listen | The core decides by mode and condition when it accepts the type, and never in a degraded state. |
| Own check | The request is checked against the core's own sensor view. Where the core cannot check it, the type is not accepted, or the effect is limited to what an unchecked wrong value could do safely. |
| Stale | A request that is too old, or requests that stop, are treated as stale. The entry says what stale means for the type (section 4). |
| Backstop | The core's own functions do not wait for the request. The result of a missing or wrong request is never worse than the core's behaviour without it. |

Two more rules:

- **The core decides.** A request never acts on the vehicle by itself. The core applies it, changes it
  or refuses it, and logs what it did through the auditor.
- **The guardian is a second layer.** It limits the rate and the type of requests and cuts the channel
  if the guest floods it ([partition_guardian.md](partition_guardian.md)). The core's own validation is
  the one the safety argument relies on.

## 3. Requests, one entry each

| Request | Sent by | Range and rate | Own check | Stale means | Backstop |
|---|---|---|---|---|---|
| Rear steering angle (section 3.1) | Infotainment | clamp on the angle and on its rate of change | handling not compromised (understeer, oversteer) | return to the core's default rear steering | the core's own rear steering |
| Brake value (section 3.2) | Infotainment | cap on deceleration and on its rate | an obstacle exists in the core's own view | no extra braking | the core's own emergency braking |
| Drive command, speed and steering (section 3.3, placeholder) | an autonomy stack, if added | to be defined | to be defined | controlled stop, not "carry on" | the core's emergency braking and its envelope |
| Cruise control: on, off, set speed (built) | Infotainment | 20 to 60 km/h, at most 15 km/h a change; at most five a second passed on; a number, no time stamp | the core's conditions to engage and to go on | a proposal is a single event: none changes nothing | the driver's brake and emergency braking end it |
| Hazard button | Infotainment | undecided | undecided | undecided | undecided |

New request types are added here before they are built.

### 3.1 Rear steering angle

Normally the rear steering is activated by the safety core to improve handling. The infotainment adds a
function with three modes, chosen on the screen:

| Mode | Rear wheels turn |
|---|---|
| Agility | opposite to the front wheels |
| Comfort | in the same direction as the front wheels |
| Auto | as in agility at low speed, as in comfort at high speed |

**Decided:** the Linux guest sends the **angle** for the rear steering servo, not only the mode. The
safety core passes it on unless the handling is compromised (understeer or oversteer), and then it drops
the request.

**Decided (2026-11-27):** the rear steering works only from the safety core on the Pi 4, which commands it separately from the front; the remote never moves it
([vehicle_api.md](vehicle_api.md) section 5). A request like this one reaches the wheels only through the core.

**Open:**
- Whether the rear steering is part of the steering function in the safety item (README section 10).
- How understeer and oversteer are detected. The vehicle has an IMU and a speed sensor; the steering
  has no position feedback and is open loop ([decision log](../decisions.md)). Whether those signals are enough is
  not known yet.
- The switch from agility to comfort in auto mode: the speed threshold, and how the angle changes
  across it.

### 3.2 Smoother emergency braking

Today the safety core's emergency braking stops the vehicle before the obstacle, in a harsh way. A
second application in the infotainment measures the distance, from the vehicle state it reads, and sends
a **brake value** earlier, for a smoother stop. The core applies it unless there is a safety issue.

Rules specific to braking:

- The request can only add braking earlier. It never reduces what the core's own emergency braking would
  do. The core's braking stays independent and stays the backstop: if the application is late, stuck or
  wrong, the result is the harsh stop of today.
- The core checks the request against its own sensor view: an obstacle must exist.
- The core caps the deceleration and its rate of change, and applies a timeout and the counter and
  timestamp check.

### 3.3 Drive command from an autonomy stack (placeholder)

A Linux part that plans and drives, sending speed and steering commands, is the same pattern with a
larger effect. It is written down here so that the gate is made generic from the start. It is a
placeholder, not a design.

What differs from the two requests above:

- **It is continuous.** A late or stalled autonomy stack is the normal failure, not a rare one. For this
  type, stale cannot mean "go back to the default behaviour", because the default is not driving on.
  It means a controlled stop by the core. The time allowed before that, and the deceleration, are open.
- **The envelope must hold without the stack.** The core enforces limits on speed, steering rate and
  lateral acceleration, and its emergency braking stays independent of the stack. The complex part
  proposes and the simple part checks.
- **It is another command source.** Priority and handover between the remote control, the autonomy
  stack, the gateway in limp mode and the core's own braking are open
  ([vehicle_architecture.md](vehicle_architecture.md) section 5).
- **The guardian matters more.** It is the layer that limits the rate of commands and cuts the channel
  to a hung or compromised guest.
- **The path from the guest to the core has a timing figure of its own.** The delay and its worst case
  would be measured like the vehicle-frame path ([S14](../studies/S14_placement_of_the_safety_core_timing.md)).

## 4. What stale means, by type

Each type states its own answer, because the right reaction differs:

- A **modifier** (rear steering angle, extra braking): stale returns to the core's own behaviour. The
  vehicle keeps driving as it would without the request.
- A **source of control** (drive command): stale means the source is lost, and the core brings the
  vehicle to a controlled stop or hands over to another command source, as decided in the limp-mode
  rules.

## 5. Limits and open points

- **The core can only prevent what its sensors let it see.** The steering is open loop and has no
  position feedback, so "unsafe" is limited to what the IMU, the speed sensor and the distance sensors
  show. That limits how much a non-safety client can safely be allowed to do. It applies to every entry
  above and most to the drive command.
- **Whether a self-driving part is in V1 is not decided.** The gate is generic either way. No hazard
  rows are added for it until the scope is decided.
- The rear steering and the other open points in section 3.1.
- The values of every envelope, rate and timeout: not set. They come from the hazard analysis and from
  the timing study, not from this note.
- The hazard button (section 3, last row).

## 6. Hazards

The core's checks are the safety mechanism, and the hazard analysis is where they get their
requirements and tests, so the hazards are listed (to be entered in `docs/safety/`):

| Request | Hazard | Mitigation by the core |
|---|---|---|
| Brake value | Unintended braking at speed (rear-end risk) | an obstacle must exist in the core's own view; cap on deceleration and its rate |
| Brake value | Late or missing request delays braking | the core's own emergency braking is independent and never waits for the request |
| Rear steering angle | An angle that makes the vehicle unstable | clamp and rate limit; dropped when handling is compromised |
| Rear steering angle | A stuck or stale angle | timeout, return to the default |
| Any request | A tampered or faulty guest floods or forges requests | core validation; the guardian cuts the channel |
| Drive command (if added) | A wrong, stuck or stalled command drives the vehicle | envelope enforced by the core; stale means controlled stop; own emergency braking |

## 7. Testing

Fault injection can target these paths: a wrong brake value, a stuck rear steering angle, a flood of
requests from the guest, and, if added, a stalled or wrong drive command. The core's rejection is logged
by the auditor, and the guardian's action is logged next to it. The core's reaction must be the same
with the test tag masked, as for the other injections ([vehicle_architecture.md](vehicle_architecture.md)
section 4).
