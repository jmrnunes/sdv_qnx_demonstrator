# Fault injection

Status: **built 2026-11-27: five tests of the vehicle and remote messages, run from the menu on the injector board's serial console and passed on the real link,
with a report saved on the laptop. The test code is published in the safety core's shared region (laptop test only, not on the Pi yet). No fault inside the Pi and
no screen for the logs is built.**

Directed by the author on 2026-11-27:

- the **injector board** (a separate ESP32, not wired to the Pi) triggers every fault: one test, a group (per feature) or all, from its serial console;
- the **serial console shows the results** of the tests;
- that board is used **only for fault injection**; its console opens with a menu, shows the results in colour and offers to save a report; with no test running it
  feeds the Pi made-up data, which also lets anyone run the system without the vehicle;
- the **test code** goes to whoever needs it through the shared memory the software already uses, and each of them triggers whatever fault it has to;
- the **infotainment only shows logs**, in a development build, mainly while tests run on the vehicle.

This is the first part of the fault injection described in [vehicle_architecture.md](vehicle_architecture.md) section 4.

## 1. The path

```
 laptop            injector board                                 gateway            QNX host
 serial    --->    runner: starts tests, judges them    ~radio~>   passes   --USB-->  safety core ---> shared region: test code
 console   <---    injector: damages, repeats or        <~radio~   on       <--USB--    (commands)       read by whoever has a fault
 (results)         holds back its own frames                                                            to carry out (not built)
```

- A **message fault** is made by the board itself, in the frames it sends. What reaches the safety core really came over the radio.
- A **fault inside the Pi** (for example a flipped bit) is to be carried out by the part of the software that has it, when it sees its test code. The code is the
  test tag that is in every frame (A-039); no other message and no separate link program is needed. **None of these faults exists yet.**

## 2. Console

On the board's USB port, 115200. `python3 esp32/fault_injector/injector_console.py <port>` shows it and saves the reports
([quick start](../../esp32/fault_injector/README.md)). Any terminal that shows ANSI colours can be used instead, without the saving; `pio device monitor` is set
up for it. Each line ends with Enter.

```
 FAULT INJECTOR                    safety core: answering

   1  Run one test
   2  Run a group
   3  Run all tests
   4  Live data
   5  Save report
 >
```

| Choice | What it does |
|---|---|
| 1 | lists the tests and asks for a number |
| 2 | lists the groups and asks for a number or a name |
| 3 | runs all tests |
| 4 | shows a status line every 2 s (frames sent and refused by the radio with the last error, commands received, gear, speed) until Enter |
| 5 | prints the report of the results since the board started |
| Enter | shows the menu again |

The commands `run -l`, `run -t 3`, `run -g loss` and `run -a` work as well, from any place in the menu.

Tests run one after the other. Each starts once the core has been in normal mode for 2 s, and is reported as not run if that does not happen within 10 s. A test
shows **TESTING** in yellow, then **PASS** in green, **FAIL** in red or **NOT RUN** in magenta with what was seen; a count ends the run. While tests run, the
menu takes no other choice.

**The report** is a Markdown table: for each result the test, its group and name, the rows of the failure analysis, the result, the time to the safe state and
back, the frames affected and the reason of a failure. It states what a result does and does not show. The board keeps the newest 40 results in memory (lost when
it restarts) and cannot write a file: it prints the report between two marker lines and `injector_console.py` writes what is between them to a new file in
`esp32/fault_injector/reports/` (not kept in git), with the laptop's date.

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

The code's copy of the list, with the analysis rows, is `injection/catalogue.hpp`. A test code is never reused.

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

Laptop (`qnx/safety_core/build_selftest.sh`): the runner, the injector, the real receive checks and the control logic in one loop, including a core that does
not react, one that stays in its safe state and commands that stop, which fail the test. The console, its menu and the report are tested with an imitated core
(`injection/build_selftest.sh`), the saving of the report by `esp32/fault_injector/injector_console_selftest.py`.

Real link, 2026-11-27 (gateway on the Pi, injector board on the laptop, `run -a` typed on its console, which then had typed commands only):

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

With the menu (same day), driven through `injector_console.py` by a script: all five passed again from choice 3, with times of 0.53 s to the safe state and 3.08
to 3.13 s back to normal and the same frame counts; the report was saved to a file; the group `loss` chosen from the menu passed; PlatformIO's monitor passed the
colour codes through. The Pi's core refused 91 more frames for a bad CRC and 90 as repeated in the full run, and no flaw file was added. How it looks on the
screen has not been judged by the author yet.

The first opening of the port after the board had been flashed delivered about 400 KB of unreadable bytes within a second, also to a plain serial read, and
sometimes repeated fragments of the start message; the second opening was clean. That is more than the port can carry in the time, so it was already waiting on
the laptop; the cause was not established. The console program drops what is waiting when it opens.

An earlier run on the same day, with the tests started another way, showed that the auditor's log reported the tag going off and on every second, because the
gateway's status frames carry none. The auditor now follows the tag per unit; a run of two tests with the changed auditor, from the Pi's memory, logged one start
and one end for each.

## 6. Not done

- Any fault inside the Pi, and the one-way copy of the test code and the logs to the Linux guest.
- The infotainment application that shows the logs, in a development build.
- The new core on the Pi.
- A log kept in the injector board's flash, scenarios, the random mode with a seed, value faults.
- A confirmation from the Pi that it saw a fault, so that a PASS cannot come from a fault that never arrived.
- The same hooks in the vehicle firmware, which does not exist yet.
