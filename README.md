# SDV QNX Demonstrator

A generic software-defined-vehicle (SDV) software platform on **QNX 8.0**, designed
from safety requirements and built for the
[QNX Global Hackathon](https://qnx.devpost.com/), category **Automotive & Mobility**.

> **Status on 2026-12-14.** The whole chain runs and drives: a remote, a gateway board and an RC truck (ESP32 boards on a 2.4 GHz radio), with a
> Raspberry Pi 4 on QNX 8.0 in the loop. On the Pi, under the QNX Hypervisor: the **safety core** (link checks, safe state, gear guard, emergency braking
> as a staged response from the stopping distance, rear-steering stability control, cruise control that holds the driver's throttle, lights, steering trim),
> an auditor, a partition guardian (which tells the auditor of each restart by QNX message passing), the instrument cluster, warning sounds, a resource
> manager that shows the vehicle state as read-only files (`cat /dev/sdv/vehicle`), and a Linux **infotainment guest** (music, an attitude display, a
> rear-steering mode, cruise control's buttons and a hazard button), which only proposes to the core. A fourth ESP32 board stands in for the vehicle and the
> remote and runs **63 fault injection tests: all pass** ([latest report, 2026-12-14](docs/safety/results/injection_report_2026-12-14_native_ipc.md); 50 of the
> first 58 before the fixes, branch `before-fixes`). A build of the real truck's firmware runs 40 of them while it is driven; it is kept on its own branch,
> out of `main` on purpose ([why](docs/architecture/fault_injection.md#injection-on-the-real-truck-kept-on-its-own-branch)). Driven on
> the stand and on the ground by the author; most thresholds are still guesses, and the safety analyses are unreviewed drafts.
> Nothing here is certified or safe for use on a vehicle.

**On this page:** [end result and state](#the-end-result) · [build and try it](#build-and-try-it) · [where QNX is used](#where-qnx-is-used) · [goal](#1-goal) · [functions](#4-what-the-software-does) · [architecture](#5-platform-and-intended-architecture) · [tests](#7-test-strategy) · [safety](#8-safety-process-and-its-limits) · [decisions](#9-key-decisions)

## The end result

What the demonstrator is meant to be at the submission, and how far each part is on **2026-12-14**.

```
  REMOTE   (ESP32: wheel, trigger,         VEHICLE   (RC truck, ESP32: motor, steering front and rear,
   gear lever, joystick, LED)               lights, range sensors, motion and speed sensors)
        \                                       /
         \______________ radio (ESP-NOW) ______/__________ FAULT INJECTOR (second ESP32, stands in
                                 |                          for the vehicle and the remote, runs the tests)
                          GATEWAY (ESP32)
                                 | USB
  +------------------------------v------------------------------- Raspberry Pi 4, QNX 8.0 -----------+
  |  QNX hypervisor host                                              Linux guest                    |
  |                                                                                                  |
  |  SAFETY CORE  --writes-->  shared vehicle state  --read-->        infotainment (10.1 inch touch) |
  |   frame checks, safe state, gear, drive command,    |             music, attitude, rear steering |
  |   emergency braking, rear-steering stability,       |                                            |
  |   cruise control, lights  <--------------------- requests ------- (cruise, rear angle, hazard)   |
  |                                                     |                                            |
  |  instrument cluster (7 inch) <----------------------+                                            |
  |  status files /dev/sdv/* <--------------------------+                                            |
  |   (resource manager)                                |                                            |
  |  auditor (read-only record)  <----------------------+             partition guardian (host       |
  |     ^                                                              process, watches the guest)   |
  |     +----------- notice of each restart (message passing) ----------------+                      |
  |  warning sounds                                                                                  |
  +--------------------------------------------------------------------------------------------------+
```

| Part | At the end | On 2026-12-14 |
|---|---|---|
| **Cockpit** | two screens behind one printed surround | done: both screens in the printed surround |
| **Instrument cluster** ([qnx/hypervisor](qnx/hypervisor/README.md)) | the live vehicle state and every warning of the safety functions, correct even if the infotainment fails | the live vehicle state, the remote's demand, telltales and messages of emergency braking, the stability control and cruise control, and the lights the core commands |
| **Infotainment** ([design](docs/architecture/infotainment_design.md)) | music with a visualiser, a vehicle attitude display, a log screen during fault tests, a rear-steering mode sent as a request | music with a visualiser; the attitude display on the vehicle's data (no heading); the rear-steering mode (opposite to the front up to 25 km/h, none from 40 km/h, set only in P); cruise control's button and view; a hazard button; in development builds the Logs screen with the fault injection's buttons and AEB ON/OFF. All of it only proposes to the core |
| **Warnings** ([rules](docs/architecture/driver_warnings.md)) | sounds from the QNX side that win over the music, telltales and messages | warning sounds from QNX with the music lowered, blinking telltales, a low battery; the safety monitor's loss and the braking override are not told |
| **Safety core** ([qnx/safety_core](qnx/safety_core/README.md)) | throttle, brake, gear, front and rear steering, warnings, lights, cruise control | frame checks, safe state (stale after 470 ms), gear taken over at standstill, drive command, indicators, beams and horn from the joystick, steering trim (20 %), the infotainment's rear angle applied while recent, cruise control holding the driver's throttle; driven with the truck |
| **Emergency braking** ([note](docs/architecture/emergency_braking.md)) | brakes for an obstacle ahead or behind, with a driver override, on the truck | a staged response from the stopping distance at the present speed: throttle eased from twice that distance, then the brake in proportion, full at the margin; measured deceleration and reaction time, halved as a margin; driven on the stand and on the ground |
| **Rear-steering stability** ([note](docs/architecture/stability_control.md)) | corrects oversteer with the rear wheels, understeer with the brake, on the truck | built, acts from 35 km/h and overrides the rear-steering mode; seen acting on the truck by the author (the rear wheels twitch when the vehicle turns a little while driving straight); its override of the rear-steering mode not tried with the truck; most thresholds guessed |
| **Auditor** ([note](docs/architecture/auditor.md)) | an independent record of what the core did, kept on the card | built, limited, run on the Pi |
| **Partition guardian** ([qnx/guardian](qnx/guardian/README.md), [design](docs/architecture/partition_guardian.md)) | keeps the Linux guest inside its limits and contains it | first version: restarts a guest that stops drawing or exceeds its processor budget, gives up after three restarts and tells the driver; tells the auditor of each restart by QNX message passing; floods not covered |
| **Link** ([frame](docs/architecture/link_frame.md), [interface](docs/architecture/vehicle_api.md)) | limp modes in which the vehicle obeys the remote | frames with counter, time and check value over radio and USB; when the core is silent for 500 ms the gateway turns the remote's frames into the drive command |
| **Gateway board** ([esp32](esp32/README.md)) | relays the radio, tells the vehicle when to follow the remote | relays the radio and the USB on a 30 ms tick; the failsafe above; steering round trip through the Pi 38 ms mean, 62 ms worst |
| **Vehicle** ([architecture](docs/architecture/vehicle_architecture.md), [pins](docs/hardware/vehicle_pinout.md), [boards](docs/hardware/pcb/README.md)) | the RC truck driven through the safety core, with its own safe state | driven through the safety core: radio, lights, both steering servos, motor with its own brake, speed, battery gauge, corner distances, motion sensor, display; each step measured for 5 minutes |
| **Remote** ([pins](docs/hardware/remote_pinout.md), [drawing](docs/hardware/remote_diagram.md)) | the driver's controls | steering, throttle/brake pedal, gear lever and trim; joystick for indicators, beams and horn; an LED shows what it hears; no recentre button |
| **Fault injection** ([note](docs/architecture/fault_injection.md)) | tests from outside and from inside the vehicle firmware, chaos runs on a track, failures kept as replayed scenarios | **63 tests from the injector board, and a seeded chaos run: all pass** (injected data; 50 of the first 58 before the fixes); 40 of the tests from a build of the real truck's firmware while it is driven, run by the author on the stand (2026-12-13) and while driving (2026-12-14), without verdicts; that build is kept on the branch [`driving_fault_injection`](https://github.com/jmrnunes/sdv_qnx_demonstrator/tree/driving_fault_injection), out of `main` on purpose |
| **Safety analysis** ([docs/safety](docs/safety/)) | safety plan, item definition, hazard and failure analyses linked to requirements and tests | hazard analysis and failure analysis as unreviewed drafts; no safety plan, item definition document or requirements register |
| **Calibration** ([table](docs/architecture/calibration.md)) | measured on the truck | measured on the truck: scale, wheelbase, track, servo middles and travel, the steering table, the wheel perimeter, the gearing, the full deceleration and the reaction time; the rest guessed |
| **Submission** | video under three minutes, this repository reproducible from a clone | all ten segments of the video recorded (the last two, the stability control and the truck driving with faults injected, on 2026-12-14); upload and form open; its overlays made; the soundtrack; both Pi images built from clean clones; card writing script not verified |

**What the tests found, and what was changed** (2026-12-03). Eight tests failed: old frames replayed and frames delivered late were used as current; a
flickering remote link made the steering swing; Park was commanded to a moving vehicle whose reported speed was stuck; the commands stopped for too long when the
safety core was killed or the processor loaded; and a demand written into the shared state by another program was commanded. The fixes are in the software: stricter
rules for a sender's restart and for late frames, a lost source taken back only after 1 s of good data, the motor's speed as a second witness of standstill, an
immediate restart, a private copy of the state, drivers above the core, and a processor of its own for the core and its drivers
([results](docs/architecture/fault_injection.md#5-results)). The fixes have limits, written down there and in the failure analysis; a pass is on injected data only.

**The state before the fixes is kept: branch [`before-fixes`](https://github.com/jmrnunes/sdv_qnx_demonstrator/tree/before-fixes).** The tests are written from
the failure analysis, before the software meets it, so some are meant to fail. Before anything was fixed, those failures were run and recorded on 2026-12-03:
a finding that is only reported after its fix cannot be checked by anyone else. With the branch, anyone can see the eight failures themselves, run the same tests
on the fixed software, and compare. The branch is the last commit before the fixes. The injector board's tests are the same on both sides, so only the Pi's image
differs:

```
git switch before-fixes && git submodule update --init
cd qnx/hypervisor && SDV_BUILD=development ./build.sh      # then onto the card, and run all tests: 50 pass, 8 fail
```

The Pi's image used for the recording was built one commit earlier. The commit between added three tests made by the injector board: the safety core and the
auditor built from the branch are byte for byte those of the recording; the fault agent differs, as it is compiled with the list of tests. The image built from
the branch has been built from a fresh clone but not run on the Pi.

**What it costs:** the screens and the Linux guest have three processors instead of four, and the cluster, which mostly holds 60 frames per second, fell to 30 for a
while after a boot, and once more late in a run of all tests (cause not established). After every loss of the remote or the vehicle the driver gets control back about 1 s later.

**What holds:** the safety core goes on commanding while the auditor crashes or runs away, the cluster or the Linux guest is killed or frozen, ordinary software
loads every processor it may use, or the free memory is used up, the serial driver of the gateway is started again within the time limit if it ends, and a safety core that hangs is ended and replaced. Linux,
given the safety data's real address, cannot write it. A first in, first out load at the default priority on every processor restarted the Pi by starving the board's watchdog feeder (seen once, before the
processor was reserved; not tried since).

**If time runs short** ([plan](docs/plan/three_week_plan.md)): the extra infotainment applications go first, then the lidar and the remaining scenarios. The minimum
for the video is the cluster and the infotainment on the Pi 4, and then the vehicle, the safety core and the auditor working together. Parts that are not built by
then are shown as designed, not as working.

## Build and try it

**QNX version:** QNX SDP 8.0 (QNX Everywhere, free non-commercial licence; the QNX Hypervisor package came from the same programme). **Target:** Raspberry
Pi 4 (aarch64). **Toolchain:** the SDP's `qcc`/`q++` for `aarch64le`; PlatformIO for the ESP32 boards. You also need the SDP's Raspberry Pi 4 BSP and
hypervisor guest BSP, a Linux computer, and for a run a Raspberry Pi 4, an SD card and ESP32 development boards (details:
[qnx/hypervisor](qnx/hypervisor/README.md#what-you-need)).

From a clone to a running Pi (development build, the one in the video):

```
git clone --recurse-submodules https://github.com/jmrnunes/sdv_qnx_demonstrator
cd sdv_qnx_demonstrator/qnx/hypervisor
source <sdp>/qnxsdp-env.sh
SDV_BUILD=development ./build.sh                       # 1. host image, QNX programs and the infotainment's user interface, in build/
./linux-guest/fetch_linux_guest.sh <cache>             # 2. the guest's kernel and busybox, from Debian (needs the network)
SDV_BUILD=development ./linux-guest/make_linux_guest.sh <cache> build/linux-guest build/ui \
    ../../docs/demo_video/soundtrack/half-time-ascent.mp3   # 3. the Linux guest, with the music track
sudo QSTI_IMG=<sdp>/images/rpi4/rpi4/rpi4.img ./write_sd_card.sh /dev/sdX          # 4. dry run; add --yes to write the card
```

The Pi then starts by itself into the instrument cluster and the infotainment, with the safety core, the auditor and the guardian (`host/demo.sh`,
`host/vehicle_chain.sh`); it makes the guest's device tree itself at boot. Without `SDV_BUILD=development` the build is production: no test code and no Logs
application. **Not verified:** `write_sd_card.sh` with the final layout. Both images were built from clean clones and run on the Pi, but the author's card is
updated by copying new images onto it.

The ESP32 boards (PlatformIO, [esp32](esp32/README.md)): the gateway `cd esp32/gateway && pio run -t upload`, the truck `cd esp32/vehicle && pio run -e vehicle
-t upload`, the remote `cd esp32/remote && pio run -e controls -t upload`, and the fault injector, which stands in for the truck and the remote: [quick
start](esp32/fault_injector/README.md). No vehicle is needed for the fault injection tests: the Pi, the gateway and the injector board.

The checks that need no hardware: `injection/build_selftest.sh`, `qnx/safety_core/build_selftest.sh`, `qnx/auditor/build_selftest.sh`,
`qnx/core_watch/build_selftest.sh`, `qnx/guardian/build_selftest.sh`, `qnx/fault_agent/build_selftest.sh`, `qnx/hypervisor/host/build_live_selftest.sh` and
`sdv_common_components/link/build_selftest.sh`.

## Where QNX is used

For reviewers, the files that show the project builds for and runs on QNX 8.0:

| What | Where |
|---|---|
| The Pi 4's host image: the BSP's build file patched for the hypervisor, the safety programs, the display, sound and USB drivers, built with `mkifs` | [`qnx/hypervisor/make_host_ifs.sh`](qnx/hypervisor/make_host_ifs.sh), [`build.sh`](qnx/hypervisor/build.sh) |
| The QNX Hypervisor: the Linux infotainment as a `qvm` guest, with a virtual UART and a shared-memory device; QNX guests used in the first experiments | [`guests/linux-guest/linux_guest.qvmconf`](qnx/hypervisor/guests/linux-guest/linux_guest.qvmconf), [`guests/qnx-guest/`](qnx/hypervisor/guests/qnx-guest/), [`host/demo.sh`](qnx/hypervisor/host/demo.sh) |
| Processor partitioning: the safety core, its USB serial driver and its watchdog on a processor of their own (`on -C`), the guest on the other three, `SCHED_FIFO` priorities | [`host/vehicle_chain.sh`](qnx/hypervisor/host/vehicle_chain.sh), [`make_host_ifs.sh`](qnx/hypervisor/make_host_ifs.sh), [`qnx/auditor/main.cpp`](qnx/auditor/main.cpp) |
| The safety core publishing the vehicle state in POSIX shared memory, which the cluster, the auditor and the copy to the guest map read-only | [`qnx/safety_core/main.cpp`](qnx/safety_core/main.cpp), [`host/live_source.cpp`](qnx/hypervisor/host/live_source.cpp), [`host/vehicle_view.cpp`](qnx/hypervisor/host/vehicle_view.cpp) |
| QNX message passing: the partition guardian attaches a name (`name_attach`) and tells the auditor of each restart with a registered pulse event (`MsgRegisterEvent`, `MsgDeliverEvent`), never waiting for it; the auditor, an ordinary user, subscribes from a thread of its own | [`guardian/notice_server.cpp`](qnx/guardian/notice_server.cpp), [`auditor/guardian_listener.cpp`](qnx/auditor/guardian_listener.cpp) |
| A resource manager: the vehicle state and the guardian's actions as read-only files, `cat /dev/sdv/vehicle` (`dispatch_*`, `resmgr_attach`, `iofunc_*`) | [`status_resmgr/main.cpp`](qnx/status_resmgr/main.cpp) |
| QNX drivers: `devc-serusb` for the gateway, restarted if it ends; `io-usb-otg`; `io-snd` for the guest's music and the warning sounds | [`host/vehicle_chain.sh`](qnx/hypervisor/host/vehicle_chain.sh), [`make_host_ifs.sh`](qnx/hypervisor/make_host_ifs.sh), [`host/audio_sink.cpp`](qnx/hypervisor/host/audio_sink.cpp) |
| Graphics with the Screen API: the cluster and the guest's picture on two panels | [`host/screen_window.cpp`](qnx/hypervisor/host/screen_window.cpp) |
| Timing measured on QNX: `ClockCycles`, `clock_nanosleep`, jitter and latency tests | [`tests/jitter.cpp`](qnx/hypervisor/tests/jitter.cpp), [`tests/latency/`](qnx/hypervisor/tests/latency/) |
| What it does on the Pi, measured: 63 fault injection tests, the steering round trip, the rear 30 ms behind the steering | [fault injection report](docs/safety/results/injection_report_2026-12-14_native_ipc.md), [S17](docs/studies/S17_trio_redo.md), [rear_steering.md](docs/architecture/rear_steering.md) |

## 1. Goal

Build, from a clean slate, vehicle software that:

- runs on QNX 8.0 and shows why a real-time OS with partitioning is the right
  foundation for an SDV;
- is **generic**: not tied to one vehicle, with vehicle-specific values (mass,
  braking capability, sensor range, timing budgets) kept as configuration;
- is derived **requirements first**: hazards, safety goals and safety requirements
  come before the architecture, and the architecture is what those requirements
  call for;
- can be reproduced by anyone from a clone of this repository.

## 2. Context: the hackathon

The QNX Global Hackathon is virtual and runs from **2 November 2026 (11:00 ET)**
to **15 December 2026 (14:00 ET)**. Requirements that shape this project
(from the official rules, <https://qnx.devpost.com/rules>):

- the project must run on or target QNX 8.0 (any supported target, QEMU included);
- the repository must be public, open source (licence file visible at the top of
  the repository page) and contain everything needed to reproduce the project,
  and must show that it genuinely builds for or runs on QNX 8.0;
- a demonstration video under three minutes, on YouTube, showing the project on
  the device it was built for, with no third-party trademarks or copyrighted music
  (the one exception is the DAF marking on the vehicle model, used with permission, see
  `NOTICE`; the material used to make the video is in `docs/demo_video/`);
- build and run instructions stating the QNX version, the target and the toolchain;
- the project is either new or significantly updated after the period opened. This
  project is new: everything in this repository was created after 2 November 2026.

Judging criteria (equally weighted): technological implementation, design,
potential impact, and innovation.

## 3. How the project started

The project started on 2026-11-03, one day after the hackathon opened. The idea
was to build a QNX vehicle platform *properly* and from scratch: write down the
hazards and the safety requirements first, using the ISO 26262 process as the
guide, and let the architecture follow from them instead of the other way round.
The first sessions were spent on the rules of the hackathon, the platform, and the
safety process, before any code. The [decision log](docs/decisions.md) lists the decisions in order.

## 4. What the software does

The safety analysis covers four vehicle-level functions:

| Function | What it covers | Built so far |
|---|---|---|
| Longitudinal control, cruise control and emergency braking | Throttle and brake command path, cruise control (automatic speed holding, with driver override and cancel conditions), and automatic braking that can override the driver when an obstacle is detected | command path; emergency braking as a staged response from the stopping distance; cruise control proposed on the infotainment, holding the driver's throttle |
| Gear and drive-mode selection | Park, Reverse, Neutral and Drive requests, with rules about when a change is allowed and who may request it | gear taken over only at a standstill |
| Driver warnings and telltales | Faults and hazards shown on the cluster and signalled by sound; they stay correct if the infotainment fails | the cluster shows vehicle faults, a lost link, the remote's demand, and what emergency braking, the stability control and cruise control do or cannot do; warning sounds from QNX |
| Steering command path | Steering demand from the driver or remote through the software to the actuator, with limits and loss-of-link behaviour | front command path with steering trim; the infotainment's rear-steering mode applied by the core; rear-steering stability control, which overrides it |

Beyond these, an infotainment system runs on Linux and is **not** safety related.
Whether anything else (lighting, autonomy) joins the scope of the analysis is open; the core works the lights since 2026-12-05.

Not planned: pairing a phone with the infotainment (calls, music and contacts over Bluetooth), as
a real vehicle would offer. Bluetooth is not available ready to use on QNX for this board, and the
project does not spend its limited time on experimental ports.

**Further infotainment features** (extras, none safety related):

- **Vehicle attitude app** (a first version is built), showing the inclination, acceleration and heading of the vehicle from its
  motion sensor, with two modes switched by a touch button:
  - *Aircraft mode*: an artificial horizon with a pitch ladder and roll scale, a heading tape and a
    slip ball. A ground vehicle tilts only a few degrees, so the scale is limited to a small range
    (45 degrees) and the ladder is fine.
  - *Raw mode*: four dials: compass heading, pitch, roll, and acceleration seen from above.
  - In both modes the display warns before a limit is reached: yellow when close, red at or past it
    (in aircraft mode the colour of the ground changes). Thresholds are set with real sensor values.
  - The scale ends at 45 degrees and yellow starts at 30 (`docs/studies/S10_attitude_application.md`). Since 2026-12-03 it shows the vehicle's data,
    which today is the injector board's: its roll and pitch are made up.
  - Open: the heading. Nothing sends one, and the magnetometer has to be checked on the vehicle, with the motor under load, before it is relied on.

## 5. Platform and intended architecture

**Decided**

- **OS:** QNX Software Development Platform 8.0, through the free non-commercial
  QNX Everywhere programme (see section 8 for what this means for safety claims).
- **Target:** Raspberry Pi 4.
- **Display:** two screens behind one printed surround, so they read as one cockpit
  surface: a 7 inch 1024 x 600 panel (already owned) as the instrument cluster and a
  10.1 inch 1280 x 800 touchscreen as the infotainment. The cluster must stay correct
  and visible if the infotainment fails.
- **Sound:** a USB audio device owned by QNX. Linux decodes the media and streams
  it to QNX. Warning sounds come from the QNX side and take priority over the music.
- **Vehicle link:** three ESP32 boards: a remote control, a gateway board connected
  to the Pi by USB, and a board on the vehicle.
- **Visualisation:** QNX handles the display for both the cluster and the
  infotainment, and owns the touch panel. The Linux side supplies infotainment
  content and receives touch decisions, but never draws on the display itself.
- **Data flow:** a *safety core* is the only receiver of the gateway board. It
  publishes the vehicle state to every other consumer through a zero-copy shared
  region. The consumers are the cluster, an auditor, the Linux infotainment and, later,
  a self-driving core. They only read it. (Today the cluster and the auditor, on the
  QNX host, map that memory read-only. **The Linux guest has no way to it**: a small
  QNX program copies what the guest's screens need into a region of the guest: the vehicle's
  motion for the attitude screen, the speed, gear and front angle, and the core's reports of
  cruise control, the rear steering and the lights, and the guest's picture reaches the screen through shared memory with
  copies.) Nothing outside the safety core writes
  vehicle state, and requests go back to the safety core through a separate path
  that the safety core arbitrates.
- **Partition guardian:** keeps the non-safety partition inside its limits and stops or restarts
  it when it goes beyond them. It does not touch the safety core or the cluster, and they do not
  depend on it. It is a small, limited process on the QNX host, built on 2026-12-03 ([qnx/guardian](qnx/guardian/README.md)). It tells
  the auditor of each restart by QNX message passing (a registered pulse; it never waits for the auditor). See
  [partition_guardian.md](docs/architecture/partition_guardian.md).
- **Requests from the non-safety partition:** the Linux guest may suggest a rear steering angle and an
  early brake value, and any future non-safety client (for example an autonomy stack) goes through the
  same gate. The safety core validates every request and decides. See
  [qm_requests.md](docs/architecture/qm_requests.md).
  Three requests are built, each on its own path: cruise control's ([cruise_control.md](docs/architecture/cruise_control.md)), where the infotainment
  proposes on, off or a speed and the core alone decides; the rear-steering angle ([rear_steering.md](docs/architecture/rear_steering.md)), which the core
  applies while recent and the stability control overrides; and the hazard button. The general gate and the early brake value are not built.

**Where the parts run**

- QNX Hypervisor with a Linux guest for the infotainment (running). **The safety core runs as a process on the QNX host, not in a guest** (decided 2026-11-21 on the
  measurements of [S14](docs/studies/S14_placement_of_the_safety_core_timing.md); see the [decision log](docs/decisions.md)). The reasoning that first pointed at a QNX guest for the
  safety functions was mixed-criticality isolation on one SoC; the measurements showed the guest placement slower and less predictable on the Pi 4, and a QNX
  process already isolates the core from the other host processes. The auditor and the guardian stay host processes with limits (2026-12-02); the cluster runs on
  the host today, and whether it stays there is open.

**Constraints we already know**

- Native QNX message passing does not cross the boundary between guests. Guests
  communicate through the hypervisor's shared-memory and virtual-network devices.
- The GPU and the audio device can be owned by only one operating system instance.
- The Pi 4 board support package and the QNX Hypervisor for SDP 8.0 cover what the
  demonstrator uses, without device pass-through: QNX owns the screens, the sound and the
  USB, and the Linux guest reaches them through the hypervisor's shared-memory device
  (`vdev shmem`): its picture, its sound and its touch go through shared regions.
- The Linux guest does not map the safety data: a QNX program copies what it needs into a
  region of the guest, and Linux, given the safety data's real address, cannot write it
  (a fault injection test).

## 6. Vehicle side

A small radio-controlled (RC) car is a **development and test platform only**. It
is a cheaper, more accessible way to run the software, including chaos-style tests
with several vehicles on a track. It is not part of the safety argument, and the
documents make no claim that results on it validate a full-size vehicle.

The remote control currently offers: a steering potentiometer, a throttle/brake
potentiometer, a gear (PRND) potentiometer and a steering trim potentiometer, all read
through an external 16-bit ADC; an analog joystick used as a
digital one (up/down for the turn indicators, forward for the low beam, back for the high
beam, press for the horn); and a status LED in three colours. Cruise control is not on the remote: it is asked for on the infotainment. The remote is powered from a slim power bank over USB, and its battery is
not monitored. The horn on the vehicle is a beeper. A drawing of the remote is in
[`docs/hardware/remote_diagram.md`](docs/hardware/remote_diagram.md) and its pin plan is in
[`docs/hardware/remote_pinout.md`](docs/hardware/remote_pinout.md).

The vehicle's firmware drives the truck through the safety core (`esp32/vehicle`, since 2026-12-10). The vehicle board (an ESP32) was planned with: a BTS7960 H-bridge for the traction
motor, supplied through a step-down converter; a PCA9685 PWM driver for the lights
and the servos; an AS5600 magnetic encoder for speed; an MPU9250 IMU for
orientation; an INA219 that reads the battery voltage; and four ultrasonic range
sensors at the corners, which are the source for emergency braking. The battery is a
2-cell LiPo.

A lidar, made of two VL53L0X sensors on a rotating mount, is planned but set aside for now
(decision of 2026-11-21: the Pico is not connected, and the lidar comes back only if time allows). A small
dedicated microcontroller (a Raspberry Pi Pico) reads the sensors and the mount's
angle, runs the motor at one tuned speed, and reports to the vehicle board as a
single I2C device. The lidar provides context (a profile of what is in front of the
car, shown on the screen) and groundwork for future self-driving. It is not part of
the braking path and is outside the safety item, so it must not be able to disturb
the safety functions.

The pin plan for the vehicle board, with a drawing of the ESP32 and a table per
device, is in [`docs/hardware/vehicle_pinout.md`](docs/hardware/vehicle_pinout.md).
The two custom boards (vehicle board and LED carrier), made in 2026-11 and partly tested on the bench, are in
[`docs/hardware/pcb/`](docs/hardware/pcb/README.md).
The parts bought are listed in [`docs/hardware/shopping_list.md`](docs/hardware/shopping_list.md).
The hardware and firmware of the vehicle stand-in are drawn in
[`docs/architecture/vehicle_architecture.md`](docs/architecture/vehicle_architecture.md).

The vehicle hardware is not final. What has been settled so far, and the limits it
brings:

- **Horn and energy level.** The horn is a beeper, triggered by the joystick press.
  The battery is a LiPo, and its level is estimated from the pack voltage.
- **Braking.** The vehicle brakes by applying reverse thrust through the traction
  driver. The drivetrain has high internal drag, so cutting motor power already slows
  the car, and little reverse thrust is needed.
- **Speed and direction.** One magnetic encoder in the central gearbox gives the
  angle, so the direction of motion follows from successive readings. The gearbox
  needs a small mechanical change to hold it. There is no per-wheel speed.
- **Park.** Park locks the transmission mechanically with a servo, driven from the
  same PWM driver as the lights and the steering servos. A motor hold (pushing the
  other way when the car is seen to move) was considered first, and it only works
  while the vehicle is powered and the software is running. Whether the servo lock
  releases or holds when power is lost is a design choice that the hazard analysis
  has to settle.
- **Steering.** There is a front steering servo and a rear steering servo, both on
  the PWM driver and not on an ESP32 pin, because driving servos from an ESP32 PWM
  pin has been seen to freeze the whole core for short periods.
- **No steering feedback.** The steering geometry leaves no practical place for a
  position sensor. The steering path is therefore open loop: the software can check
  the command and the link, but cannot detect a servo that is stuck or wrong. The
  analysis records this as a limit, and the tests cannot cover that failure.
- **No motor current or temperature reading** is wired for the traction driver at
  present.
- **Vehicle-side safe state.** If nothing else is working, the vehicle board turns
  on the hazard lights, flashes the brake lights and keeps the minimum lights on. If only
  the gateway or the safety core fails after the vehicle has heard the safety core since
  its power-up, the remote and the vehicle communicate directly
  as a fail-safe, with limits, and the safety core's functions are not available.
- **Radio addressing.** Messages are sent to all, but only the unit holding the
  matching identifier or code acts on them. This keeps several vehicles on one track
  apart and limits tampering. The vehicle board and the fault-injection board are
  separate ESP32s with no shared role.

## 7. Test strategy

- **Fault-injection board.** A separate ESP32 replaces the vehicle and the remote
  control, simulates both (including a model of how the vehicle responds), injects
  faults to test the safety requirements, and triggers test routines inside the
  Pi. It is standalone: it is not wired to the Pi. It talks to the
  gateway board over the same radio link (ESP-NOW) as the vehicle and the remote, so
  the gateway board is its only way to the Pi. It sends the messages of the vehicle and of
  the remote alternately, each with its own unit identifier, counter and timestamp. Its
  tests are run from a menu on its serial console, one test, a group or all, which shows
  the results in colour and gives a report of them
  ([fault_injection.md](docs/architecture/fault_injection.md)).
- **Trying it without the vehicle.** Because that board stands in for the vehicle and the
  remote, the software can be run and tested with the Pi, two ESP32 boards and a laptop
  ([quick start](esp32/fault_injector/README.md)).
- **Build flag.** A *production* and a *development* build. In production all
  test-related features are compiled out, and the Pi's image leaves out the fault agent and the log view (checked by listing the image on 2026-12-14);
  an automatic check for the absence of injection code is not built. The real truck's firmware in `main` has no injection code at all. The mode applies to the Pi
  software and to the firmware of the gateway, the vehicle and the remote.
- **Which tests run where.** Tests that inject faults only at the external
  interfaces (the simulated vehicle and remote) can run against the production
  build. Tests that use triggers inside the VMs need the development build, and the
  difference between the two builds is argued to be only the test features.
- **Reproducibility.** Random ("chaos") fault selection records its seed and
  timeline so that a failure found on track can be repeated.
- **Faults from inside the firmware** (built on the bench boards, 2026-12-04, and in a build of the real truck's firmware, 2026-12-13, kept on the branch
  [`driving_fault_injection`](https://github.com/jmrnunes/sdv_qnx_demonstrator/tree/driving_fault_injection); scenarios from files are not). The vehicle and remote boards can inject the tests' faults while driving, one at a time or as a run, a stress run from a seed, and say each one on their consoles. How the logs are joined is in
  [`docs/architecture/vehicle_architecture.md`](docs/architecture/vehicle_architecture.md).
- **Regression scenarios** (not built). A fault sequence that makes the system fail is turned into a
  named scenario file, with its seed, and kept in the repository. Every scenario found
  this way is replayed after each change, so that a mistake that was fixed cannot come
  back. A replay is judged from the logs, not from whether something crashes, because a
  replay on the real truck is never identical.
- **Chaos testing, and a simulator later.** The approach is chaos testing: random faults
  while the system runs, with the failures kept as fixed scenarios. A seeded chaos run is built
  on the injector board; keeping its failures as scenarios is not (above). The vehicle is an
  interface ([`docs/architecture/vehicle_api.md`](docs/architecture/vehicle_api.md)), so
  a simulator such as CARLA could replace the truck behind the gateway adapter and run
  the scenarios without hardware. That is not done now.

## 8. Safety process and its limits

The safety work follows the ISO 26262 process. The standards are consulted and
cited by part and clause; their text and tables are not reproduced here.

1. Safety plan, including what is tailored and why.
2. Item definition and the scope and assumptions of the generic software.
3. Hazard analysis and risk assessment (HARA), on a notional full-size passenger
   car that the RC car stands in for. Every rating is recorded as an assumption.
4. Safety goals and the functional safety concept.
5. Technical safety concept and the architecture that follows from it.
6. Bottom-up failure analysis (FMEA/FMECA) of the architecture elements, with
   dependent-failure and freedom-from-interference analysis.
7. Requirements register: every safety requirement has a unique ID, a status, an
   ASIL, and traces up, down and to its verification.
8. Verification specification and reports, including the fault-injection cases.
9. Assumptions register, to be validated when the software is integrated into a
   real vehicle.

The two analyses start from different places on purpose. The hazard analysis starts
from the item definition (the functions, the notional car and the operating modes), so
that the hazards do not depend on the design. The failure analysis starts from the
architecture of the software, the item, and takes each element's failure modes in turn.
The vehicle stand-in is the item's environment. Its interface to the software is
specified in `docs/architecture/vehicle_api.md`, with assumptions about how it behaves
and fails. It is not analysed as a design.

The generic software is treated as a *safety element out of context*: it is
developed against assumed safety goals and requirements, and those assumptions are
validated in the real item. The analysis sheets are kept as Excel files, with a CSV
export of each so that changes show in version control. They are in `docs/safety/`
and are drafts that have not been reviewed: 69 hazardous events and 53 failure modes
on 2026-12-02, linked to each other.

**Limits stated plainly**

- This is a demonstrator. It does **not** claim ISO 26262 compliance or
  certification.
- The free QNX SDP 8.0 stands in for development and the demo. The production target
  is the safety-certified QNX product. The assumption that the partitioning software
  meets the integrity level required of it is recorded in the assumptions register
  and is not claimed for the free edition.
- Results on the RC car are development-level test evidence only.
- The hazard and failure analyses cover a small set of scenarios chosen to exercise the
  demonstrator. They are not the analysis of a product. The aim is to show that the method
  works and can be tested on a simple model, and that the result could become a product,
  for example a custom RC model for development.
- No simulator, such as CARLA, is used for now.

## 9. Key decisions

The full log, with the reason and state of every decision, is in [docs/decisions.md](docs/decisions.md). The ones that shape the project:

| Decision | In short |
|---|---|
| Requirements first, from a clean slate | hazards, then safety goals and requirements, then the architecture |
| A generic platform, rated on a notional full-size car | the RC truck only stands in for a vehicle; what depends on it is one [calibration table](docs/architecture/calibration.md) |
| The safety core is a QNX host process, the infotainment a Linux guest | measured on the Pi: the guest placement of the core was slower and less predictable ([S14](docs/studies/S14_placement_of_the_safety_core_timing.md)) |
| One writer of the vehicle state | only the safety core reads the gateway; everyone else reads a shared region |
| Auditor and partition guardian are limited host processes | no guest of their own; a runaway auditor locked to one processor was shown to be contained |
| Two screens, both owned by QNX | the cluster must stay correct if Linux fails; sound is owned by QNX too, so that warnings win over music |
| A vehicle may not drive before it has heard the safety core | losing the Pi later leaves a limited drive from the remote |
| A separate injector board that stands in for vehicle and remote | anyone can run the system and its tests without a vehicle |
| A test states what the failure analysis requires | tests are expected to fail where the software falls short |
| One processor is reserved for the safety core and its drivers, and the drivers run above the core | no priority set wrongly elsewhere in the project can take the core's processor; the screens and Linux have three |
| A lost source is taken back only after 1 s of good data | a link that comes and goes does not move the steering; the driver waits 1 s after every loss |
| Free QNX edition now, the certifiable edition as the production target | no safety claim is made for the free edition |
| Apache-2.0 | section 12 |

## 10. Open questions

- The failure analysis for the requests' way from Linux into the core (cruise control, the rear-steering angle, the hazard button), and the ratings of their hazards.
- Where the cluster runs in the end: on the host, as today, or in a guest.
- The partition guardian beyond its first version: floods of the shared rings, requests, and its own supervision ([partition_guardian.md](docs/architecture/partition_guardian.md)).
- The cluster's slow stretch after a boot since a processor was reserved: its cause.
- Why the Linux guest's drawing slows when the Attitude application is open, until the guardian restarts the guest (not seen on the laptop).
- The times chosen for the restart, lateness and return rules, still to be derived from the analysis.
- How the driver is told of the safety monitor's loss, and whether emergency braking reports itself unavailable during the 10 s of an override
  ([driver_warnings.md](docs/architecture/driver_warnings.md)).
- Whether a failure that persists or repeats is latched, and whether repeated failures switch emergency braking off.
- Whether the front steering goes over the link as a share of the steering wheel's travel, as today, or as an angle.
- Whether the rear steering is part of the steering function in the safety item.
- Whether the turn indicators and hazard lights are in the safety item or treated as quality-managed (QM) functions.
- Whether QEMU is a second target, so that the project runs without any hardware.

**Future work, beyond the hackathon.** Not planned for the submission, listed to show how
this could be used in real development:

- A real ECU in place of the Pi, with the abstraction layer written for it. The interface
  in [`docs/architecture/vehicle_api.md`](docs/architecture/vehicle_api.md) is the
  contract of that layer, and the same layer can be adapted to an RC model for
  development.
- A test farm: several ECUs flashed and tested by script, with the same scenario files and
  logs as here.
- A pipeline on an emulated target for logic regressions on every change, with timing
  evidence kept for real hardware.
- A simulator such as CARLA in place of the truck.

## 11. Repository layout

| Folder | What is in it |
|---|---|
| `qnx/safety_core/` | the safety core: link input, frame rules, shared vehicle-state region, drive command, emergency braking, stability control, lights, cruise control; a reader and a laptop test |
| `qnx/core_watch/` | the core watch: ends a safety core that stops commanding without ending |
| `qnx/guardian/` | the partition guardian: restarts or switches off a Linux guest that goes beyond its limits |
| `qnx/auditor/` | the auditor: a read-only observer of the core that records refusals, stale sources, mode changes and flaws, and the guardian's notices |
| `qnx/status_resmgr/` | a QNX resource manager that serves the vehicle state and the guardian's actions as read-only files (`/dev/sdv/vehicle`, `/dev/sdv/guardian`) |
| `qnx/fault_agent/` | the test program of development builds that carries out the faults inside the Pi |
| `qnx/hypervisor/` | the Pi 4 hypervisor host image, the guests, the cluster and infotainment, the SD card |
| `esp32/` | firmware of the gateway and of the fault injector board, with the console program for the computer |
| `injection/` | the fault injection's test list, injector, judge, console menu and report (no operating system), with laptop tests |
| `config/` | the calibration table and the script that turns it into code |
| `sdv_common_components/` | git submodule: components that depend on no operating system (today the message frame) |
| `docs/architecture/` | link frame, vehicle interface, vehicle architecture, safety functions, calibration, fault injection, auditor, guardian, requests from Linux, naming |
| `docs/safety/` | hazard analysis (`hara.xlsx`, with an `FTTI` sheet deriving the fault tolerant time intervals) and failure analysis (`fmea.xlsx`, draft 0.6, 53 rows, with `Scales` and `Realisation` sheets); each has a `Fields` sheet. The CSV files are exports, made by `export_csv.py`, so that changes show in version control |
| `docs/hardware/` | parts list, pin plans and drawings of the vehicle and the remote, board design files |
| `docs/studies/` | what was tested or weighed, including what was dropped, and why |
| `docs/decisions.md` | the decision log |
| `docs/plan/` | the checklist of what is done and what is not, milestones, risks and the three-week plan |
| `docs/demo_video/` | the material used to make the demonstration video, filled in as it is made |

## 12. Licence

The code and documents in this repository are under the **Apache License 2.0**; the
full text is in [`LICENSE`](LICENSE). The reasons:

- the hackathon requires an open-source licence file that is visible in the
  repository, and Apache-2.0 is a standard licence that GitHub recognises;
- it is permissive, which suits a generic platform meant to be reused, including
  in closed products;
- it includes an explicit patent grant, which the MIT licence does not;
- it is commonly used in open-source automotive projects.

Copyleft licences (GPL-3.0, AGPL-3.0) were considered and not chosen, because they
tend to deter automotive integrators from reusing the software.

The [`NOTICE`](NOTICE) file names the copyright holder and will list the notices of
third-party components as they are added.

The licence covers only what is in this repository. QNX software stays under QNX's
own terms, and the standards that the documents cite are not included.

## 13. Authorship

This project is built by Jorge Nunes together with Claude, an AI assistant made by
Anthropic, which helps with the design discussion, the documents and the code.
Commits made with its help say so in a `Co-Authored-By` line. The decisions are
Jorge's, and the reasons for them are recorded in this README.
