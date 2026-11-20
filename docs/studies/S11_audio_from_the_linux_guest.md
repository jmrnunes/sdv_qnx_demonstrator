# S11: sound from the infotainment (Linux guest) through the host's USB sound dongle

Status: **works in a first test on the Pi (2026-11-19); started by hand, not yet started at boot; the track is a 40 s clip of the author's own soundtrack, converted for the test.**
Risk register: none directly; follows [S09](S09_infotainment_layout.md). The knob and the music application's play button were meant to control sound
(`docs/architecture/infotainment_design.md`, section 2).

## Hypothesis

The music application in the Linux guest can play sound and the volume knob can control it, although the guest has no sound hardware, by sending the audio to the
QNX host, which owns the USB sound dongle, through a shared-memory ring like the ones already used for frames and touch.

## What was found out first

- **The screen's own speakers cannot be used.** The 10.1 inch panel's speakers and its 3.5 mm output play only the sound that arrives over HDMI (tested by the author with a laptop and with the Pi).
  The QNX SDK has no HDMI audio driver for this board (its sound sources hold only the Pi's 3.5 mm PWM jack and an I2S codec), so the sound comes from the USB dongle, to headphones or a separate speaker.
- **QNX has no ready-made sound device for guests in this SDK.** `qvm`'s `vdev` modules installed here include blk, console, entropy, net, shmem, serial and watchdog, and none for sound. The sound vdev
  (`vdev-virtio-snd`) is documented only in the 7.1 *Advanced Virtualization Frameworks* documentation, and that documentation says that shared audio management for Linux guests needs the supplier's engineering services. Not
  found for this SDK; the 8.0 release notes were not read for it.
- **The host side works:** `io-snd` (QNX 8.0) with the dongle's driver `sndrv-ctrl-usb.so` and the configuration file `io_snd_usb.conf` that ships in the SDK (`name=usb`, software mixer on), `libasound.so.5`, and the tool `aplay`.
  `io-snd` has to be started as `io-snd -c <file>`; the library path must include the folder of the `.so` files. Played with `aplay`, a test tone and a music clip come out of the dongle (heard by the author).

## Design (decided with the author)

- **Linux owns the media** (music now, perhaps video later): the decoding and the player are non-safety software and live where the codecs are.
  **QNX owns the sound hardware**, so that warning sounds can be mixed in on the host, outside the guest, and the knob can only scale the infotainment stream.
- **Transport: a shared-memory ring**, region `lxaudio`, made by the guest through the same shmem vdev and factory page as the other regions (no change to `linux_guest.qvmconf`). Layout in `qnx/hypervisor/tests/shm_audio.h`:
  a header (format, `playing`, `volume`, `head`, `tail`, a gap counter) and 256 KB of 16-bit PCM (1.5 s at 44.1 kHz stereo).
  Considered and not chosen: PCM over a virtual network with TCP (needs a network between guest and host, a network stack and its device thread on the host, and a larger interface to argue about in the safety analysis).
  SOME/IP is meant for service calls and signals, not a sample stream. **This choice rests on reasoning about the load and the interference, not on a measurement of the alternatives.**
- **Guest** (`qnx/hypervisor/ui/guest/audio_player.cpp`, class `AudioPlayer`, used by `lx_ui`; first written in C as `ui/lx_audio.h` and then converted, S12): reads a 16-bit PCM WAV file into memory and, in its own thread, keeps about 90 ms queued in the ring while the music application plays; it publishes the knob level and the play state.
  The ring is written in 64-byte blocks at 64-byte positions, like the frame copy (device memory). The track loops. One track only for now: every list entry plays the same file.
  The WAV file is `/music/track.wav` in the guest's image, if there is one; `init` then starts `lx_ui` with `wav=/music/track.wav`. Without the file there is no audio ring and nothing changes.
- **Host** (`qnx/hypervisor/host/audio_sink.cpp`): maps the region, applies the volume (squared curve) to the PCM and pipes it to `aplay`. The guest is not safety related, so nothing in the region is trusted: format, counters and volume are checked before use,
  the sink never waits for the guest (an empty ring is silence, out-of-range counters make it drop the ring and go on), it plays only while `playing` is set, and it maps the region again if the guest was restarted and made a new one.
  A gap is counted when the sound card has played everything written and the next data is late.
- Warning sounds are not part of this and do not pass through the sink; the knob does not affect them.

## Results (2026-11-19, Raspberry Pi 4, the dongle with headphones)

- Played from the touchscreen: the author pressed play, turned the knob and paused ("seems ok"). Details such as the delay of pause were not measured.
- **Timed test, 5 minutes each, one guest start** (test aid: the argument `autoplay` of `lx_ui` makes the guest play without the button; the second phase stops the host's sink, so the guest queues up to 16 KB and then writes nothing; no touch during the test):

  | | cluster frame rate (2-second samples) | audio |
  |---|---|---|
  | with audio playing (first 5 min) | mean 59.9 fps, minimum 58.0, none at or under 50 fps | 0 gaps; at every write at least 46 ms of audio was queued |
  | sink stopped (second 5 min) | mean 55.4 fps, minimum 30.0, 19 samples at or under 50 fps | - |

  **Second run, the opposite order** (also 2026-11-19, with the guest's user interface already written in C++, S12; sink stopped first, audio playing second, same 5 minutes each, no touch):

  | | cluster frame rate (2-second samples) | audio |
  |---|---|---|
  | sink stopped (first 5 min) | mean 53.2 fps, minimum 30.0, 36 samples at or under 50 fps | - |
  | audio playing (second 5 min) | mean 59.7 fps, minimum 53.1, none at or under 50 fps, 6 under 58 | 0 gaps; at every write at least 46 ms of audio was queued |

  So audio did **not** make the cluster worse, in two runs in opposite orders. The slower phase was the one **without** audio both times, the same kind of dip as in [S07](S07_boot_to_scene_priorities_and_guest_faults.md) (cluster at 30 fps for 20 to 45 s, mechanism unknown). The order of the phases (time since the guest started) therefore does not explain it. **Why the cluster is steadier while the sink and `aplay` run is not known**; it was not investigated (a possible next test: replace the sink by a process that only wakes up periodically, to see whether any running host process has the same effect). Two runs are too few to say more.
- Raw data: the cluster log and the sink log of the run are kept outside the repository (author's working folder).

## Not done / open

- Not started at boot: `io-snd` and `audio_sink` are started by hand (and live in RAM). To be started last and without waiting for the dongle in `host/demo.sh`, so that a missing dongle can never stop the scene.
- The knob level is scaled in the host only; whether the level goes to the mixer as well, the audio of the real tracks, how tracks are chosen, and video are open.
- The track: the test clip is the first 40 seconds of the author's own track made for the demonstration video, which he owns (the ownership certificate is in the repository, next to the track). The track and the certificate are in `docs/demo_video/soundtrack/`; a note about them may be added later. Video playback is for later.
  MP3 decoding in the guest needs a decoder (a candidate, not checked or added: the single-header dr_mp3, public domain or MIT-0); the test used a WAV made on the laptop (a 40 s clip is 7 MB in the guest's image).
- Priority of the sink and of `aplay` relative to the cluster is not set; the cluster runs at 25 and these run at the default 10.
- The right channel of the dongle's mixer read as muted once (unexplained); the sink scales the samples itself and does not use the mixer.
- A long run (hours) and a restart of the guest while playing were not tested.
