# ESP32 firmware

Status on 2026-12-04: **the gateway and the fault injector work over the radio with the Pi (63 tests, [fault_injection.md](../docs/architecture/fault_injection.md)).
The vehicle and the remote have first bench firmware** ([below](#vehicle-and-remote-on-the-bench-2026-12-04)): they work with the Pi on the table, with the speed
made up and the remote's controls typed. The firmware for the driving truck and for the wired remote does not exist. The dated sections below are the record of how the gateway's path was brought up; the simulated
vehicle and remote have since changed to full-size values, a motion frame and a 30 ms period ([link_frame.md](../docs/architecture/link_frame.md)).

Arduino framework on PlatformIO (Arduino-ESP32 2.0.17, platform `espressif32@7.0.1`), forced to C++17. The frame code is shared with the QNX side
(`sdv_common_components/link/`, [link_frame.md](../docs/architecture/link_frame.md)); nothing else is shared yet.

| Folder | What it does |
|---|---|
| `gateway/` | Relays every radio frame to the Pi over USB (COBS and a zero delimiter), unchanged and unchecked. Builds its own status frame (unit 0, type 16: frames queued, dropped for a full queue, dropped for a full USB buffer) once a second, so the Pi can tell a silent vehicle from a dead gateway. Never prints text on the USB port. LED: on for 1 s after a successful start-up check, a fast blink for ever if the check or the radio start failed. |
| `fault_injector/` | The second board, used only for fault injection (called the dummy vehicle until 2026-11-27). It stands in for the vehicle and the remote over ESP-NOW: it sends a simulated vehicle (unit 1, its one frame, type 1) and remote (unit 2, type 3) and obeys the safety core's drive commands that come back. Its console has a menu in colour from which tests set what the two report and damage, repeat, delay or hold back their frames for a few seconds; it judges the safety core's commands and prints a report; `injector_console.py` shows it on the laptop and saves the report ([quick start](fault_injector/README.md), [fault_injection.md](../docs/architecture/fault_injection.md)). The LED is on while commands arrive in time. |
| `vehicle/` | The vehicle board. `-e bringup` tries each device by hand; `-e bench` is the vehicle on the table ([below](#vehicle-and-remote-on-the-bench-2026-12-04)). The traction motor is held off in both. |
| `remote/` | The remote. `-e bench`: the driver's demands are typed on its console. `-e controls`: steering, throttle/brake and the gear lever are read from the ADS1115 ([below](#remote-controls-2026-12-06)). |
| `common/` | `radio.hpp/.cpp` (ESP-NOW on a fixed channel, to everyone), `radio_queue.hpp` (received packets from the Wi-Fi task to the main loop), `relay_rx` (frames in the gateway's USB input), `sim_signals` (the made-up signals and the model vehicle), `sim_node` (the sender of those signals, with the fault injector of `../injection/`, shared by the fault injector and the gateway's simulation build) and `strict_flags.py` (applies the project's strict warnings to the shared frame code only). |

Build and flash (the board on the laptop): `cd esp32/gateway && pio run -t upload --upload-port /dev/ttyUSB1`. See what the gateway sends:
`stty -F /dev/ttyUSB1 921600 raw -echo; cat /dev/ttyUSB1 | <build>/frame_dump` (the gateway runs at 921600 since 2026-12-10) (build it with `sdv_common_components/link/build_selftest.sh`). On the laptop (Linux)
opening the port resets the board, so the first frame or two are missed; on the Pi see the section below.

## Vehicle and remote on the bench (2026-12-04)

Both boards are test equipment standing in for a vehicle set, so there is no production variant of them. They send the message types in use today
([link_frame.md](../docs/architecture/link_frame.md)), not the newer draft set of [vehicle_api.md](../docs/architecture/vehicle_api.md). The injector board must
be off while they are on: both speak as the vehicle and the remote. Build and flash: `cd esp32/vehicle && pio run -e bench -t upload --upload-port <port>`, the
same in `esp32/remote`; console: `pio device monitor` (opening it restarts the board).

**Vehicle, `bringup`** (`help`): `scan` and `check` (both I2C buses; what can be judged without a person), `sensors`, `watch`, `light`, `servo`, `beep`, `display`.

**Vehicle, `bench`:** real are the two front distances (each the middle of its last five readings, since stray echoes were seen; a real change is passed on two readings late; sent at the model's
scale), the battery voltage when a pack is on the monitor (shown as a fuel gauge that warns, caps the throttle and at last stops the motor drive:
[driver warnings](../docs/architecture/driver_warnings.md#4-the-vehicles-low-battery-since-2026-12-05); `battery <volts>` pretends a voltage, `battery real` ends
that), and on request the motion sensor (`motion sensor`; its axes against the vehicle's are assumed).
Made up are the speed and what follows from it, by the model of the injector board, driven by the core's commands; the rear corners report nothing there, and the model's own obstacle and fault warnings are not
sent. The
display shows the distances, the voltage, the speed and the core's command. The brake, indicator and reversing lights follow the command; the two steering
servos only after `servos on` (their middle, travel and directions are not calibrated).

**Remote, `bench`** (`?`): `t`, `b`, `s`, `g p|r|n|d`, `hazard`, `horn`, `rally`, `joy up|down|fwd|back` (one push of the joystick), `stop`.

## Remote controls (2026-12-06)

`cd esp32/remote && pio run -e controls -t upload --upload-port <port>`. Pins: [remote_pinout.md](../docs/hardware/remote_pinout.md) (the ADS1115 has SDA on 22 and SCL on 21;
the plan had them the other way and the wires on the table were not). The four potentiometers are on the ADS1115: A0 steering, A1 throttle and brake (one trigger, rest
in the middle), A2 gear lever, A3 steering trim. Each reading is the average of the last 8; the ADS1115 is read without waiting (475 readings a second, each input converted twice and
the second result kept), so the radio frames keep their 30 ms. The console still takes `?`, `inject` and `release`; `?` also shows what each control reads. Typed demands are
overwritten by the controls.

What was read on 2026-12-06, in raw counts of the +/-4.096 V range (0.125 mV), is in `remote/src/control_mapping.hpp`, with the dead bands, the margin and the
length of the average, which are chosen, not measured:

| Control | Rest | Ends |
|---|---|---|
| steering | 13184 (1.648 V) | 6576 full right, 18528 full left; each side has its own scale |
| throttle / brake | 12864 (1.608 V) | 10000 throttle, 15952 brake (the first was taken for throttle: it was the first move) |
| gear lever | | P 13408, R 16336, N about 19440, D 22496; the borders half way between, so no reading between P and D is undefined |

A control that reads beyond its span (a wire off reads about 0.6 V) or has not been read for 250 ms asks for nothing: no steering, no throttle and no brake; the gear stays
as it was. A new gear counts only once the averaged lever has stayed in its zone for 150 ms. The trim goes in the demands frame (byte 5, since 2026-12-06; the core limits its effect to 10 % of the steering range). Measured on 2026-12-06: the potentiometer reads from 0 to the rail (26336), its rest was 13952 to 14240 (15120 to 15470 in the sessions before: it moves by about 1 % between sessions), so `control_mapping.hpp` has the centre at 14100 and the ends at 0 and 26336, and every reading is a trim: a wire off cannot be told from it, and the 10 % limit bounds the harm. Left is the low reading, from the order of the moves only. The `bench` build takes `trim <-100..100>` on the console. Nothing on the vehicle uses the trim when the core is away: the direct remote-to-vehicle mode is not built.
Native test: `esp32/remote/build_selftest.sh` (the mapping, the borders, the hold time, the average and the link states and LED colours; the hold time was shown to matter by setting it to zero, which
made the test fail). With the Pi in the loop (2026-12-07, from the card): it saw steering, throttle, brake, trim and the gears move with the controls. The RGB LED shows what the remote hears (`link_watch.hpp`): red when the vehicle is not heard, yellow when only the vehicle is, green when the vehicle and the safety core are; it cannot tell whether its own frames arrive (a broadcast has no acknowledgement). Seen on 2026-12-07 on the LED: red with the vehicle off, green with the vehicle on, yellow with the gateway unplugged from the Pi, green again when plugged back. Not done: the joystick and its press in this firmware (the probe read them; there is no recentre button).

**Sensors on the table:** the left front sensor once reported 17 cm in about one reading in six until the space in front of the sensors was changed; the cause
was not established.

**Fault injection from either board** (`inject <test>`, `release`; `run` on the vehicle):
[fault_injection.md](../docs/architecture/fault_injection.md#injection-from-the-vehicle-and-remote-boards-2026-12-04).

**Wiring notes from the bench:** the battery monitor measures the voltage between its VIN- terminal and ground: for voltage only the pack's positive goes to
VIN- and its negative to the common ground, never across the two terminals. The motion sensor board answers as an MPU-6500.

**Found on the bench:** the second board used as the remote lost or delayed most of its radio messages in its first place on the table and worked after it was
moved (the cause beyond its position was not established). That showed a fault of the safety core, since fixed ([safety core](../qnx/safety_core/README.md)).
One USB port of the laptop gave protocol errors with one board; plain text still passed, flashing did not.

## Warnings

The shared frame code is compiled with the project's full strict set as errors (`-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
-Wold-style-cast -Werror`), checked with the ESP32 compiler's flags on 2026-11-20. The firmware's own files get `-Wall -Wextra -Werror` only: the
vendor's headers (`WString.h`, the FreeRTOS macros) do not pass the stricter set. The xtensa GCC 8 found a sign conversion in the CRC that the laptop's
newer GCC did not; it is fixed.

## Gateway, Pi to radio (2026-11-22)

The gateway now also reads the USB port: frames the Pi writes (the safety core's drive commands, unit 3) are found in the byte stream (`common/relay_rx.hpp`: the zero delimiter and the COBS
wrapping, nothing inside is looked at) and sent over the radio unchanged, to the vehicle, which checks them itself. Its status frame grew to 28 bytes: frames received from the Pi, sent on,
dropped, and the milliseconds since the last frame from the Pi (the core's commands are its heartbeat). Compiled and tested on the laptop (the assembler and the whole loop). On the board, with the core running on the laptop: the gateway received the commands (479 in 28 s) and the simulated vehicle obeyed them;
it counted 295 of those 479 as dropped, i.e. the radio refused to send them (no vehicle was listening; the cause was not found, the error code of `esp_now_send` was not read). The count stopped growing early
(the refusals were in the first part of the run; later frames were sent on at 20 a second), and the same happened on the Pi (313). The radio leg of the answer is not shown to work: no vehicle received anything.

## Simulation build (2026-11-22)

`pio run -e gateway_sim -t upload` builds the same firmware plus, in the gateway's USB output, a simulated vehicle (unit 1, types 1 and 2) and remote (unit 2, type 3) from `common/sim_node.hpp` (the signals from `common/sim_signals.hpp`), every 50 ms (the drive state every 100 ms). The simulated vehicle is a small closed-loop model (`SimVehicle`): it obeys the drive commands the Pi sends back (speed follows throttle and brake, the gear changes only at a standstill) and puts itself in a safe state
(brakes, hazard lights) if no command arrives for 500 ms. Development only: the
production environment (`-e gateway`) contains none of this code (checked on 2026-11-27: no `sdv::sim` symbol in its firmware, 14 in the simulation one). The frames are written straight to the port, so the radio path
is not exercised. Compiled for both environments (2026-11-22). Flashed to the gateway board the same day and read on the laptop for 8 s: 160 vehicle-state frames, 79 drive-state frames, 159 remote frames
and the gateway's status once a second (the 2:1:2 rate), one counter per unit, and no frame refused after the first bytes (the start-up text after the reset arrives first and is refused, 2009 times
in that capture, all before the first good frame). Then read on the Pi through `devc-serusb` and the safety core (see `qnx/safety_core/README.md`): 51 frames a second, none missing and none refused in steady state.

**Production build on the laptop (2026-11-27).** Read continuously for 30 s, after the first 10 s the port gave the status frame once a second and nothing refused, with
all counters at zero (nothing sent by radio, nothing from a Pi). Reads started after the port had been closed for a while began with many repeated or broken bytes,
as seen on the Pi (below), so that effect is not specific to the QNX driver; its cause is not established.

## Radio path, first test (2026-11-27)

The gateway (production build) on the Pi's USB port, the second ESP32 (then called the dummy vehicle) powered from the laptop, both on the author's bench (distance not noted), the
Pi started from its card.

- **To the Pi:** the core went from its safe state (vehicle stale) to normal mode when the frames arrived. Over a 50 s window it accepted 2,499 frames, about 51 a second
  (30 of the vehicle, 20 of the remote, 1 of the gateway) with 2 missing; 5 missing of 5,726 since the sender started. State ages 12 to 17 ms in the samples. The gateway
  dropped none for a full queue or a full USB buffer. Where the missing frames were lost was not determined.
- **To the vehicle:** the gateway passed all 11,105 commands to the radio with none refused. The second board's console showed 869 commands after 2,180 frames sent, about
  the 20 a second that the core writes, none of its own frames refused by the radio, and the model vehicle out of its safe state, its speed changing.
- The refusals of about 300 commands seen on 2026-11-22, with no vehicle listening, did not occur, neither with the sender nor before it was powered.
- Reading the sender's console started with a large amount of repeated text, as with the gateway's port; a second read, with the port settings already made, was clean.

## Not done

The final message set ([vehicle_api.md](../docs/architecture/vehicle_api.md) section 5), the vehicle and remote firmware, their fault hooks, and an injection log on the injector board. On the radio: range, loss under load, several senders, and a long run.

## On the Pi (2026-11-20)

The gateway on a Pi USB port is seen as the CP2102 (10c4:ea60); `devc-serusb -b921600 -d vid=0x10c4,did=0xea60` creates `/dev/serusb1` and
`cat /dev/serusb1` gives the gateway's status frames, which decode with `link/frame_dump` (counters in order, 1 s apart). The driver was started by hand
from `/tmp` (the host image built by `make_host_ifs.sh` now carries it and starts it at boot, `qnx/hypervisor/README.md`; booted from the card on 2026-11-27). **Opening the port: not settled.** On 2026-11-20 an open was followed by a counter restarting at 1 and by the chip's start-up text, which the decoder
refuses. On 2026-11-22, in three opens in one session (the driver started, a first read, a hold, a second read), the counter kept counting across all
of them (first frame 2795 at a board time of 2796 s, about the time since the Pi's power-up), so none of those opens reset the board. The first read began with 266 bytes
refused as bad encoding, a repeating pattern that looks like start-up text at a different speed; where it was held until the first read is not
established. So the safety core's link driver must open the port once and keep it open, and must treat an initial refusal as normal; whether an open
can reset the board stays open until it is reproduced or ruled out (the reset reason in the status frame would settle it). No stty on the image: the capture worked
without setting raw mode, but the port settings were not examined, so the line discipline may still alter bytes on a long run.

**Seen once, cause unknown (2026-11-21):** with the port left open and unread for about two minutes, the first `cat /dev/serusb1` afterwards returned counters 0 to 69 in order, a jump to 118, then frame 119 once and frame 120 about 1,185 times (identical bytes, including the timestamp), 1,261 frames in all and none refused. The gateway sends each frame once, so the repetition arises between the USB port and the reader (the driver, or the port settings: raw mode was never set). A second read right after was normal (counters 126 to 152 in order). **Reproduced on purpose (2026-11-22):** the port opened and read continuously for 120 s gave 123 frames, counters in order, no repeat and no gap (after
the 266 refused start bytes). Then the port was held open and unread for 150 s and read for 15 s: it returned 70 frames in order (2918 to 2987, the oldest), a
jump to 3068, then three frames repeated 303, 877 and 920 times (2,183 frames in 15 s, none refused). The pattern points at the driver's input buffer
after it overflowed, not at the gateway (which sends one frame per second); this is a reading of the evidence, not a diagnosed cause. The safety
core's counter check rejects such repeats, its link driver must read continuously so that the buffer never fills, and a high rate of repeated frames
is itself a sign of a link fault to report. Captures and the script: `~/claude_tmp_files/qnx-hackathon-v1/pi_link/run_2026-11-22/` (not in the repository).
