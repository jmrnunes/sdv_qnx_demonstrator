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

**Built for the first version** ([S11](../studies/S11_audio_from_the_linux_guest.md)): the music application's play state and the knob's level go
to the host through a shared-memory ring; the host plays the sound through the USB sound dongle and applies the level. The Linux guest owns the media, the
QNX host owns the sound hardware (so that warnings can be mixed in on the host).

**Open**

- One test track only; MP3 decoding, real tracks, video, and the priority of the audio programs next to the cluster. (The audio programs start at boot, S11; a boot without the dongle is not tested yet.)
- The screen's own speakers cannot be used: they play only HDMI sound and the SDK has no HDMI audio driver for this board (S11).

## 3. The hazard button

The hazard button is drawn and reacts to a touch (it shows its state), but **sends nothing to
the vehicle** in this version. Whether a non-safety screen may request the hazard function at
all, and through which path, is a safety question to be settled in the hazard analysis before the
button is connected to anything.

## 4. Applications planned

- **Music.** A vertical list of tracks on the left of the main area and an animation on the
  right, in the style of the visualisers of older media players. The tracks must be material the
  project may use (own or royalty free; the hackathon rules bar copyrighted music in the video).
  Until a sound path exists the animation runs on made-up data.
- **Vehicle attitude** (the first of the later features in the README): inclination, acceleration and
  heading, in an aircraft mode and a raw mode, with a yellow then red warning (yellow from 30 degrees, red from
  45, where the scale ends). Built with simulated data (S10); no sensor path yet.
- **Fault logs** (development builds only, planned): shows the logs while fault injection tests run, mainly on the vehicle. It starts nothing
  ([fault_injection.md](fault_injection.md)). Not built.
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
