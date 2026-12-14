# S15: The radio between the gateway, the remote and the vehicle

Status: measured 2026-12-08 and 2026-12-09 on the bench; the one-frame vehicle protocol is decided and **not yet built** (see Decision). Built since, in the trio redo ([S17](S17_trio_redo.md)).

## Hypothesis

The truck felt about one second late and fell into its own safe state (brake and hazard lights) by itself. Hypotheses weighed, in the order they were tried: the neighbouring
Wi-Fi networks, the I2C devices, the frame length, the three senders sending at the same moments, the ultrasonic readings, the Pi chain. Only the ones measured below are
claimed.

## Test

Three ESP32 boards (gateway, remote, vehicle) side by side on one USB expander, ESP-NOW broadcast on channel 1, 30 ms between a board's frames. Each board counts what it hears of
the other two by the sender's own frame counter (missing frames), the longest silence and the silences over 500 ms. The first 30 s of every capture are left out; most phases ran
3 minutes. The sender's own send report always says "delivered" for a broadcast, so loss can only be seen at a receiver. Firmware used: a radio lab (every parameter changeable
over the console: period, length, frame format, decode place, sender as a task, bandwidth, transmit power, channel), the real frames of a stopped vehicle, then the real remote
firmware, then the vehicle built up step by step (S16). Logs and the lab are not in the repository.

## Result

1. **The Wi-Fi modem's power save was never switched off** in the radio start-up (`esp_wifi_set_ps(WIFI_PS_NONE)` was missing). With it on, the gateway's frames to the radio went out
   about 25 % of the time; with it off, about 99 %. Fixed in `esp32/common/radio.cpp` (the channel is also set with the promiscuous toggle).
2. **The vehicle board sent 83 frames a second** (state, motion and drive in separate frames). Above about 60 a second the radio lost frames every few seconds: 83 a second gave 15 and 5
   stale episodes in 2 minutes, 58 a second gave none in 4 minutes, 33 a second about one. The bench firmware now sends 58 a second. After this the lights felt immediate.
3. **Screening, 3 minutes each, all links together** (the baseline drifted upward through the evening, 2.65 to 4.28 %, and later gave both 6.41 % and 0.43 % for the same setup):

   | Changed | Missing |
   |---|---|
   | prime-number periods (23, 29, 31 ms) | 2.73 % (no effect) |
   | sender as a FreeRTOS task | 3.12 % (no effect) |
   | the vehicle's frame 11 bytes instead of 37 | 1.60 % |
   | plain packet, no CRC | 1.20 % |
   | transmit power 8 dBm | 1.99 % |
   | all periods 60 ms | 0.09 % |
   | 20 MHz bandwidth | 0.97 %, 1.44 %, 0.48 % |
   | channel 13 (40 MHz or 20 MHz) | 0.01, 0.06, 0.09, 0.12, 0.19 % |
   | channel 13, 50 and 67 frames a second each | 0.14 % and 0.24 % |
   | 24 Mbit/s ESP-NOW rate, a pacer in the gateway | worse, no help (both dropped) |

4. **With the real frames, one run per channel (225 s):** channel 1 lost 0.56 to 1.17 % per link, channel 13 0.06 to 1.69 %. No clear difference, so channel 1 was kept. What makes channel 1
   swing from run to run is **not established**; neighbouring networks on channel 1 were seen and would fit, but that was not shown.
5. **The real remote** (controls build) gave 1.46 and 1.47 % missing at the gateway and the vehicle, longest silence 95 ms, none over 500 ms.
6. **The vehicle with lights, servos, motor, speed, battery, motion, the display and four corners running** (S16), 225 s: the vehicle hears the remote with 0.64 % missing and the core's
   commands with 0.41 % (longest silences 88 and 96 ms); the gateway hears the remote with 0.07 % and the vehicle with 1.10 % (123 ms). No silence over 500 ms. Before the fixes the same links lost
   2.7 to 6.4 %, with silences over 450 ms. The time from a command arriving at the vehicle to its outputs being written went from 1.5 ms (worst 23) to 3.0 ms (worst 46) as these were added; the cause was not looked for.
7. **The real chain on the Pi 4** (gateway with the plain firmware, safety core, auditor), 261 s: the remote's frames accepted 8,409 (about 32 a second), **6 missing (0.07 %)**, never older
   than 31 ms; the core sent 8,140 commands, none failed. The vehicle's combined test frame (type 7) was refused as "type not known for the unit" 7,073 times, so the core stayed in "vehicle stale".

## Decision

- Power save off, in the shared radio start-up. Kept.
- Channel 1 kept. (Changed to 13 on 2026-12-11, after channel 1 failed on the evening of 2026-12-10: [S17](S17_trio_redo.md).)
- **One frame per sender per period, everything at once** (the owner's decision, 2026-12-08): the vehicle sends state, motion and drive state in one frame (37 bytes of payload plus a byte
  saying which parts are usable, 38 of the 48 allowed). Several frames per sender only make sense with several control units. Not built in the core, the injector and the docs yet: a first half
  (constants, `vehicleFrame()`, one frame per period in the simulated node, the core's constants) is kept as a patch outside the repository, since the core's parsing and the injector tests
  that silence one part (tests 12, 13, 14, 37, 58) have to be reworked together.

## Superseded by

Nothing yet.

## Later test

- The same captures with the core in the loop once the one-frame change is in: compare the numbers above (item 6 and 7) with the vehicle's frames going through the Pi.
- Where the remote's boot takes about 30 s, why it sometimes sent fewer frames than the others in a phase, and why two links showed identical missing counts in two phases: all unexplained.
