# SDV QNX Demonstrator

A generic software-defined-vehicle (SDV) software platform on **QNX 8.0**, designed
from safety requirements and built for the
[QNX Global Hackathon](https://qnx.devpost.com/), category **Automotive & Mobility**.

> **Status on 2026-12-02: in development.** The Pi side runs on a Raspberry Pi 4 with QNX 8.0: the safety core, a first emergency braking and a rear-steering
> stability control, an auditor, an instrument cluster and a Linux infotainment under the QNX Hypervisor. A second ESP32 board stands in for the vehicle and the
> remote and runs **46 fault injection tests: 38 pass, 8 fail**. **The vehicle and the remote firmware are not written**, so the safety functions have only seen
> made-up data. Nothing here is certified or safe for use on a vehicle.

## State of the project

| Part | State on 2026-12-02 | More |
|---|---|---|
| Hypervisor host on the Pi 4 (2 GB), Linux infotainment with touch and sound, instrument cluster | runs; the cluster shows the live vehicle state; it does not yet show the state of the safety functions | [qnx/hypervisor](qnx/hypervisor/README.md), [studies](docs/studies/README.md) |
| Safety core: frame checks, safe state, gear guard, shared state, drive command | built, run on the Pi over the radio | [qnx/safety_core](qnx/safety_core/README.md) |
| Emergency braking with driver override; rear-steering stability control | built; injected data only; most calibration values are guesses | [braking](docs/architecture/emergency_braking.md), [stability](docs/architecture/stability_control.md), [calibration](docs/architecture/calibration.md) |
| Auditor: read-only observer, record of flaws on the SD card, held in limits | built, run on the Pi | [auditor.md](docs/architecture/auditor.md) |
| Fault injection: injector board, 46 tests, console and report | built; the failures are findings and are listed | [fault_injection.md](docs/architecture/fault_injection.md) |
| Gateway board (radio to USB) | built | [esp32](esp32/README.md) |
| Hazard analysis and failure analysis | drafts, not reviewed: 69 hazardous events, 53 failure modes | [docs/safety](docs/safety/) |
| Custom boards for the vehicle (vehicle board, LED carrier) | designed and ordered | [docs/hardware/pcb](docs/hardware/pcb/README.md) |
| Vehicle firmware, remote firmware | **not written** | [vehicle_api.md](docs/architecture/vehicle_api.md) |
| Partition guardian, cruise control, steering trim, blinkers and horn, warning sounds, message authentication, limp modes, requests from Linux to the core | **designed or decided, not built** | section 9 |

**What the failing tests show:** old frames replayed and frames delivered late are used as current; a flickering remote link makes the steering swing; Park is
commanded to a moving vehicle whose reported speed is stuck; the commands stop for too long when the safety core is killed or the processor is loaded; and a
demand written into the shared state by another program is commanded.

## Build and try it

You need **QNX SDP 8.0** (free non-commercial licence) with the Raspberry Pi 4 and hypervisor guest BSPs and the hypervisor package, a Linux computer, PlatformIO,
and for a run: a Raspberry Pi 4, an SD card and two ESP32 development boards. No vehicle is needed. The QNX programs are built with the SDP's `qcc`/`q++` for
`aarch64le`.

```
git clone --recurse-submodules https://github.com/jmrnunes/sdv_qnx_demonstrator
cd sdv_qnx_demonstrator
source <sdp>/qnxsdp-env.sh
cd qnx/hypervisor && SDV_BUILD=development ./build.sh      # the Pi's host image, in qnx/hypervisor/build/
```

Writing the SD card, and what the build needs in detail: [qnx/hypervisor](qnx/hypervisor/README.md) (its card writing script has not been verified with the final
layout; the author's card is updated by copying the new host image onto it). Then flash the two boards and open the injector's menu:
[quick start](esp32/fault_injector/README.md). The checks that need no hardware: `injection/build_selftest.sh`, `qnx/safety_core/build_selftest.sh`,
`qnx/auditor/build_selftest.sh`, `qnx/fault_agent/build_selftest.sh`, `qnx/hypervisor/host/build_live_selftest.sh` and
`sdv_common_components/link/build_selftest.sh`.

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
safety process, before any code. Section 9 lists the decisions in order.

## 4. What the software does

The safety analysis covers four vehicle-level functions:

| Function | What it covers | Built so far |
|---|---|---|
| Longitudinal control, cruise control and emergency braking | Throttle and brake command path, cruise control (automatic speed holding, with driver override and cancel conditions), and automatic braking that can override the driver when an obstacle is detected | command path and emergency braking; no cruise control |
| Gear and drive-mode selection | Park, Reverse, Neutral and Drive requests, with rules about when a change is allowed and who may request it | gear taken over only at a standstill |
| Driver warnings and telltales | Faults and hazards shown on the cluster and signalled by sound; they stay correct if the infotainment fails | the cluster shows vehicle faults and a lost link; no warning sound, nothing yet for the safety functions |
| Steering command path | Steering demand from the driver or remote through the software to the actuator, with limits and loss-of-link behaviour | front command path and rear-steering stability control; no trim |

Beyond these, an infotainment system runs on Linux and is **not** safety related.
Whether anything else (lighting, autonomy) joins the scope is open.

Not planned: pairing a phone with the infotainment (calls, music and contacts over Bluetooth), as
a real vehicle would offer. Bluetooth is not available ready to use on QNX for this board, and the
project does not spend its limited time on experimental ports.

**Later features** (ideas for the infotainment, none started; they are extras and none is safety related):

- **Vehicle attitude app**, showing the inclination, acceleration and heading of the vehicle from its
  motion sensor, with two modes switched by a touch button:
  - *Aircraft mode*: an artificial horizon with a pitch ladder and roll scale, a heading tape and a
    slip ball. A ground vehicle tilts only a few degrees, so the scale is limited to a small range
    (45 degrees) and the ladder is fine.
  - *Raw mode*: four dials: compass heading, pitch, roll, and acceleration seen from above.
  - In both modes the display warns before a limit is reached: yellow when close, red at or past it
    (in aircraft mode the colour of the ground changes). Thresholds are set with real sensor values.
  - A first version with simulated data exists (`docs/studies/S10_attitude_application.md`); the scale ends at 45 degrees and yellow starts at 30.
  - Open: how the sensor data reaches the Linux guest (see the open questions); the heading from the
    magnetometer has to be checked on the vehicle, with the motor under load, before it is relied on.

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
  a self-driving core. They only read it. Nothing outside the safety core writes
  vehicle state, and requests go back to the safety core through a separate path
  that the safety core arbitrates.
- **Partition guardian:** keeps the non-safety partition inside its limits and stops or restarts
  it when it goes beyond them. It does not touch the safety core or the cluster, and they do not
  depend on it. It is to be a small, limited process on the QNX host (2026-12-02). See
  [partition_guardian.md](docs/architecture/partition_guardian.md).
- **Requests from the non-safety partition:** the Linux guest may suggest a rear steering angle and an
  early brake value, and any future non-safety client (for example an autonomy stack) goes through the
  same gate. The safety core validates every request and decides. See
  [qm_requests.md](docs/architecture/qm_requests.md).

**Where the parts run**

- QNX Hypervisor with a Linux guest for the infotainment (running). **The safety core runs as a process on the QNX host, not in a guest** (decided 2026-11-21 on the
  measurements of [S14](docs/studies/S14_placement_of_the_safety_core_timing.md); see the decision log). The reasoning that first pointed at a QNX guest for the
  safety functions was mixed-criticality isolation on one SoC; the measurements showed the guest placement slower and less predictable on the Pi 4, and a QNX
  process already isolates the core from the other host processes. The auditor and the guardian stay host processes with limits (2026-12-02); the cluster runs on
  the host today, and whether it stays there is open.

**Constraints we already know**

- Native QNX message passing does not cross the boundary between guests. Guests
  communicate through the hypervisor's shared-memory and virtual-network devices.
- The GPU and the audio device can be owned by only one operating system instance.
- Whether the Pi 4 board support package and the QNX Hypervisor for SDP 8.0 cover
  everything we need (device pass-through, display, audio) is **not verified yet**.
- Zero-copy sharing between QNX guests is expected to work through the hypervisor's
  shared-memory device. Whether the Linux guest can map the same region, and whether
  a reader can be given a strictly read-only mapping, has to be verified. If it
  cannot, the Linux side gets a copy over the virtual network, which also suits a
  non-safety consumer.

## 6. Vehicle side

A small radio-controlled (RC) car is a **development and test platform only**. It
is a cheaper, more accessible way to run the software, including chaos-style tests
with several vehicles on a track. It is not part of the safety argument, and the
documents make no claim that results on it validate a full-size vehicle.

The remote control currently offers: a steering potentiometer, a throttle/brake
potentiometer, a gear (PRND) potentiometer and a steering trim potentiometer, all read
through an external 16-bit ADC; a recentre button; an analog joystick used as a
digital one (up/down for the blinkers, forward/backward for cruise control, press for
the horn); and a status LED in three colours. The remote is powered from a slim power bank over USB, and its battery is
not monitored. The horn on the vehicle is a beeper. A drawing of the remote is in
[`docs/hardware/remote_diagram.md`](docs/hardware/remote_diagram.md) and its pin plan is in
[`docs/hardware/remote_pinout.md`](docs/hardware/remote_pinout.md).

The vehicle's firmware is not written yet. The vehicle board (an ESP32) currently plans: a BTS7960 H-bridge for the traction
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
The two custom boards (vehicle board and LED carrier), ordered in 2026-11, are in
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
  test-related features are compiled out. The production build is checked
  automatically for the absence of injection code. The mode applies to the Pi
  software and to the firmware of the gateway, the vehicle and the remote.
- **Which tests run where.** Tests that inject faults only at the external
  interfaces (the simulated vehicle and remote) can run against the production
  build. Tests that use triggers inside the VMs need the development build, and the
  difference between the two builds is argued to be only the test features.
- **Reproducibility.** Random ("chaos") fault selection records its seed and
  timeline so that a failure found on track can be repeated.
- **Faults from inside the firmware** (not built). The development build of the vehicle firmware
  can also inject faults at the value level while driving, from a scenario or
  a seed, and logs each injection. How the logs are joined is in
  [`docs/architecture/vehicle_architecture.md`](docs/architecture/vehicle_architecture.md).
- **Regression scenarios** (not built). A fault sequence that makes the system fail is turned into a
  named scenario file, with its seed, and kept in the repository. Every scenario found
  this way is replayed after each change, so that a mistake that was fixed cannot come
  back. A replay is judged from the logs, not from whether something crashes, because a
  replay on the real truck is never identical.
- **Chaos testing, and a simulator later** (not built). The approach is chaos testing: random faults
  while the system runs, with the failures kept as fixed scenarios. The vehicle is an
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

## 9. Decision log

The entries start with the first working sessions of 2026-11-03; newer decisions carry their date.

| Decision | Why | Status |
|---|---|---|
| Enter the hackathon in Automotive & Mobility, as a new project | The category is software-defined vehicles. The rules accept new projects, and a new project is the cleanest fit. | decided |
| Build from scratch; derive the architecture from safety requirements | Every architectural choice should be traceable to a hazard or a safety requirement. | decided |
| Target: Raspberry Pi 4 and QNX SDP 8.0 (free edition) | Widely available hardware, and the rules allow any QNX-supported target. | decided; Pi 4 support to verify |
| Two screens behind one printed surround: a 7 inch 1024 x 600 cluster and a 10.1 inch 1280 x 800 infotainment touchscreen | The 7 inch panel is already owned, and the surround keeps the look of a single cockpit surface. This replaces the earlier plan of one extra-wide touchscreen split in software. | decided; driving both panels from the Pi 4 under QNX and the touch input are to verify |
| Sound through a USB audio device owned by QNX; Linux decodes media | Warnings must sound even if Linux hangs and must take priority over music. One operating system instance owns the audio device. | decided |
| Three-ESP32 vehicle link (remote, gateway, vehicle) | The rules place no restriction on peripheral hardware. The firmware is written new. | decided; hardware not final |
| Safety scope: the four functions in section 4 | They cover the longitudinal, gear, warning and steering functions, and the item must stay small enough to analyse before the deadline. | decided |
| Cruise control is part of the longitudinal function in the safety item | The remote has a cruise-control input, and unintended acceleration is a hazard that has to be analysed. | decided |
| HARA on a notional full-size car; generic software treated as a safety element out of context | A 1:10 RC car has no real injury severity, so the ratings need a reference vehicle. The software is not tied to one vehicle, which is the case the standard handles as an element out of context. | decided |
| Analysis sheets as Excel plus CSV export | Excel is the working format. CSV exports make changes visible in version control. | decided |
| RC car is for development and test only | A cheaper and more accessible way to test, including chaos-style tests with several vehicles on a track. | decided |
| Separate ESP32 for fault injection, replacing vehicle and remote | It tests the safety requirements from outside the item, and simulating both ends makes scenarios repeatable. It is standalone, over the radio link, so it needs no connection to the Pi. | decided; the path of the in-VM triggers is open |
| Production and development build flag; test features out of production | The production build must contain no test-related features. | decided; flag layout open |
| Free QNX edition for the hackathon; certifiable edition is the production target | The free edition is what the hackathon provides. The certifiable edition is the real production target. No claim is made for the free edition. | decided |
| Emergency braking uses the corner range sensors; the lidar is kept as a non-safety context feature read by its own microcontroller | The braking path stays simple and independent of the lidar. The lidar gives a profile of the surroundings for the screen and groundwork for self-driving, and a dedicated reader keeps it apart from the safety functions. | decided; mounting and wiring open |
| Lidar and its Pico are set aside for now | The work is on the vehicle board, the safety core and the link. The lidar is not part of the braking path or the safety item, and the board's lidar ports stay unpopulated. | decided 2026-11-21; revisit only if time allows |
| Park locks the transmission with a servo | A mechanical lock holds without the software pushing the motor. A motor hold was considered first and fails when power or software fails. | decided; behaviour on power loss open |
| Front and rear steering servos, both on the PWM driver | Servo pulses from an ESP32 PWM pin have been seen to freeze the whole core for short periods. | decided; rear steering scope open |
| Corner range sensors are ultrasonic | They are the braking source. Time-of-flight sensors were considered because they are small, but a way to disguise the ultrasonic ones was found, so the truck keeps its original shape. | decided; mounting open |
| Speed and direction from one encoder in the central gearbox | The angle reading gives direction as well as speed, which reverse-gear rules need. Per-wheel speed is out of scope. | decided; mechanical change needed |
| No steering position feedback | The steering shape makes a sensor impractical. The steering path is open loop and the limit is recorded. | decided |
| Vehicle-side safe state: hazard lights, flashing brake lights, minimum lights | The vehicle must reach a defined state on its own when the link or the software is lost. | decided |
| Radio messages carry an identifier or code that only the right unit accepts | Several vehicles share a track in chaos tests, and a unit must not obey a neighbour's remote. | decided; the frame has a unit field naming the sender ([link_frame.md](docs/architecture/link_frame.md)); which units a receiver accepts is open |
| Development starts on a Pi 4 with 2 GB, moving to 8 GB later | It is what is at hand. The memory budget has to be checked against the guests. | decided; to revisit |
| QNX owns the display and touch for both cluster and infotainment | One display owner is all the hardware allows, and the cluster must not depend on Linux. | decided |
| A safety core is the only receiver of the gateway board and publishes vehicle state read-only to all other consumers | One writer and many readers keeps a faulty consumer from corrupting vehicle state, and gives the cluster, auditor, Linux and a later self-driving core one consistent source. | decided; read-only enforcement and Linux access to verify |
| Steering trim is a potentiometer on the remote, read by the ADC and applied by the safety core | The trim belongs to the driver's hand, needs no buttons or stored state, and the safety core can limit its authority and show it on the display. The authority is limited to ±10% of the steering range. | decided; the limit is checked in the hazard analysis |
| Messages carry an authentication tag, and front and rear steering are commanded separately, the rear only by the safety core | The radio is open, so a check value alone lets anyone nearby send a valid command; independent rear steering is the point of having two servos under the core. Proposed form of the tag in [vehicle_api.md](docs/architecture/vehicle_api.md) section 5.11 | decided 2026-11-27; not built; replay of recorded messages and key handling open |
| The vehicle may not drive until it has heard the safety core since its power-up. After that, losing the Pi leaves it drivable from the remote until it is switched off | A drive cannot start without the safety core, and one under way is not stopped by losing it. Changes the 2026-11-21 direct mode, in which the remote and the vehicle alone could drive | decided 2026-11-27; not built; in the analyses since 2026-12-02 |
| In the gateway's limp mode the vehicle obeys the remote directly: the gateway only tells it to, and the vehicle switches only if the core's commands have also stopped or carry a fault flag. It returns to the core at standstill | The radio already lets the vehicle hear the remote, the gateway stays simple, both limp modes share the same limited driving, and a faulty gateway cannot override a healthy core. Replaces the part of the two decisions below in which the gateway takes command itself. Messages and times are drafted in [vehicle_api.md](docs/architecture/vehicle_api.md) section 5 | decided 2026-11-27; not built; in the analyses since 2026-12-02 |
| The gateway board carries the second limp mode (changed 2026-11-21; it was an adapter in the environment) | It takes command if the Pi's heartbeat stops or the safety core reports a problem, so it has behaviour and is part of the item, with its own analysis. The safety core still sees only a message set with end-to-end checks. Whether a CAN adapter for a test in a real vehicle would need the same logic is open. See [vehicle_architecture.md](docs/architecture/vehicle_architecture.md) section 5. | decided; the heartbeat, the timeouts and the handover are open |
| Two limp modes: the gateway board takes command if the Pi's heartbeat stops or the safety core reports a problem; with the gateway absent, the remote and the vehicle communicate directly | The driver keeps control of a vehicle that has lost its safety functions, with the vehicle showing hazards and limiting what it does. The direct mode does not depend on the Pi, the hypervisor or the gateway. The software treats the limp modes as degraded modes. | decided on 2026-11-21; the limits, the timeouts and the entry time are open |
| Every message carries the sender's timestamp, covered by the check value | It orders messages, shows how old a reading is, reveals a restarted sender, and lets the logs of the Pi and the ESP32s be lined up without a shared clock. The core still uses its own clock for timeouts. | decided; 32 bits, in milliseconds ([link_frame.md](docs/architecture/link_frame.md)); the limits are open |
| The gateway board is plugged into the Pi by one standard USB cable, with the safety data and the test messages as separate channels split by a link driver | It needs no extra hardware. The driver is part of the untrusted channel, the core checks every message itself, and in production the driver forwards data only. | decided; the marker is a field of the frame ([link_frame.md](docs/architecture/link_frame.md)). On 2026-11-27 faults inside the Pi were changed to start from the test tag, so no link driver is planned for them |
| Every message has a test tag, zero outside a test, that the core only logs | The auditor's log then names the active injection directly and survives a crash of the truck. A scenario run with the tag masked must give the same reaction, so the tag cannot become a hint to the core. | decided; 16 bits ([link_frame.md](docs/architecture/link_frame.md)). Since 2026-11-27 the core also copies it into its shared region, where fault code of a development build is to read it; the core still never acts on it |
| Fault injection also from inside the vehicle firmware (the remote only if a scenario needs it), in a development build, at the value level; each injection is logged in the ESP32's flash | The standalone board cannot reach faults inside the vehicle or the remote. A hook layer that compiles to nothing in production keeps test code out of the shipped firmware, and the log lets a failed injection be traced. The memory card was dropped because the vehicle board has no free pins. | decided; details open |
| The redundant sensor channels of the driver demands (throttle, brake, steering) are assumed for a real vehicle, not built into the RC truck, and the check on them is not tested on the truck | The truck has one sensor per demand and a second channel would add parts and time. The failure is still recorded in the failure analysis (FM-003, FM-004) and as assumption A-025, and the limit is stated in the test report. | decided |
| The analyses cover a few scenarios; no simulator for now | This is a proof of concept. A few well-chosen scenarios show the method working and testable on a simple model, and keep the scope finishable before the deadline. A simulator such as CARLA is a possible later addition: the vehicle is an interface, so it could replace the truck behind the gateway adapter, and the scenarios that fail on the truck are kept as regression tests. | decided |
| The auditor and the partition guardian stay processes on the QNX host, limited (priority below the safety core, locked to one processor, not root where possible); no guest of their own | A runaway load at the auditor's priority on all four processors restarted the Pi; the same load locked to one processor left the safety core's commands in their limit ([auditor.md](docs/architecture/auditor.md)). A guest would add complexity that is not needed for that | decided 2026-12-02; the auditor's limits are built, on the Pi's card and tried from it; the guardian is not built |
| The vehicle sends full-size values: it scales speed, distances and accelerations itself and removes gravity first; it reports the front steering angle it applied, and turns the rear angle the core asks for into its servo position | The safety core stays free of anything about the model. Gravity must not be scaled. Angle and motion arrive together | decided 2026-12-02; vehicle firmware not built |
| What depends on the vehicle is one calibration table, compiled into the core and the fault injector ([calibration.md](docs/architecture/calibration.md)) | No file is read at run time; the injector's simulated vehicle and the core cannot drift apart; others can run everything without a vehicle and calibrate later | decided 2026-12-02; most values are guesses |
| Emergency braking and the rear-steering stability control are built in the safety core and shown on injected data first | The injector board is what anyone can run, and the deliverable if the truck is not ready; only calibration then depends on the truck | built 2026-12-02; tried on the laptop and on the Pi over the radio, injected data only |
| A partition guardian keeps the non-safety partition (the Linux guest) inside its limits and contains it when it goes beyond them, for safety and for security | The hypervisor enforces only the limits that are configured; it does not notice a guest that hangs or floods a shared path, nor stop it. Supervising a non-critical partition is established practice, cited in [partition_guardian.md](docs/architecture/partition_guardian.md); the project applies it on open hardware and measures it. | decided on 2026-11-21 that it exists; it runs as a host process (decided 2026-12-02, above). It must act on a guest by process id, never by name, so that it cannot stop the safety core's own process (see the placement decision below and [S14](docs/studies/S14_placement_of_the_safety_core_timing.md)) |
| The safety core runs as a process on the QNX host, not in a guest | Measured in [S14](docs/studies/S14_placement_of_the_safety_core_timing.md) on the Pi 4 with stand-in programs (100 Hz, 30 minutes per condition, the USB hop not in the chain): from a frame sent to the vehicle state readable, the host placement had a worst case of 151 to 175 µs with the demonstration running and with the Linux guest stopped six times, and with CPU load on the host 5 frames over 1 ms (the largest, 49 ms, was the first frame; all in the first minutes, none in the last 25, not explained); the guest placement, which also needs a bridge from the host, had 3 to 4 ms in those two conditions, 1.15 ms under the load with `qvm` above it, and 23 ms under the load with `qvm` at the load's priority. The guest placement works (with an uncached mapping and `qvm` above the load) but is slower and less predictable, and needs the gateway's USB device bridged to the guest. | decided 2026-11-21 by the owner on that evidence; limits of the evidence are in S14 (one board, single runs, stand-in rate); repeat on the 8 GB board and on the vehicle's hardware |
| The auditor is a read-only process on the QNX host, beside the safety core | It only reads and records. A guest would still depend on the hypervisor and the host kernel, and would need a copy of the region fed by the host and about 512 MB of the 2 GB board; independence from a host kernel fault can only come from outside the SoC (the gateway already watches the core's heartbeat), which is not the aim of this version. See [auditor.md](docs/architecture/auditor.md). | decided 2026-11-22; shares the host kernel with the core: a dependent-failure candidate for the FMEA |
| The FMEA is written in words that do not force a hypervisor or an operating system (safety core, non-safety domain, isolation mechanism, supervisor, gateway, request gate), and a Realisation sheet says how each of three ways of building the safety concept meets each mechanism: a hypervisor with the core in a guest, the core as a process on the host (chosen, S14), a separate processor | The HARA is independent of the design by method, and a generic FMEA lets another team reuse the analysis with another realisation column. The weaknesses of the chosen realisation are in it, not left out: the shared platform software, priority starvation, an action on the wrong target. Ratings are qualitative and assumed, rated on what is built today, so unbuilt controls count as absent | decided 2026-11-23; draft 0.3, ratings and the three-level criticality rule to be reviewed in the safety plan |
| The analyses stop at the vehicle interface: failures inside the sensors, actuators and mechanics are the vehicle supplier's | The item is generic software developed against an assumed interface. The hazards stay: software can cause them too, and missing, old or wrong data reaching the core is still the item's to handle (HARA assumption A-083) | decided 2026-11-26 |
| When the remote is lost, version 1 removes the throttle, brakes at 30 %, lights the hazard lights and centres the steering | Neither centring nor holding the last angle is right on every road, and following the lane would add a camera and a function out of scope. Known limitation: in a curve the vehicle goes straight while it stops (HE-009, HE-064) | decided 2026-11-26; to revisit in the safety concept |
| The injector board starts every fault from its serial console, one test, a group per feature or all, and shows the results there. A fault inside the Pi is carried out by whichever part has it when it reads the test code from the shared memory. The infotainment only shows logs, in a development build, mainly while tests run on the vehicle | One place to run and judge tests, no path from the Pi to the radio and no extra program in front of the safety core: the code arrives in frames that are already sent and is read from memory that is already shared. The cost: an unauthenticated field of a data message can start a fault in a development build | decided 2026-11-27 by the author; the message tests and the faults inside the Pi (2026-11-28) are built, the log screen is not |
| The second ESP32 is used only for fault injection. Its console opens with a menu, shows each result in colour and prints a report that a small laptop program saves; with no test running it feeds the Pi made-up data | It is also the cheap way for anyone to run and test the system without building the vehicle, and the colours show well in the video. A board cannot write a file on the laptop, hence the program; any terminal with ANSI colours still shows the menu | decided and built 2026-11-27 |
| A test's pass rule states what the failure analysis requires of the item, not what the present software does. Tests are written first and are meant to fail where the software falls short or a function is not built | A test shaped around the code only confirms it. The failures are the findings, and each rule can be traced to an analysis row and, for time limits, to a fault tolerant time interval | decided 2026-11-27 by the author; the time limits are draft estimates |
| A fault inside the Pi is carried out by a separate test program, which notes what it does in a shared region of its own; a development build of the safety core copies that number into the unused test tag of its commands, which is how the injector board knows the fault happened. A production build has neither this nor the copying of the test code | A test must not pass because its fault never happened. The core stays the only writer of the port to the gateway; the cost is that it reads one word written by test software, in development builds only, which changes nothing it commands | decided 2026-11-28 by the author |
| Licence: Apache-2.0 | See section 12. | decided |

## 10. Open questions

- Where the cluster runs in the end: on the host, as today, or in a guest.
- The partition guardian: its checks, its limits and what it does ([partition_guardian.md](docs/architecture/partition_guardian.md)).
- The eight failing tests: which are fixed before the submission and which are shown as findings.
- What the driver is shown and hears when the safety functions act or cannot act, and whether emergency braking reports itself unavailable during the 10 s of an
  override.
- Whether the front steering goes over the link as a share of the steering wheel's travel, as today, or as an angle.
- Whether the rear steering is part of the steering function in the safety item.
- Whether the turn indicators and hazard lights are in the safety item or treated as quality-managed (QM) functions.
- How the infotainment learns the vehicle's data (for the attitude application and a log screen).
- Whether QEMU is a second target, so that the project runs without any hardware.
- An internal submission date ahead of the 15 December deadline.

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
| `qnx/safety_core/` | the safety core: link input, frame rules, shared vehicle-state region, drive command, emergency braking, stability control; a reader and a laptop test |
| `qnx/auditor/` | the auditor: a read-only observer of the core that records refusals, stale sources, mode changes and flaws |
| `qnx/fault_agent/` | the test program of development builds that carries out the faults inside the Pi |
| `qnx/hypervisor/` | the Pi 4 hypervisor host image, the guests, the cluster and infotainment, the SD card |
| `esp32/` | firmware of the gateway and of the fault injector board, with the console program for the computer |
| `injection/` | the fault injection's test list, injector, judge, console menu and report (no operating system), with laptop tests |
| `config/` | the calibration table and the script that turns it into code |
| `sdv_common_components/` | git submodule: components that depend on no operating system (today the message frame) |
| `docs/architecture/` | link frame, vehicle interface, vehicle architecture, safety functions, calibration, fault injection, auditor, guardian, requests from Linux, naming |
| `docs/safety/` | hazard analysis (`hara.xlsx`, with an `FTTI` sheet deriving the fault tolerant time intervals) and failure analysis (`fmea.xlsx`, draft 0.4, 53 rows, with `Scales` and `Realisation` sheets); each has a `Fields` sheet. The CSV files are exports, made by `export_csv.py`, so that changes show in version control |
| `docs/hardware/` | parts list, pin plans and drawings of the vehicle and the remote, board design files |
| `docs/studies/` | what was tested or weighed, including what was dropped, and why |
| `docs/plan/` | milestones, risks and the three-week plan |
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
