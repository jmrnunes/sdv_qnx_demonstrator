# Demo video material

The demonstration video for the hackathon is made from material that is in this
repository, so that what it shows can be traced to files here and, where it shows
the system running, reproduced from the repository.

Nothing is here yet except this file. The material is added as the video is made.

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

- **A hidden maintenance screen for the failures.** To make injected failures visible in the
  video, the auditor's messages could be shown on the vehicle's own display, in a screen that is
  not part of the normal use (opened with a hidden gesture, and only in the development build,
  because the log names the fault injection, which is a test feature). The screen would be
  recorded while the vehicle drives, and mixed with the footage of the vehicle and the cluster
  in the editing, instead of filming everything in one shot or connecting a laptop to the
  vehicle during the run. Nothing is built; the auditor and its log do not exist yet, and where
  the screen would run (Linux guest or QNX host) is open.
