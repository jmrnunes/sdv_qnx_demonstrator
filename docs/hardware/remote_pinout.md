# Remote control pinout

Status: draft, 2026-11-04. It records the pin plan for the remote's ESP32, the same
way as the [vehicle pinout](vehicle_pinout.md). The block drawing of the remote is in
[remote_diagram.md](remote_diagram.md), and the parts are in the
[shopping list](shopping_list.md).

The GPIO numbers are what matters. They do not depend on the board. The drawing in
section 1 assumes the common 38-pin ESP32-DevKitC pin order, with the antenna end at
the top. If the board that is bought differs, redraw it from the table in section 2.

## 1. Drawing

```
                                     ┌─────────────────┐
                                     │  antenna end    │
 3.3 V rail: ADS1115, pots ─ 3V3     ┤                 ├     GND ─ ground
               reset input ─ EN      ┤                 ├      23 ─ spare
                     spare ─ VP / 36 ┤                 ├      22 ─ I2C SCL (ADS1115)
                     spare ─ VN / 39 ┤                 ├ TX0 / 1 ─ console TX
                     spare ─ 34      ┤      ESP32      ├ RX0 / 3 ─ console RX
                     spare ─ 35      ┤     DevKit      ├      21 ─ I2C SDA (ADS1115)
               joystick up ─ 32      ┤                 ├     GND ─ ground
             joystick down ─ 33      ┤                 ├      19 ─ spare
           recentre button ─ 25      ┤                 ├      18 ─ spare
          joystick forward ─ 26      ┤                 ├       5 ─ unused (strapping)
         joystick backward ─ 27      ┤                 ├      17 ─ spare
            joystick press ─ 14      ┤                 ├      16 ─ spare
        unused (strapping) ─ 12      ┤                 ├       4 ─ spare
                    ground ─ GND     ┤                 ├       0 ─ unused (boot button)
                  link LED ─ 13      ┤                 ├       2 ─ unused (strapping)
          flash, never use ─ SD2 / 9 ┤                 ├      15 ─ unused (strapping)
          flash, never use ─ SD3 / 10┤                 ├ SD1 / 8 ─ flash, never use
          flash, never use ─ CMD / 11┤                 ├ SD0 / 7 ─ flash, never use
 5 V in, from the USB port ─ 5V      ┤                 ├ CLK / 6 ─ flash, never use
                                     │    USB end      │
                                     └─────────────────┘
```

Flash pins (6-11) are never used. The strapping pins (0, 2, 5, 12, 15) are left
free, so nothing can disturb the boot. Switch inputs are wired to ground and use the
ESP32's internal pull-ups.

## 2. By ESP32 pin

| GPIO | Function | Device | Note |
|---|---|---|---|
| 1 | Console TX (UART0) | dev board USB port | also the programming port |
| 3 | Console RX (UART0) | dev board USB port | also the programming port |
| 13 | Link indicator | LED with a series resistor | on when the link is up, blinking when lost |
| 14 | Joystick press (horn) | joystick switch | to ground, internal pull-up, active low |
| 21 | I2C SDA | ADS1115 | pull-ups to 3.3 V, on the board or the module |
| 22 | I2C SCL | ADS1115 | pull-ups to 3.3 V, on the board or the module |
| 25 | Recentre button | push button | to ground, internal pull-up, active low |
| 26 | Joystick forward (cruise control) | joystick switch | to ground, internal pull-up, active low |
| 27 | Joystick backward (cruise control) | joystick switch | to ground, internal pull-up, active low |
| 32 | Joystick up (blinkers) | joystick switch | to ground, internal pull-up, active low |
| 33 | Joystick down (blinkers) | joystick switch | to ground, internal pull-up, active low |

All other pins are spare.

## 3. By device

| Device | Interface | ESP32 pins | Other connections |
|---|---|---|---|
| ADS1115 ADC | I2C, address 0x48 (ADDR to ground) | 21 (SDA), 22 (SCL) | VDD 3.3 V. A0 steering potentiometer wiper, A1 throttle/brake wiper, A2 PRND wiper, A3 trim potentiometer wiper |
| Steering potentiometer | analog, to ADS1115 A0 | none | outer legs to 3.3 V and ground |
| Throttle/brake potentiometer | analog, to ADS1115 A1 | none | outer legs to 3.3 V and ground |
| PRND potentiometer | analog, to ADS1115 A2 | none | outer legs to 3.3 V and ground |
| Steering trim potentiometer | analog, to ADS1115 A3 | none | outer legs to 3.3 V and ground; a centre-detent type, so zero can be felt. The safety core limits it to +/-10% of the steering range |
| Joystick, 5 switches | 5 digital inputs | 32 (up), 33 (down), 26 (forward), 27 (backward), 14 (press) | each switch to ground |
| Recentre button | digital input | 25 | to ground |
| Link indicator LED | digital output | 13 | through a series resistor to ground |
| Console | UART0 | 1 (TX), 3 (RX) | the dev board's USB port is the same port |

## 4. Power

- A slim power bank feeds the dev board's USB port. The board's own regulator makes
  the 3.3 V that the ADS1115 and the potentiometers use.
- The battery is not monitored.
- To program the board over its USB port, unplug the power bank first.

## 5. Open points

- The ESP32 board model, which fixes the drawing in section 1.
- Whether the joystick is five plain switches. An analog stick would need different
  wiring.
- The value of the LED resistor, for the LED that is fitted.
