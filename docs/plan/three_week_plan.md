# Three-week plan (temporary)

Status: temporary, agreed 2026-11-20 with the author. It replaces the dates in
[milestones.md](milestones.md) (written on 5 November, the early milestones have
passed). The scope and the checks stay in [milestones.md](milestones.md) and
[risks.md](risks.md); this file only sets the order and the weeks. It is reviewed at the
end of each week and changed when the evidence says so.

Deadline: **15 December 2026, 14:00 ET (19:00 UTC)**. The plan freezes on 13 December (moved from the 12th on 2026-12-12).
The last four days (12 to 15 December) are kept for filming, the edit, the public
repositories and the submission. That leaves three working weeks.

Assumption to confirm: the weeks run Monday to Sunday, 23 November to 13 December;
the author's note counted "21 days plus 4 for filming", which fits 23 November to 11
December of work and 12 to 15 December of filming. The weeks below follow that.

## Week 0 (to 22 November): the Pi 4 shows music and a cluster

Milestone, reached and judged on the Pi by the author on 2026-11-20: the Pi 4 with 2 GB
runs the hypervisor, the instrument cluster and the infotainment with touch, real MP3
sound and the music visualiser (S06 to S13). Not yet measured: the processor load of
the audio thread and the cluster frame rate with it. The work from the last days is
uncommitted until the commit window (see the commit rules in the project notes).

## Week 1 (23 to 29 November): the Pi side mostly closed, the bench ESP32s talking

On the Pi:
- the message format and the vehicle API written and implemented (frame identifier,
  counter, timestamp, check value; [vehicle_api.md](../architecture/vehicle_api.md));
- the safety core on the QNX host: receives and checks frames, is the single writer of
  the shared region; the cluster shows the real state from it instead of test scenes
  (R3, R10, R15);
- the gateway ESP32 attached to the Pi over USB (R5) and receiving **dummy vehicle
  signals** from a second ESP32 that is the base of the fault injector (R6);
- the auditor logging what it sees;
- a first try of fault injection from the injector ESP32 into the Pi (the real
  injector's faults come later).

From the author, in parallel: the vehicle and the remote finished and assembled
(R7, R8, R14, R18 are the checks on that hardware).

Done when: the injector ESP32 sends dummy frames and a corrupted frame, the safety core
accepts the first and rejects the second, the cluster shows the difference, and the
auditor logs both.

## Week 2 (30 November to 6 December): integration

- the real vehicle and remote replace the dummy signals; the gateway talks to both;
- the vehicle firmware has the fault hooks and the injection log (R9);
- the standalone injector runs the first test catalogue against the real vehicle;
- chaos runs on the track start, with seeds logged and failing scenarios saved for
  replay (R11);
- the rear-steering path through Linux is measured for latency (R17) and the safe state
  on link loss is timed (R19); the extra applications and the icons in the
  infotainment are added if time is left.

Done when: the real truck drives through the abstraction with the safety core in the
loop and at least one injected fault is seen in the vehicle, the auditor's log and the
cluster.

## Week 3 (7 to 11 December): polish and first recordings

- fix what the integration week found; no new features;
- HARA and FMEA rows linked to tests (this runs in parallel from week 1, it needs no
  code);
- a clean clone builds and boots from the README (R23);
- the video is made in sections. Sections that no longer change are filmed as soon as
  they are stable, even in weeks 1 and 2 (the music and the cluster are already
  stable enough for a first take).

## 12 to 15 December: filming and submission

Plan freeze on 13 December (moved from the 12th). Filming, edit, public repositories with the licence
visible, the submission form filled in before the deadline.

## Video sections (to be refined; filmed when stable)

| Section | Can be filmed from |
|---|---|
| Infotainment and cluster on the Pi 4, music | now (week 0) |
| Safety core rejecting a corrupted frame, cluster reacting | end of week 1 |
| Fault injection on the real vehicle | week 2 |
| Chaos run on the track and the replay | weeks 2 and 3 |
| Failure analysis tied to the tests (HARA and FMEA) | week 3 |

## What can be cut first, if the weeks slip

In this order: the two extra infotainment applications and the icons, the lidar (R8),
the rear-steering assist law (R16, the envelope check stays), the remaining
scenarios. The minimum for the video, as the author set it: the infotainment and the
instrument cluster on the Pi 4 with 2 GB, and then the vehicle, the safety core and
the auditor shown working together.
