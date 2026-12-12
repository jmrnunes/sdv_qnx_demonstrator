# Infotainment design (draft)

Status: draft, 2026-11-19. This is the design of the infotainment screen (10.1 inch, 1280 x 800
touchscreen), written down as it was agreed, so that it does not depend on anyone remembering it.
The infotainment is **not safety related** (README section 4). What is decided and what is open
is marked in each section. The first version of the screen is built from this note (`qnx/hypervisor/ui/`,
`docs/studies/S09_infotainment_layout.md`).

## 1. Layout

```
┌──────┬──────────────────────────────────────────────┐
│ knob │ main area (the open app)                     │
│ home │  ┌─ track list ──┐  ┌─ animation ───────────┐ │
│ back │  │ 1 …           │  │   (visualiser)        │ │
│ open │  │ 2 …  ◄ playing│  │                       │ │
│ apps │  │ 3 …           │  │                       │ │
│      │  └───────────────┘  └───────────────────────┘ │
│ HAZ  ├──────────────────────────────────────────────┤
│      │  [music] [attitude] [app] [app] [app]        │
└──────┴──────────────────────────────────────────────┘
```

**Decided**

- **A column on the left, the full height of the screen, that is constant.** It looks the same
  and is in the same place whatever happens in the main area, and applications can never draw
  over it. The reason is safety: the driver always finds the same controls at the same spot.
- The column holds, from the top: the volume knob, *home*, *back*, *open applications* and, at the
  bottom, the red *hazard* button, always at the same position. The icons of the column are
  simple white outlines; the hazard button is red.
- **Home** shows the main screen with no application open (an image or a small animation).
  **Back** goes one step back. **Open applications** shows the applications that are running
  and switches between them.
- **A bar of application icons along the bottom,** starting to the right of the column, not under it.
- **Home has one button, for cruise control** (decided and built 2026-12-05; [cruise_control.md](cruise_control.md)); the rest of the home screen is as it was.
- Some applications may be dummies for now: they open, show that they are placeholders, and do nothing.

**Open**

- Which applications the first version has, apart from music and the attitude display.
- What the home screen shows.

## 2. The volume knob

**Decided**

- The knob is drawn on the screen above *home*, and is turned by dragging a finger around it.
  A ring round it shows the level from low to maximum. A picture of a real knob may replace
  the drawn one later.
- It controls the sound of the infotainment **only**. Warning sounds (README section 4) are not
  controlled by it, and turning the music down must never make a warning inaudible.
- While a warning sounds, the music is lowered (decided and built 2026-12-04; [driver_warnings.md](driver_warnings.md)).

**Built for the first version** ([S11](../studies/S11_audio_from_the_linux_guest.md)): the music application's play state and the knob's level go
to the host through a shared-memory ring; the host plays the sound through the USB sound dongle and applies the level. The Linux guest owns the media, the
QNX host owns the sound hardware (so that warnings can be mixed in on the host).

**Open**

- One test track only; MP3 decoding, real tracks, video, and the priority of the audio programs next to the cluster. (The audio programs start at boot, S11; a boot without the dongle is not tested yet.)
- The screen's own speakers cannot be used: they play only HDMI sound and the SDK has no HDMI audio driver for this board (S11).

## 3. The hazard button

Until 2026-12-11 the button only showed its own state and sent nothing to the vehicle; whether a
non-safety screen may request the hazard function at all was left to the hazard analysis.
**Since 2026-12-11 it asks the safety core**, decided by the author (for the video); the hazard
analysis has not been redone for it.

- A press asks for the opposite of what is shown. The guest writes the request into its region
  (`hazard_request`, tests/shm_vehicle.h); the host passes on only a new, numbered on or off, at
  most five a second (`qnx/hypervisor/host/hazard_proposals.hpp`), into an object of its own that
  the core reads (`qnx/safety_core/hazard_request.hpp`, `hazard_port.hpp`).
- The core lights the hazard lights while the screen **or** the remote's switch asks, and in its
  safe state as before (`body_controls.hpp`). A request standing when the core starts is taken as
  old. If Linux stops, the screen's last request stands; the remote's switch keeps working.
- The button shows what the core commands (its lights report, copied to the guest), so a request
  that did not arrive, or the safe state's hazard lights, are shown as they are; without that
  report it shows its own state. Checked by the author on the Pi with the truck on 2026-12-11.

## 4. Applications planned

- **Music.** A vertical list of tracks on the left of the main area and an animation on the
  right, in the style of the visualisers of older media players. The tracks must be material the
  project may use (own or royalty free; the hackathon rules bar copyrighted music in the video).
  Until a sound path exists the animation runs on made-up data.
- **Vehicle attitude** (the first of the later features in the README): inclination, acceleration and
  heading, in an aircraft mode and a raw mode, with a yellow then red warning (yellow from 30 degrees, red from
  45, where the scale ends). Built with simulated data (S10); no sensor path yet.
- **Logs** (development builds only; built 2026-12-03): the auditor's record while the system runs, for the video of the fault injection tests, mainly on the
  vehicle, and for debugging and testing. It starts nothing ([fault_injection.md](fault_injection.md)). Newest line at the bottom, the running test at the top;
  dragging scrolls back (the newest 512 lines are kept) and a button returns to the newest. Colours: **red** a failure that a test injects (named from the test
  list), **yellow** how the system reacts, **green** the return to normal, **white** anything else, and **white on a red bar** a flaw, something the system should
  not have done (also when a test provoked it, as when it kills the core). Repeated events are counted on one line. A message lost on its own while no test runs, which a radio link without acknowledgement does now and then, gets no
  line: a dimmed count under the lines holds them (since 2026-12-05). Two or more lost at once, and every loss during a test, are lines as before, and the
  auditor's record keeps every one. A production build has neither the
  application nor the program on the host that copies the record (`qnx/hypervisor/README.md`). Not shown: the logs of the core watch, the guardian's own and the
  fault agent's; that emergency braking or the stability control acts, which the auditor does not record; whether a test passed, which only the injector board
  knows.
- **Rear steering** (built 2026-12-11, branch `rear_steering`): in the bar, before Logs. A switch and a slider (from a third of the front angle to all of
  it), which can be changed only in P; a view from above of the four wheels, the front as the vehicle reports it and the rear as the safety core applies it;
  the speed, how much of the setting it leaves, and whether the core applies it. The law and the path: [rear_steering.md](rear_steering.md).
- Others: open (README section 4), and some of them may be dummies.

## 5. Where things run

**Decided for the first version.** The Linux guest draws the whole screen, the column included,
into the shared frame; the QNX viewer shows it and forwards the touch.

**Idea, not decided.** The QNX viewer could draw the column itself, on top of the guest's
picture, and read the touch on it. The column, the volume and the hazard button would then keep
working if Linux hangs, which matches the reason the column is constant. It would need a clear
split of who draws what, and some work in the viewer. To be decided after the first version has
been judged on the panel.

## 6. Written down elsewhere

- Phone pairing over Bluetooth is not planned (README section 4).
- A hidden maintenance screen for the auditor's messages is an idea for the demonstration video
  (`docs/demo_video/README.md`).
