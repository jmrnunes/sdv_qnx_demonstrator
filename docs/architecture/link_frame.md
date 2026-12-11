# The link frame

Status: **decided 2026-11-20 with the author; code written and tested on the laptop (native and with the QNX compiler), run on the gateway ESP32 and its stream read on the Pi (2026-11-20); the radio path and the code on the Pi are not tested.**

Every message between the vehicle, the remote, the gateway board and the safety core is one frame. The format is the same on the radio, on the
USB cable to the Pi and in the logs. The code is `sdv_common_components/link/` (`frame.hpp`, `frame.cpp`): C++17, no operating system, no heap, no
exceptions, so the ESP32 firmware and the QNX software use the same source. The gateway only relays frames; the safety core checks every one
itself (the black channel of [vehicle_api.md](vehicle_api.md)).

## Raw frame

All numbers are little-endian and written byte by byte (no structure overlay, so padding and byte order cannot differ between the two ends).

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 1 | version | 1; another value is refused |
| 1 | 1 | unit | which vehicle or remote sent it |
| 2 | 1 | channel | 0 data (to the safety core), 1 test (the core refuses it; no message uses it: faults are started by the test tag, [fault_injection.md](fault_injection.md)) |
| 3 | 1 | type | what the payload means (the signal tables of vehicle_api.md will assign the values) |
| 4 | 1 | length | payload bytes, 0 to 48 |
| 5 | 4 | counter | per sender, +1 per frame; 32 bits so it does not wrap in any test |
| 9 | 4 | timestamp | the sender's milliseconds since it started (A-038) |
| 13 | 2 | test tag | the active injection at the sender (the test code), zero outside a test; the core copies it into the record of the last accepted frame and never acts on it. In the core's own commands it is zero, except in a development build while a fault inside the Pi is reported (A-039, [fault_injection.md](fault_injection.md)) |
| 15 | length | payload | |
| 15 + length | 2 | CRC-16 | CRC-16/CCITT-FALSE (polynomial 0x1021, start 0xFFFF, no reflection, no final xor) over everything before it |

The longest raw frame is 65 bytes.

## On the wire (USB, and anywhere a byte stream carries frames)

The raw frame goes through COBS (Consistent Overhead Byte Stuffing), which leaves no zero byte in the data, and a zero byte ends the frame. A lost
or flipped byte then costs only the frame it is in, because the next zero starts a fresh frame. The longest wire frame is 67 bytes.

## What the receiver checks, in this order

Size, the length field against the size, the CRC, the version, the channel. A damaged frame therefore reports a CRC failure and not a bad field.
The reasons are counted for the auditor (`DecodeStatus`). What the core does with the counter, the timestamp and the unit (repeat, gap, restart,
wrong unit) is in `qnx/safety_core/` (first version 2026-11-22, rules in its README), not in this code.

## Types in use so far

A replacement message set is drafted in [vehicle_api.md](vehicle_api.md) section 5 (2026-11-27); it is not
implemented, and what this file describes is what the code does.

| Type | From | Payload |
|---|---|---|
| 1 | vehicle (unit 1) | **everything the vehicle has to say, in one frame** (since 2026-12-09, in place of types 1, 2 and 5): parts (u8: bit 0 state usable, 1 motion usable, 2 drive state usable; a part whose bit is clear is zero and is not taken, so it ages like a message that did not come); then the **state** (payload byte 1): four corner distances in mm, full-size (u16 each, 65535 nothing there), speed in mm/s, full-size (u16), flags (u8, bit 0 valid); then the **motion** (byte 12), full-size: validity (u8: bit 0 accelerations, 1 rates, 2 front steering angle), acceleration x, y, z in cm/s² with gravity removed (i16 each), rates about x, y, z in 0.1 degree/s (i16 each), roll and pitch in 0.1 degree (roll positive right side down, pitch positive nose up) (i16 each), front steering angle applied in 0.1 degree, positive left (i16); then the **drive state** (byte 31): gear (u8: P R N D), motor speed in rpm (u16), battery in percent (u8), motor temperature in degrees C (u8), lights (u8, bit mask), warnings (u8: bit 0 anti-lock, 1 obstacle, 2 fault, 3 battery low, 4 throttle capped for the battery, 5 no motor drive for the battery). 38 bytes |
| 3 | remote (unit 2) | **simulation only:** throttle, brake and steering demand in percent (u8, u8, i8), gear request (u8), buttons (u8: bit 0 hazard lights, 1 horn, 2 rally mode, 3 to 6 joystick up, down, forward, back, momentary; the back bit lasts as long as the stick is held back), steering trim (i8, -100 to +100 of its travel, right positive; since 2026-12-06, so 6 bytes: boards and Pi image must match, the core refuses a frame of 5); the core adds at most 20 % of the steering range (10 % until 2026-12-11) ([decisions.md](../decisions.md)) |
| 4 | safety core (unit 3) | **version 1, simple:** the drive command to the vehicle: throttle and brake in percent (u8, u8), steering in percent (i8), gear (u8: P R N D, or 0 for no gear commanded: the vehicle keeps the engaged one), flags (u8: bit 0 hazard lights, bit 1 the core has taken the throttle away, bit 2 emergency braking, bit 3 emergency braking unavailable, bit 4 stability control unavailable), rear wheel angle in 0.1 degree, positive left (i16; the vehicle turns it into a servo position), state of the stability control (u8), lights and horn (u8: bit 0 left turn indicator, 1 right, 2 low beam, 3 high beam, 4 horn; [cruise_control.md](cruise_control.md) section 4), error code (u8: 0 none, always 0 from the core; 1 the safety core is out and the gateway passes on the remote's demands, the failsafe); 10 bytes (9 until 2026-12-10, 8 until 2026-12-05: board firmware and Pi image must match). **Failsafe (since 2026-12-10):** when no frame has come from the Pi for 500 ms, the gateway builds this command itself from each remote frame it hears (unit 3, error code 1; `esp32/common/failsafe_relay.hpp`), so the vehicle stays driveable without the core. Written by the core on the USB port at once on new motion data and otherwise every 30 ms (every 50 ms until 2026-12-02), so it is also the gateway's heartbeat; the gateway keeps the latest and sends it over the radio every 30 ms on its own clock (type 16). The rules are in `qnx/safety_core/control_logic.hpp` |
| 16 | gateway (unit 0) | 48 bytes (28, then 36 on 2026-12-10, then 48 the same day), u32 each: radio frames queued, dropped for a full queue, dropped for a full USB buffer, frames received from the Pi, new ones of those sent over the radio, of those dropped, milliseconds since the last frame from the Pi (0xFFFFFFFF: none yet), failsafe drive commands the gateway made itself from the remote's demands, of those refused by the radio, frames missing in the core's counter as received (lost in the Pi or on the cable), the longest wait between two frames from the Pi in the last second (ms), waits of 100 ms or more (since the start). **The gateway keeps the Pi's latest frame and sends it every 30 ms on its own clock** (a frame replaced before its send is not sent; with nothing new, the latest is sent again, same counter, until the Pi has been quiet 500 ms) |

Since 2026-12-02 speeds and distances are full-size too: the vehicle does the scaling.

Types 1 to 3 and 5 are made-up signals for developing the core and the cluster before the real vehicle and remote exist (`esp32/common/sim_signals.hpp` has the bit
layouts and the generator; the fault injector board and the gateway's simulation build send them); the real values come with the signal tables of vehicle_api.md, which replace them. The counter is one per unit, shared by every type the unit sends.

**Type 6** (unit 3, development builds of the Pi only, since 2026-12-04): a request of the infotainment to the vehicle set to run the fault injection. Payload: what
(u8: 0 stop, 1 run, 2 stress) and a number (u8) that changes with each request; each is sent six times.

## How it is tested

`sdv_common_components/link/build_selftest.sh` builds and runs `frame_selftest.cpp` under the strict warnings, as errors. It checks the bytes
against an independent implementation (Python `binascii.crc_hqx` and a textbook COBS, so the test does not only prove that the code agrees with
itself), the CRC check value, 2000 varied frames through both formats, every single-bit error in the golden frame in both forms, each refusal
reason, COBS edge cases, and the stream decoder with a lost byte, 1000 bytes of noise and repeated delimiters. 34 checks pass; the same run is clean
under AddressSanitizer and UBSan, and the code builds with `q++ -Vgcc_ntoaarch64le` under the same flags (2026-11-20).

On the ESP32: the firmware runs the golden check at start (`golden::check()`; the ESP32's compiler also compiled the frame code with the full strict set), and the gateway's frames decode on the laptop with the same decoder (2026-11-20). The gateway's frames also arrive on the Pi through `devc-serusb` and decode there (laptop decoder on the captured bytes; see esp32/README.md). Not checked: the frame code compiled and run on the Pi, and CRC-16's weakness for long frames does not matter at 65 bytes but
is a choice, not a proof for this channel; a stronger check value is one constant away if a test shows undetected errors.
