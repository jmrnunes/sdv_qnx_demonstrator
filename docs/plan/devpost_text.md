# Devpost submission text (draft)

Draft of the text for the submission form, written from this repository on 2026-12-13; every figure is in the linked documents. To be read and changed by
the author before it is entered. Category: **Automotive & Mobility**.

## Tagline

A software-defined vehicle on QNX 8.0: a safety core that decides, an infotainment guest that only proposes, and an RC truck that proves it.

## Inspiration

In a software-defined vehicle, the convenient software (apps, screens, music) and the software that must not fail (braking, steering) share one computer.
The question was whether QNX 8.0 and its hypervisor can keep them apart on a small board, and whether a safety function built requirements-first, the way
ISO 26262 asks, holds up when someone deliberately breaks things.

## What it does

A Raspberry Pi 4 on QNX 8.0 is the vehicle computer of a 1:12 RC truck, driven with a handmade remote over a 2.4 GHz radio through a gateway board.

- **The QNX safety core** is the only one that commands the truck: link checks with a safe state, a gear guard, the lights, steering trim, and three
  driving functions:
  - **Emergency braking**, a staged response from the stopping distance at the present speed: the driver is warned and the throttle eased from twice
    that distance, then the brake rises in proportion, full at the margin. The deceleration and reaction time were measured on the truck.
  - **Rear-steering stability control**: it compares what the vehicle should do with what its motion sensor reports, and steers the rear wheels against
    an unwanted turn.
  - **Cruise control**, which holds the driver's throttle.
- **The infotainment guest** (Linux under the QNX Hypervisor, not safety related) has music, an attitude display, a rear-steering mode and cruise
  control's buttons. It only **proposes**; the safety core checks each request and applies or overrides it. Nothing that stops a function goes through it.
- **The instrument cluster** on a second screen stays correct if the infotainment fails; the warning sounds come from QNX and win over the music.
- **Fault injection:** a fourth board stands in for the truck and the remote and runs 63 tests written from the failure analysis: stale, replayed,
  corrupted and missing frames, a frozen speed, a killed safety core, a loaded processor. Before the fixes 8 of the first 58 failed (kept on the branch
  `before-fixes`); now all 63 pass.

## How we built it

- **QNX 8.0 and the QNX Hypervisor** on the Pi 4: a host image built from the BSP with `mkifs`, the Linux guest under `qvm`, the safety core, its USB
  serial driver and its watchdog on a processor of their own, the guest on the other three.
- **Shared memory** for the vehicle state: written by the safety core, mapped read-only by the cluster and the auditor; the guest gets only a copy.
- **Screen API** for both panels, **io-snd** for sound, **devc-serusb** for the gateway.
- **Requirements first:** a hazard analysis and a failure analysis came before the architecture; the fault injection tests come from the failure analysis.
- ESP32 boards for the truck, the remote, the gateway and the fault injector, with our own firmware.

Where QNX is used, file by file: the README's section "Where QNX is used".

## Challenges we ran into

- The Linux guest's device tree describes an interrupt controller the Pi 4 does not have; the tree is rewritten at boot.
- Rough distance sensors made the first emergency-braking designs brake for nothing; the staged design from the stopping distance replaced them.
- Radio channels that worked in the morning failed in the evening; re-running the known-good build found the channel, not the code.
- 3D-printed gears make the speed ripple; it is now averaged over whole turns of the sensor's shaft.

## Accomplishments that we're proud of

- All 63 fault injection tests pass, and the failures before the fixes are kept for anyone to reproduce.
- The steering command makes the round trip through the Pi in 38 ms on average (62 ms at worst), and the rear wheels follow the infotainment's request
  30 ms behind the steering.
- The truck drives with the QNX safety core in the loop; emergency braking and cruise control work on it, and the stability control acts on it.

## What we learned

A partition is only as safe as the requests that cross it: the infotainment may ask, never command. And tests written before the code finds real faults:
8 of them, in software that looked finished.

## What's next

Reviewing the safety analyses, a safety plan and requirements register, faults injected while driving, and full throttle on a track.

## Built with

QNX SDP 8.0, QNX Hypervisor, C++17, Raspberry Pi 4, ESP32, PlatformIO, Python.

## Not claimed

Nothing here is certified or safe for use on a vehicle; most thresholds are guesses, and the hazard and failure analyses are unreviewed drafts.
