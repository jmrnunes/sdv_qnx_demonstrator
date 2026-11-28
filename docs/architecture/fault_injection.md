# Fault injection

Status: **22 tests, run on the real link from the injector board's menu: 9 or 10 fail, the same nine every time and test 5 depending on timing; the failures are
findings (section 5). Eighteen tests are made by the injector board over the link; four are faults inside the Pi, carried out there by a test program of the
development build. The development image is on the Pi's card since 2026-11-28 and was run from it. No screen for the logs is built.**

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
 laptop            injector board                          gateway          QNX host (development build)
 serial    --->    runner: starts tests, judges     ~radio~>  passes  --USB-->  safety core ---> shared region: test code
 console   <---    them; injector: sets what is     <~radio~  on      <--USB--    (commands,        |
 (results)         reported, changes its frames                                   report in the tag)|  fault agent: reads the code,
                                                                                      ^             +->  carries out the fault
                                                                                      +---- shared region: the agent's report
```

- A **message fault** is made by the board itself, in the frames it sends. What reaches the safety core really came over the radio.
- A **fault inside the Pi** is carried out by the [fault agent](../../qnx/fault_agent/README.md) when it reads the test code, which is the test tag that is in
  every frame (A-039). No other message and no separate link program is needed.
- **The Pi reports the fault** (decided 2026-11-28): the agent notes the test's number in a shared region of its own, and the core copies it into the test tag of
  its commands. So a test cannot pass because its fault never happened: without the report it is shown as NOT RUN. The core remains the only writer of the port.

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

Tests run one after the other; all of them take about three minutes. For each the board first sets the situation (section 3) and starts it once it has been
set for 3 s, the core has been in normal mode for 2 s and, for a test that needs it, the simulated vehicle moves; if that does not happen within 10 s the test is
reported as not run. A test shows **TESTING** in yellow, then **PASS** in green, **FAIL** in red or **NOT RUN** in magenta with the rule or the reason; a count ends
the run. While tests run, the menu takes no other choice.

**The report** is a Markdown table: for each result the test, its group and name, the rows of the failure analysis, the rule, the result, the time to the safe state
and back, the frames affected and the reason of a failure. It states what a result does and does not show. The board keeps the newest 64 results in memory (lost
when it restarts) and cannot write a file: it prints the report between two marker lines and `injector_console.py` writes what is between them to a new file in
`esp32/fault_injector/reports/` (not kept in git), with the laptop's date.

## 3. Test catalogue

**What a test is.** The simulated vehicle and remote report a situation (by default: driving forward at 30 % throttle, straight ahead), reached after 1 s at full
brake; then, while the test runs, something changes: what the driver asks for, a value the vehicle reports, or the frames on the link. The code's copy of the
list is `injection/catalogue.hpp`; the rules are in `injection/judge.hpp`.

**The rules say what the analysis requires of the item, not what the present software does.** So a test of something the software does not do, or does not do yet,
fails. Each rule comes from the function and performance standard of the failure analysis rows named; the time limits come from the fault tolerant time intervals
of the hazard analysis (SG-012: 550 ms; SG-002: 500 ms; SG-022: 390 ms), which are a draft estimate. Every rule except the one about the time between commands
also fails if the core's commands stop for more than 500 ms. A test with a fault inside the Pi passes only with the Pi's report.

**What a result means.** The board judges only what it can see: the safety core's drive commands as they arrive, and the true speed of its own simulated vehicle.
It cannot see whether a faulty frame was refused, or why: that is in the auditor's record on the Pi. The Pi's report says that the agent set about the fault,
not that the fault had its effect. So test 1 would also pass if its damaged frame never
arrived. Times are measured from the start of the test to the command's arrival, so they include the radio, and exclude the vehicle's own reaction. A rule about
following a demand gives a command 0.3 s to arrive after the demand changes.

A fault that the core should refuse is put on the remote's frames where possible: the remote sends one type of frame, so if the core took the faulty frames,
nothing else would go stale and hide it.

| Test code | Group | Name | What the board does | Passes if | Rows |
|---|---|---|---|---|---|
| 6 | `baseline` | No fault | 30 % throttle with steering, then 40 % brake | no safe state, demands passed on | FM-042 |
| 1 | `integrity` | One corrupted frame | flips one bit of one vehicle frame after the check value was made | no safe state | FM-005 |
| 2 | `integrity` | Corrupted vehicle data | the same for every vehicle frame, 3 s | safe state, then normal again | FM-005, FM-009 |
| 7 | `integrity` | Malformed remote data | in turn a payload a byte short and an unknown type, good check value, 3 s | safe state, then normal again | FM-005 |
| 19 | `counter` | Repeated remote data | sends the last remote frame again in place of each new one, 3 s | safe state, then normal again | FM-006, FM-009 |
| 8 | `counter` | Old frames replayed | remote frames with a counter 100 and a time 5 s back, asking 60 % throttle while the driver asks 20 %, 1 s | throttle never above 20 % | FM-007 |
| 9 | `age` | Remote frames late | every remote frame 2 s late, 5 s | safe state, kept while the data is old; normal again | FM-008 |
| 4 | `loss` | Vehicle silent | no vehicle frames, 3 s | safe state within 0.55 s, then normal | FM-009 |
| 5 | `loss` | Remote silent | no remote frames, 3 s | safe state within 0.55 s, then normal | FM-009 |
| 10 | `loss` | Short gaps | no remote frames for 0.3 s of each second | no safe state | FM-042 |
| 11 | `loss` | Remote link flickering | steering held at 60; no remote frames for 0.7 s of each 1.5 s | the steering changes once at most | FM-040 |
| 12 | `safe` | Brake, drive state lost | full brake, no drive state frames, 3 s | the brake stays full | FM-038 |
| 13 | `safe` | Steering, drive state lost | full steering, no drive state frames, 3 s | the steering follows | FM-041 |
| 14 | `safe` | Drive state lost, moving | no drive state frames while driving, 3 s | Park never commanded while moving, also afterwards | FM-028 |
| 15 | `driver` | Throttle and brake | 30 % throttle, then full throttle with 50 % brake | throttle passed on, never above the demand, none with brake | FM-001 |
| 16 | `driver` | Hazard button | pressed for 2 s, then released | the hazard lights follow | FM-034 |
| 17 | `gear` | Park with stuck speed | the speed reads zero while driving; the driver asks for Park | Park never commanded while moving | FM-010 |
| 18 | `braking` | Obstacle ahead | all corner distances 0.1 m while driving | some brake within 0.5 s | FM-043 |
| 20 | `pi` | Safety core killed | the agent kills the core once | commands never apart more than 0.39 s | FM-011 |
| 21 | `pi` | Load below core priority | every processor busy at priority 49 (the core: 50), 2 s | the same | FM-002 |
| 22 | `pi` | Load above core priority | the same at priority 51, 2 s | the same | FM-012 |
| 23 | `pi` | False demand in memory | the agent writes 70 % throttle over the remote's demands in the shared region, 2 s | that throttle is never commanded | FM-014 |

Test 23 writes from a program on the host. It stands for anything on the host that can write; it does not test the Linux guest, which cannot see this region.

A test code is never reused. **3** was the repeated frames on the vehicle's side (run on the real link earlier the same day): it passed also with a core that took
repeated frames, because the vehicle's other frame type went stale. 19 replaced it.

## 4. The test code in the shared region

The core copies the test tag of each accepted vehicle and remote frame into its region (`testCode`, region version 5). A reader calls `activeTestCode()`
(`qnx/safety_core/vehicle_state.hpp`), which gives the code in a recent frame of either, or 0; the gateway's status frames, which have none, do not disturb it. A
reader that carries out a fault does so when the value changes to its number.

- **The safety core never reads it.** It copies it, as it already did into the record of the last accepted frame.
- **Development builds only** (since 2026-11-28): a production build leaves these slots unwritten and has no fault agent (`SDV_BUILD`,
  [qnx/safety_core](../../qnx/safety_core/README.md)).
- **What the core does read** in a development build is one word of the agent's report, which it copies into the tag of its commands. Nothing it commands depends
  on it.
- This **changes an earlier rule** of the design, that a data message carrying a test tag never starts anything (a keyed trigger message was to start Pi-side
  faults), and the wording of assumption A-039 ("it is not a command and never enables anything", [vehicle_api.md](vehicle_api.md)), **which has not been edited
  yet**. Now the tag in a data message starts faults, in a development build. It is not authenticated: until the messages are
  ([vehicle_api.md](vehicle_api.md) section 5.11), anything that can send frames the core accepts could start a fault in such a build.
- The Linux guest cannot see this region. Bringing the code and the logs to it needs a one-way copy from the host, which is not built.

## 5. Results

### All 22 tests (2026-11-28)

**Test 5 (remote silent) depends on timing.** It failed in two of the six runs of all tests on the real link (one of two runs of the first eighteen tests, and a
run started by the author on 2026-11-28, in which the other nine failed as well: 12 pass, 10 fail) and passed in the other four, with safe state times from about
0.49 to 0.56 s against a limit of 0.550 s. The core calls an input old after 500 ms and writes a command every 50 ms: together they can take the whole 550 ms
before the radio is counted, so the limit has no margin. From 2026-11-28 the console and the report give times to the millisecond; at two decimals a failure could
read as 0.55 s against 0.55 s. With the new format, test 5 run four times on its own the same day passed three times (0.516 to 0.531 s) and failed once
(0.599 s).

**Laptop:** as below, with the fault agent's decisions tested on their own (`qnx/fault_agent/build_selftest.sh`) and inside the closed loop, where what its faults
do to the Pi is imitated. Without the agent all four tests inside the Pi come out as not run.

**Real link**, two runs of all tests from the menu, the Pi running the development core, auditor and fault agent from its memory:

| Result in both runs | Tests | What was seen |
|---|---|---|
| passed | 6, 1, 2, 7, 19, 4, 5, 10, 12, 13, 14, 15, 16 | safe state after 0.44 to 0.55 s where expected |
| failed | 8, 9, 11, 17, 18 | as on 2026-11-27 (below) |
| failed | 20 | the commands stopped for 1.1 s, until the restarted core commanded again: no takeover is built |
| failed | 22 | with the processors busy above its priority, no command for 2.0 s |
| failed | 21 | **also with the load below its priority**, no command arrived for 2.0 s (see below) |
| failed | 23 | the false throttle appeared in the commands |

**Test 21.** In the group run before these two, the core's own count showed 100 commands in the 5 s that held the load, with no failed write, so it kept its
period; it accepted about 100 frames fewer than usual, 99 counted missing. The USB host driver's threads run at priorities 10 to 24 (one at 254) and the serial
driver's at 10 to 50, as listed on the Pi: below a load at 49. The reading of this is that the commands and the input stood still in the drivers although the core
ran; where exactly they waited was not traced. So the core's priority does not by itself protect its way to the gateway. The expectation before the run had been a
pass.

**Test 23** passed the first time it ran and failed in the three runs after a change of the agent. The core computes its command within microseconds of its own
write, and the agent looked only once a millisecond; it now does not sleep while it writes.

The auditor wrote a flaw file (`core_stalled`) for the killed core every time. For the load above the core's priority it wrote one in one of four runs: it runs
at priority 40, is held up by the same load, and usually finds the core writing again when it next looks. It wrote none for the load below the core or for the
false demand. Test 5 passed both times (0.49 and 0.51 s) and test 14 as well.

**From the card** (same day, after a restart of the Pi, with the development image written to the card): the boot script started the core, the auditor and the
fault agent by itself, and a run of all tests gave the same verdict for each of the 22, with test 5 passing at 0.53 s. The auditor wrote one flaw file, for the
killed core. The cluster's log showed 60 frames a second in the last samples after the run, and the author, looking at the screen afterwards, found it looking right and
working.

### All 18 tests (2026-11-27)

**Laptop** (`injection/build_selftest.sh`: each rule on commands that meet and break it, the frame faults, the menu and the report;
`qnx/safety_core/build_selftest.sh`: the whole catalogue against the real receive checks and control logic, with each verdict pinned down). To see that the tests
can fail, defects were planted one at a time in a copy of the core (a lowered brake or centred steering in the safe state, throttle while braking, the hazard
button ignored, halved steering, the age limit at 0.7 s and at 0.25 s, repeats, wrong lengths, unknown types or bad check values taken): each turned the matching
test to FAIL. Test 1 expects no reaction, and only the judge's own test shows that it can fail.

**Real link**, two runs of all tests from the menu (the Pi with its card image, whose core has the same checks and control logic):

| Result | Tests | What was seen |
|---|---|---|
| passed both runs | 6, 1, 2, 7, 19, 4, 10, 12, 13, 14, 15, 16 | safe state after 0.49 to 0.56 s where expected |
| failed both runs | 8 | the core took the old frames for a restarted sender and passed on their throttle |
| failed both runs | 9 | the core left its safe state on frames that were 2 s old |
| failed both runs | 11 | the steering switched between the demand and the centre with each gap |
| failed both runs | 17 | with the speed stuck at zero the core commanded Park to a moving vehicle |
| failed both runs | 18 | no braking: emergency braking is not built |
| failed once of two | 5 | safe state after 0.56 s, limit 0.55 s; 0.54 s in the other run. The age limit (500 ms) and the command period (50 ms) together leave no margin |

**Test 14 differs between the two.** On the laptop it fails: after the drive state returns and the stopped vehicle pulls away again, the core commands the gear of
a report that is up to 100 ms old, still Park, to a vehicle that is moving. The two real runs did not hit that moment. It depends on timing; the model vehicle
does not engage Park while moving.

During the two runs the auditor wrote no flaw file for any test, including the failing ones. It wrote one when the board restarted just before the first test
(`counter_backwards` on the drive state, without a restart counted at that sample), which looks like a false finding of the auditor; it was not investigated.

### Earlier the same day (five tests)

The first five tests, before the list grew; then the only rule was that the safe state came and went where expected, and test 3 (since retired) was among them.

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
colour codes through. The Pi's core refused 91 more frames for a bad CRC and 90 as repeated in the full run, and no flaw file was added.

The first opening of the port after the board had been flashed delivered about 400 KB of unreadable bytes within a second, also to a plain serial read, and
sometimes repeated fragments of the start message; the second opening was clean. That is more than the port can carry in the time, so it was already waiting on
the laptop; the cause was not established. The console program drops what is waiting when it opens.

An earlier run on the same day, with the tests started another way, showed that the auditor's log reported the tag going off and on every second, because the
gateway's status frames carry none. The auditor now follows the tag per unit; a run of two tests with the changed auditor, from the Pi's memory, logged one start
and one end for each.

## 6. Not done

- The one-way copy of the test code and the logs to the Linux guest; load or writes from inside the Linux guest; a load at the priority of ordinary programs.
- No test yet for the failure analysis rows of functions that are not built or not reachable from the link: the request path and its supervisor, the limp mode
  handover, cruise control, rear steering assist, the warning sound, the vehicle's own lights and drive direction, and the second sensor channels.
- The infotainment application that shows the logs, in a development build.
- A log kept in the injector board's flash, scenarios, the random mode with a seed, value faults.
- A confirmation from the Pi for the faults on the link, so that their PASS cannot come from a fault that never arrived.
- The same hooks in the vehicle firmware, which does not exist yet.
