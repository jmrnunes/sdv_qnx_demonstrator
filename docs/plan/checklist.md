# V1 checklist

Status on 2026-12-14. Deadline **15 December 2026, 14:00 ET**; plan freeze on **Sunday 13 December** (moved from the 12th by the author on 2026-12-12). Updated as work goes; the order of the weeks is in
[three_week_plan.md](three_week_plan.md), the risks in [risks.md](risks.md).

`[x]` done · `[~]` partly · `[ ]` not started · **?** to be decided

## Pi side

- [x] Hypervisor, Linux guest, two screens
- [x] Safety core: link checks, safe state, gear guard, emergency braking, rear-steering stability (injected data; most thresholds guessed)
- [x] Auditor, core watch, restart of the serial driver
- [~] Partition guardian: first version; floods of the shared rings and its own supervision not covered
- [x] QNX message passing and a resource manager (2026-12-14, branch `qnx_native_ipc`): the guardian tells the auditor of each restart (`name_attach`, a registered pulse, never waiting); `/dev/sdv/vehicle` and `/dev/sdv/guardian` as read-only files. On the card from a fresh clone's image; all 63 injector tests passed with it, the guardian's two restarts told to the auditor ([report](../safety/results/injection_report_2026-12-14_native_ipc.md)). Limit: a hung guardian leaves the auditor's listener waiting (its own loop is not affected)
- [x] Cluster: live vehicle data; telltales and messages for emergency braking and the stability control, blinking and lit at the start as a check (on the card; seen on the panel); since 2026-12-11 the lights the core commands (the truck reports none), indicators blinking while on (on the card; seen by the author); since 2026-12-12 the remote's demand reads "THR 80 %" over "STEER +60 %" ("BRAKE n %" while braking), checked by the author on the Pi. Seen that day: the cluster at 30 fps (copy and post 27 ms) against 58 fps the night before; drawing still 4 to 5 ms; cause not known, it looks fine
- [x] Infotainment: music with touch, and the attitude screen on the vehicle's data, both checked by the author on 2026-12-11 with the truck (on the card; no heading)
- [~] Warning sounds ([rules and what is built](../architecture/driver_warnings.md)): built and heard on the Pi; not told: the safety monitor's loss, the 10 s braking override; open: latching and a state that switches emergency braking off
- [x] Log screen: the Logs application, development builds only; single messages lost outside tests are counted, not listed (on the card)
- [x] Safety core (closed by the author on 2026-12-13): turn indicators, beams and horn from the joystick (built 2026-12-05; seen on the cluster; the bench vehicle has no horn); steering trim built 2026-12-06: native test, and on the Pi from the card on 2026-12-07 the remote's trim reaches the core as a signed value; on 2026-12-11 driven with the truck through the core: the trim works but needs a bit more amplitude: the core's authority raised from 10 to 20 %, the same as the gateway's failsafe (2026-12-11): driven on the stand and accepted by the author
- [~] Requests from Linux: the cruise control proposals, the rear-steering angle and the hazard button (both since 2026-12-11; the hazard button through the core checked by the author on the Pi with the truck: "perfect") and, in development builds, the fault injection's buttons; none of these paths is in the failure analysis yet, and the hazard button's was to be settled in the hazard analysis first ([infotainment_design.md](../architecture/infotainment_design.md) section 3)
- [x] Gateway takes over when the core fails (2026-12-10): with no frame from the Pi for 500 ms the gateway turns each remote frame into the drive command (unit 3, error code 1; `esp32/common/failsafe_relay.hpp`), trim at 20 %; 5-minute runs within 1 % missing, nothing refused; checked by the author on the stand ([S17](../studies/S17_trio_redo.md)). Open: twice the gateway stopped sending right after its USB port was opened, cause not known
- [x] The Pi joined to the gateway (2026-12-11): 921600 baud; the gateway does everything in its loop: the core's latest command on each remote frame (every 30 ms with the remote silent), the latest truck and remote frames to the Pi on a 30 ms tick. On channel 13 through the Pi: steering round trip mean 38 ms, worst 62 ms; with the safety core always in normal mode, the truck's longest command silence 55 ms, no safe state; driven by the author. `qnx/pi_bridge` measures the link without the core. Open: about 2 gateway USB writes a second dropped for a full buffer (the core still sees 97 % of the frames); the gateway's count of frames from the Pi below what was written in one run
- [x] Cruise control, proposed on the infotainment and decided by the core ([cruise_control.md](../architecture/cruise_control.md)): built 2026-12-05, on the
  Pi's card, the 0.5 s wait before "following" included (not tried on the table since); holding, the arrows and the brake tried on the table;
  following and slopes not; its way from Linux into the core is not in the failure analysis. On the truck on the stand (2026-12-11): it ends within about 1 s
  of engaging, by emergency braking's warning of the object in front, after speeding up; it starts its throttle at speed x 1.54 %, about twice what the author
  holds (to decide). The speed it and emergency braking judge by is now averaged over two turns of the speed sensor's shaft (the ripple of the 3D-printed
  gears: +-1.5 km/h to +-0.3), and the cluster's speedometer shows it: steady, checked by the author ([cruise_control.md](../architecture/cruise_control.md) section 7)
  Since 2026-12-13 (branch `cruise_control`, decided by the author): it **holds the driver's throttle** at engaging, scaled to the speed aimed at, instead of
  controlling the speed (the 1.54 % per km/h start came from the made-up bench model); laptop tests pass; on the Pi's card (edc635c) and tried by the author
  on the truck: "Purrrrrfect"; at higher speed on the stand emergency braking ends it, as designed ("no problem"); closed by the author on 2026-12-13. Not tried: following
  and slopes; its way from the infotainment is not in the failure analysis ([section 8](../architecture/cruise_control.md#8-holding-the-throttle-2026-12-13))
- [x] Rear-steering mode ([rear_steering.md](../architecture/rear_steering.md); on `main` since 2026-12-11, squashed from the branch `rear_steering`): the "Rear steering" application computes the rear angle in Linux (opposite to the front, full up to 25 km/h, none from 40 km/h, slider 1/3 to 1/1, set only in P); the core applies it, the stability control overrides it and now acts from 35 km/h. On the Pi's card (d17d671): the rear 30 ms behind the steering (121 ms before the two delay changes), checked by the author on the stand ("Now, it looks perfect!"), rechecked and closed by the author in the evening. Not tried: driving on the ground; the stability control's override with the truck
- [ ] **Open fault:** opening the Attitude application, the Linux guest's draw time climbs (16 to 63 ms a frame on 2026-12-11, 30 to 14 fps) and the guardian restarts the guest for its processor budget: the screen shows the cross meanwhile. Seen by the author several times before 2026-12-11's images too; on the laptop the same screen draws in 1 to 8 ms and does not climb. Cause not known
- [~] **Emergency braking redone as a staged response** (2026-12-12/13, the author's design; on `main` since 2026-12-13, squashed from the branch `vehicle_fault_injection`). It braked fully at about
  77 km/h against the stand's obstacle. The share-of-deceleration curves of 2026-12-12 (fed7def) hiccupped on the stand and on the ground: they braked at 54 to
  56 km/h with the obstacle at 16.9 m. Since 2026-12-13, by the author: from the stopping distance at the present speed (the measured full deceleration and
  reaction time, kept at 24 m/s² and 0.3 s as margins), the throttle eased in proportion from twice that distance to it, then the brake in proportion to
  full at the margin, from the vehicle's own speed reading, without rate limits ([emergency_braking.md](../architecture/emergency_braking.md)). Replayed
  against the recordings: on the stand only easing from about 47 km/h. On the Pi's card (067f997, then 550f4aa) and driven by the author on 2026-12-13: on the
  stand "in a sense, already better", then on the ground (recording `aeb_ramps2_2026-12-13.txt`: braking from 2.3 to 12.6 m on the ground; on the stand above
  77 km/h, as designed); not analysed further. FM-043 not revised. The warning leads the brake by less than 0.8 s (R152) between about 10 and 77 km/h
- [x] **Test 4 (vehicle silent) failed about half the time** (2026-12-12, ten runs), **solved** (and no harm seen from it by the author the next day): the safe state reaches the vehicle 0.519 to 0.570 s after its last frame,
  the limit is 0.55 s (0.511 s on 2026-12-05). The core's stale time was 500 ms; the rest is the core's command period, the gateway's wait since the trio
  redo (commits 8c092c0, 251eb9a: before, it passed each command at once) and the radio. Decided by the author: the core's stale time 470 ms (`kStaleAfterMs`,
  branch `vehicle_fault_injection`); the gateway unchanged. On the Pi: test 4 ten times 0.490 to 0.542 s, all passed
- [ ] Flood checks in the guardian

## Vehicle side — the biggest gap

- [x] Boards made; lights tested on the bench
- [x] Printed surround of the screens: ready (2026-12-10)
- [x] Vehicle assembled, firmware written (2026-12-10, env `vehicle`; on `main` since 2026-12-11, every step on the branch `trio-redo`; on 2026-12-11 the brake pushes against the measured turning, not the gear, after the wheels ran backward under emergency braking on the stand: validated by the author, [S17](../studies/S17_trio_redo.md) step E4): built step by step and each step measured for 5 minutes ([S17](../studies/S17_trio_redo.md)): radio, lights, both servos, motor, speed, battery gauge, corners (rewritten without busy waiting), motion, display (own task), the brake (accepted by the author), throttle inertia (4 s from 50 %), the motor's rpm from the gearbox (3.8 to 1); checked by the author on the stand, the gateway unplugged included. The link with the motor under load measured once (the remote's frames 1.3 to 1.4 % missing; the battery is in poor shape, a restart in a discharge run); not measured: the motor's temperature (no sensor, sent as 0); lights are not fed back (the truck obeys the commands); its report also gives the radio's last send error. The beeper and the RGB cabin LED have no code, the Park lock servo is dropped for now
- [x] Remote assembled, firmware written (`controls` build; its own code unchanged since ef24443, reviewed 2026-12-10: native test and both builds pass; rebuilt and flashed on 2026-12-11 for channel 13): steering, throttle/brake
  pedal, gear lever and trim from the ADS1115; the joystick gives the blinkers and the beams (held back: the high beam flash), its press the horn; the RGB LED
  shows what it hears (red nothing, yellow the vehicle, green the vehicle and the core). Driven through the gateway's failsafe and checked by the author on the
  stand on 2026-12-10. Hazard lights, rally mode and faults are typed on its USB console: no button for them; no recentre button
- [~] Low battery: usable-power gauge, warning, capped throttle, no motor drive ([rules](../architecture/driver_warnings.md#4-the-vehicles-low-battery-since-2026-12-05)):
  built, tried on the table with typed voltages; thresholds not checked on a discharge; no real motor; on the Pi's card
- [x] Calibration measured on the truck: servo middles (front 1645 µs, rear 1625 µs) and travel ±500 µs; the steering wheel table, servo position to front angle, for the stability control (`config/vehicle_calibration.json`, `steering.wheel_table`: circles on the tiles at 37, 77 and 96 % of the travel, 2026-12-09, right as the mirror of left); wheel perimeter 0.34 m; 0.385 wheel turns per sensor turn, checked on the ground on 2026-12-09: 10 tiles of 30 cm (3.00 m) driven straight, the speed sensor gave 3.0 to 3.08 m (one run; the spread is the way the log is summed); motor 3.8 turns per sensor turn; motor start duty 10 % forward, 12 % reverse. Not yet: the motion sensor's offsets
- [x] Drive with the safety core in the loop (2026-12-11): remote, gateway, the core on the Pi, gateway, truck; the Pi image with the 10-byte drive command, the 48-byte gateway status and the commanded lights on the card; driven by the author on the stand
- [x] Radio channel 13 (2026-12-11): on the evening of 2026-12-10 channel 1 (and 9) failed with unchanged firmware (the radios refused more than half their sends), 5 and 13 were clean, 13 the cleanest ([S17](../studies/S17_trio_redo.md)). What crowds channel 1 was not measured
- [ ] **?** Channel selector (idea, 2026-12-11): pick the radio channel on the infotainment during a recording; the request goes to the core, which announces "go to channel N" in its drive command for about a second (a temporary error code or a field of its own); the gateway passes it to the truck and the remote hears it on the air; all three switch at an agreed moment, and a board that hears nothing for about 2 s on the new channel goes back. Touches the truck, remote, gateway, core, drive command, infotainment, injector and docs. Simpler meanwhile: the channel sweep before recording (`run_channels.sh`, outside the repository) and a reflash to the best channel

## Fault injection

- [x] 63 tests from the injector board and a seeded chaos run, on injected data
- [x] "Before" recorded; branch `before-fixes`
- [x] "After" recorded (the author, 2026-12-13)
- [~] Open points: tests 58, 27 and 4 each failed once, not explained; tests 4, 26 and 27 pass with little margin. 2026-12-12, the injector rebuilt for the trio redo's frames and channel 13, against the Pi as it was: 62 of 63 passed, test 4 failed (see the Pi side); with the core's stale time at 470 ms all 63 passed ([report](../safety/results/injection_report_2026-12-12.md))
- [~] Faults on the running vehicle: from the vehicle and remote boards, singly and as a driving run (bench: a whole run of 58 tests completed; no verdicts); saved scenarios not built
- [~] Run, Stress and Stop buttons in the Logs app (development builds): built, on the card; each reached the boards from the screen (tried from memory; a whole stress run not completed)
- [x] AEB ON / AEB OFF button in the Logs app (2026-12-13, the author, for recordings; development builds): off, the core's emergency braking does nothing and is reported unavailable ([fault_injection.md](../architecture/fault_injection.md)). Laptop checks pass; on the Pi's card (550f4aa, guest 3985271698); used by the author on 2026-12-13 to switch emergency braking off while recording: "works perfectly"
- [ ] **Open: a restart in which the core heard nothing** (2026-12-13, about 01:15, after writing 550f4aa): every byte from the gateway refused (about 5,200 "bad encoding" in 2 minutes, at about 500 bytes a second), neither truck nor remote heard, the truck in the gateway's failsafe. Back on 067f997 it worked, and 550f4aa again, the same files, worked: not the build. Cause not known; if it comes back, unplug and plug the gateway's USB first
- [x] The safety core's fix of the late-frame lockout: on the card since 2026-12-05; run on the Pi from the card that day, all tests of the injector board: 63 passed, none failed or not run ([report](../safety/results/injection_report_2026-12-05.md))
- [x] All 63 tests again after cruise control and the lights went into the core, from the card, 2026-12-05: all passed ([report](../safety/results/injection_report_2026-12-05_cruise.md)); no test engages cruise control
- [x] The tests again after the trio redo (2026-12-12): the injector board rebuilt for the 10-byte drive command, the 48-byte gateway status and channel 13; all 63 passed with the core's stale time at 470 ms ([report](../safety/results/injection_report_2026-12-12.md)). No test yet for the trim, the requests from Linux, the gateway's failsafe or cruise control

## Safety documents

- [~] Hazard analysis and failure analysis: drafts, to be reviewed by the author (ratings changed on 2026-12-03 included)
- [ ] Item definition, safety plan, requirements register
- [ ] **?** Any MISRA claim: no MISRA checker has been run

## Submission

- [x] The work of 3 December and the warning sounds of 4 December committed and pushed (`main`; `before-fixes` kept); the trio redo squashed onto `main` on 2026-12-11 with the cluster's lights after it, `trio-redo` pushed and kept untouched as the reference for latency
- [x] Soundtrack and its ownership record
- [~] Video under 3 minutes, showing the system on the device. The author's plan (2026-12-12): recording from the 12th, starting with the parts that take
  time; rear steering and the other features shown on the bench (clearer there than on the road); the end on the ground, running on dust, with the fault
  injection. Each part closed on its own, so that the ending can be left out if it goes badly or cannot be done

  **Segments still to record** (the author, 2026-12-12, roughly in the video's order; priority 0 is mandatory, 5 nice to have):

  | # | Segment | Where | Priority | State (2026-12-14) |
  |---|---|---|---|---|
  | 1 | Infotainment: music playing, the attitude indicator briefly, out of it; the hazard lights, low and high beams | Pi | 0 | **done**: recorded and ready for the full video (the author, 2026-12-13); assembled (2026-12-14) |
  | 2 | The hazard analysis (HARA) being made, the failure analysis (FMEA), the architecture | screen | 0 | **done**: assembled (the author, 2026-12-14) |
  | 3 | A brief glimpse of the truck, the remote and the case as 3D models, sped up | screen | 1 | **done**: assembled (the author, 2026-12-14); only the models shown |
  | 4 | Fault injection with failing tests | injector board | 0 | **done**: assembled (the author, 2026-12-14), from the "before" run |
  | 5 | Fault injection with passing tests | injector board | 0 | **done**: assembled (the author, 2026-12-14), the "after" run |
  | 6 | Bench: the rear-steering mode | bench | 0 | **done**: recorded 2026-12-12; assembled (2026-12-14) |
  | 7 | Bench: cruise control | bench | 1 | **done**: assembled (the author, 2026-12-14); it holds the driver's throttle |
  | 8 | Balcony: emergency braking | balcony | 0 | **done**: assembled (the author, 2026-12-14); against a screen as the obstacle |
  | 9 | Balcony or outside: the stability control, with a high-speed camera | balcony / outside | 5 | **done**: recorded (the author, 2026-12-14); its override of the rear-steering mode not tried with the truck |
  | 10 | Bench, balcony or outside: the truck running with faults injected | any | 3 | **done**: recorded (the author, 2026-12-14), driving with the truck's build `vehicle_faults` (40 tests; on the branch `driving_fault_injection`, kept out of `main` on purpose); the first stand run (2026-12-13) worked until a brownout; Stop not yet seen |

  The author on 2026-12-14: everything but 9 and 10 is assembled, and a version without them ("zero") is kept in case the last recordings go wrong. Later that day: 9 and 10 recorded too.
- [x] Architecture diagram, 16:9, for the video: approved by the author 2026-12-11: `docs/demo_video/architecture_diagram.pptx`, two slides
  (QNX on the Pi in full, then a Morph zoom out to the vehicle side), every element a separate named shape; previews as PNG. Morph not yet seen in PowerPoint. On 2026-12-14 the repository's copy gained the status files and the guardian's notices; the video keeps the version it was made with
- [~] Rebuilds from a clean clone: checked on 4 December with the warning sounds; on 2026-12-11 from a fresh clone of `main` the three ESP32 builds, the gateway's, the core's and the cluster's tests pass (the clone needs `--recurse-submodules`); on 2026-12-14 from a fresh clone of what went into `main`: both Pi images (development and production) built, the development one's programs byte for byte those on the card; the four ESP32 builds (gateway, truck, remote, injector) and all eight laptop self tests pass; the guest's steps (fetch and make) not repeated; the card writing script is not verified
- [x] Repository and submodule public, licence visible (2026-12-13, checked without logging in: both public, Apache-2.0 detected). The submodule's
  address is now https (aac61c9), so a clone with `--recurse-submodules` works without a GitHub key; it reaches people once pushed to `main`
- [~] Video on YouTube; Devpost form. The rules checked against the repository on 2026-12-13: the README's status, full build steps and a "Where QNX is used"
  section brought up to date; the form's text drafted with the author (kept outside the repository). The author on 2026-12-13: no third-party program's interface
  and no Pi board visible in the video; the truck's brand marking with permission; the QNX Hypervisor from QNX Everywhere. Open: card writing from a
  clean clone (`write_sd_card.sh` not verified), the video's upload, the form

## Suggested order (2026-12-03)

| When | What |
|---|---|
| 3 Dec, evening | commit and push; check from a fresh clone |
| 4 to 7 Dec | vehicle and remote firmware, enough to drive through the safety core |
| 8 to 9 Dec | calibration and drive tests |
| 10 to 11 Dec | filming in sections; item definition and a short safety plan |
| 13 Dec | freeze (moved from 12 Dec) |
| 13 to 15 Dec | edit, repositories public, submit |

If the truck is not ready, the video shows the Pi and the injector, which can be filmed already.
