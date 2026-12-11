# S17: The three boards redone from a clean start (remote, gateway failsafe, vehicle)

Status: in progress, 2026-12-10. Branch `trio-redo`; one commit per step, each step measured for 5 minutes before the next.

## Aim

The remote sends its demands; the gateway passes them on to the vehicle as the drive command when the safety core is out (the failsafe, `esp32/common/failsafe_relay.hpp`); the
vehicle sends its one frame back. The vehicle firmware (`esp32/vehicle`, env `vehicle`) is written new and built up one part at a time; a part that makes the link worse is rewritten.

## Frame sizes compared with a plain design

A packet of the same three roles with no CRC and an 8-byte header would be about 50 bytes. Here: remote 23 bytes (6 of payload), drive command 27 (10), vehicle 55 (38), with the
link frame's 15-byte header and CRC-16 on each. On top of the bare driving signals they carry the battery level, the rear wheel angle, the remote's buttons and trim, the light and horn bits,
roll and pitch, the warnings and the engaged gear. Every sender sends every 30 ms.

## How it is measured

`trio_measure.py` (working folder, outside the repository) reads the three USB ports for 5 minutes after a 10 s warm-up:

- **Truck's REPORT lines** (`vehicle_main.cpp`, `esp32/common/link_stats.hpp`, which has its own native test): frames heard from the remote and the core per sender, missing frames
  (counter gaps), restarts, the longest silence and silences over 500 ms, frames sent and refused by the radio, the loop's longest gap.
- **Relay latency on one clock.** The truck hears the remote's frame directly and the failsafe command the gateway made from it, so the time between the two is the whole relay delay,
  with no clocks to line up.
- **Gateway's USB stream.** The remote's and the truck's frames as the gateway heard them, and its status frame. The status frame now also counts the failsafe commands sent and the ones
  the radio refused.

Pass, per run:
- no silence over 500 ms
- missing frames at most 1 % per link
- no frame refused by the radio
- no board restart

## Step A: radio only (commit aad4387)

**Trial, 20 s (2026-12-10 10:45):**

| What | Result |
|---|---|
| Remote heard by the truck | 32.4 frames a second, 0.41 % missing, longest silence 63 ms |
| Truck's own sending | 33.2 frames a second, none refused |
| Truck's loop | longest gap 43 ms |
| Drive commands heard by the truck | **none** |

**Problem found: the gateway board browns out when its radio starts.**

- The board resets in a loop: its boot ROM prints "Brownout detector was triggered" on every start.
- Last night's gateway image, restored from the backup taken this morning, does the same on this board and USB port.
- A sketch with no radio runs on the same board without a reset (`noradio`, working folder).
- So the board cannot draw the radio's start-up current from its USB supply as connected (laptop USB port 1-1.2, through the USB expander).
- The kernel logged no over-current event.
- It ran last night on the laptop. When it started failing is not known.

The firmware is not the cause. The fix is physical: another port, a direct laptop port, a shorter cable, or a powered hub.

**Fixed by Jorge:** he connected the USB expander's own power supply (same port). After that the gateway board runs; the truck did not restart.

**5-minute run (2026-12-10 11:01, `stepA_5min_*`): PASS.**

| Link | Rate | Missing | Longest silence | Over 500 ms |
|---|---|---|---|---|
| remote -> truck | 32.3/s | 37 (0.39 %) | 64 ms | 0 |
| gateway failsafe -> truck | 32.2/s | 31 (0.33 %) | 94 ms | 0 |
| truck -> gateway | 33.1/s | 34 (0.34 %) | 101 ms (laptop clock, USB included) | 0 |
| remote -> gateway | 32.3/s | 34 (0.35 %) | 101 ms (laptop clock) | 0 |

- **Relay latency (remote frame -> failsafe command, at the truck):** median 2.0 ms, 99th percentile 11.75 ms, maximum 30.7 ms (worst 5 s window 24.5 ms).
- **Gateway:** 9663 failsafe commands sent, none refused, no queue or USB drops.
- **Truck:** 9794 frames sent, none refused; no restart and no safe-state entry; error code 1 throughout.
- **Truck loop, longest gap:** 44 ms with only the radio running. Suspected: the 600-character REPORT line blocking on the serial transmit buffer. Checked in step A2.

The relay figures count since the truck started, which includes the minutes before the gateway was powered.

## Step A2: the serial buffer (one line changed)

The truck's serial transmit buffer was raised to 2 KB. **5-minute run (11:07, `stepA2_5min_*`): PASS.**

- **Truck's loop, longest gap:** 3 ms, from 44 ms. The REPORT line was the cause.
- **Links:** remote -> truck 0.42 %, failsafe -> truck 0.37 %, truck -> gateway 0.41 %, remote -> gateway 0.41 % missing. Longest silence 77 ms at the truck; none over 500 ms; nothing refused; no restart.
- **Relay latency (counted from this start):** 9816 pairs, median 2.0 ms, 99th percentile 11.0 ms, maximum 29.4 ms.

This is the reference that every later step is compared with.

## Step B: + lights and both steering servos (the repository's `outputs` and `pca9685`, unchanged)

Applied when a command arrives and again every period; bus 0 at 400 kHz with a 50 ms timeout.

**First 5-minute run (11:13, `stepB_5min_*`): not valid; the gateway failed. OPEN, cause not known.**

- From 11:13:28 to 11:18:38 the gateway's USB stream held nothing but copies of one remote frame (counter 86772).
- They came at about 17,000 a second, more than the 115200-baud link can carry, so part of that picture is on the laptop side.
- The truck heard no drive command in that time (it never received a first one, so it stayed in its start-up safe state).
- The gateway restarted by itself at about 11:19:30: its status counter started again from 0. Its reset reason is not reported. Since then it works.
- The truck's side was clean throughout: remote heard at 0.39 % missing, loop gap 3 ms, the PWM module answered.
- In a later 60 s capture, 56 of 1997 remote frames came twice in a row on the gateway's USB. The remote sends each counter once. Not seen in run 2.
- The logger now also saves the gateway's raw bytes (`*_gateway_raw.bin`), so a repeat can be traced to the board or to the laptop.

**Second 5-minute run (11:22, `stepB_5min_run2_*`): PASS.**

- **Links:** remote -> truck 0.24 %, failsafe -> truck 0.37 %, truck -> gateway 0.39 %, remote -> gateway 0.23 % missing. Longest silence 89 ms at the truck; none over 500 ms; nothing refused; no restart; no repeated frames.
- **Truck loop, longest gap:** 4 ms (3 ms in A2).
- **Relay latency (worst 5 s window):** maximum 25.3 ms, median 2.0 ms, 99th percentile 12.5 ms.
- **Undecodable chunks:** 248, all in the first 3 s after the port opened (inside the warm-up). They are repeated fragments of a truck frame without delimiters, in the bytes as received from the USB adapter.

The outputs do not make the link worse. Lights and servos still have to be checked by eye with Jorge.

## Step C: + the traction motor (the repository's `traction`, unchanged)

Driven in 'D' and 'R' while commands arrive and the brake is not pressed; off (coasting) otherwise.

**5-minute run (11:29, `stepC_5min_*`): PASS.**

- **Links:** remote -> truck 0.33 %, failsafe -> truck 0.37 %, truck -> gateway 0.39 %, remote -> gateway 0.34 % missing. Longest silence 90 ms at the truck; none over 500 ms; nothing refused; no restart.
- **Truck loop, longest gap:** 4 ms.
- **Relay latency:** median 2.0 ms, 99th percentile 10.5 ms, maximum 27.0 ms.

Nobody was at the remote, so the throttle was 0 and the motor never turned. This run shows that the driver does not disturb the link. It says nothing about the link while
the motor draws current; that is checked with Jorge driving on the stand.

## Step D1: + the speed (new module `speed_sensor`, which reuses `sensors.cpp`'s first reading)

The AS5600 on bus 1 is read every 2 ms by its own task. The speed is taken every 100 ms and sent full-size in the state part; the corners go as "nothing there" with the valid
bit clear until they are read. The arithmetic has a native test.

**5-minute run (11:36, `stepD1_5min_*`): PASS.**

- **Speed sensor:** 152,443 reads (500 a second), 0 failed; the magnet is seen.
- **Links:** remote -> truck 0.40 %, failsafe -> truck 0.35 %, truck -> gateway 0.44 %, remote -> gateway 0.33 % missing. Longest silence 103 ms at the truck; none over 500 ms; nothing refused; no restart.
- **Truck loop, longest gap:** 5 ms.
- **Relay latency:** median 2.0 ms, 99th percentile 9.75 ms, maximum 23.5 ms.

## Step D2: + the battery (the repository's `battery_gauge` and `sensors` read, unchanged)

The INA219 is read every 100 ms and the gauge fed once a second. The gauge caps the throttle of a low pack, and the empty latch is kept in flash. The drive part now goes in the
frame: engaged gear, gauge and battery warnings; the motor's speed and temperature are not measured and go as 0.

**5-minute run (11:43, `stepD2_5min_*`): PASS.**

- **Battery:** 7.68 V (lowest 7.67 V), gauge 56 %, stage normal, 0 reads failed.
- **Links:** remote -> truck 0.38 %, failsafe -> truck 0.36 %, truck -> gateway 0.47 %, remote -> gateway 0.33 % missing. Longest silence 96 ms at the truck; none over 500 ms; nothing refused; no restart.
- **Truck loop, longest gap:** 5 ms.
- **Relay latency:** median 2.0 ms, 99th percentile 13.25 ms, maximum 39.6 ms. Higher than steps A2 to D1 (maximum 23 to 29 ms, 99th percentile 10 to 12.5 ms); one run, watched in the next steps.
- **Gateway:** one frame dropped for a full USB buffer, on the laptop side.

## Step D3: + the four ultrasonic corners; the repository's `ranger_task` made the link worse and was rewritten (`corner_rangers`)

**With `ranger_task`, unchanged (11:49, `stepD3_5min_*`): inside the limits, but clearly worse.** It reads each corner with `pulseIn()`, a busy wait of up to 20 ms, on the radio's core.

| | Steps A2 to D2 (6 runs) | D3 with `ranger_task` |
|---|---|---|
| failsafe -> truck missing | 0.33 to 0.37 % | **0.92 %** |
| truck -> gateway missing | 0.34 to 0.47 % | **0.94 %** |
| longest silence at the truck | 77 to 103 ms | **151 ms** |
| relay latency, 99th percentile | 9.75 to 13.25 ms | **18 ms** |

The remote -> gateway link, which does not involve the truck, stayed at 0.48 %. Only the truck's own links got worse.

**Rewritten from scratch (`esp32/vehicle/src/corner_rangers.{hpp,cpp}`).** The echo is timed by an interrupt on its pin, and the task sleeps on a notification while it waits; it runs on
core 1 at a priority above the main loop. A second rising edge with no falling edge between them is ignored, against short false edges on GPIO 36 and 39. The middle-of-five filter is
reused. The corner pins moved from `sensors.cpp` to `pins.hpp`, so both readers use one table; `ranger_task` stays for the bench build.

**Run 1 (11:56, `stepD3b_5min_*`): PASS, on a noisier channel.**

- **Links:** failsafe -> truck 0.69 %, truck -> gateway 0.74 %, remote -> truck 0.60 %.
- **Control link** (remote -> gateway, not involving the truck): 0.60 %, up from 0.23 to 0.48 % in the earlier runs, so the whole channel was noisier.
- **Truck's links relative to the control:** about 1.2 times; 1.1 in A2 to D2, 2 with `pulseIn()`.

**Run 2 (12:02, `stepD3b_5min_run2_*`): PASS.**

- **Links:** failsafe -> truck 0.30 %, truck -> gateway 0.28 %, remote -> truck 0.42 %, remote -> gateway 0.42 % missing. Longest silence 94 ms; none over 500 ms; nothing refused; no restart.
- **Truck loop, longest gap:** 5 ms.
- **Relay latency:** median 2.0 ms, 99th percentile 14.0 ms, worst 5 s window 29.0 ms.
- **Corners:** 1490, 2906, 161 and 23 mm (truck on its stand), all four current, 0 timeouts.

## Step D4: + the motion sensor (the repository's `motion_measure` and `attitude`, unchanged)

Read every period on bus 0. The motion part carries accelerations full-size with gravity removed, rates, roll, pitch, and the front angle applied from the table.

**5-minute run (12:09, `stepD4_5min_*`): PASS.**

- **Motion sensor:** 10,150 reads, 0 failed.
- **Links:** failsafe -> truck 0.34 %, truck -> gateway 0.34 %, remote -> truck 0.48 %, remote -> gateway 0.47 % missing. Longest silence 97 ms; none over 500 ms; nothing refused; no restart.
- **Truck loop, longest gap:** 5 ms.
- **Relay latency:** median 2.0 ms, 99th percentile 10.5 ms, maximum 32.3 ms.

## Step D5: + the display (`status_screen`). The 29 ms loop stall is gone with the display in its own task (D5c); its cause is still not known

**With `status_screen` unchanged (12:15, `stepD5_5min_*`).** The links pass: 0.29 to 0.40 % missing, longest silence 102 ms, relay p99 11.75 ms. But the loop's longest gap is 28 to 30 ms
in every 5 s window, against 4 to 6 ms in D4. One strip of the picture took 5.4 ms to send, the strip that also draws 8.5 ms.

**`status_screen` changed (`stepD5b_5min_*`).** Drawing is now a step of its own, and the picture is sent a quarter strip at a time (about 1.3 ms a step; a whole picture
in 33 periods, about 1 s). The links pass: 0.26 to 0.31 % missing, longest silence 95 ms, relay p99 10.25 ms. **The loop gap is unchanged: 27 to 30 ms in every window.**

**What is known (diagnostic builds, not committed; patches in the working folder):**

- The stall happens once a second (5 gaps over 20 ms per 5 s window), about 25 ms after a period starts, in the period's own work.
- The draw step (clearing the picture and writing 5 lines, step 0 of 33) is the slowest display step: 3.6 to 5.5 ms measured.
- Bus 0 runs at 400 kHz throughout. The other parts of the loop take at most: radio 1.0 ms, frame and motion 1.9 ms, outputs 1.2 ms, battery 0.3 ms, gauge 9 µs.
- **With timing code around the display call, or around every part of the loop, the stall does not appear: the gap is 6 to 10 ms.** Without it, the stall comes back. Why the
  timing code changes the result is not known.

**D5c: the display in a task of its own (commit 3de5fa1, Jorge's choice).** The task runs at the lowest priority on core 1 and draws and sends a whole picture each
time the loop sets new text (3 times a second), one piece per tick. The same build raises the forward motor limit from 40 to 50 % (Jorge); the motor did not turn in the run.

- First try (15:27, `failed_runs/D5c_*`): stopped. 5 s in, the gateway stopped sending commands (142 heard, then none) and its USB port gave the laptop one remote frame
  repeated 1,003,683 times (25 MB in under a minute, more than 115200 baud can carry, so the repetition is on the laptop's side). The truck entered its safe state after
  502 ms. This is the same failure as the first step-B run at 11:13. Both times it began right after the logger opened the gateway's port; other openings were fine.
  All three boards are on one USB expander. Cause not known.
- Second try (15:33, `D5c_*`), 300 s: **pass.** Loop's longest gap **6 ms**. Truck heard the remote 0.61 % missing, the failsafe commands 0.45 %, longest silence 114 ms;
  the gateway heard the truck 0.90 % missing (the highest of all runs, still within 1 %), the remote 0.19 %. Nothing refused, no restart, no safe-state entry.
  Relay latency median 2.00 ms, p99 15.25 ms, max 63.6 ms (since start; worst 5 s window 41.8 ms).

## Step E: the brake (`brake_control`)

- **E (649685d):** push against the gear in proportion to the brake (cap 50 %), only while moving, ramped at 1000 %/s, a 2 s limit, an anti-lock style cap on
  the duty when the direction turns, one last-resort short-brake pulse. The brake's speed was taken over 20 ms windows. On the stand (`stepE_brake_test.txt`)
  the wheels stopped in about 40 ms and the push drove them backward to -0.3 to -0.4 m/s before the cap acted. Not accepted.
- **E2 (812b93f):** the same without the cap, the pulse and the limit. Worse (Jorge). Not accepted.
- **E3 (81fd825):** E's brake again, fed the speed of each sample: the sensor read every 800 us (a timer wakes its task), each sample's speed over the actual
  time since the read before, direction filtered, in the truck's own km/h times 10. On the stand (`stepE3_brake_test.txt`): 26 motor changes while braking,
  the anti-lock cap acted (down to 0), 2 short-brake pulses, no time-out, the latest backward sample -3.5 km/h of the truck. **Jorge: "braking is perfect".**
  Reads: 18602 in 15 s, 0 failed; loop gap 6 ms.
- **E4 (3778803, 2026-12-11, on the branch `cruise_speed_filter`):** on the stand, with emergency braking holding the brake against an object 1.45 m ahead, the
  wheels ran backward at 110 to 147 km/h (full-size) with the throttle at 0, more than once after the truck restarted in the middle of a brake
  (`stand_after_f6e7467_2026-12-11.txt`, `stand_eb_*_2026-12-11.txt` in the author's working files). The push went against the gear (backward in D) whichever
  way the wheels turned, and the cap only acted on a change from the direction seen when the push began: wheels already turning backward when a brake began
  were pushed faster backward. Now the push goes against the measured direction, and not at all while it is not known (brake_selftest). Flashed on the truck
  on 2026-12-11 on the author's word. On the stand, emergency braking against the object: **validated by the author** ("I confirm, this is ok").

## Step F: inertia on the throttle (`traction.hpp`, `coastDown`)

Let off, the duty falls at most `kCoastDownPctPerS`; more throttle acts at once; brake, P, N, a change between D and R or on its own cut the motor at once.
- **F (8045071):** 35 %/s (50 % to 0 in 1.4 s). Jorge: should take longer, 3 to 5 s.
- **F2 (47a35cd):** 12.5 %/s (50 % to 0 in 4 s). **Jorge: "Perfect!"** Loop gap 6 ms after the flash (13 ms in the first window of F, not seen again).

## Checked by Jorge on the stand (2026-12-10)

Steering front and rear, pedal and motor, brake, throttle inertia, gear, indicators, beams, horn (on the fog lights), hazard, display; and the gateway unplugged:
the truck goes to its safe state. Confirmed by Jorge, not timed by a log.

## The bridge to the Pi (gateway, 2026-12-10)

Before, the gateway sent each frame from the Pi over the radio the moment it was read, so the radio followed the Pi's timing; on the Pi about half the core's
commands had been dropped (one run, not proven to be that). Now, as the earlier gateway did: the latest frame from the Pi is kept, and a task of its own sends
it every 30 ms on the gateway's clock; a frame replaced before its send is not sent, the latest is repeated while nothing new comes, the failsafe takes over
after 500 ms of quiet. The gateway reports what it saw of the Pi (status type 16, now 48 bytes; the core reads it): gaps in the core's counter, the longest wait
between two frames, waits of 100 ms or more. So a stall or a loss is placed: before the gateway (the Pi, the cable) or after it (the radio, the truck).

Measured with the laptop standing in for the core on the gateway's USB port (`trio_measure.py --core`: a command at once on each vehicle frame, otherwise
every 30 ms, as the core), `bridge_5min_*`, 300 s:
- laptop to gateway: 16152 frames received (54/s), none missing in the counter, longest wait 35 ms, no wait of 100 ms or more;
- gateway to radio: 9406 new frames sent (the rest replaced before their send, by design), nothing refused;
- truck: the core's commands heard 9826 times in 295 s, 33.3/s against 33.3/s sent (the truck's "missing" counts the replaced frames and its "restarts" the
  repeats, both by design); longest silence 93 ms, none over 500 ms, no safe-state entry; the remote 0.84 % missing, longest silence 103 ms.
On the Pi the same status shows where a stall or loss is: a long wait or missing counter at the gateway is the Pi's side.

## The motor under load, and a first discharge (2026-12-10)

`motorload_5min_*`: the laptop as the core with a fixed 30 % throttle in D (22 % duty, wheels at about 1 m/s on the stand), 300 s. Laptop to gateway: 16290
frames, none missing, longest wait 35 ms. The truck heard the commands at 33.2/s, longest silence 104 ms, none over 500 ms, nothing refused. The remote's
frames: 1.30 % missing at the gateway and 1.40 % at the truck (0.2 to 0.8 % with the motor off). Pack lowest 7.64 V. Accepted by the author for now: the
battery is in poor shape.

`discharge1_*`: the same throttle until the gauge would stop the motor. From 7.65 V (gauge 57 %) to 7.55 V (49 %) in about 10 minutes; then, at 18:29:55,
the truck restarted (its USB dropped and came back, its uptime started again); the restart reason was lost with the port. The author has seen brownouts
while running and puts them on the battery; to revisit with a better battery. The low point of the pack was not reached.

## The Pi bridge: the link measured on the Pi without the core (2026-12-10)

With the safety core on the Pi, the link was bad: the gateway dropped about 38 to 50 % of the core's new commands, the core refused truck frames as late
(more than 300 ms over the quickest) and went to vehicle stale with the hazards, and the truck entered its safe state up to 38 times in 3 minutes. The author
saw about 2 s from a gear change to the screen. A reader on the Pi alone (`link_probe`, core stopped) saw the remote's extra delay at 9 ms or less.

To place the fault, a new test program, [pi_bridge](../../qnx/pi_bridge/README.md), does the gateway's failsafe job from the Pi: each remote frame becomes at
once a drive command (the gateway's `failsafe_relay`, error code 0), written to the gateway; the truck's frames are read back. Nothing else runs in the link.
Setup: the Pi's hypervisor host image with the safety core and the core watch stopped, the gateway on the Pi's USB at 921600 baud (the gateway's latch and
30 ms send task, commit 8c092c0, with the line speed raised to 921600, not yet committed), the truck's console logged on the laptop.
`pi_run1.txt`, `pi_run1_truck.txt`, 60 s:

| | Measured |
|---|---|
| remote to Pi | 32.5 frames/s; after the first second 11 missing in 59 s; longest gap 96 ms; worst extra delay 27 ms |
| truck to Pi | 33.4 frames/s; after the first second 5 missing; longest gap 175 ms, none over 500 ms; worst extra delay 218 ms |
| Pi to gateway | 1952 commands written, none failed; longest write 0.7 ms; remote frame to command written 0.8 ms at most |
| gateway to air | every new command sent, 0 dropped; the Pi's counter showed no new gap during the run |
| truck (its log) | the commands heard at about 33/s, longest silence 91 ms, none over 500 ms, 0 safe-state entries, 0 refused sends |

The totals' 277 and 279 "missing" are the first second only (the counters jumping when the program started reading). The round trip was not measured: the
steering did not move during the run. (Corrected 2026-12-11: an earlier version of this entry said the author then drove the truck through the Pi bridge; the
bridge had run only for that minute, and the later drive was on the gateway's failsafe.)

Result, accepted by the author as a successful test: **the QNX hypervisor on the Pi 4 does not add significant latency or lost frames to the link.** The
fault seen with the core is in the core's handling of the link (how it reads, decides and writes), which is the next thing to look at.

## The radio channel: the evening's failures (2026-12-10 evening to 2026-12-11)

From about 20:00 the link got worse and worse, whatever ran on it: truck frames reached the Pi 1.6 to 4 s late, the truck went to its safe state many times a
minute and the remote's light turned red. Several gateway versions were tried and blamed in turn. What placed it: the morning's firmware, rebuilt from a fresh
clone at commit aad4387 (step A) and measured with the morning's tool, failed at 23:49 where it had passed at 11:01; then the same firmware on other channels.
Logs: `trio_redo_2026-12-10/stepA_again_2350_*`, `channel_scan/`. Step A firmware on all three boards, 5 minutes each:

| | Ch 1, 11:01 | Ch 1, 23:49 | Ch 5, 00:00 | Ch 9, 00:06 | Ch 13, 00:13 | Ch 1, 00:19 |
|---|---|---|---|---|---|---|
| Truck's sends refused by its radio | 0 | 5737 | 0 | 0 | 0 | 6010 |
| Gateway's commands refused by its radio | 0 | 5522 | 0 | 6220 | 0 | 6812 |
| Commands missing at the truck | 0.33 % | 57 % | 0.34 % | 64 % | 0.07 % | 71.5 % |
| Truck's longest command silence | 94 ms | 1.17 s | 75 ms | 1.02 s | 64 ms | 1.57 s |
| Truck frames missing at the gateway | 0.34 % | 60 % | 0.35 % | 0.53 % | 0.08 % | 63.6 % |
| Truck safe-state entries | 0 | 52 | 0 | 51 | 0 | 161 |

The refusals are the radios' own (`ESP_ERR_ESPNOW_NO_MEM`: the send cannot be queued). The remote's frames got through on every channel. What crowds channel 1
in the evening was not measured (the laptop's list showed no access point on channel 1, but it shows no phones or traffic; S15 had already seen channel 1 swing
from run to run). **Channel 13 adopted** (`esp32/common/radio.hpp`). Step D4 on channel 13 then measured better than step D4 on channel 1 in the morning:
commands 0.02 % missing, longest silence 63 ms, relay median 1.75 ms, worst 10.6 ms.

## The gateway joined to the Pi in its loop (2026-12-11)

The gateway now does everything in `loop()`, as the failsafe that measured good all afternoon: on each remote frame it sends one command at once, the Pi's latest
while the Pi is heard (else the failsafe's); with the remote silent for 100 ms it sends the Pi's latest every 30 ms, so the Pi keeps control without the remote.
To the Pi, it writes the latest truck and remote frames on a fixed 30 ms tick (only the latest is kept, so the Pi never reads a backlog). The separate send task
of 8c092c0 is gone. Tried and dropped on the way: a version with the radio and the Pi sides in two tasks (its radio side left the truck without commands for up to
700 ms even with no Pi; measured on channel 1, so not conclusive) and a "latest per sender" version that read the sender from the wrong byte of the frame.

Measured on channel 13 with the Pi (`trio_redo_2026-12-10/ch13_latest/`):
- `pi_bridge`, 60 s: steering round trip (remote, Pi, truck applies, back at the Pi) 115 measured, mean 38 ms, worst 62 ms; truck frames at the Pi 33.1/s,
  longest gap 62 ms, worst extra delay 33 ms; truck: commands about 32/s, longest silence 64 ms, no safe state, nothing refused.
- the safety core after a Pi restart, 60 s: core always in normal mode; truck: longest command silence 55 ms, no safe state, nothing refused; gateway: core
  frames missing 0, longest wait 46 ms. The author drove it and found the response good.
- Open: the gateway counted about 2 USB writes a second dropped for a full buffer ("dropped (USB full)"), so some frames never reach the core (it still saw
  97 %); and its count of frames from the Pi was below what `pi_bridge` wrote in one run. Not explained yet.

## The lights on the cluster (2026-12-11)

The cluster showed no lights: it read them from the truck's frame, whose `lights` byte is 0 (the truck obeys and reports no lights, decided at step G). The safety
core decides the lights (`body_controls`) and now also publishes what its last command asks for, in a new slot of its region (`lights`, region version 12): the
indicators and beams from the command's `body` bits, the brake lamp while it brakes, the hazard lights from its flag, in the drive state's light bits. The cluster
shows the truck's reported lights together with these while the report is fresh (under 1 s): what was commanded, not what was confirmed. Its indicators now blink
while on, at the hazard lights' 400 ms. `state_dump` prints the commanded lights. Checked by tests (core: the mapping; cluster: shown when fresh, hidden when old,
the blink) and on the Pi with the image built from this tree; seen right by the author on the cluster.
