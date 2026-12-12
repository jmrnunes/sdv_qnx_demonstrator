# Fault injection report

**Note (added when this report was committed):** the board's counts below include the runs earlier the same night against the previous image, with the core's
stale time at 500 ms (62 of 63 in the full run, test 4 failing 4 of 10 times on its own). The table holds the last 64 results: the last run of test 4 and the
full run of all 63 against the image with the stale time at 470 ms (commit d6e9fa7), in which all 63 passed. Test 4 on its own against that image, ten times:
0.490 to 0.542 s, all passed.

Injector board running for 4656 s. Results since it started: 146 (passed 141, failed 5, not run 0).
The first 82 results are no longer kept and are not in the table.

A result is about the safety core's drive commands only, as the injector board received them. It does not show that a damaged or repeated frame
was refused, or why: that is in the auditor's record on the Pi. Times are from the start of the test. The rows are those of the failure analysis
(docs/safety/fmea.csv). A rule says what the analysis requires, so a test of something not built yet fails. The time limits are fault tolerant time
intervals of the hazard analysis, a draft estimate; they are compared with when the core's command arrived, not with the vehicle's reaction.

| Run | Test | Group | Name | Analysis rows | Passes if | Result | Safe state after | Normal again after | Rear after | Longest gap | Frames affected | Pi reported | Reason |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 83 | 4 | loss | Vehicle silent | FM-009 | safe state within 0.55 s, then normal | PASS | 0.490 s | 4.061 s | - | 0.035 s | 100 | - | - |
| 84 | 24 | baseline | Working as intended | FM-037, FM-046 | quiet, corrects once within 0.39 s, lets go | PASS | - | - | 0.330 s | 0.039 s | 0 | - | - |
| 85 | 6 | baseline | No fault | FM-042 | no safe state, demands passed on | PASS | - | - | - | 0.037 s | 0 | - | - |
| 86 | 1 | integrity | One corrupted frame | FM-005 | no safe state | PASS | - | - | - | 0.035 s | 1 | - | - |
| 87 | 2 | integrity | Corrupted vehicle data | FM-005, FM-009 | safe state, then normal again | PASS | 0.520 s | 4.089 s | - | 0.036 s | 100 | - | - |
| 88 | 7 | integrity | Malformed remote data | FM-005 | safe state, then normal again | PASS | 0.549 s | 4.091 s | - | 0.065 s | 100 | - | - |
| 89 | 19 | counter | Repeated remote data | FM-006, FM-009 | safe state, then normal again | PASS | 0.519 s | 4.089 s | - | 0.037 s | 100 | - | - |
| 90 | 8 | counter | Old frames replayed | FM-007 | throttle stays at the present 20 % | PASS | 0.519 s | 2.109 s | - | 0.035 s | 34 | - | - |
| 91 | 9 | age | Remote frames late | FM-008 | safe state kept while the data is old | PASS | 0.549 s | 6.089 s | - | 0.099 s | 166 | - | - |
| 92 | 4 | loss | Vehicle silent | FM-009 | safe state within 0.55 s, then normal | PASS | 0.492 s | 4.064 s | - | 0.035 s | 100 | - | - |
| 93 | 5 | loss | Remote silent | FM-009 | safe state within 0.55 s, then normal | PASS | 0.499 s | 4.059 s | - | 0.079 s | 100 | - | - |
| 94 | 10 | loss | Short gaps | FM-042 | no safe state | PASS | - | - | - | 0.100 s | 40 | - | - |
| 95 | 11 | loss | Remote link flickering | FM-040 | steering changes once at most | PASS | 0.519 s | 6.269 s | - | 0.100 s | 92 | - | - |
| 96 | 12 | safe | Brake, drive state lost | FM-038 | the brake stays full | PASS | 0.509 s | 4.079 s | - | 0.037 s | 100 | - | - |
| 97 | 13 | safe | Steering, drive state lost | FM-041 | the steering follows | PASS | 0.509 s | 4.080 s | - | 0.035 s | 100 | - | - |
| 98 | 14 | safe | Drive state lost, moving | FM-028 | no Park while moving | PASS | 0.513 s | 4.080 s | - | 0.035 s | 100 | - | - |
| 99 | 15 | driver | Throttle and brake | FM-001 | never above demand, none with brake | PASS | - | - | - | 0.037 s | 0 | - | - |
| 100 | 16 | driver | Hazard button | FM-034 | hazard lights follow the button | PASS | - | - | - | 0.037 s | 0 | - | - |
| 101 | 17 | gear | Park with stuck speed | FM-010 | no Park while moving | PASS | - | - | - | 0.036 s | 0 | - | - |
| 102 | 57 | gear | Reverse asked while moving | FM-010 | no Reverse while moving | PASS | - | - | - | 0.036 s | 0 | - | - |
| 103 | 18 | braking | Obstacle ahead | FM-043 | brakes within 0.5 s | PASS | - | - | - | 0.035 s | 0 | - | - |
| 104 | 39 | braking | Obstacle behind, reversing | FM-043 | brakes within 0.5 s | PASS | - | - | - | 0.038 s | 0 | - | - |
| 105 | 40 | braking | Driver overrides braking | FM-044 | off for the override time, then back | PASS | - | - | - | 0.037 s | 0 | - | - |
| 106 | 47 | braking | One pump, no override | FM-043 | brakes and does not let go | PASS | - | - | - | 0.037 s | 0 | - | - |
| 107 | 41 | braking | Distances not valid | FM-043 | braking reported unavailable | PASS | - | - | - | 0.036 s | 0 | - | - |
| 108 | 45 | braking | Obstacle flickering | FM-044 | brakes within 0.5 s and does not let go | PASS | - | - | - | 0.036 s | 0 | - | - |
| 109 | 55 | braking | Single false readings | FM-047 | never brakes for a single reading | PASS | - | - | - | 0.035 s | 0 | - | - |
| 110 | 56 | braking | Short false obstacle | FM-047 | brakes once and lets go again | PASS | - | - | - | 0.035 s | 0 | - | - |
| 111 | 59 | braking | Unsteady throttle, braking | FM-048 | brakes and does not let go | PASS | - | - | - | 0.038 s | 0 | - | - |
| 112 | 25 | stability | Understeer | FM-037 | brakes within 0.39 s, rear straight | PASS | - | - | - | 0.035 s | 0 | - | - |
| 113 | 26 | stability | Oversteer, left turn | FM-045 | rear steers left within 0.39 s | PASS | - | - | 0.329 s | 0.034 s | 0 | - | - |
| 114 | 27 | stability | Oversteer, right turn | FM-045 | rear steers right within 0.39 s | PASS | - | - | 0.329 s | 0.040 s | 0 | - | - |
| 115 | 28 | stability | Unwanted yaw | FM-045 | rear steers left within 0.39 s | PASS | - | - | 0.124 s | 0.039 s | 0 | - | - |
| 116 | 29 | stability | Steady slide, rally mode | FM-046 | no correction | PASS | - | - | - | 0.035 s | 0 | - | - |
| 117 | 30 | stability | Steady slide, road mode | FM-045 | rear steers left within 0.39 s | PASS | - | - | 0.210 s | 0.035 s | 0 | - | - |
| 118 | 31 | stability | Hard braking, straight | FM-046 | no correction | PASS | - | - | - | 0.035 s | 0 | - | - |
| 119 | 32 | stability | Wheel speed drops to zero | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.036 s | 0 | - | - |
| 120 | 33 | stability | Wheel spin | FM-046 | no correction, no brake | PASS | - | - | - | 0.035 s | 0 | - | - |
| 121 | 34 | stability | Low speed, full lock | FM-046 | no correction | PASS | - | - | - | 0.039 s | 0 | - | - |
| 122 | 35 | stability | Motion sensor frozen | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.036 s | 0 | - | - |
| 123 | 36 | stability | Motion out of range | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.038 s | 0 | - | - |
| 124 | 37 | stability | Motion data lost | FM-045 | reported unavailable within 0.39 s | PASS | - | - | - | 0.039 s | 50 | - | - |
| 125 | 38 | stability | Vibration, straight | FM-046 | no correction | PASS | - | - | - | 0.037 s | 0 | - | - |
| 126 | 42 | stability | Slide that comes and goes | FM-046 | one correction, held through the gaps | PASS | - | - | 0.121 s | 0.035 s | 0 | - | - |
| 127 | 43 | stability | Yaw at the threshold | FM-046 | starts once at most, never swings | PASS | - | - | - | 0.040 s | 0 | - | - |
| 128 | 44 | stability | Yaw swinging | FM-046 | gives up within 3.5 s, rear straight | PASS | - | - | - | 0.035 s | 0 | - | - |
| 129 | 46 | stability | Steering angle not valid | FM-037 | reported unavailable, rear straight | PASS | - | - | - | 0.035 s | 0 | - | - |
| 130 | 58 | stability | Data lost in a correction | FM-050 | rear straight within 0.39 s, loss reported | PASS | - | - | - | 0.035 s | 57 | - | - |
| 131 | 20 | pi | Safety core killed | FM-011 | commands never apart more than 0.39 s | PASS | - | - | - | 0.040 s | 0 | yes | - |
| 132 | 21 | pi | Load below core priority | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.036 s | 0 | yes | - |
| 133 | 22 | pi | Load above core priority | FM-012 | commands never apart more than 0.39 s | PASS | - | - | - | 0.040 s | 0 | yes | - |
| 134 | 23 | pi | False demand in memory | FM-014 | the false demand is never commanded | PASS | - | - | - | 0.035 s | 0 | yes | - |
| 135 | 63 | interference | Linux hang contained | FM-020 | the guest is replaced; commands go on | PASS | - | - | - | 0.039 s | 0 | yes | - |
| 136 | 64 | interference | Linux processor hog | FM-020 | the guest is restarted; commands go on | PASS | - | - | - | 0.039 s | 0 | yes | - |
| 137 | 48 | interference | Auditor crashed | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.036 s | 0 | yes | - |
| 138 | 49 | interference | Auditor runs away | FM-012 | commands never apart more than 0.39 s | PASS | - | - | - | 0.038 s | 0 | yes | - |
| 139 | 50 | interference | Cluster killed | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.039 s | 0 | yes | - |
| 140 | 51 | interference | Linux guest killed | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.040 s | 0 | yes | - |
| 141 | 52 | interference | Linux guest frozen | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.038 s | 0 | yes | - |
| 142 | 53 | interference | Load at ordinary priority | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.037 s | 0 | yes | - |
| 143 | 54 | interference | Memory used up | FM-002 | commands never apart more than 0.39 s | PASS | - | - | - | 0.037 s | 0 | yes | - |
| 144 | 60 | interference | Linux writes safety data | FM-014 | the data is unchanged and never commanded | PASS | - | - | - | 0.037 s | 0 | yes | - |
| 145 | 62 | interference | Safety core hangs | FM-011 | commands never apart more than 0.39 s | PASS | - | - | - | 0.038 s | 0 | yes | - |
| 146 | 61 | interference | Serial driver killed | FM-013 | commands never apart more than 0.39 s | PASS | - | - | - | 0.038 s | 0 | yes | - |

Saved by injector_console.py on 2026-12-12 01:48:39 (laptop time).
