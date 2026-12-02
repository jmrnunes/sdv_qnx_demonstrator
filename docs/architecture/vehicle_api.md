# Vehicle interface (draft)

Status: draft, 2026-11-04; message set added on 2026-11-27 (section 5). The generic software is developed as a safety element out of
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
| Loss of the gateway or of the safety core, with the remote still alive | if the vehicle has heard the safety core since its power-up, the remote and the vehicle communicate directly, as a fail-safe. The vehicle shows hazards and flashing brake lights, limits what the driver can do (limits TBD), and the safety core's functions, such as emergency braking, the gear interlock and the trim limit, are not available | A-045 |
| A stuck vehicle task | the vehicle cuts the motor without depending on a serial bus | A-041 |
| Power loss | the motor is off; what the Park lock does is for the hazard analysis to decide | A-042 |
| Which unit it obeys | only the unit with the matching identifier | A-043 |
| The gateway board and its transport (radio, or a CAN bus) | they relay messages unchanged or not at all; if they drop, delay, repeat or corrupt a message, the safety core's end-to-end checks detect it | A-044 |

## 5. Message set, version 2 (draft for review, 2026-11-27)

Status: **a draft for the author's review. Nothing of it is implemented.** The software and the firmware still use the made-up messages of
[link_frame.md](link_frame.md) (types 1 to 4 and 16). Decided so far (2026-11-27): the limp mode in which the vehicle obeys the remote when the gateway tells it to,
no driving before the safety core has been heard since the vehicle's power-up (section 5.7, with its five rules), the motor speed sent by the vehicle, front and rear
steering commanded separately with the rear never moved by the remote, the times of 5.2 and 5.7, error flags that change no command yet, and an authentication tag on the
messages (5.11). What is still a proposal is listed in section 5.10.

### 5.1 Common rules

- The frame is unchanged ([link_frame.md](link_frame.md)): header with unit, channel, type, length, counter, sender timestamp and test tag, then the payload, then the
  check value. This section only says what the payloads carry.
- All numbers are little-endian. Types: `u8`, `u16`, `u32` unsigned, `i8`, `i16` signed (two's complement).
- Every payload ends with **2 spare bytes**: the sender writes zero, the receiver ignores them.
- **Validity bits:** bit set means the field is usable. A receiver ignores the content of a field whose bit is clear.
- **Units are the sender's own.** The truck sends what it measures at model scale; the receiving software converts to the notional car by one configuration value
  (section 6).
- **Radio:** ESP-NOW broadcast on one fixed channel, to everyone. Which unit and message a packet is comes from the frame.
- **Test tag:** the identifier of the test, from the test catalogue, while an injection is active at the sender; zero otherwise. It is only logged. No decision reads
  it, and a scenario with the tag masked must give the same reaction (A-039).

**Unit field:** as today, the sender's role alone: 0 gateway, 1 vehicle, 2 remote, 3 safety core. It carries no number of the vehicle set: each set has its own
authentication key (5.11), so a neighbour's messages are refused by their tag (decided 2026-11-27).

### 5.2 The messages

| Type | Message | From | Heard by | Per second | Payload bytes | Taken as lost after |
|---|---|---|---|---|---|---|
| 32 | Vehicle motion | vehicle | core | 50 | 20 | 200 ms |
| 33 | Vehicle surroundings | vehicle | core | 20 | 11 | 200 ms |
| 34 | Vehicle status | vehicle | core | 10 | 18 | 500 ms |
| 48 | Remote demands | remote | core; the vehicle when it obeys the remote | 50 | 10 | 200 ms |
| 64 | Core command (also the heartbeat) | safety core | gateway, vehicle | 50 | 10 | section 5.7 |
| 80 | Command source | gateway | vehicle, core | 50, and at once on a change | 6 | section 5.7 |
| 81 | Gateway counters | gateway | core | 1 | 30 | 2.5 s |

New type numbers, so that no old payload can be read as a new one. The times were agreed on 2026-11-27: today the core takes remote and vehicle data as lost after 500 ms, which with
its 50 ms cycle leaves no margin against the 550 ms of SG-012 (FM-009).

### 5.3 Vehicle motion (32)

**Out of date since 2026-12-02** in two points, which the code (type 5 of [link_frame.md](link_frame.md)) already follows and this draft has not been rewritten
for: the vehicle sends **full-size** values, with **gravity removed** from the accelerations, in cm/s²; and it reports the **front steering angle** it applied,
while the core commands the rear as an **angle**.

| Offset | Type | Field | Unit, values | Validity bit |
|---|---|---|---|---|
| 0 | u8 | validity | bit set | |
| 1 | u16 | speed | mm/s, without sign | 0 |
| 3 | u8 | direction | 0 standstill, 1 forward, 2 reverse | 1 |
| 4 | i16 x 3 | acceleration x (forward), y (left), z (up) | mm/s², as the sensor reads it, gravity included | 2 |
| 10 | i16 x 3 | angular rate about x, y, z | 0.1 degree/s | 3 |
| 16 | u16 | motor speed, for the cluster (the truck derives it from the encoder in its gearbox) | rpm | 4 |
| 18 | 2 | spare | zero | |

### 5.4 Vehicle surroundings (33) and status (34)

| Offset | Type | Field of **surroundings** | Unit, values | Validity bit |
|---|---|---|---|---|
| 0 | u8 | validity | bit set | |
| 1 | u16 x 4 | distance at front left, front right, rear left, rear right | mm; 65535 means nothing within range | 0 to 3 |
| 9 | 2 | spare | zero | |

| Offset | Type | Field of **status** | Unit, values | Validity bit |
|---|---|---|---|---|
| 0 | u8 | validity | bit set | |
| 1 | u8 | engaged gear | 'P', 'R', 'N', 'D' | 0 |
| 2 | u8 | energy level | percent, an estimate (A-014) | 1 |
| 3 | u8 | obeys | 0 nobody (the vehicle's safe state), 1 safety core, 2 remote on the gateway's word, 3 remote because neither gateway nor core is heard | |
| 4 | u32 | echo: counter of the command last applied | the core's counter, or the remote's while it obeys the remote | |
| 8 | u8, u8, i8, i8 | echo: throttle, brake, front steering, rear steering applied | as in the command | |
| 12 | u16 | lights that are on | light bits (5.8) | |
| 14 | u16 | error flags | section 5.9 | |
| 16 | 2 | spare | zero | |

### 5.5 Remote demands (48)

| Offset | Type | Field | Unit, values | Validity bit |
|---|---|---|---|---|
| 0 | u8 | validity | bit set | |
| 1 | i8 | drive | -100 full brake to +100 full throttle (one control) | 0 |
| 2 | i8 | steering | -100 full left to +100 full right | 1 |
| 3 | i8 | trim | -100 to +100 of its travel; the core limits its effect to 10 % of the steering range | 2 |
| 4 | u8 | gear request | 'P', 'R', 'N', 'D' | 3 |
| 5 | u8 | switches, as they are now | bit 0 joystick up, 1 down (blinkers), 2 forward, 3 back (cruise), 4 press (horn), 5 recentre | 4 |
| 6 | u16 | error flags | section 5.9 | |
| 8 | 2 | spare | zero | |

The switches are sent as states in every frame, not as events, so a lost frame does not lose a press. The remote has no hazard button.

### 5.6 Core command (64), command source (80), gateway counters (81)

| Offset | Type | Field of the **core command** | Unit, values |
|---|---|---|---|
| 0 | u8 | throttle | 0 to 100 percent |
| 1 | u8 | brake | 0 to 100 percent |
| 2 | i8 | front steering | -100 full left to +100 full right |
| 3 | i8 | rear steering, independent of the front; only the safety core moves it, never the remote | as the front |
| 4 | u8 | gear | 'P', 'R', 'N', 'D', or 0: keep the engaged gear |
| 5 | u16 | lights to switch on | light bits (5.8) |
| 7 | u8 | flags | bit 0 safe state (the core has taken the throttle away), 1 **core fault** (the core says it can no longer be trusted), 2 horn |
| 8 | 2 | spare | zero |

| Offset | Type | Field of the **command source** | Unit, values |
|---|---|---|---|
| 0 | u8 | source | 0 safety core, 1 **follow the remote** |
| 1 | u8 | reason | 0 none, 1 the core's heartbeat is lost, 2 the core reported a fault |
| 2 | u16 | time since the last valid core command | ms, 65535 for longer or never |
| 4 | 2 | spare | zero |

The gateway counters are the seven `u32` of today's type 16 (link_frame.md) followed by the 2 spare bytes.

### 5.7 Who the vehicle obeys

Decided on 2026-11-27: in the gateway's limp mode the **vehicle** obeys the remote directly, told to do so by the gateway. This replaces the design of 2026-11-21, in which
the gateway turned the remote's demands into commands itself.

**The gateway** says "follow the remote" when no valid core command has arrived for **150 ms**, or when a valid command carries the core fault flag. Only a
frame that passes the checks, of the command type, with a counter that moved on, counts as the heartbeat.

**The vehicle** starts disarmed: it is in its safe state and obeys nobody, not even the remote, until it has received a valid core command without the fault flag. From
then until it is switched off it is armed (any restart of the vehicle board disarms it again). A message from the gateway alone does not arm it.

| What the vehicle has | It obeys |
|---|---|
| fresh core commands without the fault flag, whatever the gateway says | the safety core |
| armed, the gateway saying "follow the remote", **and** either no core command for 100 ms or commands carrying the fault flag, remote demands fresh | the remote (limp) |
| armed, neither the gateway nor the core heard for 200 ms, remote demands fresh | the remote (direct mode) |
| anything else: not yet armed, no source left, or the remote lost while obeying it | nobody: the safe state |

The five rules behind it, decided on 2026-11-27:

1. A faulty gateway cannot override a healthy core: the vehicle switches only if the gateway says so and the core's commands have stopped or carry the fault flag.
2. The gateway gives up on the Pi before the vehicle gives up on commands (150 ms against 200 ms), so the vehicle has the gateway's word before it would stop.
3. While it obeys the remote, the vehicle shows hazard lights and limits its speed. If the remote is lost too, the safe state. The rear steering works only from the
   safety core, so it is centred while the vehicle obeys the remote.
4. No flapping: control returns to the core only **at standstill**, after the core has been healthy for 2 s.
5. No drive starts without the safety core: the vehicle may not drive if the Pi has not been heard since its power-up. Once it has, losing the Pi does not stop the drive:
   the vehicle can be driven from the remote until it is switched off. (What counts as "heard", a valid core command without the fault flag, is a proposal.)

### 5.8 Light bits

Bit set means the function is on; the vehicle does the flashing and the dimming.

| Bit | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 to 15 |
|---|---|---|---|---|---|---|---|---|---|---|
| Function | left blinker | right blinker | hazard | presence | low beam | high beam | fog | brake | reverse | spare, zero |

### 5.9 Error flags

What a sender knows is wrong with itself; a bit stays set while the condition lasts. This gives hardware a signal to report that it cannot meet the interface (A-083).
They are separate from the test tag: an injected sensor failure may set a flag, as a real failure would.

| Bit | Vehicle | Remote |
|---|---|---|
| 0 | a distance sensor | reading the controls |
| 1 | speed sensor | spare |
| 2 | motion sensor | spare |
| 3 | motor driver | spare |
| 4 | battery low | spare |
| 5 to 14 | spare | spare |
| 15 | any other fault | any other fault |

The core logs a change and the cluster warns. No flag changes the command until the hazard analysis and the failure analysis give it a reaction (agreed 2026-11-27).
The assignment of the bits is a proposal.

### 5.10 To confirm, and what is not covered

To confirm:

- that a valid core command without the fault flag is what arms the vehicle (rule 5);
- the assignment of the error flag bits (5.9);
- the details of the authentication tag (5.11).

Open:

- the limits while obeying the remote (to be discussed);
- which joystick direction is the left blinker;
- a rate of 20 per second for four ultrasonic sensors read in turn is not measured;
- radio and cable load: about 230 frames a second on the radio, not measured; about 5.7 kB/s to the Pi and 1.5 kB/s from it without the
  authentication tag, about 7.1 and 1.9 with it, of the 11.5 kB/s that 115200 baud carries;
- not carried: a motor temperature (the simulation sends one, the truck has no sensor; the temperature on the cluster is that of the Pi's own processor, read on the
  Pi), the anti-lock, obstacle and general warnings of the simulation (the core can derive an obstacle warning), the cabin RGB light, the lidar;
- the new rows need identifiers in the assumptions register (error flags, command source), and A-044 says the gateway only relays, which no longer covers it;
- the analyses were brought up to this limp mode on 2026-12-02 (FM-022 to FM-026, the takeover row of the FMEA's Realisation sheet, HE-066, HE-069, A-045, A-080); the
  safety goals' wording has not been reviewed against it.

### 5.11 Authentication tag

Decided on 2026-11-27: messages carry an authentication tag, so that a receiver can tell a message of its own vehicle set from a forged one. It has nothing to do with
the **test tag**, which only marks injections. How, as proposed:

- HMAC with SHA-256 (RFC 2104), cut to 8 bytes, over the header and the payload, placed before the check value; the frame version becomes 2. The libraries exist on both
  sides (the SDP's libcrypto for QNX, mbedTLS in the ESP32's framework); using them there is not yet tried.
- One key per vehicle set (decided), in every board that sends or acts on a message, the gateway included (it acts on the core's command). The key is never in the repository.
- A receiver drops a message with a wrong tag and counts it.
- **What the tag does not stop:** a recorded message sent again. The counter and the timestamp catch most repeats, but the rule that accepts a restarted sender lets old
  frames through (FM-007); that rule has to change for the tag to mean much. Open.
- Open: where the Pi keeps its key (the card's boot partition can be written by anyone on the Pi), and how a key is changed.

## 6. Open points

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
