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
