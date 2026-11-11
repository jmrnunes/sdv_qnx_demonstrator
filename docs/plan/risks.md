# Risk register (draft)

Status: draft, 2026-11-05. Updated when a check is done.

The rule: **nothing is known until it has been checked in this project.** Prior
experience and documentation make a risk less likely to hurt, but they do not remove
it. Every item that has not been done here, and for which nothing was found online, is
a risk. Each risk gets a check with a time box and a fallback, so a failed check costs
days, not weeks. The plan in [milestones.md](milestones.md) runs the risky items first.

How much we know about an item:

| Label | Meaning |
|---|---|
| Verified here | Done and checked in this project |
| Not yet checked here | Believed to be feasible from general engineering knowledge; not tested in this project |
| Documented | A source says it works; nobody here has tried it |
| Unknown | Nothing found, and not done |

| ID | Risk | What we know | Check and time box | Fallback |
|---|---|---|---|---|
| R1 | QNX SDP 8.0 does not boot with the hypervisor on the Pi 4, or the board cannot be recovered when something hangs | Not yet checked here | Boot QNX, then the hypervisor and one guest, with the UART debug probe attached. 3 days | Read the QNX hypervisor documentation and ask on the QNX forum; run the safety core in plain QNX without the hypervisor first |
| R2 | A Linux guest cannot read the safety core's shared region, or the access traps. The hypervisor's shared-memory handshake region is a register-style window (see `qvm/guest_shm.h` in the SDK), so bulk or vectorised accesses may fault | Not yet checked here; SDK header read | Read the region from a Linux guest using scalar accesses only. 2 days | The Linux guest reads a copy that a small QNX process publishes |
| R3 | The shared region cannot be made read-only for its consumers, or a consumer can still write to it | Unknown | Try a read-only mapping from a QNX guest and from the Linux guest and attempt a write. 1 day | Consumers get copies; the single writer keeps the master region |
| R4 | The two screens (7 inch 1024 x 600 cluster, 10.1 inch 1280 x 800 touchscreen) do not both work under QNX on the Pi 4: the two display outputs, the 10.1 inch panel's HDMI mode, or its touch controller | Documented (Screen and the Pi 4 graphics configurations exist in the SDK). Verified here only that one display takes a non-default mode, with a 2560 x 1080 monitor standing in ([S03](../studies/S03_display_ultrawide_vs_two_screens.md)); neither panel, both screens together nor touch has been seen working | Check the 10.1 inch panel's HDMI mode and touch controller first; then `gles2-gears` on one output, then both outputs together with the cluster and the infotainment as separate windows. Undo the forced 2560 x 720 mode on the Pi before testing. 3 days | Cluster only on the first screen, with the infotainment as a second window on the same panel; touch handled by a separate input device |
| R5 | The gateway ESP32 over USB: the serial driver does not support the chip, or opening the port resets the board | Not yet checked here | Open the port from the Pi and check the firmware keeps running. 1 day | Use the board's second UART through a separate USB-UART adapter |
| R6 | One ESP32 cannot play two units (vehicle and remote) over ESP-NOW with separate counters and timing | Unknown | Send both streams alternately and check the gateway receives both with correct identifiers. 1 day | Two injector boards |
| R7 | The custom vehicle board, or its wiring, fails or is late | Unknown | Order early; bench test each device on the pin plan. 1 week for parts and assembly | Perfboard with plug connectors; a bench harness instead of the truck for some tests |
| R8 | The rotating lidar with its slip ring and the Pico reader does not give usable data | Unknown | Bench spike first: the ESP32 reads the Pico, with two VL53L0X sensors, over I2C. Then spin the mount and log the distances. 3 days | Ultrasonic corner sensors only; the lidar becomes a later extra |
| R9 | The fault hooks and the injection log in flash disturb the real-time behaviour, or the records are lost on power loss | Unknown | Measure the write time in a low-priority task; cut power during a write. 2 days | Log over serial to a laptop |
| R10 | The safety core's checks (identifier, counter, timestamp, check value) cannot meet the time budget on the Pi | Unknown | Measure on the target with a stream of frames. 2 days | Lower the message rate; simplify the check value |
| R11 | Chaos runs on the track find failures that cannot be reproduced | Unknown | Log the seed and replay the saved scenario on the bench. During the test phase | Judge replays from the logs, not from the outcome |
| R12 | The video cannot be finished: music rights, footage, or time | Documented | Decide the music by 22 November; shoot after 29 November | A licensed or original track; a shorter edit |
| R13 | There is too little time for the whole scope | Unknown | Review the plan weekly against the milestones | Cut the extras first: the simulator, the extra middleware, the lidar, the remaining scenarios |
| R14 | The I2C link between the ESP32 (master) and the Pico (slave) is unreliable: clock stretching, timeouts, noise from the motors, a lost frame counter or a bad check value | Unknown | Bench spike with the final wiring: the Pico serves a register map with a frame counter and check value, the ESP32 polls it at 400 kHz, and the ESP32 resets the Pico on its reset line. Count errors over an hour, then repeat with the traction motor running. 2 days | A UART link between the two, on the ESP32's spare pins 32 and 33 |
| R15 | The control commands from the Linux guest (rear steering angle, at a control rate) flood, starve, block or mislead the safety core | Unknown | Flood and garbage test: write at the maximum rate, with stale, repeated, out-of-range and frozen values; measure the core's cycle time, deadline misses and that the envelope check always wins. 2 days | Linux commands become advisory: the core applies a speed-dependent gain map itself and ignores the Linux value |
| R16 | The rear-steering assist law is not stable or useful in the time available | Unknown | Log manual driving first with a regular RC set and a passive logger, fit a speed-dependent gain map offline, then try it on the truck at low speed with the envelope limits on. 1 week | Gain map only (no yaw damping), or fully manual rear steering with the envelope still enforced |
| R17 | The round trip through Linux is too slow for the rear-steering control (the vehicle to the core, to Linux, back to the core, to the vehicle, over the radio) | Not yet checked here; the Linux hop is not measured | Measure the round-trip latency and its jitter with a test message. A feedforward map tolerates tens of milliseconds, a yaw-damping loop may not. 1 day | Feedforward map in Linux, yaw damping in the vehicle firmware |
| R18 | Motor and servo current spikes reset the ESP32, corrupt the I2C bus or overload the traction driver | Not yet checked here; the motor's running and stall current is not measured here | Run the real motor and servos from the real battery: start, reverse, stall; log resets and bus errors; measure the currents. 2 days (check listed, not planned) | Suppression capacitors, separate rails, a driver with a higher rating |
| R19 | The vehicle takes too long to reach its safe state when the radio link is lost | Not yet checked here | Cut the link at a random moment and time it from the last good frame to the stopped truck; repeat with the gateway power cut. 1 day (listed, not planned) | Shorter timeouts; a lower speed limit |
| R20 | The emergency-braking law does not stop the truck in time: the surface has little grip, and scaled and real dimensions are mixed up | Not yet checked here | Tune on a surface with good grip, with brake pressure proportional to the distance; state in every interface value whether it is the truck's or the scaled one. 3 days (listed, not planned) | A lower speed limit; braking claims limited to the tested surface |
| R21 | The speed encoder on the gearbox shaft aliases, or its direction reading fails | Documented; the place for it is known, not fitted | Fit the AS5600 and magnet and compare with a hand-measured speed. 2 days (listed, not planned) | A second sensor on a wheel |
| R22 | The USB audio device does not play warning sounds over music under QNX 8.0 | Not yet checked here | Play a warning over a music stream on the Pi 4. 1 day (listed, not planned) | The warning comes from a buzzer driven by the core |
| R23 | A fresh clone cannot build and boot for QNX 8.0 from the README instructions | Not yet checked here (image building in QEMU is documented in the author's own course) | Clone into an empty directory with only the SDK, build, and boot in the `mkqnximage` QEMU target; then build for aarch64le. 2 days | Instructions per step, with the SDK version pinned |

Out of scope on purpose (future work, see the README): a standards-based middleware
bridge, a simulator in place of the truck, a test farm.
