# Emergency braking

Status: **first version, 2026-12-02. Behaves as specified on injected data, on the laptop and on the Pi over the radio; no vehicle, parameters are guesses
([calibration.md](calibration.md)).** Code: `qnx/safety_core/emergency_brake.*`. The distances and times below were chosen while building it; the override is the
author's.

- **Looks** ahead in Drive and behind in Reverse, at the nearer of the two corner distances.
- **A staged response, since 2026-12-13 (the author's design).** From the distance and own speed, worked out again for every new sample. The **stopping
  distance** at the present speed is the margin, the reaction distance and the braking distance at the full deceleration:

  `stopping distance = margin + speed × reaction time + speed² / (2 × full deceleration)`

  | Distance | What it does |
  |---|---|
  | beyond `aeb.ease_factor` (2) × the stopping distance | nothing |
  | from 2 × down to 1 × the stopping distance | the throttle eased in proportion to the distance, none left at the stopping distance; the driver is warned |
  | from the stopping distance down to the margin (1.2 m) | the brake rises in proportion to the distance, full at the margin |
  | within the margin | full brake |

  Nothing moves the brake or the throttle by a rate: they follow the distance and come back as soon as it opens again. Three things keep the sensors'
  noise out (fault injection tests 45, 47, 55 and 56): it starts after two close samples in a row (`aeb.confirm_samples`), it lets go once the path has
  been clear for `aeb.clear_s` (0.2 s, the last values kept meanwhile), and once it has stopped the vehicle in front of an obstacle it holds it while the
  obstacle stays within 1.8 m. Otherwise nothing acts while the vehicle stands (below 0.5 m/s). On the stand, with the obstacle 17.3 m ahead: easing from
  about 47 km/h, no throttle and a brake only from 77.5 km/h, so the speed settles in between. Driving at a wall at 35 km/h: easing and warning from 12.0 m,
  brake from 6.0 m, full at 1.2 m. The warning comes with the easing, so it leads the brake by less than the 0.8 s of UN R152 between about 10 and 77 km/h.
- **The values.** The full deceleration (24 m/s² full-size) and the reaction time (0.3 s) were measured on 2026-12-12 on the balcony's tiles, low grip, the
  worst case: full brake from 36 to 62 km/h stopped the wheels within 4 to 22 cm of the truck (under one 30 cm tile), about 40 to 60 m/s² full-size, and the
  wheels slowed 0 to 0.12 s after the remote's brake. Both are kept at about half of that, as a margin. With the forward drive limited to 50 % the truck tops
  out at about 60 km/h on the ground. The front sensors see about 48 m full-size: the easing and the warning fit within that up to about 96 km/h.
- **What was tried that day and dropped.** First emergency braking judged by how fast the obstacle comes closer (a closing speed measured from its
  distance), so that one keeping its distance would be let off; then it trusted that measure only after 2 s of a steady distance. The front sensors'
  readings made both wrong: driving into a wall at 35 km/h the distances fell about 1.2 m in the second in which the truck moved about 5 m, so the measure
  read 1 to 2 m/s and it braked at 3.7 m; on the stand at speed the right sensor read 15.9 and 13.7 m instead of 18.7 m, which read as an approach, and in
  a room the readings jumped by 3 m now and then: phantom braking and hiccups. The recordings are replayed on the laptop against any change
  (`aeb_replay/` in the author's working files).
  On 2026-12-12 the response was then judged by the share of the full deceleration needed to stop (warning at 0.15, easing from 0.20, brake from 0.40,
  full at 1), with the throttle taken away and given back at a limited rate and the brake rising at most 200 %/s. On the stand it braked at 54 to 56 km/h
  with the obstacle at 16.9 m (the throttle came off too slowly to hold the speed below the brake's share), which stopped the wheels: hiccups; the author
  tried it on 2026-12-13 and it was dropped for the response above (recording `aeb_curves1_2026-12-13.txt`).
- **The speed** in these rules is the vehicle's own reading, as it sends it (since 2026-12-13; from 2026-12-11 it was the speed averaged over two turns of the speed sensor's shaft, which sees a change of speed 150 to 250 ms later; cruise control and the speedometer still use that average, [cruise_control.md](cruise_control.md) section 7).
- **Driver override** (FM-044, defined by the author on 2026-12-02). With x the throttle when the braking began: **pump to 1.3 x and back to x, twice**
  (at x = 50 %: 50, 65, 50, 65, 50). At the second return emergency braking is **off for 10 s**, for every obstacle, and comes back by itself.

  | Case | Rule |
  |---|---|
  | imprecision | 5 points: a pump counts from 1.3 x − 5, "back at x" is within x ± 5; a pump may go higher |
  | small x | the top of a pump is never inside the margin around x, so below about x = 37 % it must be more than 1.3 x − 5 |
  | time | both pumps within 3 s of the first one's top |
  | throttle let go (below 5 %) | the sequence is cancelled |
  | x above 77 % | a pump means 95 % or more |
  | x below 10 % or above 90 % | no override |

- **Cannot see** (distances or speed old or marked invalid): it says so in the command; a braking under way goes on while the vehicle was last seen moving.
- It does not act at a standstill, in Park or in Neutral, and it never adds throttle or takes brake away.

Not covered: obstacles to the side, a blind distance sensor that reports "nothing there", and any behaviour of a real sensor. The cluster shows its telltale and a message since 2026-12-03, struck through with
"AEB OFF" while the function cannot act.

Since 2026-12-04 the core also says when it is **about to brake**, and the host sounds the warnings ([driver_warnings.md](driver_warnings.md)).

**Open:** the telling of the 10 s without braking (the command does not report the function as unavailable during them).
