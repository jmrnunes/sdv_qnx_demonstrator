# Fault injection

Status: **built 2026-11-27: five tests of the vehicle and remote messages, run from the injector board's serial console and passed on the real link. The test code is
published in the safety core's shared region (laptop test only, not on the Pi yet). No fault inside the Pi and no screen for the logs is built.**

Directed by the author on 2026-11-27:

- the **injector board** (a separate ESP32, not wired to the Pi) triggers every fault: one test, a group (per feature) or all, from its serial console;
- the **serial console shows the results** of the tests;
- the **test code** goes to whoever needs it through the shared memory the software already uses, and each of them triggers whatever fault it has to;
- the **infotainment only shows logs**, in a development build, mainly while tests run on the vehicle.

This is the first part of the fault injection described in [vehicle_architecture.md](vehicle_architecture.md) section 4.

## 1. The path

```
 laptop            injector board (dummy vehicle)                 gateway            QNX host
 serial    --->    runner: starts tests, judges them    ~radio~>   passes   --USB-->  safety core ---> shared region: test code
 console   <---    injector: damages, repeats or        <~radio~   on       <--USB--    (commands)       read by whoever has a fault
 (results)         holds back its own frames                                                            to carry out (not built)
```

- A **message fault** is made by the board itself, in the frames it sends. What reaches the safety core really came over the radio.
- A **fault inside the Pi** (for example a flipped bit) is to be carried out by the part of the software that has it, when it sees its test code. The code is the
  test tag that is in every frame (A-039); no other message and no separate link program is needed. **None of these faults exists yet.**

## 2. Console

On the board's USB port, 115200, each line ended with Enter:

| Line | What it does |
|---|---|
| `run -l` | lists the groups and tests |
| `run -t 3` | runs one test |
| `run -g loss` | runs the tests of a group |
| `run -a` | runs all tests |

Tests run one after the other. Each starts once the core has been in normal mode for 2 s, and is reported as not run if that does not happen within 10 s. The
console shows a line when a test starts, one with its result, and a count at the end; the board's periodic status line is silent while tests run.

**What a result means.** The board judges only what it can see: the safety core's drive commands. A test **passes** if the commands never stopped for more than
500 ms and either the safe-state flag appeared and had gone again 1.5 s after the test, or, for a test that expects no reaction, never appeared. It cannot see
whether a damaged or repeated frame was refused, or why: that is in the auditor's record on the Pi. So test 1 would also pass if its damaged frame never arrived.

## 3. Test catalogue

| Test code | Group (feature) | Name | What the board does | What the safety core should do | Failure analysis rows |
|---|---|---|---|---|---|
| 1 | `integrity` (frame integrity check) | One corrupted frame | flips one bit of one vehicle frame, after the check value was made (active 0.5 s) | refuses it (bad CRC), counts a missing frame, keeps its mode | FM-005 |
| 2 | `integrity` | Corrupted vehicle data | the same for every vehicle frame, 3 s | refuses all; after 500 ms the vehicle is stale and it enters the safe state; recovers | FM-005, FM-009 |
| 3 | `counter` (counter and timestamp check) | Repeated vehicle data | sends the last vehicle frame again in place of each new one, 3 s | refuses them as repeated; safe state; recovers | FM-006, FM-009 |
| 4 | `loss` (loss of inputs) | Vehicle silent | sends no vehicle frames, 3 s | safe state (vehicle stale); recovers | FM-009 |
| 5 | `loss` | Remote silent | sends no remote frames, 3 s | safe state (remote stale); recovers | FM-009 |

The code's copy of the list is `injection/catalogue.hpp`. A test code is never reused.

## 4. The test code in the shared region

The core copies the test tag of each accepted vehicle and remote frame into its region (`testCode`, region version 5). A reader calls `activeTestCode()`
(`qnx/safety_core/vehicle_state.hpp`), which gives the code in a recent frame of either, or 0; the gateway's status frames, which have none, do not disturb it. A
reader that carries out a fault does so when the value changes to its number.

- **The safety core never reads it.** It copies it, as it already did into the record of the last accepted frame.
- **Only a development build may contain a reader that acts on it.** No reader exists, so no build option has been made for it yet.
- This **changes an earlier rule** of the design, that a data message carrying a test tag never starts anything (a keyed trigger message was to start Pi-side
  faults), and the wording of assumption A-039 ("it is not a command and never enables anything", [vehicle_api.md](vehicle_api.md)), **which has not been edited
  yet**. Now the tag in a data message starts faults, in a development build. It is not authenticated: until the messages are
  ([vehicle_api.md](vehicle_api.md) section 5.11), anything that can send frames the core accepts could start a fault in such a build.
- The Linux guest cannot see this region. Bringing the code and the logs to it needs a one-way copy from the host, which is not built.

## 5. Results

Laptop (`qnx/safety_core/build_selftest.sh`): the runner, the injector, the console's commands, the real receive checks and the control logic in one loop,
including a core that does not react, one that stays in its safe state and commands that stop, which fail the test.

Real link, 2026-11-27 (gateway on the Pi, injector board on the laptop, `run -a` typed on its console):

| Test | Console: result | Safe state after | Normal again after | Frames affected |
|---|---|---|---|---|
| 1 | pass, no safe state | | | 1 |
| 2 | pass | 0.53 s | 3.14 s | 90 |
| 3 | pass | 0.54 s | 3.13 s | 90 |
| 4 | pass | 0.54 s | 3.13 s | 90 |
| 5 | pass | 0.54 s | 3.09 s | 60 |

The times are from the start of the test, as the board saw the commands. In the same period the core on the Pi refused 91 frames for a bad CRC and 90 as repeated,
counted 331 missing frames (the number the laptop test gives), changed to vehicle stale three times and to remote stale once, and the auditor reported no flaw.
(The Pi was running an image without the fault injection changes, so its auditor and core had neither the new test code nor the change below.)

A second full run the same day, started by the author from the console: the Pi's records, read afterwards, show the same counts (91 refused for a bad CRC, 90 as
repeated, 331 missing) and no new flaw file. The author watched the instrument cluster: it showed NO LINK during tests 2 to 4 and came back afterwards.

An earlier run on the same day, with the tests started another way, showed that the auditor's log reported the tag going off and on every second, because the
gateway's status frames carry none. The auditor now follows the tag per unit; a run of two tests with the changed auditor, from the Pi's memory, logged one start
and one end for each.

## 6. Not done

- Any fault inside the Pi, and the one-way copy of the test code and the logs to the Linux guest.
- The infotainment application that shows the logs, in a development build.
- The new core on the Pi.
- A log kept on the injector board, scenarios, the random mode with a seed, value faults.
- The same hooks in the vehicle firmware, which does not exist yet.
