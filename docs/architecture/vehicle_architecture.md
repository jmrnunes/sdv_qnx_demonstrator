# Vehicle stand-in architecture (draft)

Status: draft, 2026-11-04. This document describes the **vehicle stand-in**: the RC
truck's hardware and the firmware on its ESP32. It is how the demonstrator is built. It
is not the item that is analysed.

The item is the generic software (README sections 4 and 5). The vehicle stand-in is
its **environment**, an abstraction of a real vehicle. So the stand-in's parts are not
rows of the failure analysis, and the hazard analysis does not follow the hardware we
happen to have. What the software has to assume about its environment, and which
failures of the environment it must tolerate, are written as assumptions (section 3).
The hazard analysis starts from the item definition: the four functions of section 4 of
the [README](../../README.md), the notional full-size car and the operating modes.

## 1. Hardware

```
                      VEHICLE (RC truck, development platform)

2-cell LiPo -- fuse, main switch, emergency stop --+--> BTS7960 --> traction motor
                                                   +--> INA219 (battery voltage only)
                                                   +--> step-down 5 V --> ESP32, Pico, servo rail,
                                                                        ultrasonics, buzzer

   radio (ESP-NOW) <---> gateway board and remote, over the air
                                |
┌────────────────────────────────────────────────────────────────┐
│                     ESP32 (vehicle board)                      │
├────────────────────────────────────────────────────────────────┤
│ I2C bus 0: PCA9685 (3 servos, lights), MPU9250, INA219, Pico   │
│ I2C bus 1: AS5600 (speed), on its own bus                      │
│ PWM and enable: BTS7960 traction driver                        │
│ Trigger and echo x4: ultrasonic corner sensors                 │
│ GPIO: beeper     UART0: console                                │
│ Radio: ESP-NOW, with the unit identifier                       │
└────────────────────────────────────────────────────────────────┘
                                | I2C bus 0 (the Pico is a slave)
┌────────────────────────────────────────────────────────────────┐
│                      Pico (lidar reader)                       │
├────────────────────────────────────────────────────────────────┤
│ 2 x VL53L0X and an AS5600 on the mount; lidar motor            │
│ Reports to the ESP32 as one I2C device                         │
└────────────────────────────────────────────────────────────────┘
```

Pins are in [vehicle_pinout.md](../hardware/vehicle_pinout.md) and the parts in the
[shopping list](../hardware/shopping_list.md).

## 2. Software on the ESP32

```
Commands in, outputs out

radio receive ----------+
(unit ID, counter,       +--> command check --> actuation task --+--> BTS7960 (traction motor)
 timeout)                      |                                  +--> PCA9685 (servos, lights)
                               |                                  +--> beeper
                    link lost: safe state (hazards, flashing brake lights,
                    minimum lights, motor off)

State out

ultrasonic task (interrupt capture) ----+
speed task (own timer, own bus) --------+
IMU task -------------------------------+--> vehicle state --> status task --> radio (to the gateway)
battery task (INA219) ------------------+
lidar link (non-safety) ----------------+

Watchdog task: checks that every task is alive. If one is stuck it cuts the
motor with a plain GPIO write, which does not depend on I2C.
```

Task rates are not fixed yet. They come from the requirements: the freshness of the
corner distances needed for braking, the control cycle of the actuators, and the
time within which a fault has to be handled.

## 3. What the analyses take from here

- **Hazard analysis:** the functions of the item, not this hardware.
- **Failure analysis:** the software elements of the item, each analysed one failure
  mode at a time. The intended elements are in section 5 of the README: the safety
  core, the cluster and display, the auditor, the Linux infotainment, the audio and
  the link to the gateway board. The requirements may change this list.
- **The stand-in:** it is the implementation of the interface in
  [vehicle_api.md](vehicle_api.md). That document lists each signal and command with
  the failures the software has to tolerate. They go into the assumptions register, and
  the software's checks for them become requirements.

## 4. Fault injection from inside the stand-in firmware (planned)

Besides the standalone fault-injection board (README section 7), the vehicle firmware
can inject faults from the inside while the truck is driven. The remote firmware gets
the same hooks only if a scenario needs a real remote in the loop; the faults of the
remote side, such as a stuck throttle or a skipped counter, come from the standalone
board, which plays the remote. This is the
environment misbehaving, which the safety core has to tolerate. No test code goes into
the item.

- **Build.** A development build, chosen when the firmware is compiled. The production
  firmware has none of it. Every message has a test tag field (A-039 in
  [vehicle_api.md](vehicle_api.md)), zero outside a test, and set to the identifier of
  the injection while one is active. The safety core and the auditor only copy the tag
  into their logs. No decision of the safety core reads it. This is checked by running a
  scenario with the tag masked and comparing the reaction, which must be the same.
- **Hook points.** A few places where values cross the boundary: just after a sensor
  read, just before a message is sent, just before an actuator command is applied, one
  for each signal in [vehicle_api.md](vehicle_api.md). In the production build a hook
  expands to nothing. A new signal gets a new hook.
- **What is simulated.** Faults at the value level: a value held, dropped, offset,
  noisy, out of range, delayed or corrupted. Hardware faults such as a bus that hangs,
  a power dip or false echoes on the ultrasonic sensors are not covered; those are done
  by hand. Each injection is logged as applied before or after the conversion to
  full-size quantities, so a failing sensor and a failing abstraction can be told apart.
- **Scenarios.** A test is a named list of fault, start and duration. The random mode
  writes such a list from a seed, with a new fault every 3 to 5 seconds and at most one
  fault at a time unless the scenario says otherwise. Every fault belongs to a failure
  analysis row and an assumption in [vehicle_api.md](vehicle_api.md), and the random
  mode draws only from the faults the system claims to handle. A scenario may also be
  armed with a condition and fire when the situation arises, for example a frozen front
  distance while an obstacle is close and the speed is above a threshold. Such
  scenarios are scripted, not random, because a situation like an emergency stop is too
  rare to wait for. Which injections are too dangerous to run while driving, and are
  done on the bench instead, is decided per scenario.
- **Test catalogue.** One table in the repository gives every test a stable identifier,
  its class (value, link or Pi-side), the failure analysis row it exercises and what it
  does. The identifier is the one carried in the test tag, so the logs, the catalogue
  and the failure analysis refer to the same thing.
- **Tests on the Pi.** Routines such as a bit flip in memory are in a separate fault
  agent, not in the safety core. The build mode decides whether they exist: in the
  production build of the Pi software no fault-injection code is compiled in, and in the
  development build it is. The agent is started by a keyed trigger message that carries
  the test identifier. The agent looks the identifier up in the catalogue. A plain data
  message that carries a test tag never starts anything.
- **One cable, two channels.** The gateway board is plugged into the Pi with one
  standard USB cable, which gives one serial port. Every message on it has a channel
  marker, data or test. A small link driver on the Pi, which belongs to the untrusted
  channel, separates them: data goes to the safety core, and in the development build the
  test messages go to the fault agent. In the production build the driver only forwards
  data and discards anything else. The safety core checks every message it receives
  itself, so anything that is not a valid data message is rejected there even if the
  driver passes it by mistake. The gateway board, in its development build, is what
  turns a trigger from the radio into a test message.
- **Port opening resets the gateway.** The gateway's USB-UART chip has its modem control
  lines wired to the ESP32's reset and boot pins. Opening the serial port can reset the
  board or leave it in its bootloader with no firmware running. The Pi software must
  open the port in a way that starts the firmware, and a restart of the Pi software that
  reboots the gateway is treated as a loss of the link. To be checked at the first
  bring-up.
- **Injection log.** One record per injection, kept in the ESP32's flash and read out
  over USB afterwards (the vehicle board has no free pins for a memory card): seed,
  sequence number, fault, hook point, start in milliseconds since boot, duration,
  parameters, whether it was applied, and the message counter at the start.
- **Joining the logs.** The auditor logs, for each message, its counter, the sender's
  timestamp (A-038) and its own receive time. The test tag in the auditor's log
  names the injection directly. The counter and timestamp in the injection record
  still place an injection on the Pi's timeline without a shared clock, to within the
  radio latency jitter, for injections that no valid message carries: a dropped or a
  corrupted message has no tag that reaches the Pi. The auditor's log says what was detected and
  what the core did, and the join gives the detection time. "Applied" comes from the
  injection log, "detected and handled" from the auditor.

## 5. Limp modes (decided 2026-11-21, details open)

There are two limp modes, both outside the Pi, so that they do not depend on the Pi, the hypervisor
or the safety core:

1. **Gateway limp mode.** The ESP32 connected to the Pi takes command as a secondary controller if the
   Pi stops sending a heartbeat, or if the safety core sends a message that it has a problem. The remote
   then drives the vehicle through the gateway.
2. **Direct mode.** If the gateway is absent (only the remote and the vehicle are powered), the remote
   and the vehicle communicate directly and the vehicle still drives.

In normal operation the safety core rules over everything.

Consequences:

- The gateway is no longer only an adapter. It has a heartbeat monitor, a takeover and a forwarding path
  for the remote's commands, so it is part of the item and needs its own analysis. The decision log
  entry of 2026-11-21 records this.
- The vehicle accepts commands from one source at a time: the safety core through the gateway, the
  gateway in limp mode, or the remote directly. The order of priority and the handover are to be
  defined, so that two sources never act at once. A non-safety client that drives (an autonomy stack on
  the Linux side, if one is added) would be one more source, and it goes through the core like any
  request ([qm_requests.md](qm_requests.md)).
- The vehicle shows hazards and limits what it does in the limp modes, as in the safe state of section 2.

## 6. Open points

- The limits of the two limp modes, the time after which the vehicle enters each, the heartbeat and
  its timeout, the message by which the safety core reports a problem, and the rule for which
  command source the vehicle accepts.
- The rates and timeouts, from the requirements.
- The reset behaviour of the PCA9685 outputs (see the pinout).
- The channel marker is decided (a field of the frame, [link_frame.md](link_frame.md)). How the trigger key is handled, and whether a physical
  enable is added on top of the build mode (proposed, not decided). That the QNX USB
  serial driver (`devc-serusb`, started with the CP210x module) works with our gateway
  board is expected but not yet verified on it.
- The scenario file format and the exact record layout of the injection log.
- The width and content of the test tag: the sequence number of the injection alone,
  or the fault identifier as well.
