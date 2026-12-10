# V1 checklist

Status on 2026-12-09. Deadline **15 December 2026, 14:00 ET**; plan freeze on 12 December. Updated as work goes; the order of the weeks is in
[three_week_plan.md](three_week_plan.md), the risks in [risks.md](risks.md).

`[x]` done · `[~]` partly · `[ ]` not started · **?** to be decided

## Pi side

- [x] Hypervisor, Linux guest, two screens
- [x] Safety core: link checks, safe state, gear guard, emergency braking, rear-steering stability (injected data; most thresholds guessed)
- [x] Auditor, core watch, restart of the serial driver
- [~] Partition guardian: first version; floods of the shared rings and its own supervision not covered
- [x] Cluster: live vehicle data; telltales and messages for emergency braking and the stability control, blinking and lit at the start as a check (on the card; seen on the panel)
- [~] Infotainment: music with touch; attitude screen on the vehicle's data (on the card; no heading; pitch and roll simulated by the injector, their signs not yet decided)
- [~] Warning sounds ([rules and what is built](../architecture/driver_warnings.md)): built and heard on the Pi; not told: the safety monitor's loss, the 10 s braking override; open: latching and a state that switches emergency braking off
- [x] Log screen: the Logs application, development builds only; single messages lost outside tests are counted, not listed (on the card)
- [~] Safety core: turn indicators, beams and horn from the joystick (built 2026-12-05; seen on the cluster; the bench vehicle has no horn); steering trim built 2026-12-06: native test, and on the Pi from the card on 2026-12-07 the remote's trim reaches the core as a signed value (the effect on the commanded steering not seen: no vehicle in that run)
- [~] Requests from Linux: only the cruise control proposals and, in development builds, the fault injection's buttons
- [~] Gateway takes over when the core fails: tried on the truck on 2026-12-08 with a stand-in on the gateway board (the remote's demands passed on at once as drive commands: lights, both servos and the motor followed, 0.1 ms in the gateway); the repository's gateway firmware does not do it yet
- [~] Cruise control, proposed on the infotainment and decided by the core ([cruise_control.md](../architecture/cruise_control.md)): built 2026-12-05, on the
  Pi's card, the 0.5 s wait before "following" included (not tried on the table since); holding, the arrows and the brake tried on the table;
  following and slopes not; its way from Linux into the core is not in the failure analysis
- [ ] **?** Rear-steering mode
- [ ] Flood checks in the guardian

## Vehicle side — the biggest gap

- [x] Boards made; lights tested on the bench
- [~] Printed surround of the screens: nearly ready
- [~] Vehicle assembled, firmware written: on the assembled truck, 2026-12-08 to 09, all working with the gateway stand-in: lights, both servos, motor, speed, battery gauge, display, motion at full size, four corners ([S16](../studies/S16_vehicle_bring_up_on_the_truck.md)); the firmware is a test build outside the repository, to be ported; the bench firmware in the repository is the older one; the beeper and the RGB cabin LED have no code, the Park lock servo is dropped for now
- [~] Remote assembled, firmware written: bench firmware with typed controls; `controls` build reads steering, throttle/brake and the gear lever from the ADS1115 (read on
  the table 2026-12-06, native test; on 2026-12-07 the Pi, booted from its card, saw steering, throttle, brake, trim and the gears move as the controls were moved, with no vehicle connected); the trim is read and sent (measured 2026-12-06; direction from the order of the moves, left negative and right positive as seen on the Pi), the core applies it (tried natively; on the Pi only its arrival seen); the joystick and its press read by a probe, not in this firmware; no recentre button
- [~] Low battery: usable-power gauge, warning, capped throttle, no motor drive ([rules](../architecture/driver_warnings.md#4-the-vehicles-low-battery-since-2026-12-05)):
  built, tried on the table with typed voltages; thresholds not checked on a discharge; no real motor; on the Pi's card
- [~] Calibration measured on the truck: servo middle and travel (both 1625 µs, ±500 µs), wheel perimeter 0.34 m, 0.385 wheel turns per sensor turn, motor start duty (10 % forward, 12 % reverse, wheels in the air) are measured; not yet: the steering angle in degrees, the speed over a measured distance, the motion sensor's offsets, anything on the ground
- [ ] Drive with the safety core in the loop: the remote's path through the gateway and the real core on the Pi is clean (0.07 % missing, S15); the vehicle's frame is not understood by the core until the one-frame protocol is built (decided, half done)

## Fault injection

- [x] 63 tests from the injector board and a seeded chaos run, on injected data
- [x] "Before" recorded; branch `before-fixes`
- [ ] "After" recorded
- [~] Open points: tests 58, 27 and 4 each failed once, not explained; tests 4, 26 and 27 pass with little margin
- [~] Faults on the running vehicle: from the vehicle and remote boards, singly and as a driving run (bench: a whole run of 58 tests completed; no verdicts); saved scenarios not built
- [~] Run, Stress and Stop buttons in the Logs app (development builds): built, on the card; each reached the boards from the screen (tried from memory; a whole stress run not completed)
- [x] The safety core's fix of the late-frame lockout: on the card since 2026-12-05; run on the Pi from the card that day, all tests of the injector board: 63 passed, none failed or not run ([report](../safety/results/injection_report_2026-12-05.md))
- [x] All 63 tests again after cruise control and the lights went into the core, from the card, 2026-12-05: all passed ([report](../safety/results/injection_report_2026-12-05_cruise.md)); no test engages cruise control

## Safety documents

- [~] Hazard analysis and failure analysis: drafts, to be reviewed by the author (ratings changed on 2026-12-03 included)
- [ ] Item definition, safety plan, requirements register
- [ ] **?** Any MISRA claim: no MISRA checker has been run

## Submission

- [x] The work of 3 December and the warning sounds of 4 December committed and pushed (`main`; `before-fixes` kept)
- [x] Soundtrack and its ownership record
- [~] Video under 3 minutes, showing the system on the device
- [ ] Architecture diagram, 16:9, for the video: in PowerPoint with separate elements if possible, so that the author can animate it being built up; otherwise
  a plain image to be adapted
- [~] Rebuilds from a clean clone (checked on 4 December with the warning sounds; to be repeated after the last commit); the card writing script is not verified
- [ ] Repository and submodule public, licence visible
- [ ] Video on YouTube; Devpost form

## Suggested order (2026-12-03)

| When | What |
|---|---|
| 3 Dec, evening | commit and push; check from a fresh clone |
| 4 to 7 Dec | vehicle and remote firmware, enough to drive through the safety core |
| 8 to 9 Dec | calibration and drive tests |
| 10 to 11 Dec | filming in sections; item definition and a short safety plan |
| 12 Dec | freeze |
| 13 to 15 Dec | edit, repositories public, submit |

If the truck is not ready, the video shows the Pi and the injector, which can be filmed already.
