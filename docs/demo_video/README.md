# Demo video material

The demonstration video for the hackathon is made from material that is in this
repository, so that what it shows can be traced to files here and, where it shows
the system running, reproduced from the repository.

So far: the soundtrack and its ownership record (`soundtrack/`), and the architecture diagram (2026-12-11, a draft for the author's review):
`architecture_diagram.pptx`, two 16:9 slides with every box and arrow a separate, named shape for animation: QNX on the Raspberry Pi 4 in full, then a zoom
out (a Morph transition) to the truck, the remote and the gateway around it. `architecture_qnx.png` and `architecture_overview.png` are previews of the two
slides; `make_architecture_diagram.py` makes all three (python-pptx and Pillow), so a fact that changes is changed there. The rest is added as the video is made.

The overlay for the rear-steering scene (2026-12-13, the author's request: simple, to show mixed criticality while the rear steering acts):
`mixed_criticality_2x1.png` (1800 x 900), `mixed_criticality_23x10.png` (1800 x 783, 2.3 : 1), `mixed_criticality_3x1.png` (1800 x 600; these two have the same letter size, rows closer) and `mixed_criticality_16x9.png` (1600 x 900), a slightly see-through dark panel: the infotainment guest's rear-steering app
(not safety related) asks, the QNX safety core (safety related) checks the request and applies or overrides it, and steers the rear wheels; the QNX
Hypervisor keeps the two apart. The guest is not named by its operating system: the rules allow no third-party trademarks in the video (the author, 2026-12-13). `make_mixed_criticality.py` makes all four (Pillow, Liberation Sans).

`stability_control_3x1.png` (1800 x 600), the same panel for the stability-control scene: driving straight, the rear wheels twitch because the motion
sensor feels the vehicle turn a little while no curve is asked, and the core steers the rear against it (from 35 km/h full size;
[stability_control.md](../architecture/stability_control.md)). The same script makes it.

`agility_mode_6x1.png` (1800 x 300), a card with the author's wording (2026-12-13): "Agility mode", rear wheels turn the same direction, speed below
30 km/h. Not what the code does: the rear-steering mode turns the rear wheels opposite to the front, fully up to 25 km/h and fading to none at 40 km/h
([rear_steering.md](../architecture/rear_steering.md)).

## What goes in this folder

- `scenes.md`: one entry per scene of the video, with the time in the video, what is
  on screen, and where it comes from (a file in the repository, a script, or a
  logged run of the system with the commit it was made from).
- A descriptive transcript and an SRT caption file, both made from `scenes.md`. They say
  what is on screen and what it means, so that viewers who cannot see the video, or cannot
  hear it, can follow the project. The captions are optional: the transcript is linked from
  the project description and the SRT is uploaded as a caption track.
- The extra images used in the video that are not already elsewhere in the
  repository, such as sketches and diagrams. Images made with an AI tool are marked
  as such in `scenes.md`.
- The scripts that produce the animated parts, for example rows appearing in the
  hazard analysis sheet, and the log excerpts shown on screen.
- Short fast segments used in the video, if they are small enough for a repository.
  Long raw footage is not kept here; the finished video is on YouTube and linked
  from the project description.

## What is not here

- Third-party logos and trademarks, and other people's images or music. The video
  uses none, with one exception: the DAF marking on the vehicle model, which the project
  has permission to use.
- Anything that is a mock-up and is not marked as one. If a scene is staged or
  simulated, `scenes.md` says so.

## Ideas, not decided

- **A log screen for the failures** (an application instead of a hidden screen, decided 2026-11-27; built 2026-12-03,
  [infotainment design](../architecture/infotainment_design.md)). To make injected failures visible in the
  video, the logs are shown on the vehicle's own display by an application of the infotainment that exists in a development build only and starts nothing. The
  screen would be recorded while the vehicle drives, and mixed with the footage of the vehicle and the cluster in the editing, instead of filming everything in
  one shot or connecting a laptop to the vehicle during the run.
