# Vehicle board pinout

Status: draft, 2026-11-04. It records the pin plan for the vehicle ESP32, so the
wiring can be done by hand or drawn into a custom board without redoing the
reasoning. It follows the decisions in section 6 and the decision log of the
[README](../../README.md) and the parts in the [shopping list](shopping_list.md).

The GPIO numbers are what matters. They do not depend on the board. The drawing in
section 1 assumes the common 38-pin ESP32-DevKitC pin order, with the antenna end at
the top. If the board that is bought differs, redraw the drawing from the table in
section 2.

## 1. Drawing

```
                                     ┌─────────────────┐
                                     │  antenna end    │
   3.3 V rail: logic parts ─ 3V3     ┤                 ├     GND ─ ground
               reset input ─ EN      ┤                 ├      23 ─ trigger RR
                   echo RL ─ VP / 36 ┤                 ├      22 ─ I2C bus 0 SCL
                   echo RR ─ VN / 39 ┤                 ├ TX0 / 1 ─ console TX
                   echo FR ─ 34      ┤      ESP32      ├ RX0 / 3 ─ console RX
                   echo FL ─ 35      ┤     DevKit      ├      21 ─ I2C bus 0 SDA
          UART TX (header) ─ 32      ┤                 ├     GND ─ ground
          UART RX (header) ─ 33      ┤                 ├      19 ─ trigger FL
                trigger RL ─ 25      ┤                 ├      18 ─ trigger FR
         BTS7960 R_EN+L_EN ─ 26      ┤                 ├       5 ─ unused (strapping)
              BTS7960 LPWM ─ 27      ┤                 ├      17 ─ I2C bus 1 SCL (speed)
              BTS7960 RPWM ─ 14      ┤                 ├      16 ─ I2C bus 1 SDA (speed)
        unused (strapping) ─ 12      ┤                 ├       4 ─ Pico RUN (reset)
                    ground ─ GND     ┤                 ├       0 ─ unused (boot button)
             beeper driver ─ 13      ┤                 ├       2 ─ unused (strapping)
          flash, never use ─ SD2 / 9 ┤                 ├      15 ─ unused (strapping)
          flash, never use ─ SD3 / 10┤                 ├ SD1 / 8 ─ flash, never use
          flash, never use ─ CMD / 11┤                 ├ SD0 / 7 ─ flash, never use
5 V in, from the step-down ─ 5V      ┤                 ├ CLK / 6 ─ flash, never use
                                     │    USB end      │
                                     └─────────────────┘
```

Flash pins (6-11) are never used. The strapping pins (0, 2, 5, 12, 15) are left
free, so nothing can disturb the boot. Pins 34, 35, 36 and 39 are input-only, which
suits the four echo lines.

## 2. By ESP32 pin

| GPIO | Function | Device | Note |
|---|---|---|---|
| 1 | Console TX (UART0) | debug header / USB | also the programming port |
| 3 | Console RX (UART0) | debug header / USB | also the programming port |
| 4 | Pico reset | Pico RUN pin | driven low to reset the Pico; otherwise an input |
| 13 | Beeper (horn) | buzzer, through a transistor | output |
| 14 | Traction PWM, forward | BTS7960 RPWM | pull-down on the board; motor off at reset |
| 16 | I2C bus 1 SDA | AS5600 (speed) | own bus; sampled fast |
| 17 | I2C bus 1 SCL | AS5600 (speed) | own bus |
| 18 | Ultrasonic trigger, front right | ultrasonic FR | output |
| 19 | Ultrasonic trigger, front left | ultrasonic FL | output |
| 21 | I2C bus 0 SDA | PCA9685, MPU9250, INA219, Pico | pull-ups to 3.3 V, once, on the board |
| 22 | I2C bus 0 SCL | PCA9685, MPU9250, INA219, Pico | pull-ups to 3.3 V, once, on the board |
| 23 | Ultrasonic trigger, rear right | ultrasonic RR | output |
| 25 | Ultrasonic trigger, rear left | ultrasonic RL | output |
| 26 | Traction enable | BTS7960 R_EN + L_EN (joined) | pull-down on the board; low = motor off |
| 27 | Traction PWM, reverse | BTS7960 LPWM | pull-down on the board |
| 32 | Reserved UART TX | header only | spare; kept for a possible computer link |
| 33 | Reserved UART RX | header only | spare; kept for a possible computer link |
| 34 | Ultrasonic echo, front right | ultrasonic FR | input only; 5 V echo needs a divider |
| 35 | Ultrasonic echo, front left | ultrasonic FL | input only; divider |
| 36 | Ultrasonic echo, rear left | ultrasonic RL | input only; divider |
| 39 | Ultrasonic echo, rear right | ultrasonic RR | input only; divider |

All 4 input-only pins and 13 of the 15 safe output pins are used. Pins 32 and 33 are
spare and are broken out to a header. If more outputs are needed, sharing the
ultrasonic trigger line between diagonal sensors (front left with rear right, front
right with rear left) frees two more.

## 3. By device

| Device | Interface | ESP32 pins | Other connections |
|---|---|---|---|
| PCA9685 PWM driver | I2C bus 0, address 0x40 | 21 (SDA), 22 (SCL) | VCC 3.3 V; V+ from the servo rail (5-6 V, per the servos); no output-enable pin used; channels in section 4 |
| MPU9250 IMU | I2C bus 0, address 0x68 (magnetometer 0x0C behind it) | 21, 22 | 3.3 V; interrupt output unused; fixed flat to the chassis |
| INA219 battery monitor | I2C bus 0, address set with its pads (for example 0x41) | 21, 22 | Measures battery voltage only. No motor current through its shunt |
| Pico (lidar reader) | I2C bus 0 slave, address to choose | 21, 22; reset on 4 | 5 V supply; its own bus to the lidar sensors; motor PWM from the Pico |
| AS5600, speed | I2C bus 1, address 0x36 | 16 (SDA), 17 (SCL) | 3.3 V; magnet on the gearbox shaft |
| BTS7960 traction driver | PWM and enable | 14 (RPWM), 27 (LPWM), 26 (R_EN and L_EN) | VCC 5 V logic; motor supply straight from the battery, not through the PCB; current-sense outputs unused |
| Ultrasonic, front right | trigger and echo | 18 (trigger), 34 (echo) | 5 V; divider on the echo line |
| Ultrasonic, front left | trigger and echo | 19 (trigger), 35 (echo) | 5 V; divider on the echo line |
| Ultrasonic, rear right | trigger and echo | 23 (trigger), 39 (echo) | 5 V; divider on the echo line |
| Ultrasonic, rear left | trigger and echo | 25 (trigger), 36 (echo) | 5 V; divider on the echo line |
| Beeper | digital output | 13 | through a transistor, supply per the buzzer |
| Console | UART0 | 1 (TX), 3 (RX) | debug header; the USB port of the dev board is the same port |
| Reserved header | UART | 32 (TX), 33 (RX) | spare, not used by the four functions |
| Servos (front steering, rear steering, Park lock) | PWM, 50 Hz | none, through the PCA9685 | servo rail; channels in section 4 |
| Lights | PCA9685 channels | none, through the PCA9685 | one logic-level MOSFET per channel on the board |

The lidar unit (two VL53L0X, a magnetic angle sensor and a motor) belongs to the
Pico, so its pins are on the Pico and are assigned with the Pico firmware.

## 4. PCA9685 channels

| Channel | Use |
|---|---|
| 0 | right blinker, front and rear in series |
| 1 | left blinker, front and rear in series |
| 2 | brake |
| 3 | rear presence |
| 4 | front presence |
| 5 | spread / fog (the four upper front lights) |
| 6 | high beam |
| 7 | reverse (dimmed) |
| 8 | low beam |
| 9 | rear fog, optional |
| 10-12 | spare |
| 13 | rear steering servo |
| 14 | Park lock servo |
| 15 | front steering servo |

The channel numbers are labels. Any channel behaves the same, so they can change
as long as the board connectors and the firmware agree.

## 5. Power and behaviour at reset

| Rail | Source | Feeds |
|---|---|---|
| Battery (2-cell LiPo, 6.6-8.4 V) | pack, through the fuse, switch and emergency stop | the BTS7960 motor supply, the INA219 voltage input, LED strings if they run from battery |
| 5 V | the step-down | the ESP32 board (5V pin), the Pico, the PCA9685 servo supply, the BTS7960 logic, the ultrasonic sensors, the buzzer |
| 3.3 V | the ESP32 board's regulator | the PCA9685 logic, MPU9250, the speed AS5600, INA219 |

- The traction enable and both PWM lines have pull-downs, so the motor is off while
  the ESP32 resets.
- The PCA9685 has no output-enable pin in this plan, so lights and servos keep their
  last state until the ESP32 restarts and clears them.
- A task watchdog in the firmware cuts the motor with a plain GPIO write, so the cut
  does not depend on I2C.

## 6. Open points

- The ESP32 board model, which fixes the drawing in section 1.
- The Pico's I2C address, and the INA219's.
- The ultrasonic supply voltage (5 V with dividers is the plan).
- Whether the PCA9685 channels 10-12 stay spare.
