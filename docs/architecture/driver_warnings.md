# Driver warnings

Status: **rules recorded 2026-12-04; no sound is built.** The cluster has telltales and messages for emergency braking and the stability control since
2026-12-03; they do not yet follow the rules below. What has been tried is the mixing of a warning-like sound over the music
([S11](../studies/S11_audio_from_the_linux_guest.md)). Analysis: FM-027 and HE-053, HE-058 in [../safety/](../safety/).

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

## 3. What the project has today, and what is missing

| Needed | Today |
|---|---|
| "About to brake" | the safety core has no such stage |
| Emergency braking acting and unavailable, stability control acting and unavailable | published by the core and shown by the cluster; the stability control's telltale does not flash |
| The driver's override of emergency braking (10 s) | the function is not reported as unavailable during it |
| Safety monitor lost | the shared region carries no state of a monitor |
| Vehicle data lost | the cluster shows NO LINK |
| Start-up check of the telltales | none seen in the cluster's telltale code |
| Sound | none; QNX owns the sound device and already plays the music (S11) |

## 4. Proposed, not decided

- A **small warning program on the QNX host**, below the safety core, that reads the published state as the cluster does and makes the sounds in code, so that no
  warning depends on Linux or on the program that plays the music.
- To lower the music it signals that program; **if no confirmation comes in time it stops it**, so that a hung music player cannot mask a warning.
- "About to brake" at **twice the distance** at which braking starts, to be checked against the 0.8 s of 5.2.1.1.

## 5. Open

- Whether a failure that persists or repeats is **latched**, and whether repeated failures lead to a state that **switches emergency braking off** and asks for
  a workshop visit. This goes beyond a warning: it changes how the vehicle brakes.
- How the 10 s override is told to the driver.
- How the safety monitor's loss is detected.
