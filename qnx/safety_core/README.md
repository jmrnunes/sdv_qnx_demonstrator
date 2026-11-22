# Safety core, version 1 (receive path)

Status: **first version, 2026-11-22; simulated vehicle and remote signals and the cluster's live mode added the same day.** The core runs as a process on the QNX host (decision of 2026-11-21, [S14](../../docs/studies/S14_placement_of_the_safety_core_timing.md)).
This version does the receiving half only: it reads the gateway's byte stream, checks every frame, publishes the accepted state into a shared
region and counts every refusal. It does not yet send anything to the gateway, does not run any safety function (braking, steering, the request
to the limp mode) and does not check the values against ranges, because the signal tables of [vehicle_api.md](../../docs/architecture/vehicle_api.md) are not written.
Nothing here has been analysed against a safety goal yet.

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
| counter < last and timestamp earlier too | accepted as a restart of the sender; tracking starts again; counted |
| counter < last, timestamp not earlier | refused: old (replayed or reordered) |

Known limits: a restart is accepted because a rebooted sender starts both counters from zero, and an old frame with both fields lower looks like
one, so each restart is counted and a later step must treat it as a change of state. The 32-bit counter is not expected to wrap. Whether a gap is
acceptable is for the safety functions to decide. The rules were written for this version; they are not yet in `link_frame.md` as a requirement.

## The shared region (`vehicle_state.hpp`)

One writer (the core), any number of read-only readers. Sequence-locked slots for the last accepted frame of each kind (vehicle state, type 1; the vehicle's drive state,
type 2; the remote's demands, type 3; the gateway's own status, type 16), each with `publishedAtMs`, the host's monotonic clock at the write, which a reader uses to tell a state that stopped updating from a current one.
Then the counters: accepted, frames missing, sender restarts, bytes read, and the refusals by reason (link decoding and the core's own checks). The header
carries a magic, a version and the size, written last. The slot read copies bytes the writer may be writing and retries; this is a data race in the strict
C++ sense, accepted as in the S14 test and noted in the header.

## Build and test

- `build_selftest.sh`: builds `core_selftest` on the laptop with the strict flags (as errors) and runs 34 checks: every rule above, the published values, the
  counters, 1000 repeated frames (the driver overflow seen on the Pi), a flipped bit, 3000 bytes of noise, the restart, and a reader refusing a slot being
  written, and 480 frames of each simulated type through the wire into the region. Also run clean under AddressSanitizer and UBSan (2026-11-22).
- `build.sh <out>`: builds `safety_core`, `state_dump` (a read-only reader that prints the region once a second) and `sim_source` (see below) for the Pi with `q++` and the same flags.

## Run on the Pi (2026-11-22, by hand, from /tmp)

With the gateway on a USB port and `devc-serusb -b115200 -d vid=0x10c4,did=0xea60` running: `safety_core /dev/serusb1 50 &`, then `state_dump`.

- Against the real gateway: its status frames were accepted one per second, in order; after an unread period the first read gave the oldest 70 frames,
  a jump of 225 counted as frames missing, and nothing repeated.
- Against the vehicle stand-in (`latency_feeder`, 100 Hz, through a pipe): 2000 of 2000 frames accepted, none missing; `state_dump` showed the values changing
  and an age of a few milliseconds.

## Simulated vehicle and remote

Until the real vehicle and remote exist, made-up signals stand in for them (`esp32/common/sim_signals.hpp`; type 2 and 3 in
[link_frame.md](../../docs/architecture/link_frame.md); they are replaced by the signal tables of vehicle_api.md). They are smooth pseudo-random functions of the time and
consistent with each other (no speed in Park, the brake lamp follows the brake demand, and so on). Two sources send them:

- the gateway in its simulation build (`esp32/gateway`, `pio run -e gateway_sim`, development only; the production build contains none of it), straight onto the USB port;
- `sim_source <seconds>` on the Pi, to a pipe: `sim_source 0 | safety_core - 50`, for when the gateway is not in that build.

The cluster shows the result: `cluster_app <display> <seconds> live` reads the region (read-only), draws the values, scales the 1:10 model's speed by 10 for the full-size
dial, shows the driver's demands from the remote in the message panel, and shows NO LINK with zero speed when the state is older than a second
(`qnx/hypervisor/host/live_source.*`, 11 checks in `build_live_selftest.sh`).

Run on the Pi (2026-11-22): `sim_source 0 | safety_core - 50` accepted 1333 frames with none missing, `state_dump` showed vehicle, drive and remote values, and the cluster
(started in live mode through a wrapper in /tmp/dev) logged live speeds and gears; stopping the source and starting it again was followed by the cluster.

With the gateway itself in its simulation build on the Pi's USB port (2026-11-22): `safety_core /dev/serusb1 50` accepted 51 frames a second (the 20, 10 and 20 a second of the three
simulated frame types and the gateway's status), and `state_dump` showed vehicle, drive, remote and gateway state with ages of 20 to 30 ms (the gateway's status once a second). The first
read after the port had been unread gave 106 frames missing (the overflow of the driver's buffer) and 79 refusals (a partial first chunk); nothing more over the next 40 s. The cluster in live mode
logged live speeds and gears from it.

Not done: a long run, the safety functions, sending the heartbeat to the gateway, the auditor, the reading by the cluster, a test with fault injection,
and a start at boot (the host image does not carry the core or the serial driver on the card yet).
