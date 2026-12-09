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
| Ends | the driver's brake; another gear; emergency braking or its warning; the stability control acting; vehicle or remote data lost; emergency braking unable to see; speed under 15 km/h, or under 70 % of the aim for 8 s; "off" |
| Throttle | holds the speed aimed at; the driver's larger demand goes before it; never more than the core's 80 % |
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

- On the truck it needs the real speed sensor; the controller's gains suit only the made-up model.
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

