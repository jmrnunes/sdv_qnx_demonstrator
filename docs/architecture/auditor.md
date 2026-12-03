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

**Confirmed on 2026-12-02: limited, not moved into a guest** (author: if the auditor can be limited, that is the way; no complexity that is not needed). A small
QNX guest for the auditor was considered, to isolate it further, and is not taken: what the trial below showed to be dangerous, a runaway load, was contained by
locking it to one processor, and a guest would add a feed of the region, boot order, memory and new timing runs.

| Limit | State |
|---|---|
| priority below the safety core (40 against 50) | built |
| read-only mapping of the region | built |
| **locked to one processor** (processor 2) | built 2026-12-02 in the boot script (`host/vehicle_chain.sh`) on processor 3; moved on 2026-12-03, when processor 3 was reserved for the safety core; tried from the card, where it applies at boot |
| **not run as root** (user and group 60) | the same. It writes its log, and booted from the card it wrote flaw files to the card's flaw folder during a run of all tests |

**The auditor itself made to run away** (development build only, `qnx/auditor/runaway.*`, on SIGUSR1: busy loops for 16 s), with both limits, during test 40 on
the radio link, three runs from the Pi's memory (the last with the final build) and one with the image booted from the card: **the test passed each time, with
the longest time without a safety core command 0.050, 0.045, 0.052 and, from the card, 0.055 s** (limit 0.39 s). The auditor used 16.0 s of processor time in the 16 s, one processor whole. Four loops were asked for; two threads came to exist,
because the first loop holds the locked processor and the others are never created. Without the limits the auditor itself was not made to run away: the case
with four free busy loops (below) restarted the Pi.

**What the limits do not do:** a process in them can widen its own processor lock again (tried: allowed without root). They contain a fault that runs away,
not an auditor that acts against the system.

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
| `counter_backwards` | a source's counter went down with no sender restart counted, within one run of the core |
| `safe_state_missing` | an input is older than 700 ms and the core's mode is still normal after 300 ms |
| `safe_state_stuck` | every input is current and the core's mode has been a safe state for 1.9 s (the core takes a lost source back only after 1 s of it without a break) |
| `test_tag` | the injection tag in a unit's accepted frames changed, with the unit, counter and sender time (followed per unit since 2026-11-27: a unit without a test, such as the gateway with its status frames, no longer looks like the end of another unit's test) |
| `summary`, `auditor_started`, `auditor_stopped` | housekeeping |

## 5. The record of a flaw on the card

The normal log holds only changes, so on its own it shows little of what led up to a problem. The auditor therefore keeps the last 5 s of its lines in memory, together with a compact state line
(counters, mode, ages of the sources) every 100 ms. When a **flaw** is found, it writes those 5 s to a file in a directory on the card, then keeps adding every line to that file until 5 s have passed without another
flaw (so a stalled core and the missing safe state that follows it end up in one file), and at most 60 s per file. The file is synced when it is opened, at every flaw and when it is closed.
The file is named after the host time of the flaw (`flaw_<ms>.tsv`), and the normal log gets a `dump_opened` line with the name.

A flaw is what the chain should not do, not what it does correctly in reaction to a fault:

| Flaw (dumps) | Not a flaw (log only) |
|---|---|
| `core_stalled`, `core_restarted`, `command_write_failed`, `counter_backwards`, `safe_state_missing`, `safe_state_stuck` | `refused`, `frames_missing`, `sender_restart`, `source_stale`, `source_fresh`, `command_mode`, `core_resumed`, `test_tag` |

A source going stale is the injected fault, or a real loss of the link, and the core's change of mode is its answer: both are the item working, so they are in the log and in a dump only when a flaw is near them.
The list is a decision of the auditor (`isFlaw`, `auditor.hpp`) and is to be reviewed with the FMEA. At most 20 files per run: further flaws are logged with `dump_skipped`. If the file cannot be opened the log gets `dump_failed`.

## 6. Limits and open points

- The thresholds are the project's, not derived from a fault tolerant time interval; they come from the message rates and the FTTI work still to do.
- The normal log is a text file appended and flushed on every line. On the Pi it is on the RAM disk and is lost at a reboot; only the flaw files (section 5) go to the card. Nothing protects either from being altered.
  The files are named by the host's monotonic time, which restarts at each boot (the Pi has no clock set), so files from different boots cannot be ordered by name, and the limit of 20 files is per run, not per card.
  Not tested: a power cut during a write (the files are synced, the card is FAT).
- Nobody watches the auditor except the reader of its summary line. Its own liveness check (and the guardian's) is open.
- The guardian's actions are to be recorded next to the core's (partition_guardian.md section 3); the guardian does not exist yet.
- The join to the injection record needs the fault agent and its log, which do not exist yet; the auditor only publishes the side it can see.
- Whether the auditor is safety related, and at which level, is for the safety analysis (it is a safety mechanism by its effect on the evidence, not by acting on the vehicle).

## A crashing and a runaway auditor, tried on the Pi (2026-12-02)

New programs run from memory, driven by the injector board; measured on test 40, whose watching lasts about 16 s, as the longest time without a command of the
safety core (limit 0.39 s; 0.043 s in an undisturbed run).

| What was done | Longest time without a command | Seen |
|---|---|---|
| the auditor crashed (SIGSEGV) 8 times | 0.066 s | restarted each time; the core's process unchanged |
| one busy loop at the auditor's priority (40), two runs | 0.048, 0.067 s | passed |
| **four busy loops at priority 40**, free to use all processors, one run | 11.6 s, to the end of the watching | **the Pi restarted**; the SSH connection broke |
| four busy loops at priority 40 **locked to one processor**, three runs (processor 3 twice, 0 once) | 0.046 to 0.054 s | passed, no restart |

- The busy loops stand for a looping auditor; the auditor itself was not made to loop. It has one thread, so the one-loop rows are the nearer case.
- **The restart** is read as the hardware watchdog: `wdtkick` runs at priority 10, below four loops at 40, and the Pi's clock shows a start at about the time the
  commands stopped. It was not traced, and the case was not repeated. (Three runs attempted right after it ran against the card's older image and count for nothing.)
- **Locking to one processor contained the load.** At the time of these trials the auditor was not locked to a processor and ran as root; the limits above were
  built after them.
