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
`stty -F /dev/ttyUSB1 115200 raw -echo; cat /dev/ttyUSB1 | <build>/frame_dump` (build it with `sdv_common_components/link/build_selftest.sh`). Opening the port
resets the board, so the first frame or two are missed.

## Warnings

The shared frame code is compiled with the project's full strict set as errors (`-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
-Wold-style-cast -Werror`), checked with the ESP32 compiler's flags on 2026-11-20. The firmware's own files get `-Wall -Wextra -Werror` only: the
vendor's headers (`WString.h`, the FreeRTOS macros) do not pass the stricter set. The xtensa GCC 8 found a sign conversion in the CRC that the laptop's
newer GCC did not; it is fixed.

## Not done

The reverse direction (Pi to radio), the real signal payloads, the vehicle and remote firmware, fault hooks and the injector. The radio path (needs a second ESP32 running `dummy_vehicle`).

## On the Pi (2026-11-20)

The gateway on a Pi USB port is seen as the CP2102 (10c4:ea60); `devc-serusb -b115200 -d vid=0x10c4,did=0xea60` creates `/dev/serusb1` and
`cat /dev/serusb1` gives the gateway's status frames, which decode with `link/frame_dump` (counters in order, 1 s apart). The driver was started by hand
from `/tmp` (the host image built by `make_host_ifs.sh` now carries it; that image is not on the card yet). **Every open of the port resets the
board**: the counter restarts at 1 (timestamp about 2 s) and the chip's start-up text arrives first, which the decoder refuses as too long. The safety
core's link driver must open the port once and keep it open, and must treat that first refusal as normal. No stty on the image: the capture worked
without setting raw mode, but the port settings were not examined, so the line discipline may still alter bytes on a long run.

**Seen once, cause unknown (2026-11-21):** with the port left open and unread for about two minutes, the first `cat /dev/serusb1` afterwards returned counters 0 to 69 in order, a jump to 118, then frame 119 once and frame 120 about 1,185 times (identical bytes, including the timestamp), 1,261 frames in all and none refused. The gateway sends each frame once, so the repetition arises between the USB port and the reader (the driver, or the port settings: raw mode was never set). A second read right after was normal (counters 126 to 152 in order). Not reproduced on purpose yet. The safety core's counter check would reject such repeats, and its link driver must read continuously.
