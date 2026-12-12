# Driver warnings

Status: **first version built 2026-12-04, on injected data only** (section 3); the safety monitor's loss and the driver's override are not told yet. Code:
`qnx/hypervisor/host/driver_warnings.*` (the rules), `warning_sounds.*`, `warning_player.cpp`, `duck_channel.hpp`; the "about to brake" stage in
`qnx/safety_core/emergency_brake.*`. Analysis: FM-027 and HE-053, HE-058 in [../safety/](../safety/); the ratings there are not revised yet.

## 1. The rules (decided with the author)

| Situation | Sound | Telltale |
|---|---|---|
| About to brake | double beep, 880 Hz, two 120 ms pulses, every 2 s | emergency braking icon blinks, 0.5 s lit and 0.5 s dark |
| Emergency braking | the same double beep every 1 s | blinks, 0.25 s lit and 0.25 s dark |
| Emergency braking failing | **one** falling two-note tone (330 Hz, then 220 Hz) when it begins, then silence | steady yellow; it wins over blinking |
| Stability control acting | none | flashes |
| Stability control unavailable | the same falling tone, once | steady |
| The failure is gone | a rising two-note tone (220 Hz, then 330 Hz) | off |
| Safety monitor lost | the falling tone, once | steady "check system" icon |
| Vehicle data lost | a two-note ping every 3 s while it lasts; it takes priority over the beeps | warning banner |
| The vehicle's pack is low | the falling tone, once | red battery icon; from 10 % the message "POWER LIMITED", at 0 % "BATTERY EMPTY" ([battery](#4-the-vehicles-low-battery-since-2026-12-05)) |
| At start-up | none | the emergency braking and stability control telltales light as a check |

Why:

- **A falling tone** says that something serious happened, **a rising one** that it is gone, and **silence** that nothing changed.
- A failure is told **once**: a continuous alarm distracts more than it informs. Its icon stays lit.
- A failing function's icon is **steady** even while the beeps sound, because a blinking icon would look like emergency braking working normally.
- While a warning sounds the **music is lowered**, not stopped.

## 2. What the regulations require

Read online on 2026-12-04. Only the official UN texts have legal effect, and a later supplement may exist.

**Emergency braking:** [UN R152](https://eur-lex.europa.eu/eli/reg/2024/2497/oj/eng), text up to Supplement 3 to the 02 series; the annexes were not read.

| Paragraph | Requires |
|---|---|
| 5.5.1 | the collision warning in at least two of: acoustic, haptic, optical |
| 5.2.1.1 | the collision warning at the latest 0.8 s before emergency braking (where it can be anticipated) |
| 5.1.4.1, 5.5.4 | a constant yellow optical warning for a failure |
| 5.4.3 | a constant optical warning while emergency braking is deactivated |
| 5.5.3 | the optical collision warning may be the flashing of the failure signal |
| 5.5.5 | the optical warnings are lit at ignition on, as a check |
| 5.3 | the driver can interrupt the collision warning and the emergency braking |

In what was read, R152 gives **no frequency, rhythm or loudness** for a sound. The sounds of section 1 are design choices.

**Stability control:** [UN R140](https://eur-lex.europa.eu/eli/reg/2018/1592/oj/eng) (text up to Supplement 2) and
[FMVSS 126](https://www.law.cornell.edu/cfr/text/49/571.126) (49 CFR 571.126). Both ask for a malfunction telltale that stays on while a fault exists, and allow
(not require) its flashing while the control intervenes. **No audible warning was found.** FMVSS 126 was read in full (not the symbol tables it refers to). Of
R140 the telltale paragraphs (7.2 to 7.6) were seen only as a summary and the annexes were not read, so for R140 this is not confirmed word for word. The tones
for the stability control are therefore the project's own choice, for consistency with emergency braking.

## 3. How it is built (first version, 2026-12-04)

- **The core says when it is about to brake:** the obstacle is within twice the distance at which its first action starts (since 2026-12-12 the gap's edge,
  at the closing speed: [emergency_braking.md](emergency_braking.md)), or less than 1 s ahead of it at the present
  speed, whichever is farther (`aeb.warn_distance_factor`, `aeb.warn_lead_s`, both guesses). Twice the distance alone gave about 0.6 s at some speeds with the
  present values, less than the 0.8 s of R152 5.2.1.1; the core's self test now holds 0.8 s from 1 to 60 m/s towards a standing obstacle. The driver's
  override silences the warning too (5.3). The warning is in the core's report to the host (shared region version 10), not in the command to the vehicle.
- **One set of rules** (`driver_warnings.*`) for the cluster's telltales and the sounds; blink and beep fall together because both are timed from the host's
  monotonic clock.
- **A warning program of its own on the QNX host** (`warning_player`, priority 20, above the music's program and below the cluster) reads the core's region,
  read-only, makes the sounds in code and plays them through a second player on `io-snd`'s mixer. No warning depends on Linux or on the program that plays
  the music.
- **Lowering the music:** the warning program asks through a small shared object of the host; the music's program (`audio_sink`) plays at 20 % of the
  amplitude and confirms. If it says it is playing and neither confirms within 0.2 s nor shows that it is alive for 0.5 s, the warning program ends it, and the
  boot script starts it again. The music stays low between repeated beeps. The music's program writes at most 0.25 s ahead of the card (it had reached 0.6 s,
  so that the lowering could be heard after the warning had begun), and the music is asked down 0.4 s before a warning that was not expected.
- **Details chosen while building:** the braking warnings stop when the vehicle has stood for more than 2 s; a function must be unable to act for 1 s before
  the tone (its telltale lights at once) and able for 1 s before it counts as gone; lost vehicle data are told only once there were data; the telltales are
  amber, and lit for 3 s after the cluster starts as a check.

| Situation of section 1 | Built |
|---|---|
| About to brake, emergency braking, failing, gone; stability control acting and unavailable; vehicle data lost; start-up check | yes |
| Safety monitor lost | no: the shared region carries no state of a monitor |
| The driver's override of emergency braking (10 s) | not told: the function is not reported as unavailable during it |

Checked on the laptop: `qnx/safety_core/build_selftest.sh` and `qnx/hypervisor/host/build_live_selftest.sh` (`warning_selftest`: rules, times of the sounds,
the sounds' samples, the rule for ending the music's program).

Tried on the Pi from memory, on the injector board's simulated vehicle (2026-12-04):

- All 63 fault injection tests pass ([results](fault_injection.md)); none of them judges a warning.
- The author heard the warnings and saw the telltale blink: "sound is perfect", "blinking perfectly" (before the music's queue was capped).
- With the music playing and warnings over it, after the cap: 10 s of audio delivered in every 10 s, no gaps, at most 250 ms queued.
- The music's program was frozen on purpose: at the next beep the warning program ended it, within a second; the boot script started it again and the music
  went on without being touched.
- After the cap the author listened to the lowered music: "music was ok".
- From the card, after a restart of the Pi: all 63 fault injection tests pass; the start-up check was captured from the cluster panel (both telltales lit, then
  dark).
- Not tried: the music at full level, a warning while the guest is hung, a boot without the sound dongle, the cluster's frame rate compared under control.

## 4. The vehicle's low battery (since 2026-12-05)

The gauge shows the **power that may be used**: 0 % is the voltage at which the motor is no longer driven (6.8 V, 3.4 V a cell), 100 % is 8.4 V.

| Gauge | Vehicle | Driver |
|---|---|---|
| at or below 20 % | drives as before | red battery icon, one falling tone |
| at or below 10 % | throttle capped at 40 % | "POWER LIMITED" |
| 0 % | no motor drive; steering, brakes and lights go on | "BATTERY EMPTY" |

- The vehicle board decides (`esp32/vehicle/src/battery_gauge.*`), so the pack is protected without the link, and says so in its warnings byte
  ([link frame](link_frame.md)). The safety core only passes it on.
- The voltage is averaged (time constant 20 s) and the gauge moves only for changes above 1 %, so a short dip under load does not move it; a stage is entered or
  left after 5 s, and left only 3 % above where it is entered.
- **Empty is kept**, over a restart too, until the board is restarted with a pack of 7.2 V or more: a pack's voltage rises again once the load is gone.
- On other messages: braking, emergency braking, an obstacle and the stability control acting are shown first.
- **All numbers are chosen, not derived**, and not checked against a discharge of the pack; a LiPo's discharge is not a straight line. The ESC's own low-voltage
  cut-off, if it has one, has not been looked at. No regulation was read for this warning. Using the falling tone for it was chosen while building.

Checked: `esp32/vehicle/build_selftest.sh` and `qnx/hypervisor/host/build_live_selftest.sh` on the laptop. On the table on 2026-12-05, with the voltage typed on
the vehicle's console (`battery <volts>`), driven from the remote's console: 51.8 km/h at full throttle, 25.9 km/h when limited, standing when empty (the speed
is the model's; the traction motor is held off, so no real motor was cut). The cluster showed the icon and both messages, the warning program logged one falling
tone each time the pack became low, and a restart with the real pack (7.90 V) ended the empty state. The sound was not listened to.

## 5. Open

- Whether a failure that persists or repeats is **latched**, and whether repeated failures lead to a state that **switches emergency braking off** and asks for
  a workshop visit. This goes beyond a warning: it changes how the vehicle brakes.
- How the 10 s override is told to the driver.
- How the safety monitor's loss is detected.
- Nothing checks that a warning was heard or a telltale seen, and nothing starts the warning program again if it hangs without ending.
