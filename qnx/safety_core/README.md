# Safety core, version 1

Status on 2026-12-03: **first version, starts at boot on the Pi; none of it is analysed against its safety goals, and no vehicle has been connected.** The core runs as a
process on the QNX host (decision of 2026-11-21, [S14](../../docs/studies/S14_placement_of_the_safety_core_timing.md)). It reads the gateway's byte stream, checks
every frame, publishes the accepted state into a shared region, counts every refusal and **answers back** with a drive command, at once on new motion data and
otherwise every 30 ms (every 50 ms until 2026-12-02; `CommandTiming`). The base answer ("Answering back") is the smallest rule set that closes the loop;
[emergency braking and the stability control](#safety-functions-assisthpp-2026-12-02) work on top of it. The receive path does not check values against ranges (the
stability control does for the motion data). The fault injection's 63 tests pass on the Pi since the work of 2026-12-03 ([fault_injection.md](../../docs/architecture/fault_injection.md), with what the passes do not cover).
Since 2026-12-05 the lights and cruise control ([below](#lights-and-cruise-control-2026-12-05)). Since 2026-12-06 the steering trim (byte 5 of the remote demands, limited to 10 % of the steering range, added to the driver's steering in the normal and in the safe state while the remote is trusted; 8 checks in `core_selftest`, a mutation of the rule fails them). Not built: the general request gate.

## What it does

`safety_core <input|-> [priority [seconds]]`: the input is the gateway's port (`/dev/serusb1`, opened once and kept open) or `-` for a test stream.
Every byte goes through the link decoder (`sdv_common_components/link`: size, length, CRC, version, channel), every decoded frame through the
rules below, and an accepted frame is published into the region `/sdv_vehicle_state` as the single writer. The counters are printed every 5 s.

The port is read continuously and nothing slow happens between reads: an unread port overflows the driver's buffer and later returns repeated
frames ([esp32/README.md](../../esp32/README.md)).

## The rules (`frame_checker.hpp`)

Per paired unit, the sender's counter goes up by one per frame and its timestamp does not go back.

| Case | Result |
|---|---|
| unit not paired (only the gateway 0, the vehicle 1 and the remote 2), test-channel frame, type not known for the unit, wrong payload length | refused |
| first frame of a unit | accepted |
| counter = last + 1, timestamp not earlier | accepted |
| counter > last + 1, timestamp not earlier | accepted, the missing frames are counted |
| counter = last | refused: repeated |
| counter > last, timestamp earlier | refused: timestamp went backwards |
| counter < last and timestamp earlier too, and the restart is believable | accepted as a restart of the sender; tracking starts again; counted |
| counter < last, otherwise | refused: old (replayed or reordered) |
| in order, but more than 300 ms longer on the way than the sender's quickest frames | refused: late |

**A restart** (since 2026-12-03). A rebooted sender starts both counters from zero, and an old frame has both lower too. A restart is believed only if the unit
has been silent: 0.5 s if the sender's clock reads at most 3 s (it has just started), otherwise 3 s. **A late frame** (since 2026-12-03). The two clocks are not
synchronised, so the core compares their difference with the smallest it has seen for that unit, allowing 1 ms per second of drift. These limits were chosen, not
derived from the analysis.

**The reference is not held for ever** (since 2026-12-04). A frame that would be refused as late is taken for a restart, and the reference learnt anew, if
either nothing has been accepted from the unit for 3 s and its clock reads at least 1 s less than that silence (it started during it), or the last accepted frame
came within 3 s of the sender's start and nothing has been accepted for 10 s. Without this, a sender last heard just after it started, whose counter had already
passed the one accepted when it was heard again, had every later frame refused until the core was restarted. Found with the first two real boards: the remote was
refused for over 20 minutes. Reproduced on the Pi by restarting the remote's board after 0.75 s: with the earlier core it stayed refused (about 1,950 frames
refused as late); with this rule it was current again in two of two rounds.

Known limits: frames recorded just after a sender started and replayed during a silence are accepted; a delay that is there from the first frame on, or that grows
more slowly than the drift allowance, is not seen. The 32-bit counter is not expected to wrap. Whether a gap is acceptable is for the safety functions to decide.
The rules were written for this version; they are not yet in `link_frame.md` as a requirement.

## Lights and cruise control (2026-12-05)

`body_controls.hpp` keeps the lights' state from the remote's joystick; `cruise.hpp` holds the driver's throttle (scaled to the speed aimed at) when the infotainment proposes it and the conditions allow,
read from `cruise_port.hpp`: [cruise_control.md](../../docs/architecture/cruise_control.md). Both change the command after the safety functions have had theirs.

## Safety functions (`assist.hpp`, 2026-12-02)

On top of the answer of "Answering back" two functions can add brake, remove the throttle and set the rear wheels: [emergency braking](../../docs/architecture/emergency_braking.md)
and the [rear-steering stability control](../../docs/architecture/stability_control.md). What depends on the vehicle is in [one table](../../docs/architecture/calibration.md),
compiled in; the core prints how many values are still guesses. Since 2026-12-04 emergency braking also reports when it is about to brake ([driver warnings](../../docs/architecture/driver_warnings.md)). Both have been tested on injected data only (laptop, and the Pi over the radio, from memory and from its card,
2026-12-02), and are **enabled in every build**: with guessed parameters
the core must not drive a vehicle. The region has a slot for the motion frame (version 6), so the cluster, the auditor and the fault agent must be rebuilt with it.

## The shared region (`vehicle_state.hpp`)

One writer (the core), any number of read-only readers. **The core does not decide from it** (since 2026-12-03): it keeps its own copy of the same layout in the
process's memory and publishes each accepted frame into both, so that a program that gets a writable mapping of the shared one deceives its readers, not the core. Sequence-locked slots for the last accepted frame of each kind (vehicle state, type 1; the vehicle's drive state,
the remote's demands, type 3; the gateway's own status, type 16), each with `publishedAtMs`, the host's monotonic clock at the write, which a reader uses to tell a state that stopped updating from a current one.
A slot with the last accepted frame of any kind (unit, type, counter, sender time and test tag; region version 4) is what [the auditor](../auditor/README.md) joins to an injection record. One slot each for the vehicle's and the remote's latest test tag (`testCode`, region version 5, 2026-11-27; written by a development build only) lets whatever carries out a fault read the test code ([fault_injection.md](../../docs/architecture/fault_injection.md)); the core never reads it. Then the counters: accepted, frames missing, sender restarts, bytes read, and the refusals by reason (link decoding and the core's own checks). The header
carries a magic, a version (10 since 2026-12-04, with the warning before emergency braking in the report of the safety functions; 9 since 2026-12-03, with the refusal reason `late`, the core's process number for the [core watch](../core_watch/README.md) and what the
safety functions did in the last command, for the cluster) and the size, written last. The slot read copies bytes the writer may be writing and retries; this is a data race in the strict
C++ sense, accepted as in the S14 test and noted in the header.

## Answering back (`control_logic.hpp`)

When the input is a device, the core writes a drive command (type 4, unit 3, [link_frame.md](../../docs/architecture/link_frame.md)) to the same port, on new motion data or every 30 ms. The gateway
sends it on over the radio to the vehicle, unchanged; the vehicle checks it as the core checks what it receives. The command stream is also the gateway's heartbeat:
the gateway reports the time since its last frame from the Pi in its status, which the core publishes. The command is computed from the last accepted state and how old it is
(older than 470 ms is stale; 500 ms until 2026-12-12, lowered for the gateway's wait since the trio redo, injection test 4):

| Situation | Command |
|---|---|
| remote demands and vehicle state both current | the demands, limited: throttle at most 80 %, no throttle while braking, steering within -100..+100, always a gear: the lever's, taken over only when the vehicle's own speed is at most 50 mm/s and its motor turns at most 20 rpm (the motor since 2026-12-03, against a speed stuck at zero) and held while it moves (`GearGuard`, 2026-12-02; before, the vehicle's report was repeated), a hazard button passed on |
| the remote stale or never seen | safe state: no throttle, 30 % brake, steering centred, hazard lights, the gear unchanged (when the gear is not current: see below) |
| the vehicle's state stale or never seen, the remote current | safe state (the core cannot judge what it cannot see): no throttle, hazard lights, the gear as above; the driver's steering, and the larger of their brake demand and 30 % |
| both the vehicle's state and the remote stale or never seen | as for a stale remote |

**Leaving the safe state** (since 2026-12-03). A source that was lost, the remote or the vehicle's two states, is taken back only after 1 s of it without a break
(never older than 200 ms), so that a link that comes and goes does not switch the command, and the steering, back and forth. Until then it counts as lost, except
that a brake demand of a remote heard again is taken at once if it is larger than 30 %. A core that has just started trusts a source that is current at its first decision; one that is not yet there counts as lost. The cost: after
every loss the driver gets control back about 1 s later. Both times were chosen, not derived from the analysis.

**The gear in the safe state.** A current gear is repeated, which changes nothing. When the drive state (which carries the gear) is stale or was never received, the core
commands Park only if a current speed shows a standstill (at most 50 mm/s); otherwise it commands no gear (gear byte 0) and the vehicle keeps the engaged one. A gear that
is no longer current is never repeated. Until 2026-11-26 the core commanded Park in this case whatever the speed (found by a review, reproduced with a test program on the
laptop; FM-028 in `docs/safety/fmea.csv`). The hardware runs below were made before the change; the changed core has run on the Pi in normal operation (2026-11-26), and these safe-state cases on the laptop only.

**The driver in the safe state.** The safe state takes the throttle away. It does not take the steering or the brake from a driver whose demands are current: until
2026-11-26 it sent 30 % brake and zero steering also when only the drive state or the vehicle state was old, so a full brake demand became 30 % (reproduced with a test
program on the laptop; FM-038 and FM-041). Changed the same day; these cases have been run on the laptop only.

**When the remote is lost** (decided 2026-11-26 for version 1): the steering is centred. In a curve the vehicle then goes straight while it stops (HE-009, HE-064).
Holding the last demand may keep a wrong angle, and following the lane would need a function that is out of scope. A known limitation, to be revisited in the safety
concept.

The write never waits: the port is opened non-blocking, and a write that does not go through is counted (`commandWriteFailures`). The region also counts the commands sent and
which mode the last one was in. These rules were written for this version, are not derived from a hazard or a safety goal, and are not tested against a real vehicle.

On real hardware (2026-11-22, the laptop in place of the Pi: the same core built for Linux, the gateway in its simulation build on the USB port in raw mode): over 34 s the core
accepted 1735 frames with none missing, sent 680 commands with none failing, and the gateway reported receiving them (`from the core 479` after 28 s, 32 ms since the last one).
The simulated vehicle's speed followed the commands: 525, 660 and 975 mm/s while the remote's throttle demand was 36, 44 and 65 % (15 mm/s per percent), and the core stayed in its normal mode.
Two things seen and not explained: the gateway counted 295 of those 479 frames as dropped (the radio refused them; no vehicle was listening, and the error code was not read), so
the commands reaching the vehicle over the real radio are not shown by this test. The count stopped growing early (295 at 28 s and at 29 s, while the sent-on count kept rising by 20 a second): the refusals were in
the first part of the run only, for a reason not found; and a run started right after a flash, with the port not in raw mode, saw only garbage bytes for 12 s
(a capture of the same board a minute later, in raw mode, was clean: 255 frames and none refused).

The same on the Pi (QNX, the gateway on its USB port, 2026-11-22): the core wrote 712 commands with none failing, the gateway reported 701 received from the core, last 51 ms ago, and the simulated vehicle
obeyed (speed 1176 to 1196 mm/s at a 78 to 79 % throttle demand, gear changes). Refused at the start 1 and 6 frames and 129 frames missing (the driver buffer that was unread before the core started); then none.
The gateway's count of frames it could not send over the radio was 313 and stayed at 313 while 20 more a second were sent on, as on the laptop.

## Build and test

- `build_selftest.sh`: builds `core_selftest` on the laptop with the strict flags (as errors) and runs 182 checks: every rule above, the published values, the
  counters, 1000 repeated frames (the driver overflow seen on the Pi), a flipped bit, 3000 bytes of noise, the restart, and a reader refusing a slot being
  written, 480 frames of each simulated type through the wire into the region, the command rules (limits, brake priority, gear only at standstill, every stale case, the gear and the driver in the safe state), the command
frame, the gateway's frame assembler, the simulated vehicle's response, and the whole loop in one process for 30 s (nothing refused, no frame missing, the vehicle's speed follows the commands, it is
never in its own safe state after the first second), and the fault injection ([fault_injection.md](../../docs/architecture/fault_injection.md)): its console commands, its injector and runner, every test of its
catalogue against the receive checks and the control logic, and the test code in the region. Also run clean under AddressSanitizer and UBSan (2026-11-22, and again on 2026-11-26 and 2026-11-27).
- `build.sh <out>`: builds `safety_core`, `state_dump` (a read-only reader that prints the region once a second) and `sim_source` (see below) for the Pi with `q++` and the same flags.
  `SDV_BUILD` chooses `production` (the default) or `development`. Only a development build (`-DSDV_FAULT_INJECTION`) writes the test code into the region and puts
  the fault agent's report into the test tag of the commands (`fault_echo.hpp`); it also builds [the fault agent](../fault_agent/README.md). The script fails if a
  production binary contains the report's code. Nothing the core commands depends on either.

## Run on the Pi (2026-11-22, by hand, from /tmp)

With the gateway on a USB port and `devc-serusb -b921600 -d vid=0x10c4,did=0xea60` running (the core itself sets the port raw at 921600): `safety_core /dev/serusb1 50 &`, then `state_dump`.

- Against the real gateway: its status frames were accepted one per second, in order; after an unread period the first read gave the oldest 70 frames,
  a jump of 225 counted as frames missing, and nothing repeated.
- Against the vehicle stand-in (`latency_feeder`, 100 Hz, through a pipe): 2000 of 2000 frames accepted, none missing; `state_dump` showed the values changing
  and an age of a few milliseconds.

## Simulated vehicle and remote

Until the real vehicle and remote exist, made-up signals stand in for them (`esp32/common/sim_signals.hpp`; the vehicle's one frame, type 1, and the remote's, type 3, in
[link_frame.md](../../docs/architecture/link_frame.md); they are replaced by the signal tables of vehicle_api.md). They are smooth pseudo-random functions of the time and
consistent with each other (no speed in Park, the brake lamp follows the brake demand, and so on). Two sources send them:

- the gateway in its simulation build (`esp32/gateway`, `pio run -e gateway_sim`, development only; the production build contains none of it), straight onto the USB port;
- `sim_source <seconds>` on the Pi, to a pipe: `sim_source 0 | safety_core - 50`, for when the gateway is not in that build.

The cluster shows the result: `cluster_app <display> <seconds> live` reads the region (read-only), draws the values (full-size as received since 2026-12-02; until then it scaled the model's speed by 10) on the full-size
dial, shows the driver's demands from the remote in the message panel, and shows NO LINK with zero speed when the state is older than a second
(`qnx/hypervisor/host/live_source.*`, 11 checks in `build_live_selftest.sh`).

Run on the Pi (2026-11-22): `sim_source 0 | safety_core - 50` accepted 1333 frames with none missing, `state_dump` showed vehicle, drive and remote values, and the cluster
(started in live mode through a wrapper in /tmp/dev) logged live speeds and gears; stopping the source and starting it again was followed by the cluster.

With the gateway itself in its simulation build on the Pi's USB port (2026-11-22): `safety_core /dev/serusb1 50` accepted 51 frames a second (the 20, 10 and 20 a second of the three
simulated frame types and the gateway's status), and `state_dump` showed vehicle, drive, remote and gateway state with ages of 20 to 30 ms (the gateway's status once a second). The first
read after the port had been unread gave 106 frames missing (the overflow of the driver's buffer) and 79 refusals (a partial first chunk); nothing more over the next 40 s. The cluster in live mode
logged live speeds and gears from it.

The host image carries the core, the auditor and the serial driver and starts them at boot. Booted from the card on 2026-11-27, the core ran for 5 h 42 min up to the last
reading with none of the gateway's frames missing and no command failing (figures in `qnx/hypervisor/README.md`, which also has the gateway being unplugged and plugged
in again).

Not done at that date: a longer run, safety functions, fault injection (the last two came later, above).
