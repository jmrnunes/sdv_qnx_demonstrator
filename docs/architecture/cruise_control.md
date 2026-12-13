# Cruise control, and the lights

Status: **built 2026-12-05; tested on the laptop and partly on the table** ([section 6](#6-tried-on-the-table-2026-12-05)). Every number below is a guess
(`config/vehicle_calibration.json`, `cruise.*`). Analysis: HE-005 and HE-061 to HE-063 in [../safety/](../safety/); **the failure analysis does not yet cover the
proposals from Linux**, and no rating has been looked at for what is built here.

## 1. Who decides

**The infotainment proposes; the safety core decides.** The button and the arrows are in Linux, which no safety function relies on. A proposal is one word: off,
on, or "this set speed". It goes from the guest through the host program `vehicle_view`, which passes on only a new word of one of the three kinds, at most five a
second, into an object that the core reads. Nothing that ends cruise control goes through Linux.

| | |
|---|---|
| Engages | on "on", at the **present** speed, never a remembered one: gear D, speed 20 to 60 km/h, brake released, vehicle and remote data current, emergency braking able to see, and neither it nor the stability control acting |
| Ends | the driver's brake; another gear; emergency braking, its warning or its easing of the throttle (since 2026-12-12: [emergency_braking.md](emergency_braking.md)); the stability control acting; vehicle or remote data lost; emergency braking unable to see; speed under 15 km/h, or under 70 % of the aim for 8 s; "off" |
| Throttle | **holds the driver's throttle** at engaging (since 2026-12-13, [section 8](#8-holding-the-throttle-2026-12-13)), scaled by the speed aimed at over the speed engaged at; the driver's larger demand goes before it; never more than the core's 80 % |
| Set speed | a proposal changes it by at most 15 km/h, within 20 to 60 km/h; the aim moves towards it at 2 km/h a second |

**What a false proposal can still do:** a wrong "on" while driving makes the vehicle keep the speed it has when the driver lifts off; a wrong speed moves the set
speed by up to 15 km/h, and repeated ones further, up to 60 km/h. The brake ends either, and the cluster shows the set speed.

## 2. Slower than set

By at most 10 %, and back by itself.

- **Behind a slower vehicle:** an obstacle within 40 m ahead that closes at 4 % of the own speed or more is followed down to its speed, but not below 90 % of the
  set speed; the lower speed stays while the distance holds, and 3 s after it opens or goes. One closing faster is emergency braking's. It has to close for 0.5 s
  before it is followed, so that a stray reading is not.
- **Uphill** (pitch 4 degrees or more for 2 s): the aim may sag by 1 % a second, to 90 %, to save energy.
- **Downhill:** the screens say **charging**. Nothing recovers energy.

The pitch is the vehicle's, with nose up positive, a sign that is proposed and not decided. On the bench model the body's lean under acceleration is all the
pitch there is, below the threshold; the motion sensor tilted by hand shows both slopes.

## 3. What the driver sees

- Home screen: a round **Cruise** button, ringed green with the set speed while on. A tap proposes "on" and opens the view.
- The view: the speed now, the set speed, up and down arrows (5 km/h a press), and switch on or off. A new speed blinks and is proposed 2 s after the last press.
  A line says what cruise control is doing, or why it ended.
- Cluster: "CRUISE" with the set speed; under it "FOLLOWING", "ECO CLIMB", "CHARGING", and for 3 s "CRUISE OFF" (so that it never drops out silently), "CRUISE
  NOT SET" or "SPEED NOT TAKEN". No sound.

## 4. Lights, indicators and horn

The remote's joystick is momentary (the back pull is sent for as long as the stick is held back, for the flash); the safety core keeps the state (`qnx/safety_core/body_controls.hpp`) and tells the vehicle in the drive command
([link frame](link_frame.md)).

| Joystick | Does |
|---|---|
| up, down | that turn indicator on or off, and the other off |
| forward | low beam on or off |
| back, low beam on | high beam on or off (it stays) |
| back, low beam off | high beam only while the stick is held back (a flash); switching the low beam off puts a latched high beam out |
| press | horn while held (the bench vehicle has none) |

Without current remote data: indicators, horn and high beam off; the low beam stays as it was.

## 5. Open

- On the truck: holding the throttle (section 8) liked by the author on 2026-12-13; following and slopes not tried.
- The joystick is not wired: the remote's console takes `joy up|down|fwd|back` (in the `bench` build, which is the one that has it).
- The failure analysis for the new way from Linux into the core, and the ratings of the hazards named above.
- Steering trim: in the core since 2026-12-06 ([safety core README](../../qnx/safety_core/README.md)); on the Pi (2026-12-07, from the card) the trim from the remote was seen to arrive in the core, left negative and right positive; its effect on the steering sent to the vehicle was not seen.

## 6. Tried on the table (2026-12-05)

The Pi from its card (development build), the bench vehicle (speed from the model) and the bench remote; the screen was tapped by a test program.

| Tried | Seen |
|---|---|
| Engage at 36 km/h, throttle released | held at 36 km/h |
| Two presses up, then three down | set 46, then 31 km/h; the vehicle followed |
| Brake | ended |
| Request at standstill | "not set: too slow" |
| Joystick pushes typed on the remote | low beam, high beam and left indicator lit on the cluster |

- Cruise control was ended twice by emergency braking when the left front sensor reported something close that was not meant to be there (one stray reading in 60
  was counted at rest).
- "Following" showed once with nothing meant to be moving; whether something moved or a stray reading did it was not established.
- Changed after that, the same day: the vehicle passes on the middle of five distance readings instead of three; "following" waits for 0.5 s of closing; the
  bench vehicle no longer sends the model's made-up obstacle and fault warnings (the cluster had shown "OBSTACLE AHEAD" after the brake).
  With the vehicle flashed with this: about 200 s at rest, no warning in its drive frame (47 samples); the readings showed the wall except in one stretch of
  about 15 s, in which they still showed something near (whether something was there was not established; a filter of this kind passes on what lasts).
  The wait before "following" is tested on the laptop only. It was written to the Pi's card later that day; after the boot the core was receiving the vehicle's
  and remote's data, and cruise control was not tried again.
  The author says the sensors' near readings seen in these checks were their own doing.
- Not tried: following a slower object on purpose, uphill and downhill, the lights on the vehicle's board, listening to anything.


## 7. On the truck, on the stand (2026-12-11)

The Pi from its card (image of the branch `rear_steering`, d17d671), the truck on the stand, the wheels free. Cruise control engaged 4 times and ended within a
second each time: 3 times by emergency braking's warning, once by the stability control (the core's region, read once a second, 10 minutes:
`cruise_stand_2026-12-11.txt` in the author's working files).

- **The speed the truck reports jumps at a steady throttle:** at 22 % of throttle, 26.8, 27.4, 60.6 and 22.0 km/h a second apart (full-size). The author: on
  the ground too it is not steady to the digit.
- On the stand something stood about 1.45 m before the front sensors (17.2 m full-size); emergency braking warns of it from about 38 km/h, and the jumps went
  past that.
- Engaged at 24 km/h, cruise control starts the throttle at speed x `cruise.throttle_per_kmh` (1.54 % per km/h, a guess): 37 %; the author held about 19 % for
  that speed. Not changed yet: for the author to decide.

**Changed (branch `cruise_speed_filter`, decided by the author):** cruise control and emergency braking act on the speed smoothed by a first-order low pass,
`speed.filter_s` 0.3 s (a guess; `qnx/safety_core/speed_filter.hpp`). A single reading of 60.6 km/h among 27 km/h now moves it by less than 4 km/h; two
readings of 60.6 km/h no longer warn of an obstacle 17.2 m ahead, and 60 km/h held still does (core self test; both fail with the filter off). The stability
control keeps the readings as they come, as it judges a locked or spinning wheel by them. Emergency braking now sees a change of speed about 0.3 s later.
Not yet tried on the truck.

**Then (same branch, 2026-12-11):**
- *With the low pass on the truck* (`cruise_stand_filtered_2026-12-11.txt`): cruise control still ended within about 1 s of engaging, by emergency braking's
  warning; the speed read 29 to 47 km/h right after engaging at 25. The author heard it go to full throttle first.
- *Ignoring readings that change faster than 24 m/s²* (tried, reverted): with the wheels free the speed changes faster than that, so cruise control kept
  seeing an old, low speed and added throttle: 54 to 76 km/h within a second of engaging at 23 to 29 (`cruise_stand_jumps_2026-12-11.txt`; 10 to 22 readings
  ignored a second).
- *Every speed frame at a steady throttle* (`speed_frames_2026-12-11.txt`, a read-only probe of the core's region, 2481 frames 30 ms apart): no jumps of the
  kind seen in the one-second samples. The speed ripples by +-1.4 km/h at 22 km/h and +-1.5 at 37, and the ripple repeats with the turns of the speed sensor's
  shaft: every 255 ms at 22 km/h (one turn takes 257 ms) and every 300 ms at 37 km/h (two turns take 306 ms). The author: the gears are 3D printed, so the
  rotation is a bit wobbly; a reduction gear on the motor, three in the splitter and the axles'.

**Changed (decided by the author):** the low pass is replaced by an **average over two turns of the sensor's shaft**, by distance: the speed over the last
`speed.average_distance_m` (3.142 m full-size), or over `speed.average_max_s` (0.5 s, a guess) below about 23 km/h, where that takes longer
(`qnx/safety_core/speed_filter.hpp`). An average over a whole number of turns cancels a ripple that repeats with them, at any speed. On the captured frames
(core self test): +-1.38 km/h becomes +-0.34 at 22 km/h, and +-1.54 becomes +-0.26 at 37 km/h; over one turn it was +-0.51 and +-0.80. It answers a change
of speed about half the window later: 150 ms at 37 km/h, 250 ms at 22 km/h (the low pass: 300 ms). Cruise control and emergency braking use it; the core
publishes it in its region (`speed`, region version 14), the **cluster's speedometer shows it** (the rpm stays the reading), and `state_dump` prints it. The
author checks it on the speedometer: steady means the ripple is gone, a visible lag means too much. Cruise control itself is not changed yet.

## 8. Holding the throttle (2026-12-13)

Decided by the author: on the truck **a throttle keeps a speed**, so cruise control holds the throttle instead of controlling the speed. Only the way it acts
changed; when it engages, the arrows, following, the uphill sag and every reason it ends are as above.

- At the tap it takes the throttle the driver holds then (the remote's demand, at most the core's 80 %), at the speed it engaged at.
- From then on it sends that throttle times the speed aimed at over the speed engaged at: the arrows' new set speed, following and the uphill sag move the aim
  as before (at 2 km/h a second), and the throttle with it. The screens still show speeds.
- The speed loop is gone, and with it `cruise.throttle_per_kmh` (1.54 % per km/h, the inverse of the made-up bench model's 18 m/s at full throttle, about
  twice what the truck needs), `cruise.kp`, `cruise.ki` and `cruise.rise_pct_per_s`.
- A driver holding no throttle at the tap engages it at 0 %: the vehicle coasts, and it ends below 15 km/h or after 8 s under 70 % of the aim.
- Core self test: the throttle at engaging is held after the driver lets go (30 % in the region test, where the old start gave 62 %); 62 % at 40 km/h becomes
  78 % at a set 50 km/h; never more than 80 %.
- On the Pi's card (edc635c) and tried by the author on the truck on 2026-12-13: "Purrrrrfect". Not recorded: the core counted 11 engagements,
  ends or refusals, the last "emergency braking cannot see".
- At higher speed on the stand it was ended by emergency braking (the obstacle 17.3 m ahead: easing from about 47 km/h), as designed; the author:
  "no problem". Closed by the author on 2026-12-13.

