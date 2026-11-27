# ESP32 firmware

Status: **gateway and dummy vehicle written 2026-11-20; both build; the gateway is flashed on the board meant for the Pi and its USB output was read on
the laptop; the dummy vehicle is built but not yet flashed, so the radio path is not tested.**

Arduino framework on PlatformIO (Arduino-ESP32 2.0.17, platform `espressif32@7.0.1`), forced to C++17. The frame code is shared with the QNX side
(`sdv_common_components/link/`, [link_frame.md](../docs/architecture/link_frame.md)); nothing else is shared yet.

| Folder | What it does |
|---|---|
| `gateway/` | Relays every radio frame to the Pi over USB (COBS and a zero delimiter), unchanged and unchecked. Builds its own status frame (unit 0, type 16: frames queued, dropped for a full queue, dropped for a full USB buffer) once a second, so the Pi can tell a silent vehicle from a dead gateway. Never prints text on the USB port. LED: on for 1 s after a successful start-up check, a fast blink for ever if the check or the radio start failed. |
| `dummy_vehicle/` | Sends made-up vehicle state (unit 1, type 1: four distances, a speed, a valid flag; all functions of the time) 20 times a second over ESP-NOW, to test the link before the real vehicle exists. Console on USB at 115200. |
| `common/` | `radio.hpp/.cpp` (ESP-NOW on a fixed channel, to everyone) and `strict_flags.py` (applies the project's strict warnings to the shared frame code only). |

Build and flash (the board on the laptop): `cd esp32/gateway && pio run -t upload --upload-port /dev/ttyUSB1`. See what the gateway sends:
`stty -F /dev/ttyUSB1 115200 raw -echo; cat /dev/ttyUSB1 | <build>/frame_dump` (build it with `sdv_common_components/link/build_selftest.sh`). On the laptop (Linux)
opening the port resets the board, so the first frame or two are missed; on the Pi see the section below.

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

`pio run -e gateway_sim -t upload` builds the same firmware plus, in the gateway's USB output, a simulated vehicle (unit 1, types 1 and 2) and remote (unit 2, type 3) from `common/sim_signals.hpp`, every 50 ms (the drive state every 100 ms). The simulated vehicle is a small closed-loop model (`SimVehicle`): it obeys the drive commands the Pi sends back (speed follows throttle and brake, the gear changes only at a standstill) and puts itself in a safe state
(brakes, hazard lights) if no command arrives for 500 ms. Development only: the
production environment (`-e gateway`) contains none of this code (checked: no `sdv::sim` symbol in its firmware, seven in the simulation one). The frames are written straight to the port, so the radio path
is not exercised. Compiled for both environments (2026-11-22). Flashed to the gateway board the same day and read on the laptop for 8 s: 160 vehicle-state frames, 79 drive-state frames, 159 remote frames
and the gateway's status once a second (the 2:1:2 rate), one counter per unit, and no frame refused after the first bytes (the start-up text after the reset arrives first and is refused, 2009 times
in that capture, all before the first good frame). Then read on the Pi through `devc-serusb` and the safety core (see `qnx/safety_core/README.md`): 51 frames a second, none missing and none refused in steady state.

## Not done

The reverse direction (Pi to radio), the real signal payloads, the vehicle and remote firmware, fault hooks and the injector. The radio path (needs a second ESP32 running `dummy_vehicle`).

## On the Pi (2026-11-20)

The gateway on a Pi USB port is seen as the CP2102 (10c4:ea60); `devc-serusb -b115200 -d vid=0x10c4,did=0xea60` creates `/dev/serusb1` and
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
