# S13: the music application shows the real track and an animation that follows the sound

Status: **written and checked on the laptop; on the card since 2026-11-20; the author looked at it on the Pi on 2026-11-20 and found the look good ("beautiful") and the bars "ok"; no lead or lag was reported, so the default 250 ms stays; the processor load and the frame rate on the Pi are not measured.**
Risk register: none directly; follows [S11](S11_audio_from_the_linux_guest.md) (the sound) and [S09](S09_infotainment_layout.md) (the layout).

## Hypothesis

The music application's animation, until now bars that move on made-up data, can follow the sound that is played, and the application can show the real track (title,
length, format) in its list, with a small amount of code in the guest and no extra process. The guest already holds the PCM it writes to the audio ring, so the analysis
needs no new data path.

## What was built

- **Analysis** (`qnx/hypervisor/ui/guest/spectrum.cpp`, class `SpectrumAnalyser`; no operating-system calls): a Hann-windowed FFT of 2048 samples (the last 2048 mono samples; stereo is
  averaged) every block of 1024 frames (about 23 ms), the power of the bins grouped into 28 bands spaced evenly on a log frequency scale from 60 Hz to 16 kHz, in decibels relative to full
  scale, with a tilt of +6 dB per octave above 200 Hz, mapped from -60..-8 dB to 0..1. The lowest bands are narrower than one bin (21.5 Hz) at this size, so the lowest bars can show the same bin.
- **Timing** (`audio_player.cpp`): the audio thread analyses each block it writes and stamps it with the time it should be *heard*: now, plus what is queued in the ring (head minus
  tail, over the byte rate), plus a fixed delay for the host's player and the sound server (`viz-delay=<ms>` of `lx_ui`, default 250 ms, **an estimate, to be tuned by eye and ear**).
  `spectrum()` hands the user interface the analysis for the present moment, and zeros while the music is paused.
- **Music application** (`music.cpp`): the bars rise at once and fall in half a second; the list's first entry is the real track (title, length, "MP3, 44.1 kHz, stereo"), the other entries
  are still placeholders; the title is also under the animation; the status text says "playing" or "paused" (it said "made-up animation, no sound yet").
- **Title:** the MP3 has no title tag (only an encoder tag and a cover picture), so the title is the first line of `<track>.title` if that file exists, else the file name with "-" and "_" as
  spaces and a capital first letter ("Half time ascent"). `linux-guest/make_linux_guest.sh` puts `/music/track.title` in the image.

## How it was checked

- `ui/guest/spectrum_selftest` (native), synthetic sounds: a sine peaks in its own band (or the next one: 100, 440, 1000, 4000, 10000 Hz), silence gives zero, a louder sine gives a
  higher level, white noise lights every band, mono input works. All pass.
- The mapping was chosen with the same program on the real track (statistics per band over the 190 s). With the first values (-72..-20 dB, 3 dB per octave) the low bands sat at the top
  (median 0.93) and the highs hardly moved (median 0.18); after the change the medians are 0.5 to 0.7 in all bands, the 95th percentile 0.77 to 0.9 and the maximum close to 1 (the track
  is loud). The look is a matter of taste and can be changed in two constants.
- The scenes of the infotainment self test show the real track in the list (scene 14, and 1 and 2 with a made-up test spectrum); looked at on the laptop. Against the renders of the C version
  (S12), scenes 0, 3, 4 and 6 to 12 are byte for byte the same; scenes 1, 2 and 5, which show the music application, differ only in its content (the first list row, the bars, the title and
  status text: the differing pixels lie in x 214..1201, y 112..581 for scene 1 and x 702..1201, y 124..581 for scenes 2 and 5). Scene 13 had no reference render.
- The program builds with the strict warnings on both toolchains (native and aarch64 Linux).

## Not done / open

- **Not judged on the Pi:** whether the bars agree with the sound (the 250 ms estimate), how they look on the panel, the processor load of the analysis in the guest (it adds one 2048-point
  FFT per 23 ms) and its effect on the frame rate and on the cluster.
- Only the first list entry is real; every entry still plays the same file. More tracks (the author owns more versions) need a list of tracks in the guest and one source per entry.
- The analysis is of what is *written*, not of what the sound card plays; with the sink stopped or the dongle missing the bars still move while the music "plays".
