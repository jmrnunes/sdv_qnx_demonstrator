# Emergency braking

Status: **first version, 2026-12-02. Behaves as specified on injected data, on the laptop and on the Pi over the radio; no vehicle, parameters are guesses
([calibration.md](calibration.md)).** Code: `qnx/safety_core/emergency_brake.*`. The distances and times below were chosen while building it; the override is the
author's.

- **Looks** ahead in Drive and behind in Reverse, at the nearer of the two corner distances.
- **A staged response, since 2026-12-12 (the author's design).** One number decides it: the **share of the full deceleration it would take to stop now**,
  with the margin left, from own speed and the distance:

  `share = speed² / (2 × (distance − margin − speed × reaction time)) / full deceleration`

  That is the stopping distance at a constant deceleration (reaction distance, braking distance, margin) solved for the deceleration. At each speed it is a
  curve over distance:

  | Share | What it does |
  |---|---|
  | below `aeb.warn_share` (0.15) | nothing |
  | from 0.15, and at least `aeb.warn_lead_s` (1 s) before the brake starts | warning |
  | `aeb.ease_share` (0.20) to `aeb.brake_share` (0.40) | the throttle eased in proportion, none left at 0.40 |
  | 0.40 to 1 | the brake rises in proportion, full at 1 (the stopping distance) |
  | within the margin (1.2 m) | full brake |

  The throttle is taken away over about 1 s at most (`aeb.ease_down_per_s`) and given back over about 2 s (`aeb.ease_up_per_s`); the brake rises at most
  200 %/s (`aeb.brake_rise_pct_per_s`) unless the full deceleration is needed, and falls at once. Each starts after two close samples in a row, and all end
  once the path has been clear for `aeb.clear_s` (0.2 s). Once it has stopped the vehicle in front of an obstacle it holds it while the obstacle stays within
  1.8 m. Nothing acts while the vehicle stands (below 0.5 m/s). On the stand, with the obstacle 17.3 m ahead: easing from about 40 km/h, no throttle at
  about 54 km/h, so the speed settles in between (full brake would be at 77.5 km/h). Driving at a wall at 35 km/h: warning from 18.5 m, easing from 13.7 m,
  no throttle at 8.9 m, full brake by 6.0 m.
- **The values.** The full deceleration (24 m/s² full-size) and the reaction time (0.3 s) were measured on 2026-12-12 on the balcony's tiles, low grip, the
  worst case: full brake from 36 to 62 km/h stopped the wheels within 4 to 22 cm of the truck (under one 30 cm tile), about 40 to 60 m/s² full-size, and the
  wheels slowed 0 to 0.12 s after the remote's brake. Both are kept at about half of that, as a margin. With the forward drive limited to 50 % the truck tops
  out at about 60 km/h on the ground. The front sensors see about 48 m full-size: the warning fits within that up to about 62 km/h (44.8 m at 60 km/h), the
  easing up to about 70 km/h (35.1 m at 60 km/h), the full stopping distance well beyond. With more power (a stretch goal) the warning and the easing would
  start only once the obstacle comes into view: to be tied to the sensors' range then.
- **What was tried that day and dropped.** First emergency braking judged by how fast the obstacle comes closer (a closing speed measured from its
  distance), so that one keeping its distance would be let off; then it trusted that measure only after 2 s of a steady distance. The front sensors'
  readings made both wrong: driving into a wall at 35 km/h the distances fell about 1.2 m in the second in which the truck moved about 5 m, so the measure
  read 1 to 2 m/s and it braked at 3.7 m; on the stand at speed the right sensor read 15.9 and 13.7 m instead of 18.7 m, which read as an approach, and in
  a room the readings jumped by 3 m now and then: phantom braking and hiccups. The recordings are replayed on the laptop against any change
  (`aeb_replay/` in the author's working files).
- **The speed** in these rules is the vehicle's, averaged over two turns of the speed sensor's shaft (`speed.average_distance_m`, 3.142 m full-size, at most `speed.average_max_s`; since 2026-12-11, `qnx/safety_core/speed_filter.hpp`): the truck's reading ripples by about +-1.5 km/h with the sensor's turns ([cruise_control.md](cruise_control.md) section 7). It sees a change of speed about half the window later: 150 ms at 37 km/h, 250 ms at 22 km/h.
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
