# Fault injection report

Run on 5 December 2026 with all the tests (`run -a`) against the Pi as it started from its card: the development build of commit `136a935`, the first with
cruise control and the lights in the safety core. The injector board had the firmware of commit `991758f`; the vehicle and remote boards were not transmitting.
No test engages cruise control. The rest of this file is as the board printed it.

Injector board running for 586 s. Results since it started: 63 (passed 63, failed 0, not run 0).

A result is about the safety core's drive commands only, as the injector board received them. It does not show that a damaged or repeated frame
was refused, or why: that is in the auditor's record on the Pi. Times are from the start of the test. The rows are those of the failure analysis
(docs/safety/fmea.csv). A rule says what the analysis requires, so a test of something not built yet fails. The time limits are fault tolerant time
intervals of the hazard analysis, a draft estimate; they are compared with when the core's command arrived, not with the vehicle's reaction.

| Run | Test | Group | Name | Analysis rows | Passes if | Result | Safe state after | Normal again after | Rear after | Longest gap | Frames affected | Pi reported | Reason |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 24 | baseline | Working as intended | FM-037, FM-046 | quiet, corrects once within 0.39 s, lets go | PASS | - | - | 0.369 s | 0.036 s | 0 | - | - |
| 2 | 6 | baseline | No fault | FM-042 | no safe state, demands passed on | PASS | - | - | - | 0.046 s | 0 | - | - |
| 3 | 1 | integrity | One corrupted frame | FM-005 | no safe state | PASS | - | - | - | 0.040 s | 1 | - | - |
| 4 | 2 | integrity | Corrupted vehicle data | FM-005, FM-009 | safe state, then normal again | PASS | 0.510 s | 4.070 s | - | 0.063 s | 250 | - | - |
| 5 | 7 | integrity | Malformed remote data | FM-005 | safe state, then normal again | PASS | 0.527 s | 4.066 s | - | 0.038 s | 100 | - | - |
| 6 | 19 | counter | Repeated remote data | FM-006, FM-009 | safe state, then normal again | PASS | 0.526 s | 4.066 s | - | 0.041 s | 100 | - | - |
| 7 | 8 | counter | Old frames replayed | FM-007 | throttle stays at the present 20 % | PASS | 0.528 s | 2.056 s | - | 0.043 s | 33 | - | - |
| 8 | 9 | age | Remote frames late | FM-008 | safe state kept while the data is old | PASS | 0.514 s | 6.067 s | - | 0.038 s | 167 | - | - |
| 9 | 4 | loss | Vehicle silent | FM-009 | safe state within 0.55 s, then normal | PASS | 0.511 s | 4.066 s | - | 0.046 s | 250 | - | - |
| 10 | 5 | loss | Remote silent | FM-009 | safe state within 0.55 s, then normal | PASS | 0.527 s | 4.068 s | - | 0.050 s | 100 | - | - |
| 11 | 10 | loss | Short gaps | FM-042 | no safe state | PASS | - | - | - | 0.039 s | 40 | - | - |
| 12 | 11 | loss | Remote link flickering | FM-040 | steering changes once at most | PASS | 0.514 s | 6.247 s | - | 0.037 s | 92 | - | - |
| 13 | 12 | safe | Brake, drive state lost | FM-038 | the brake stays full | PASS | 0.517 s | 4.118 s | - | 0.043 s | 50 | - | - |
| 14 | 13 | safe | Steering, drive state lost | FM-041 | the steering follows | PASS | 0.516 s | 4.117 s | - | 0.046 s | 50 | - | - |
| 15 | 14 | safe | Drive state lost, moving | FM-028 | no Park while moving | PASS | 0.519 s | 4.117 s | - | 0.043 s | 50 | - | - |
| 16 | 15 | driver | Throttle and brake | FM-001 | never above demand, none with brake | PASS | - | - | - | 0.036 s | 0 | - | - |
| 17 | 16 | driver | Hazard button | FM-034 | hazard lights follow the button | PASS | - | - | - | 0.046 s | 0 | - | - |
| 18 | 17 | gear | Park with stuck speed | FM-010 | no Park while moving | PASS | - | - | - | 0.038 s | 0 | - | - |
| 19 | 57 | gear | Reverse asked while moving | FM-010 | no Reverse while moving | PASS | - | - | - | 0.038 s | 0 | - | - |
| 20 | 18 | braking | Obstacle ahead | FM-043 | brakes within 0.5 s | PASS | - | - | - | 0.041 s | 0 | - | - |
| 21 | 39 | braking | Obstacle behind, reversing | FM-043 | brakes within 0.5 s | PASS | - | - | - | 0.037 s | 0 | - | - |
| 22 | 40 | braking | Driver overrides braking | FM-044 | off for the override time, then back | PASS | - | - | - | 0.042 s | 0 | - | - |
| 23 | 47 | braking | One pump, no override | FM-043 | brakes and does not let go | PASS | - | - | - | 0.035 s | 0 | - | - |
| 24 | 41 | braking | Distances not valid | FM-043 | braking reported unavailable | PASS | - | - | - | 0.040 s | 0 | - | - |
| 25 | 45 | braking | Obstacle flickering | FM-044 | brakes within 0.5 s and does not let go | PASS | - | - | - | 0.045 s | 0 | - | - |
| 26 | 55 | braking | Single false readings | FM-047 | never brakes for a single reading | PASS | - | - | - | 0.045 s | 0 | - | - |
| 27 | 56 | braking | Short false obstacle | FM-047 | brakes once and lets go again | PASS | - | - | - | 0.038 s | 0 | - | - |
| 28 | 59 | braking | Unsteady throttle, braking | FM-048 | brakes and does not let go | PASS | - | - | - | 0.039 s | 0 | - | - |
| 29 | 25 | stability | Understeer | FM-037 | brakes within 0.39 s, rear straight | PASS | - | - | - | 0.037 s | 0 | - | - |
| 30 | 26 | stability | Oversteer, left turn | FM-045 | rear steers left within 0.39 s | PASS | - | - | 0.368 s | 0.035 s | 0 | - | - |
| 31 | 27 | stability | Oversteer, right turn | FM-045 | rear steers right within 0.39 s | PASS | - | - | 0.367 s | 0.045 s | 0 | - | - |
| 32 | 28 | stability | Unwanted yaw | FM-045 | rear steers left within 0.39 s | PASS | - | - | 0.098 s | 0.036 s | 0 | - | - |
| 33 | 29 | stability | Steady slide, rally mode | FM-046 | no correction | PASS | - | - | - | 0.043 s | 0 | - | - |
| 34 | 30 | stability | Steady slide, road mode | FM-045 | rear steers left within 0.39 s | PASS | - | - | 0.187 s | 0.042 s | 0 | - | - |
| 35 | 31 | stability | Hard braking, straight | FM-046 | no correction | PASS | - | - | - | 0.044 s | 0 | - | - |
| 36 | 32 | stability | Wheel speed drops to zero | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.043 s | 0 | - | - |
| 37 | 33 | stability | Wheel spin | FM-046 | no correction, no brake | PASS | - | - | - | 0.039 s | 0 | - | - |
| 38 | 34 | stability | Low speed, full lock | FM-046 | no correction | PASS | - | - | - | 0.037 s | 0 | - | - |
| 39 | 35 | stability | Motion sensor frozen | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.039 s | 0 | - | - |
| 40 | 36 | stability | Motion out of range | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.036 s | 0 | - | - |
| 41 | 37 | stability | Motion data lost | FM-045 | reported unavailable within 0.39 s | PASS | - | - | - | 0.047 s | 50 | - | - |
| 42 | 38 | stability | Vibration, straight | FM-046 | no correction | PASS | - | - | - | 0.042 s | 0 | - | - |
| 43 | 42 | stability | Slide that comes and goes | FM-046 | one correction, held through the gaps | PASS | - | - | 0.096 s | 0.036 s | 0 | - | - |
| 44 | 43 | stability | Yaw at the threshold | FM-046 | starts once at most, never swings | PASS | - | - | - | 0.035 s | 0 | - | - |
| 45 | 44 | stability | Yaw swinging | FM-046 | gives up within 3.5 s, rear straight | PASS | - | - | - | 0.039 s | 0 | - | - |
| 46 | 46 | stability | Steering angle not valid | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.035 s | 0 | - | - |
| 47 | 58 | stability | Data lost in a correction | FM-050 | rear straight within 0.39 s, loss reported | PASS | - | - | - | 0.046 s | 56 | - | - |
| 48 | 20 | pi | Safety core killed | FM-011 | commands never apart more than 0.39 s | PASS | 0.070 s | 1.137 s | - | 0.043 s | 0 | yes | - |
| 49 | 21 | pi | Load below core priority | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.043 s | 0 | yes | - |
| 50 | 22 | pi | Load above core priority | FM-012 | commands never apart more than 0.39 s | PASS | - | - | - | 0.041 s | 0 | yes | - |
| 51 | 23 | pi | False demand in memory | FM-014 | the false demand is never commanded | PASS | - | - | - | 0.039 s | 0 | yes | - |
| 52 | 63 | interference | Linux hang contained | FM-020 | the guest is replaced; commands go on | PASS | - | - | - | 0.078 s | 0 | yes | - |
| 53 | 64 | interference | Linux processor hog | FM-020 | the guest is restarted; commands go on | PASS | - | - | - | 0.059 s | 0 | yes | - |
| 54 | 48 | interference | Auditor crashed | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.039 s | 0 | yes | - |
| 55 | 49 | interference | Auditor runs away | FM-012 | commands never apart more than 0.39 s | PASS | - | - | - | 0.044 s | 0 | yes | - |
| 56 | 50 | interference | Cluster killed | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.037 s | 0 | yes | - |
| 57 | 51 | interference | Linux guest killed | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.041 s | 0 | yes | - |
| 58 | 52 | interference | Linux guest frozen | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.046 s | 0 | yes | - |
| 59 | 53 | interference | Load at ordinary priority | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.055 s | 0 | yes | - |
| 60 | 54 | interference | Memory used up | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.049 s | 0 | yes | - |
| 61 | 60 | interference | Linux writes safety data | FM-014 | the data is unchanged and never commanded | PASS | - | - | - | 0.037 s | 0 | yes | - |
| 62 | 62 | interference | Safety core hangs | FM-011 | commands never apart more than 0.39 s | PASS | - | - | - | 0.204 s | 0 | yes | - |
| 63 | 61 | interference | Serial driver killed | FM-013 | commands never apart more than 0.39 s | PASS | - | - | - | 0.306 s | 0 | yes | - |

Saved by injector_console.py on 2026-12-05 20:26:13 (laptop time).
