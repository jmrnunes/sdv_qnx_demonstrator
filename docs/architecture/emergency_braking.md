# Emergency braking

Status: **first version, 2026-12-02. Behaves as specified on injected data, on the laptop and on the Pi over the radio; no vehicle, parameters are guesses
([calibration.md](calibration.md)).** Code: `qnx/safety_core/emergency_brake.*`. The distances and times below were chosen while building it; the override is the
author's.

- **Looks** ahead in Drive and behind in Reverse, at the nearer of the two corner distances.
- **Since 2026-12-12 (decided by the author) it does not assume that the obstacle stands still.** On the stand the obstacle stayed 17 m ahead however fast the
  wheels turned, and the first version braked fully at about 77 km/h against something that never came closer. It now judges by the **closing speed**, how
  fast the distance shrinks, measured over 1 s (`closing_speed.hpp`, shared with cruise control's following): a standing obstacle closes at own speed, a
  vehicle ahead at the same speed at 0, a slower one at the difference, one coming towards us faster than own speed. **The measure is trusted only once the
  obstacle keeps its distance** (closing slower than `aeb.steady_closing_mps`, 1.0 m/s, or drawing away; `aeb.steady_s` 0 s since a 2 s wait gave phantom
  braking while driving around a room: no distance stays steady that long); otherwise the larger of
  own speed and the measure is used, so an approaching obstacle is judged as standing still, or faster. The floor test of 2026-12-12 showed why: driving into
  an obstacle at 35 km/h the distances lagged the truck's own movement (they fell about 1.2 m in the second in which the truck moved about 5 m), the 1 s
  measure read 1 to 2 m/s at 9.6 m/s, and it braked only at 3.7 m, where about 6 m were needed (`aeb_crash_2026-12-12.txt` in the author's working files).
  A single reading that jumps by more than 3 m and is not confirmed by the next is dropped from the measure (the stand's front sensors read 34 m among
  17 m now and then, which restarted it and gave hiccups). Both changes were tried on the laptop against the floor and room recordings of 2026-12-12
  (`aeb_replay/` in the author's working files): the room run's throttle cuts went from 14 to 13, none with the obstacle steady or drawing away; the floor
  crash is acted on at 6.7 m. Nothing acts while the vehicle itself stands (below 0.5 m/s).
- **Three steps**, each after two close samples in a row:

  | Step | When | What |
  |---|---|---|
  | gap | distance < margin + closing speed × `aeb.gap_s` (1.0 s) | the throttle is cut |
  | progressive brake | inside the gap | brake share = deceleration needed / full deceleration, the deceleration needed being closing speed² / (2 × (distance − margin − closing speed × reaction time)); it rises at most `aeb.brake_rise_pct_per_s` (200 %/s) and jumps to full when the full deceleration is needed |
  | too close | distance ≤ margin (1.2 m) | full brake, whatever the closing speed |

  The equation is the stopping distance at a constant deceleration (reaction distance, braking distance, margin) solved for the deceleration; the reaction
  time (0.3 s), the full deceleration (24 m/s², the truck's 2 m/s² × 12) and the margin (1.2 m) are guesses ([calibration.md](calibration.md)).
- **The speed** in these rules is the vehicle's, averaged over two turns of the speed sensor's shaft (`speed.average_distance_m`, 3.142 m full-size, at most `speed.average_max_s`; since 2026-12-11, `qnx/safety_core/speed_filter.hpp`): the truck's reading ripples by about +-1.5 km/h with the sensor's turns ([cruise_control.md](cruise_control.md) section 7). It sees a change of speed about half the window later: 150 ms at 37 km/h, 250 ms at 22 km/h.
- **Lets go** once the path has been clear for `aeb.clear_s`, 0.2 s (0.5 s until 2026-12-12; the author: back to normal quickly when the obstacle draws away
  or goes): longer than the injector's flickering obstacle (0.15 s), so that does not make the brake flutter. Once it has stopped the vehicle in front of an
  obstacle it holds it while the obstacle stays within 1.5 margins (1.8 m).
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
