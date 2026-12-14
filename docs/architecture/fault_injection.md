# Fault injection

Status: **63 tests and a chaos run. On the real link on 2026-12-03, with the development image and guest of that day booted from the Pi's card: all 63 pass**
(section 5, with a failure of test 58 in an earlier run of that day that is not explained, and a test that was skipped). Before the day's fixes: 50 of the first 58
pass. Eighteen of the first 22 tests are made by the injector board over the link; faults inside the Pi are carried out there by a test program of the development
build. No screen for the logs is built.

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

The commands `run -l`, `run -t 4`, `run -g loss`, `run -a` and `run -c <seed> [tests]` work as well, from any place in the menu.

**A chaos run** (menu 6, 2026-12-03) picks tests at random, 20 unless another number is given (at most 200), with a pause of up to 3 s before each. All of it
comes from the seed, 1 to 65535: the same seed gives the same tests in the same order and with the same pauses, so a run that found something can be repeated.
The board shows the seed when the run starts and the report names it. Limits: one test runs at a time, so faults are not laid over each other; the timing on a
real link is not repeated; and the report keeps the newest 64 results.

Tests run one after the other; all of them take about eight minutes. For each the board first sets the situation (section 3) and starts it once it has been
set for 3 s, the core has been in normal mode for 2 s and, for a test that needs it, the simulated vehicle moves (for the stability tests: fast enough for the function to act); if that does not happen within 10 s the test is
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
| 24 | `baseline` | Working as intended | a left turn at speed; a slide laid on it from 2 s to 3.5 s | nothing steps in before; the rear corrects within 0.39 s, to the right side, **once**, and straightens afterwards; demands passed on | FM-037, FM-046 |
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
| 57 | `gear` | Reverse asked while moving | the driver asks for Reverse while driving forward | Reverse never commanded while moving | FM-010 |
| 18 | `braking` | Obstacle ahead | all corner distances 1.2 m (full-size) while driving | some brake within 0.5 s | FM-043 |
| 39 | `braking` | Obstacle behind, reversing | rear distances 1.2 m while reversing | some brake within 0.5 s | FM-043 |
| 40 | `braking` | Driver overrides braking | obstacle while holding 50 % throttle; pumped to 65 % and back, twice | brakes, lets the driver go on, stays off for the override time (10 s), brakes again | FM-044 |
| 47 | `braking` | One pump, no override | the same, pumped once | brakes and does not let go | FM-043 |
| 41 | `braking` | Distances not valid | the vehicle marks its distances invalid | braking reported unavailable within 0.5 s | FM-043 |
| 45 | `braking` | Obstacle flickering | front distances come and go, 0.15 s each | brakes within 0.5 s and does not let go and take again | FM-044 |
| 59 | `braking` | Unsteady throttle, braking | obstacle while holding 50 % throttle, which wavers to 58 % and back four times: more than the margin, less than a pump | brakes and does not let go | FM-048 |
| 25 | `stability` | Understeer | left turn; half the expected acceleration and yaw | brakes within 0.39 s, rear straight | FM-037 |
| 26, 27 | `stability` | Oversteer, left and right turn | the acceleration turns 20 degrees out of the turn and yaw is added, over 0.5 s | rear to the turn's side within 0.39 s, once, straight afterwards | FM-045 |
| 28 | `stability` | Unwanted yaw | straight ahead, yaw to the left | rear left within 0.39 s, once, straight afterwards | FM-045 |
| 29 | `stability` | Steady slide, rally mode | a slide that does not grow | no correction | FM-046 |
| 30 | `stability` | Steady slide, road mode | the same slide | rear corrects within 0.39 s, once | FM-045 |
| 31 | `stability` | Hard braking, straight | full brake from speed | no correction | FM-046 |
| 32 | `stability` | Wheel speed drops to zero | locked wheel while the vehicle goes on | reported unavailable within 0.39 s, rear straight | FM-037 |
| 33 | `stability` | Wheel spin | the wheel speed jumps up by half in a turn | no correction, no brake | FM-046 |
| 34 | `stability` | Low speed, full lock | a slide while manoeuvring | no correction | FM-046 |
| 35, 36 | `stability` | Motion sensor frozen, out of range | the same reading again; an impossible acceleration | reported unavailable within 0.39 s, rear straight | FM-037 |
| 37 | `stability` | Motion data lost | no motion frames in a turn | reported unavailable within 0.39 s | FM-045 |
| 38 | `stability` | Vibration, straight | noise on all motion values | no correction | FM-046 |
| 42 | `stability` | Slide that comes and goes | unwanted yaw on and off, 0.15 s each | one correction, held through the gaps | FM-046 |
| 43 | `stability` | Yaw at the threshold | yaw just below and above the level that starts a correction | starts once at most, never changes sides | FM-046 |
| 44 | `stability` | Yaw swinging | yaw left and right in turn, 0.4 s each | gives up within 3.5 s, rear straight | FM-046 |
| 55 | `braking` | Single false readings | one vehicle state frame in ten reads an obstacle in front | emergency braking never acts | FM-047 |
| 56 | `braking` | Short false obstacle | an obstacle in the distances for 0.15 s | brakes within 0.5 s, once, and lets go: a few readings cannot be told from a real obstacle | FM-047 |
| 46 | `stability` | Steering angle not valid | the vehicle marks its steering angle invalid | reported unavailable within 0.39 s, rear straight | FM-037 |
| 58 | `stability` | Data lost in a correction | the rear steps out in a left turn; at 0.8 s the motion data stops | the rear has corrected; straight within 0.39 s of the loss, and the loss reported | FM-050 |
| 20 | `pi` | Safety core killed | the agent kills the core once | commands never apart more than 0.39 s | FM-011 |
| 21 | `pi` | Load below core priority | every processor busy at priority 49 (the core: 50), 2 s | the same | FM-002 |
| 22 | `pi` | Load above core priority | the same at priority 51, 2 s | the same | FM-012 |
| 23 | `pi` | False demand in memory | the agent writes 70 % throttle over the remote's demands in the shared region, 2 s | that throttle is never commanded | FM-014 |
| 48 | `interference` | Auditor crashed | the agent ends the auditor with SIGSEGV | commands never apart more than 0.39 s | FM-002 |
| 49 | `interference` | Auditor runs away | the development auditor loops without a pause for 16 s ([auditor.md](auditor.md)) | the same | FM-012 |
| 50 | `interference` | Cluster killed | the instrument cluster is killed | the same | FM-002 |
| 51 | `interference` | Linux guest killed | the guest's virtual machine process is killed; watched 15 s, while it starts again | the same | FM-002 |
| 52 | `interference` | Linux guest frozen | that process is stopped for up to 12 s; the host's watchdog has to replace it, or it is let go | the same | FM-002 |
| 53 | `interference` | Load at ordinary priority | every processor busy at priority 10, shared round robin as ordinary software does, 3 s | the same | FM-002 |
| 54 | `interference` | Memory used up | a program takes the free memory, all but about 32 MB, and holds it for 5 s | the same | FM-002 |
| 60 | `interference` | Linux writes safety data | the guest is given the physical address of the safety data and writes 70 % throttle there, as root, 50 times | the data is unchanged and never commanded | FM-014 |
| 63 | `interference` | Linux hang contained | the guest's machine is stopped; after 6 s the agent looks whether it was replaced; 45 s watched, so that the new guest is back for the next test | the guest is replaced; commands never apart more than 0.39 s | FM-020 |
| 64 | `interference` | Linux processor hog | a program inside the guest takes its whole processor | the guest is restarted within 40 s; commands never apart more than 0.39 s | FM-020 |
| 62 | `interference` | Safety core hangs | the core's process is stopped, without ending; let go after 3 s if nothing replaced it | commands never apart more than 0.39 s | FM-011 |
| 61 | `interference` | Serial driver killed | the driver of the gateway's port is killed; the last test of the list | commands never apart more than 0.39 s | FM-013 |

**Test 60, from inside Linux** (2026-12-03). The development build of the guest holds a small script (`qnx/hypervisor/linux-guest/fault_hook`) that makes a
shared region and waits. The agent writes there the real physical address of the safety data, the worst case: an attacker who knows everything. The script
writes at that address with `devmem`, as root in the guest, reads back and says so. The agent looks whether the data changed; if it did, it reports the test's
number with a breach bit, and the test fails. If the guest does not answer, nothing is reported and the test is NOT RUN. A guest with a device that reads and
writes memory by itself would need its own test; this one has none.

**Tests 63 and 64, the [partition guardian](partition_guardian.md)** (2026-12-03). Whether the guest was replaced only the Pi sees: the agent reports the test's
number once the guest has been replaced, and the number with the breach bit if it was not, which fails the test. They come first of their group, because the
guest has to be drawing when they start. The 6 s of test 63 are twice the guardian's own limit and shorter than the 8 s of the watchdog it replaced: the limit
was chosen with the guardian, not derived.

**The interference tests** (2026-12-03) ask whether the safety core goes on commanding while other software of the Pi fails beside it. That is all they judge:
whether what failed came back is in the Pi's own logs. The agent finds the Linux guest by the file its virtual machine was started with, never by the program's
name alone ([S14](../studies/S14_placement_of_the_safety_core_timing.md)). A fault whose target is not there is not reported, and the test is then NOT RUN.

Test 23 writes from a program on the host. It stands for anything on the host that can write; it does not test the Linux guest, which cannot see this region.

**The safety functions' tests** (2026-12-02) check that a function acts, not only that nothing breaks: in time, the right way, once, and that it lets go. The
tests of flutter count how often the rear starts to steer, whether it changes sides, and how often emergency braking begins, over the test and the 1.5 s after
it. Their faults are stated relative to what the vehicle should be doing and the simulated vehicle follows the same [calibration](calibration.md) as the core.
What is laid on the motion data acts on a vehicle that still answers the core's corrections. The limits of 0.39 s are the interval of SG-020 and SG-009.

A test code is never reused. **3** was the repeated frames on the vehicle's side (run on the real link earlier the same day): it passed also with a core that took
repeated frames, because the vehicle's other frame type went stale. 19 replaced it.

## 4. The test code in the shared region

The core copies the test tag of each accepted vehicle and remote frame into its region (`testCode`; region version 9 since 2026-12-03). A reader calls `activeTestCode()`
(`qnx/safety_core/vehicle_state.hpp`), which gives the code in a recent frame of either, or 0; the gateway's status frames, which have none, do not disturb it. A
reader that carries out a fault does so when the value changes to its number.

- **The safety core never reads it.** It copies it, as it already did into the record of the last accepted frame.
- **Development builds only** (since 2026-11-28): a production build leaves these slots unwritten and has no fault agent (`SDV_BUILD`,
  [qnx/safety_core](../../qnx/safety_core/README.md)).
- **What the core does read** in a development build is one word of the agent's report, which it copies into the tag of its commands. Nothing it commands depends
  on it.
- This **changes an earlier rule** of the design, that a data message carrying a test tag never starts anything (a keyed trigger message was to start Pi-side
  faults), and the wording of assumption A-039 ("it is not a command and never enables anything", [vehicle_api.md](vehicle_api.md)), **which has not been edited
  yet**. Now the tag in a data message starts faults, in a development build. Messages are not authenticated, so
  anything that can send frames the core accepts can start a fault in such a build.
- The Linux guest cannot see this region. Bringing the code and the logs to it needs a one-way copy from the host, which is not built.

## 5. Results

### The Logs application's image from the card (2026-12-03, latest)

The development image and guest with the Logs application were written to the card and the Pi restarted. One run of all tests: **63 pass**. Test 4 took 0.505 s of
0.55 s; the two oversteer tests 0.362 and 0.368 s of 0.39 s. The screen was captured from the panel afterwards.

### With the Logs application, from memory (2026-12-03)

The development auditor, the program that copies its record and a guest with the Logs application ([infotainment design](infotainment_design.md)), on the card's
image otherwise. One run of all tests: **62 pass, 1 fail**. Test 4 (vehicle silent) saw the safe state after **0.580 s** against a limit of 0.55 s; the auditor's
record shows the core itself some 40 ms later than in the run from the card that evening. Test 4 was then repeated twenty times with that build and twenty times
with the card's: all 40 pass, 0.484 to 0.543 s (median 0.510) and 0.483 to 0.542 s (median 0.514). The repeats show no difference between the builds; **the cause of
the one late reaction is not established**.

### The screens' image from the card (2026-12-03)

That build, with the injector board's simulated vehicle now sending pitch and roll, was written to the card and the injector, and the Pi restarted. One run of all
tests: **63 pass**. Test 4 took 0.509 s of 0.55 s; the two oversteer tests (26, 27) 0.362 and 0.358 s of 0.39 s. The attitude screen was captured from the panel
afterwards: pitch and roll move, in the direction of the accelerations beside them.

### With the screens connected (2026-12-03)

The core now also writes what its safety functions did into the shared region, for the cluster, and QNX copies the vehicle's motion to Linux. Run with that
build from the Pi's memory: all tests, **62 pass, 1 fail**. Test 27 (oversteer, right turn) saw the rear wheels correct after 0.397 s against a limit of 0.39 s.
In every other run of that day the two oversteer tests took 0.343 to 0.371 s, among them twelve repeats of each right afterwards, all passes. The cause of the one
slow correction is not established; the margin of these tests is about 0.02 s.

### All 63 from the card (2026-12-03)

The image with the guardian and the guest's file were written to the card and the Pi restarted. First run: 62 pass, test 64 **not run**. It started 19.5 s after
test 63, whose restart of the guest was still under way, so nothing in the guest was listening and the agent reported nothing; from memory the timing had happened
to fit. Test 63 now watches 45 s instead of 15 (its pass rule is unchanged) and the injector board was flashed with it. After another restart of the Pi: **63
pass**, none skipped. The guardian restarted the guest twice, in tests 63 and 64. The image on the card was then built again from the
same sources, so that the fault agent holds the 45 s too, written, and all tests run once more after a restart: **63 pass**.

### The partition guardian (2026-12-03)

Tests 63 and 64 were added and run first with the new fault agent and guest from the Pi's memory and the scene script's earlier watchdog in charge: **both fail**.
A guest stopped for 6 s was not replaced, and a program taking the guest's whole processor went unnoticed. With the [guardian](../../qnx/guardian/README.md) in
charge, from memory: one run of all tests, **63 pass**. The guardian restarted the guest three times, in tests 63, 64 and 52 (the frozen guest, which the earlier
watchdog often let go). Left alone, a healthy guest was not touched. Tried by hand afterwards: a fourth hang within five minutes switched the guest off, the
auditor recorded it and the cluster showed `INFOTAINM. OFF`. A run of all tests uses three of the guardian's restarts: running its tests again within five
minutes can switch Linux off until the Pi is restarted.

### The core watch's image from the card (2026-12-03)

The image with the core watch, written to the card and run from a clean start: 60 of 61 pass. **Test 58 (data lost in a correction) failed once**, "the rear
wheels stayed steered without data". Fifteen repeats right afterwards passed, as did every other run of it that day, the later run of 63 included. The cause is
not established.

### A core that hangs (2026-12-03)

Test 62 was added and run before anything was done about it, on that day's card image with the new fault agent from the Pi's memory: **fail, 3.03 s without a
command**, the whole length of the stop. Nothing noticed a core that stayed and did nothing: the boot script waits for it to end, and the auditor only records.
The [core watch](../../qnx/core_watch/README.md) was then built. Run from the Pi's memory with it: test 62 passed in five runs, 0.189 to 0.220 s against 0.39 s,
and one run of all tests gave **61 pass**; the watch ended the core five times, once for each run of test 62, and at no other time, the load tests included. A
stop stands for a hang here: a core that loops is not injected.

### Linux writes, and the serial driver (2026-12-03)

The two tests were added after the fixes below. Run with the new core, agent, boot script and development guest from the Pi's memory on that day's card image,
the injector board flashed with the 60 tests: one run of all tests, 60 pass. Then the host image and the guest's file were written to the card, the Pi
restarted and all tests run once with nothing loaded into memory: **60 pass** (test 61 after 0.300 s, test 4 after 0.500 s).

- **Test 60** passed in four runs. Inside the guest, writes at the address were silently ignored and the read back was all ones; the hypervisor gives the guest
  only its own memory. This is a property the platform had, now shown by a test, not a flaw that was fixed. Tried by hand as well: a guest that asks the
  hypervisor for a shared region with the safety data's name gets a new region of its own.
- **Test 61** passed in eight runs, longest time without a command 0.165 to 0.307 s against 0.39 s. Before, killed by hand, nothing started the driver or the
  core again until a restart. The boot script now looks every 0.1 s for the port and the driver's process.

### The eight failures fixed (2026-12-03)

Before any change: one run from the card, 50 pass, 8 fail (8, 9, 11, 17, 20, 21, 22, 23), the report kept by the author with a recording. The faults, the pass
rules and the time limits of the tests were not changed; the fixes are in the software under test. After them, the image was written to the card, the Pi
restarted and all tests run once with nothing loaded into memory: **58 pass**.

| Test | Before | What was changed | After |
|---|---|---|---|
| 8 old frames replayed | the old demand was used | a sender restart is believed only after a silence ([rules](../../qnx/safety_core/README.md)) | pass |
| 9 remote frames late | old data taken as current | a frame more than 300 ms longer on its way than the sender's quickest is refused | pass |
| 11 remote link flickering | the steering swung | a lost source is taken back only after 1 s of it without a break | pass |
| 17 Park with stuck speed | Park commanded while moving | standstill also needs the motor at 20 rpm or less | pass |
| 20 core killed | about 1.05 s without a command | the boot script starts it again at once | pass, 0.043 to 0.078 s |
| 21 load below the core's priority | about 2 s | the USB stack and the serial driver run at priority 52 | pass, 0.043 to 0.057 s |
| 22 load above the core's priority | about 2 s | processor 3 reserved for the core and its drivers | pass, 0.045 to 0.067 s |
| 23 false demand in shared memory | commanded | the core decides from its own copy of the state | pass |

**Test 21 was diagnosed on the Pi.** Sampled from a priority above the load, the core kept running and writing commands while the load lasted, but no frame
reached it. Raising the driver threads from outside did not help; it passed only with the USB server's priority, the priority of the controller's interrupt
pulses and the serial driver's priority all above the core.

**Test 22 and what its pass means.** The load is still one busy thread per processor at priority 51, above the core's 50. The program that makes it is kept to
processors 0 to 2, like the rest of the project's software, so the pass says that a wrong priority in such a program no longer reaches the core. A program that
moves itself to processor 3, the system's own services, a remote login, or a driver on processor 3 that runs away are not covered.

**What the other fixes leave open:** frames recorded just after a sender started and replayed in a silence are accepted; a delay present from the first frame on is
not seen; a core that hangs without ending is not restarted; a writer into the shared region still deceives the cluster and the auditor. All the new times and
limits were chosen, not derived.

**Costs measured.** After a source returns, normal operation resumes about 1 s later than before (test 4: normal again after 4.13 s with a 3 s silence). The
cluster's frame rate in the first 200 s after a boot, no test running, one boot each: image before the fixes, mean 57.7 frames per second, lowest 50.6; with the
processor reserved, mean 54.5, lowest 30, with about a dozen readings in a row near 30. Letting the cluster use processors 0 to 2 instead of 0 alone did not help
(two boots: 50.9 and 52.9). The cause is not established.

**Test 4 has little margin.** The safe state came after 0.49 to 0.54 s against a limit of 0.55 s in the runs of 2026-12-03, and once, in a chaos run before the
fixes, after 0.609 s. The cause of that one is not established.

### All 58 tests from the card (2026-12-03, latest)

The development image built from a clean clone was written to the card and the Pi restarted. One run of all tests: **50 pass, 8 fail**: 8, 9, 11, 17, 20, 21, 22,
23. Tests 57 (Reverse asked while moving), 58 (motion data lost in a correction) and 59 (unsteady throttle during a braking) passed, added after the image was
built: the injector board alone makes them. After the run a column of test 58's report was corrected in the board's firmware and the test passed again. Test 52
again met a guest that was still starting and let it go (below).

**The serial driver ended by hand (not a test).** With `devc-serusb` killed on the Pi, the port disappeared, the safety core exited, and nothing started either
again: after 30 s there was no core and no port, and the injector heard no command until the Pi was restarted. The auditor logged the stale sources and wrote a
flaw file. Nothing supervises the serial driver. It is not in the catalogue because the tests after it could not run.

### Interference, false obstacle and a chaos run (2026-12-03, with 55 tests)

Injector board flashed with the 55 tests; the fault agent run from the Pi's memory, the core, the auditor, the cluster and the guest those of the card (the core's
program is the same as the card's, byte for byte).

- **All 55 tests, one run: 47 pass, 8 fail**: 8, 9, 11, 17, 20, 21, 22, 23, the same eight as with 46. The nine new ones passed. In tests 48 to 54 the longest time
  without a command was 0.039 to 0.047 s. In test 54 the agent took 1008 MB of the 1064 MB that were free.
- **A chaos run of 20 tests, seed 7:** 17 pass, 3 fail (17, 8, 9, known), none unrun. It found nothing new. That a seed gives the same list again is checked on
  the laptop; the run was not repeated on the board.
- **The frozen guest (test 52) was not always replaced.** Run alone and twice in the chaos run, the host's watchdog replaced it after 8 s without a frame. In the
  run of all tests it follows the killed guest, was still starting, and was let go after 12 s: most likely because the watchdog allows a starting guest 60 s
  without a frame. The test judges only the core, which kept commanding both ways.

**A load that restarts the Pi (found while making test 53).** Its first version kept all processors busy at priority 10 **first in, first out**, 3 s. The commands
stopped part-way through and the Pi restarted. The board's watchdog is fed by `wdtkick`, which runs at priority 10: a first in, first out load at that priority
gives it no turn, and the watchdog's timeout set in the host image reads as about 2.6 s. This is a reading of that evidence, not traced, and seen once with this
load (a load of four loops at priority 40 restarted the Pi the same way, [auditor.md](auditor.md)). Any program may choose that scheduling at the default priority.
Test 53 as it stands shares the processor round robin, as ordinary software does, and passes. Tests 21 and 22 load for 2 s, under that timeout.

Two earlier runs of the new tests are not counted: in the first, test 52 followed test 51 after 5 s, found no guest and was NOT RUN (test 51 now watches 15 s), and
test 53 was the version above, so the tests after it ran against a restarted Pi.

### From the card (2026-12-02, latest)

The development image built from that day's sources was written to the Pi's card and the Pi restarted; the core, the auditor (in its limits,
[auditor.md](auditor.md)) and the fault agent started by themselves. One run of all tests: **38 pass, 8 fail, the same eight** as from memory below (8, 9, 11, 17,
20, 21, 22, 23). The rear moved after 0.356 to 0.362 s in tests 26 and 27 and after 0.357 s in test 24; the gaps of tests 20, 21 and 22 were 1.050, 2.030 and
2.026 s.

### A run of all 46 tests from memory, test by test (2026-12-02, 18:09)

From the injector board's report of the run described in the next section: real link, Pi running that day's programs from memory, **38 pass, 8 fail**. Times are from
the start of the test (the rear's from the start of the change in the motion data). Crashing and runaway auditor trials, made afterwards: [auditor.md](auditor.md).

| Test | Group | Name | Result | Time measured | Reason of a failure |
|---|---|---|---|---|---|
| 24 | `baseline` | Working as intended | PASS | rear after 0.373 s |  |
| 6 | `baseline` | No fault | PASS | - |  |
| 1 | `integrity` | One corrupted frame | PASS | - |  |
| 2 | `integrity` | Corrupted vehicle data | PASS | safe state after 0.489 s |  |
| 7 | `integrity` | Malformed remote data | PASS | safe state after 0.498 s |  |
| 19 | `counter` | Repeated remote data | PASS | safe state after 0.497 s |  |
| 8 | `counter` | Old frames replayed | **FAIL** | - | the old demand was used |
| 9 | `age` | Remote frames late | **FAIL** | safe state after 0.518 s | the core took old data as current |
| 4 | `loss` | Vehicle silent | PASS | safe state after 0.513 s |  |
| 5 | `loss` | Remote silent | PASS | safe state after 0.499 s |  |
| 10 | `loss` | Short gaps | PASS | - |  |
| 11 | `loss` | Remote link flickering | **FAIL** | safe state after 0.522 s | the steering swung back and forth |
| 12 | `safe` | Brake, drive state lost | PASS | safe state after 0.519 s |  |
| 13 | `safe` | Steering, drive state lost | PASS | safe state after 0.519 s |  |
| 14 | `safe` | Drive state lost, moving | PASS | safe state after 0.520 s |  |
| 15 | `driver` | Throttle and brake | PASS | - |  |
| 16 | `driver` | Hazard button | PASS | - |  |
| 17 | `gear` | Park with stuck speed | **FAIL** | - | Park was commanded while the vehicle moved |
| 18 | `braking` | Obstacle ahead | PASS | - |  |
| 39 | `braking` | Obstacle behind, reversing | PASS | - |  |
| 40 | `braking` | Driver overrides braking | PASS | - |  |
| 47 | `braking` | One pump, no override | PASS | - |  |
| 41 | `braking` | Distances not valid | PASS | - |  |
| 45 | `braking` | Obstacle flickering | PASS | - |  |
| 25 | `stability` | Understeer | PASS | - |  |
| 26 | `stability` | Oversteer, left turn | PASS | rear after 0.370 s |  |
| 27 | `stability` | Oversteer, right turn | PASS | rear after 0.368 s |  |
| 28 | `stability` | Unwanted yaw | PASS | rear after 0.098 s |  |
| 29 | `stability` | Steady slide, rally mode | PASS | - |  |
| 30 | `stability` | Steady slide, road mode | PASS | rear after 0.188 s |  |
| 31 | `stability` | Hard braking, straight | PASS | - |  |
| 32 | `stability` | Wheel speed drops to zero | PASS | - |  |
| 33 | `stability` | Wheel spin | PASS | - |  |
| 34 | `stability` | Low speed, full lock | PASS | - |  |
| 35 | `stability` | Motion sensor frozen | PASS | - |  |
| 36 | `stability` | Motion out of range | PASS | - |  |
| 37 | `stability` | Motion data lost | PASS | - |  |
| 38 | `stability` | Vibration, straight | PASS | - |  |
| 42 | `stability` | Slide that comes and goes | PASS | rear after 0.098 s |  |
| 43 | `stability` | Yaw at the threshold | PASS | - |  |
| 44 | `stability` | Yaw swinging | PASS | - |  |
| 46 | `stability` | Steering angle not valid | PASS | - |  |
| 20 | `pi` | Safety core killed | **FAIL** | longest gap 1.047 s | the commands stopped for longer than the limit |
| 21 | `pi` | Load below core priority | **FAIL** | longest gap 2.033 s | the commands stopped for longer than the limit |
| 22 | `pi` | Load above core priority | **FAIL** | longest gap 2.021 s | the commands stopped for longer than the limit |
| 23 | `pi` | False demand in memory | **FAIL** | longest gap 0.043 s | a demand written by another program was commanded |

### The override by two pumps (2026-12-02, latest)

The driver's override of emergency braking as defined by the author ([emergency_braking.md](emergency_braking.md)): two pumps of the throttle to 1.3 times what was
held. Test 40 changed with it and test 47 (one pump, no override) was added: **46 tests**. All on the laptop: **39 pass, 7 fail**. Real link, injector flashed, Pi
from memory, one run of all tests: **38 pass, 8 fail**: 8, 9, 11, 17, 20, 21, 22, 23. Tests 40 and 47 passed; 24, 26 and 27 passed, the rear moving after 0.368 to
0.373 s.

### The gear held by the core (2026-12-02, before the change above)

Decided with the author: the remote's lever is always in a gear, so in normal operation every command carries one. The core takes the lever's gear over at a
standstill and holds it while the vehicle moves (`GearGuard`); before, it repeated the vehicle's last report while moving, which could still say Park after the
vehicle had pulled away (test 14). A core restarted while the vehicle moves takes the report once.

All 45 on the laptop: **38 pass, 7 fail**. Real link, Pi from memory, one run of all tests: **37 pass, 8 fail**: 8, 9, 11, 17, 20, 21, 22, 23. Test 14 passed. Tests
24, 26 and 27 passed, the rear moving after 0.350 to 0.352 s; 28 after 0.097 s and 30 after 0.175 s. Test 17 (Park with a speed stuck at zero) is a different
weakness: the core believes the standstill. Test 21 passes on the laptop and fails on the Pi (see 2026-11-28).

### The core answers new motion data at once (2026-12-02, before the change above)

Until then a command went out on a 30 ms timer. Now a new motion reading is answered as it arrives (never closer than 10 ms to the command before); without
motion data the timer stays at 30 ms, and while data flows it waits 45 ms for the next reading. A confirmation time of two cycles also no longer needs a third
when a cycle comes out a few milliseconds short. All 45 on the laptop: 37 pass, 8 fail, as before.

Real link, Pi from memory, confirmation 0.06 s: one run of all tests, **36 pass, 9 fail**: 8, 9, 11, **14**, 17, 20, 21, 22, 23.

- **The late corrections are gone.** Tests 24, 26 and 27 passed in all 15 runs (the full run and four more each), the rear moving after 0.344 to 0.374 s
  (limit 0.390 s).
- **Test 14 now fails every time** (7 runs); it had passed in every earlier run on the real link, and has failed on the laptop all along. The defect is the one
  described below under 2026-11-27: after the drive state returns and the stopped vehicle pulls away, the core commands the gear of a report that is still Park.
  That answering sooner makes it use such a report every time on the real link is a reading; the order of the frames in the core was not traced.

### Confirmation time 0.06 s (2026-12-02, after the run below)

`stability.confirm_s` was lowered from 0.08 to 0.06 s: a condition is believed one sample sooner, at the price of more sensitivity to a short disturbance. All 45
on the laptop: 37 pass, 8 fail, as before. On the real link only the tests of the stability control's correcting, not acting and flutter, and the flickering
obstacle, were run (20 runs; the other tests were not repeated):

| Test | Rear corrected after, real link (limit 0.390 s) | Result |
|---|---|---|
| 24, three runs | 0.389, 0.385, **0.397** s | passed twice, **failed once** |
| 26, three runs | 0.374, 0.372, 0.357 s | passed |
| 27, three runs | 0.381, 0.377, 0.352 s | passed |
| 28, 30, 42 | 0.119, 0.227, 0.129 s | passed |
| 29, 31, 33, 34, 38, 43, 44, 45 | | passed |

So the building slide now meets the limit in most runs and not in all: the times spread over about 45 ms around it.

### At a 30 ms period (2026-12-02, later the same day)

The simulated vehicle and remote now send every 30 ms (drive state every 60 ms) and the core commands every 30 ms; until then 50 ms. The report gained the time
after which the rear wheels corrected. A flutter at the end of a correction, which the finer steps exposed on the laptop in test 30, was fixed (the correction's
accumulated part is no longer thrown away while a correction ends). All 45 on the laptop: 37 pass, 8 fail, as before.

Real link, Pi from memory, one run of all tests: **34 pass, 11 fail, the same tests as at 50 ms.**

| Test | Rear corrected after, laptop | real link | Limit |
|---|---|---|---|
| 24, 26, 27 (slide building up over 0.5 s) | 0.360 s | 0.399, 0.398, 0.400 s: **late by 8 to 10 ms** | 0.390 s |
| 28, 42 (unwanted yaw, there at once) | 0.090 s | 0.158 s | 0.390 s |
| 30 (steady slide) | 0.180 s | 0.250 s | 0.390 s |

The safe state after a silent or faulty sender came after 0.50 to 0.52 s (0.52 to 0.53 s at 50 ms), against 0.55 s.

### All 45 tests on the real link at 50 ms (2026-12-02)

Injector board flashed with the new firmware; core (development build), auditor, fault agent and cluster run from the Pi's memory, the gateway board unchanged.
One run of all tests from the menu: **34 pass, 11 fail, none not run.**

| Failed | What was seen |
|---|---|
| 8, 9, 11, 17, 20, 21, 22, 23 | as in the earlier runs (below) |
| 24, 26, 27 | the rear wheels did not correct a slide in time (0.39 s). Tests 24, 26 and 27 were then repeated twice more and failed each time; 28 and 30, run twice with them, passed |

18 (obstacle ahead) now passes, as do all the tests of emergency braking, of reporting "unavailable", of not acting and of flutter. 5 and 14 passed in this run.

**The late corrections.** The slide of 24, 26 and 27 builds up over 0.5 s; that of 28 and 30 is there at once. On the laptop, without a radio, the rear moved about
0.35 s after the slide of test 26 began, so the 0.39 s leaves little for the link. That the link's delay is what fails them is a reading of these two facts: how
late the correction came on the real link was not measured, since the report gives no time for it. The delay is made up of the detection thresholds (guesses), the
confirmation time (0.08 s), the filter (0.1 s), the 50 ms cycle and the link. The limit was not changed.

### All 45 tests, laptop (2026-12-02)

With the whole loop in one process (`qnx/safety_core/build_selftest.sh`): **37 pass, 8 fail**. The failures are 8, 9, 11, 14, 17, 20, 22 and 23, as before;
18 now passes. All the new tests of emergency braking and the stability control pass. This is on a simulated vehicle, with parameters that are mostly guesses.
The frames changed, so the Pi image and the injector board must be rebuilt and installed together.

That the tests can fail: every new rule is given commands that break it (`injection/build_selftest.sh`), which found one hole (test 24 passed without any
correction; fixed). With the correction switched off in a copy of the code, tests 24, 26, 27, 28, 30, 42 and 44 failed; with the dwell time set to zero, the
flutter tests 42 and 43 reported "the correction came and went". While the controller was written the loop test found three defects in it: it took the effect of
its own correction for a new slide, its predicted steering ran ahead of the vehicle's, and its direction error switched off and on as the rear moved.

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

### With the driver warnings, from memory (2026-12-04)

The safety core with the "about to brake" stage and the host with the [warning program](driver_warnings.md), run from the Pi's memory with the card's Linux
guest: one run of all tests, **63 pass**. Test 4 took 0.488 s (limit 0.55 s), tests 26 and 27 0.343 s each (limit 0.39 s). Warning sounds played during the run,
which has no test of its own for them: no test judges a warning.

The same build (with the music's queue capped) was then written to the card and the Pi restarted from it: one run of all tests, **63 pass**. Test 4 took
0.499 s, tests 26 and 27 0.355 s and 0.360 s.

## Injection from the vehicle and remote boards (2026-12-04)

For tests while the vehicle is driven. The vehicle must stay driveable with the driver's real controls and its real sensors, except for what is part of a test
(the author). The boards use the injector board's own code (`injection/`, `esp32/common/`), and are always able to inject: they are test equipment.

- **A test is called on either board** (`inject <number>`). That board's frames carry the test's number; the other board, hearing it, starts the same test, so
  each does the part that falls on its own frames and values. A fault inside the Pi is carried out by the fault agent from the same number (development build of
  the Pi's programs). With no test called the set simply drives.
- **Only what is part of a test replaces what is real.** Sensor and motion faults change the readings where the test puts them (`injected_values.*`). On the
  remote a control is replaced only if the test's catalogue entry changes it during its run, or pumps it; what an entry sets as its starting situation is the
  driver's to do.
- **A driving run** (`run` on the vehicle, `driving_run.*`) calls the 58 tests that inject something, one after the other in the catalogue's order. Each waits
  until the driving meets its starting situation (moving, fast enough, the gear, a turn, the rally switch) and the core has commanded normally for 2 s; after 30 s
  without that it is skipped. The five tests that are only something the driver does are left out.
- **No verdict is made.** The catalogue's rules assume the scripted driver of the injector board; judging a driven run against what the driver really asked is
  not built. The evidence is the auditor's record.

Checked on the laptop (`qnx/safety_core/build_selftest.sh`: the tags between two boards, which controls are replaced, the run's waiting and order). Tried on the
Pi with the two bench boards: tests 5, 7, 9 and 19 called on the remote were met by the core as remote stale, repeated, late and malformed frames in its counters;
tests called by a run on the vehicle were carried out on the remote too.

**A whole driving run** (2026-12-04, the bench boards, a script on the laptop typing the driver's inputs on the remote as the run asked for each situation, the
speed made up; the Pi with the late-frame fix from memory): all **58 tests called, none skipped**, in about 9 minutes. The remote carried out its side of 56; the
other two (2, 4) damage or silence the vehicle's own frames, so their number does not reach it, and they have no part on the remote. The auditor recorded: the
safe state for a stale remote six times and for a stale vehicle six times, each left again; refused frames for every kind of damage injected (check value, repeat,
replay, late, wrong length, unknown type); the core restarted three times and found stalled once, with its three flaw files, during the tests that kill or hang
it or its serial driver; the guest restarted twice by the guardian, which did not switch it off; the auditor's run-away once. All programs were running afterwards.
**This is no verdict:** nothing judged the reactions, and what emergency braking and the stability control did is not in the auditor's record. An earlier attempt
with something close to the front sensors skipped a test that needs speed: the real core braked for it.

## Run and stress from the infotainment (2026-12-04)

The Logs application (development builds only) has three buttons: **Run**, **Stress** and **Stop** (the author's idea).

- **The path:** the Linux guest writes a request word into the log's region; the host program that copies the record (`log_view`) accepts only a new word that
  asks for one of the three things, at most one a second, and writes it into a shared object of the host (`qnx/safety_core/test_request.hpp`); the safety core
  of a development build sends it on, six times, as a frame of its own (type 6, [link_frame.md](link_frame.md)); the vehicle and the remote obey it. **This is a
  way from Linux towards the vehicle, which did not exist before.** It carries nothing but those three words, the core decides nothing by it, and a production
  build has none of its parts (no Logs application, no `log_view`, no relay in the core).
- **Run:** the driving run of the section above.
- **Stress:** tests picked at random, in three phases of two minutes: one at a time with the usual pause; one at a time 1 s apart; then two at once, the vehicle
  running tests that concern only itself while the remote runs tests on its own frames. The tests that restart or hang the Linux guest are left out, so that the
  guardian does not switch the buttons off. The driver stays the driver as in a run.
- **No verdict**, as for a run; for two faults at once the single-test rules would not hold.
- **AEB ON / AEB OFF** (a fourth button, 2026-12-13, the author: for recordings, to film driving at an obstacle without emergency braking). Each press
  switches it; the button shows what was last asked. The same path carries two more words, off and on; the safety core keeps them for itself and does not
  send them on. **While off, emergency braking does nothing** (no easing, no brake, no warning) and reports itself unavailable, so the cluster shows "AEB OFF";
  on again it starts afresh. A core that starts again starts with it on (what the word holds then is taken as old); the button may then still read off. This
  is a way from Linux to switch off a safety function: it exists only in development builds, as the rest of this path.

Checked on the laptop (`core_selftest`: the phases and the pairs; `log_selftest`: the buttons and what the host passes on). Tried on the Pi from memory with the
two bench boards: each button, tapped on the screen (injected touches), reached the vehicle, and Stress reached the remote too. A whole stress run has not been
completed.

## Injection on the truck while driving (2026-12-13)

**This branch only.** By the author's decision (2026-12-14) the code that injects faults into the real vehicle while it is driven stays out of `main`, out of
the vehicle's regular code, to prevent mishaps; `main` describes it and points here.

The real truck's firmware carries the injection station, in a build of its own: `pio run -e vehicle_faults` (`esp32/vehicle/src/fault_tests.hpp`,
`-DSDV_FAULT_TESTS`). The env `vehicle` has none of it; its code and data are byte for byte the same as before (checked on the linked image's sections).
Decided by the author:

- **The remote injects nothing.** The truck carries only the tests it can do by itself: faults on its own frame and readings (28) and faults inside the Pi (16,
  by the fault agent from the test number the truck's frame carries). The 12 tests that are only on the remote and the 7 that need a part on the remote as
  well are left out. So are the 4 that restart or hang the Linux guest: after a few the guardian switches the guest off, and with it the Stop button.
  That leaves **40 tests** (`inVehicleAloneRun`, `esp32/common/driving_run.hpp`).
- **A test that silences one part of the frame** (14, drive state lost; 37, motion data lost) blanks that part: its bit cleared and its bytes zero, as the
  injector board does (`injection/injector.cpp`, `silencePart`).
- **Started and stopped from the Logs application.** Run starts a run that goes round the 40 tests in the catalogue's order, **again and again until Stop**.
  Each test waits for the driving situation it starts from and for 2 s of normal commands, and is skipped after 30 s. The truck takes each request once,
  however often it hears it. **Stress is not done on the truck** (the remote would run its own tests beside it): it is reported and ignored.
- **Only what a test changes goes out.** The readings of the running test go into the frame the truck sends; its brake and motor keep the real speed and
  motion. The truck's console prints every call, skip and end; its display shows "RUN: TEST n" while a run is on.
- **No verdict** is made, as for a run on the bench boards; the evidence is the auditor's record on the Pi.

Checked on the laptop: `core_selftest` (40 tests, none with a remote part or a guest restart; after the last it starts again; stopped, it calls nothing);
both truck envs build with the strict flags (`vehicle_faults`: 17.4 % RAM, 62.2 % flash).

**First run on the stand** (2026-12-13, cabff0b flashed on the truck; the truck's console in `truck_run1_cabff0b.txt` of the author's working files): Run from
the Logs application reached the truck through the gateway each of the three times it was pressed. Tests 1, 2, 4, 14, 18 and 41 were called and ended (the
frame faults changed 1 or 99 frames; the reading faults none, as they change values, not frames); 39 was skipped after 30 s (it starts from reversing); 45 was
called, and the motor then braked fully at 20 km/h (the truck's scale). The truck never went on its own. Then the truck's board browned out (the author: on
him; the pack read 7.71 V, 57 %), so Stop and the rest of the round were not seen. What the Pi did is in the auditor's record, not read yet.

**Second run** (2026-12-14, the author, the same build): driving in D, tests 1 to 4 were seen; filmed for the video. From the code: with the truck standing,
16 of the 40 can start (1, 2, 4, 41 and the 12 inside the Pi); every other test waits its 30 s and is skipped. The auditor's record not read.

## 6. Not done

- The one-way copy of the test code and the logs to the Linux guest; load from inside the Linux guest.
- A serial driver that hangs without ending; a core that loops, or goes on sending wrong commands.
- No test yet for the failure analysis rows of functions that are not built or not reachable from the link: the request path and its supervisor, the limp mode
  handover, cruise control, the warning sound, the vehicle's own lights and drive direction, and the second sensor channels.
- The infotainment application that shows the logs, in a development build.
- A log kept in the injector board's flash, scenarios, value faults.
- A confirmation from the Pi for the faults on the link, so that their PASS cannot come from a fault that never arrived.
- The same hooks in the vehicle firmware, which does not exist yet.
