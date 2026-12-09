# Studies

Status: started 2026-11-11.

This folder records what was tried, what was found and why an idea was kept or dropped, so
that the design can be seen to come from tests and reasoning and not from luck. The
[README](../../README.md) says what the project **is and will be**; this folder keeps the
**hypotheses that were tested or weighed**, including the ones that were dropped. A dropped
hypothesis is never deleted: it is marked as dropped, with the reason.

How it connects to the other documents:

- [`docs/plan/risks.md`](../plan/risks.md) says what could go wrong and how it will be checked.
  A study says what the check found.
- The [decision log](../decisions.md) gives a short reason for each decision and points here for
  the evidence.

## Entry format

One file per study, named `<id>_<short_topic>.md`, with these headings:

| Heading | Content |
|---|---|
| Hypothesis | What was believed before the test, in one or two sentences. |
| Test | What was run, on what hardware and software, with what setup. Enough to repeat it. |
| Result | What was observed, with numbers. Anything not observed is said so. |
| Decision | Kept, changed or dropped, and the reason. |
| Superseded by | The decision or study that replaced it, if any. |
| Later test | What would be worth trying later, if anything. |

Rules: a study is written only for a real test or a recorded assessment. Reasoning that was
not tested is marked "reasoned, not tested". Keep each file short; put long logs next to the
spike and link them.

## Index

| Study | Topic | Status |
|---|---|---|
| [S01](S01_hypervisor_boot_and_first_guest.md) | QNX hypervisor on the Pi 4 and a first guest | first guest boots 2026-11-12; open: long run, second guest, shared memory, Linux guest |
| [S03](S03_display_ultrawide_vs_two_screens.md) | One ultrawide screen against two screens | ultrawide dropped 2026-11-09; two screens chosen |
| [S04](S04_display_ownership_under_the_hypervisor.md) | Who owns the screens when a guest runs the infotainment | hypothesis; steps 1 to 4 pass in short runs (2026-11-12) |
| [S05](S05_linux_guest_on_the_pi4_hypervisor.md) | A Linux guest on the Pi 4 hypervisor host | Linux guest boots with a GICv2 device-tree workaround; shared memory works with scalar accesses (2026-11-13) |
| [S06](S06_crude_cluster_and_linux_infotainment_with_touch.md) | A crude cluster on the host, a crude infotainment in the Linux guest, and touch | works in a first test (2026-11-13) |
| [S07](S07_boot_to_scene_priorities_and_guest_faults.md) | The scene starts by itself, the cluster is protected from the guests, guest faults are recovered | works in first tests (2026-11-18) |
| [S08](S08_cluster_look_from_a_reference_picture.md) | The cluster's look, adapted from a reference picture | first version drawn on the laptop (2026-11-18) |
| [S09](S09_infotainment_layout.md) | The infotainment layout: constant column, application bar, music application | drawn, used by hand on the panel: touch works, the knob feels good (2026-11-19) |
| [S10](S10_attitude_application.md) | The attitude application (aircraft and raw modes, yellow and red warning), simulated data | drawn and checked on the laptop, on the card; not yet used by hand (2026-11-19) |
| [S11](S11_audio_from_the_linux_guest.md) | Sound from the infotainment (Linux guest) to the host's USB dongle through a shared-memory ring | works, starts at boot, plays MP3 (2026-11-20) |
| [S12](S12_conversion_to_cpp.md) | The conversion of the code under `qnx/` from C to C++17 for MISRA C++:2023: the Linux guest part and the QNX host programs | runs on the Pi, written and checked (2026-11-19) |
| [S13](S13_music_visualiser_from_the_sound.md) | The music application shows the real track and bars that follow the sound | checked on the laptop, on the card; not yet judged on the Pi (2026-11-20) |
| [S14](S14_placement_of_the_safety_core_timing.md) | Where the safety core runs: a process on the QNX host or a QNX guest, by timing | measured 2026-11-21; host process chosen; longer runs and the 8 GB board not done |
| [S15](S15_radio_between_the_boards.md) | The radio between the gateway, the remote and the vehicle: the loss and the delay | power save off and fewer frames fixed the stale episodes (2026-12-08); remote through the real core on the Pi 0.07 % missing; one-frame vehicle protocol decided, not built |
| [S16](S16_vehicle_bring_up_on_the_truck.md) | The vehicle brought up on the truck one part at a time | lights, steering, motor, speed, battery, display, motion and four corners work with the core's stand-in (2026-12-09); the core in the loop is next |
