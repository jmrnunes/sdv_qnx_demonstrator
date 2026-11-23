# The auditor (draft)

Status: draft, 2026-11-22. The auditor is the part of the Pi software that **records what the safety core did and checks it from the outside**. Version 1 is built
(`qnx/auditor/`); this note records what it is for, where it runs and why, and what it does not do.

## 1. Role

- **An observer, never an actor.** It reads the vehicle state region that the safety core publishes, read-only, and writes a record. It does not write into the
  region, send anything to the vehicle, or stop anything. The part that records is never the part that intervenes, so the record stays independent
  ([partition_guardian.md](partition_guardian.md) section 3).
- **It checks the core with thresholds of its own.** The core decides when an input is stale and when to enter its safe state. The auditor has its own numbers for the
  same questions (written in `qnx/auditor/auditor.hpp`, not copied from the core), so that a wrong value in the core is not repeated in the check of it. It reports
  when the core's behaviour disagrees with what the auditor can see in the inputs.
- **It produces the evidence for the fault-injection scenes:** what was refused and why, when a source went stale, what the core answered, and which injection was
  active (the test tag, with the counter and sender time that join it to the injection record, [vehicle_architecture.md](vehicle_architecture.md) section 4).

## 2. Where it runs: a process on the QNX host (decided 2026-11-22)

A separate process on the QNX host, with a priority below the safety core's and a read-only mapping of the region.

Why, and what the choice does not give:

- It only reads. It does not need a hypervisor boundary to stay an observer.
- **A guest would not escape the failure that matters.** An auditor in a guest still depends on the hypervisor and the host kernel: if they fail, the guest stops too. What a guest would
  add is a copy of the region fed by the host (a new writer, and the auditor would then audit the copy, not the source), the cost of the shared-memory crossing measured in
  [S14](../studies/S14_placement_of_the_safety_core_timing.md), and about 512 MB of the 2 GB board.
- Independence from a **host kernel fault** can only come from outside the SoC. That is not the aim of this version. The gateway ESP32 already is an observer outside the Pi: it
  monitors the core's heartbeat and takes over on its loss (vehicle_architecture.md section 5).

The limit, to be carried into the FMEA as a dependent-failure candidate: the auditor and the core share the host kernel, so one fault can stop both and the log would then be missing at the moment it matters. The
periodic summary line in the log (every 5 s) lets a silent log be told from a dead auditor, and the core's liveness is itself something the auditor records.

## 3. What it reads and does not read

It reads the region only: the last accepted frame of each kind with the host time it was published, the core's counters (accepted, refused by reason, frames
missing, sender restarts, commands sent and failed, the command mode) and the last accepted frame's unit, type, counter, sender time and test tag. It does **not** see the byte stream, so it does not
re-check the CRC or the framing; an independent decode of the same stream is a possible later step (it needs a tap on the port). It sees counts of refusals, not the refused frames.

## 4. What it records

One line per event: host time in ms, a tab, the kind, a tab, the detail. A summary line every 5 s.

| Kind | When |
|---|---|
| `attached` | it mapped the region; the counters at that moment are the baseline |
| `refused` | the core refused frames: the reason, the amount and the total |
| `frames_missing`, `sender_restart` | the core counted missing frames or a restart of a sender |
| `command_write_failed` | the core's write of a command did not go through |
| `command_mode` | the core's mode changed (normal, remote stale, vehicle stale) |
| `source_stale`, `source_fresh` | vehicle, drive, remote (older than 500 ms) or gateway (older than 2.5 s) |
| `core_stalled`, `core_resumed` | no command written for 250 ms while the core writes them; and the recovery (a core fed a test stream writes none and is not judged) |
| `core_restarted` | the core's counters went down: it started again with a fresh region; the new counters are reported from zero |
| `counter_backwards` | a source's counter went down with no sender restart counted |
| `safe_state_missing` | an input is older than 700 ms and the core's mode is still normal after 300 ms |
| `safe_state_stuck` | every input is current and the core's mode has been a safe state for 700 ms |
| `test_tag` | the injection tag of the last accepted frame changed, with the unit, counter and sender time |
| `summary`, `auditor_started`, `auditor_stopped` | housekeeping |

## 5. Limits and open points

- The thresholds are the project's, not derived from a fault tolerant time interval; they come from the message rates and the FTTI work still to do.
- The log is a text file appended and flushed on every line. On the Pi it is on the RAM disk and is lost at a reboot; a place on the card, rotation and a size limit are not done.
  Nothing protects the log from being altered.
- Nobody watches the auditor except the reader of its summary line. Its own liveness check (and the guardian's) is open.
- The guardian's actions are to be recorded next to the core's (partition_guardian.md section 3); the guardian does not exist yet.
- The join to the injection record needs the fault agent and its log, which do not exist yet; the auditor only publishes the side it can see.
- Whether the auditor is safety related, and at which level, is for the safety analysis (it is a safety mechanism by its effect on the evidence, not by acting on the vehicle).
