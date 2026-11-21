# LED carrier: resistor list (starting values, NOT tested)

Values are placeholders from typical LED voltages at 3.3 V; the spike sets the real values. A 0 ohm link fits the same holes. The first design used 270 ohm in nine places (R1 to R6, R19 to R21); 330 ohm is used since 2026-11-21, a more common value that also keeps the two-LED BRAKE+POS channel under the output's about 10 mA (about 3.9 mA per LED at a forward voltage of 2.0 V, untested).

| Ref (KiCad) | LED | Plug | PCA9685 channel | Use | Ohms |
|---|---|---|---|---|---|
| R1 | BLINK_R_F_1 | BLINK FR | 0 | right blinker | 330 |
| R2 | BLINK_R_R_1 | BLINK RR | 0 | right blinker | 330 |
| R3 | BLINK_L_F_1 | BLINK FL | 1 | left blinker | 330 |
| R4 | BLINK_L_R_1 | BLINK RL | 1 | left blinker | 330 |
| R5 | BRAKE_1 | BRAKE+POS | 2 | brake / rear presence | 330 |
| R6 | BRAKE_2 | BRAKE+POS | 2 | brake / rear presence | 330 |
| R7 | LOW_1 | LOW BEAM | 3 | low beam (+ front presence, dimmed) | 47 |
| R8 | LOW_2 | LOW BEAM | 3 | low beam (+ front presence, dimmed) | 47 |
| R9 | HIGH_1 | HIGH BEAM | 4 | high beam | 47 |
| R10 | HIGH_2 | HIGH BEAM | 4 | high beam | 47 |
| R11 | FOG_1 | FOG FRONT | 5 | fog (front white x4 + rear red x2) | 100 |
| R12 | FOG_2 | FOG FRONT | 5 | fog (front white x4 + rear red x2) | 100 |
| R13 | FOG_3 | FOG FRONT | 5 | fog (front white x4 + rear red x2) | 100 |
| R14 | FOG_4 | FOG FRONT | 5 | fog (front white x4 + rear red x2) | 100 |
| R15 | REV_1 | REVERSE | 6 | reverse | 47 |
| R16 | REV_2 | REVERSE | 6 | reverse | 47 |
| R17 | FOG_REAR_1 | FOG REAR | 5 | fog (front white x4 + rear red x2) | 470 |
| R18 | FOG_REAR_2 | FOG REAR | 5 | fog (front white x4 + rear red x2) | 470 |
| R19 | SPARE1_1 | SPARE 1 | 10 | spare plug 1 | 330 |
| R20 | SPARE2_1 | SPARE 2 | 11 | spare plug 2 | 330 |
| R21 | RGB_R | RGB | 7 | RGB red | 330 |
| R22 | RGB_G | RGB | 8 | RGB green | 47 |
| R23 | RGB_B | RGB | 9 | RGB blue | 47 |
