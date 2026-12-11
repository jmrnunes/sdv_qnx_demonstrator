# Emergency braking

Status: **first version, 2026-12-02. Behaves as specified on injected data, on the laptop and on the Pi over the radio; no vehicle, parameters are guesses
([calibration.md](calibration.md)).** Code: `qnx/safety_core/emergency_brake.*`. The distances and times below were chosen while building it; the override is the
author's.

- **Looks** ahead in Drive and behind in Reverse, at the nearer of the two corner distances.
- **Brakes** fully, with no throttle, when the distance is no more than speed × reaction time + speed² / (2 × full deceleration) + margin, in two samples in a row.
- **The speed** in these rules is the vehicle's, smoothed by a first-order low pass (`speed.filter_s`, 0.3 s, a guess; since 2026-12-11, `qnx/safety_core/speed_filter.hpp`): the truck's reading jumps at a steady throttle, and single jumps made it warn of a standing obstacle ([cruise_control.md](cruise_control.md) section 7). It sees a change of speed about 0.3 s later. A reading further from the last one than `speed.max_change_mps2` (24 m/s², a guess) x the time between them is ignored first (since 2026-12-11, decided by the author): a single 0 while driving does not lower the speed it judges by, and a real stop is still followed as fast as the vehicle can stop.
- **Holds** until the path has been clear for 0.5 s. A flickering obstacle therefore does not make the brake flutter.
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
