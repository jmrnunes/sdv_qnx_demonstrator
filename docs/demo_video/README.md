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

`emergency_braking_3x1.png` (1800 x 600), the same panel for the emergency-braking scene: the sensors' distance ahead and the speed reach the safety
core, which from the stopping distance at that speed eases the throttle, then brakes in proportion; the driver is warned before it brakes
([emergency_braking.md](../architecture/emergency_braking.md)). The same script makes it.

`cruise_control_3x1.png` (1800 x 600), the same panel for the cruise-control scene: the infotainment guest's cruise app (not safety related) asks
on, off or a speed across the hypervisor's line; the safety core's cruise control decides, holds the driver's throttle, and the brake ends it
([cruise_control.md](../architecture/cruise_control.md)). The same script makes it.

`fault_injection_pt1_3x1.png` and `fault_injection_pt2_3x1.png` (1800 x 600), the same panel for the two fault-injection scenes: the injector board stands in
for the truck and the remote and injects faults into the safety core; the tests come from the failure analysis, written before the code. Part 1, before the
fixes: 50 of 58 pass, 8 fail (branch `before-fixes`); part 2, after them: 63 of 63 ([fault_injection.md](../architecture/fault_injection.md)). The same script
makes them.

`hara_3x1.png` and `fmea_3x1.png` (1800 x 600), the same panel for the safety analyses (segment 2), with the numbers of `docs/safety/`: the hazard
analysis, 69 hazardous events rated to an ASIL (10 D, 11 C, 27 B, 12 A, 9 QM) and 23 safety goals; the failure analysis, 53 failure modes, the 63 fault
injection tests written from it before the code, and the 8 faults they found and that were fixed. Both say they are unreviewed drafts. The same script
makes them.

`hara_reading_3x1.png` and `fmea_reading_3x1.png` (1800 x 600), how to read one row of each analysis, left to right as its columns: function and
malfunction, hazardous event, S E C, ASIL, safety goal with its safe state and FTTI; part and function, failure mode and cause, effect, S O D, control and
its test. `make_row()` measures every line and stops if one does not fit its box.

`agility_mode_6x1.png` (1800 x 300), a card with the author's wording (2026-12-13): "Agility mode", rear wheels turn the same direction, speed below
30 km/h. Not what the code does: the rear-steering mode turns the rear wheels opposite to the front, fully up to 25 km/h and fading to none at 40 km/h
([rear_steering.md](../architecture/rear_steering.md)).

## Overlay style (keep new overlays like this)

The overlays above share one look, approved by the author on 2026-12-13; new ones should follow it so the video stays consistent. All of it is in
`make_mixed_criticality.py`: `panel()` draws the background and titles and places three boxes, `box()` one box, `arrow()` one arrow; a new overlay is a new
`make_...()` function there, added to the list at the bottom.

- **Width 1800 px**; the height sets the shape: 900 (2:1), 783 (2.3:1), 600 (3:1), 300 (6:1, a title and two boxes); 1600 x 900 for 16:9. The letters keep
  the same size in pixels whatever the height; a lower image gets the rows closer, not smaller letters. Scaled to the same width on screen, they all read alike.
- **Panel:** rounded corners (radius 32), colour (11, 16, 32) at alpha 215, so the footage shows a little. Transparent outside the corners (PNG with alpha).
- **Letters:** Liberation Sans. Title 56 bold; subtitle 42 regular, muted (159, 179, 200); label under the boxes 38 bold; arrow labels 36 bold in the
  arrow's colour.
- **Boxes:** radius 22, outline 5; centred text: title 54 bold (44 when a word is long, as INFOTAINMENT), a kind line 36 bold in the outline colour
  (may be left out), then plain lines 40. Text (234, 240, 246).
- **Colours (fill / outline):** infotainment guest (58, 36, 96) / (195, 155, 240); safety core (138, 42, 20) / (255, 138, 92); sensor and inputs
  (16, 52, 72) / (80, 190, 230); wheels and vehicle (21, 51, 37) / (76, 195, 138); hypervisor line and label (59, 130, 196).
- **Arrows:** solid for what the core does, dashed for a request it may refuse; the label above the arrow.
- **Words:** no third-party names (no operating system, board or radio brand); short lines; what a box says must match the code and its doc.
- **Check:** run the script, look at every image for text touching lines or edges, and confirm with `git status` that the images not meant to change
  did not (the script rewrites them all).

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
