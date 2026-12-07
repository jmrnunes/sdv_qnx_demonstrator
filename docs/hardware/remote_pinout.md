# Remote control pinout

Status: draft, 2026-11-04; joystick and RGB LED updated 2026-12-02; the I2C pins swapped and the potentiometers read 2026-12-06. It records the pin plan for the remote's ESP32, the same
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
               reset input ─ EN      ┤                 ├      23 ─ network LED blue
                     spare ─ VP / 36 ┤                 ├      22 ─ I2C SDA (ADS1115)
                     spare ─ VN / 39 ┤                 ├ TX0 / 1 ─ console TX
                     spare ─ 34      ┤      ESP32      ├ RX0 / 3 ─ console RX
                     spare ─ 35      ┤     DevKit      ├      21 ─ I2C SCL (ADS1115)
            joystick axis X ─ 32      ┤                 ├     GND ─ ground
            joystick axis Y ─ 33      ┤                 ├      19 ─ network LED red
                     spare ─ 25      ┤                 ├      18 ─ network LED green
                     spare ─ 26      ┤                 ├       5 ─ unused (strapping)
                     spare ─ 27      ┤                 ├      17 ─ spare
            joystick press ─ 14      ┤                 ├      16 ─ spare
        unused (strapping) ─ 12      ┤                 ├       4 ─ spare
                    ground ─ GND     ┤                 ├       0 ─ unused (boot button)
                     spare ─ 13      ┤                 ├       2 ─ on indicator (onboard LED)
          flash, never use ─ SD2 / 9 ┤                 ├      15 ─ unused (strapping)
          flash, never use ─ SD3 / 10┤                 ├ SD1 / 8 ─ flash, never use
          flash, never use ─ CMD / 11┤                 ├ SD0 / 7 ─ flash, never use
 5 V in, from the USB port ─ 5V      ┤                 ├ CLK / 6 ─ flash, never use
                                     │    USB end      │
                                     └─────────────────┘
```

Flash pins (6-11) are never used. The strapping pins (0, 5, 12, 15) are left
free, so nothing can disturb the boot. Pin 2 is also a strapping pin; it only drives the
board's own LED, with nothing external attached. Switch inputs (the joystick press) is wired to ground and use the
ESP32's internal pull-ups. The joystick axes are on ADC1 pins, because ADC2 cannot be read while the radio is in use.

## 2. By ESP32 pin

| GPIO | Function | Device | Note |
|---|---|---|---|
| 1 | Console TX (UART0) | dev board USB port | also the programming port |
| 2 | On indicator | the dev board's own LED | on while the remote is powered and running; GPIO2 on this board type, to be confirmed on the board |
| 3 | Console RX (UART0) | dev board USB port | also the programming port |
| 14 | Joystick press (horn) | joystick SW | to ground, internal pull-up, active low |
| 18 | Network status, green | RGB LED, green leg, through a series resistor | green alone: the vehicle and the safety core are both heard. With red: yellow, only the vehicle is heard (directly connected) |
| 19 | Network status, red | RGB LED, red leg, through a series resistor | red alone: the vehicle is not heard. With green: yellow |
| 21 | I2C SCL | ADS1115 | pull-ups to 3.3 V, on the board or the module |
| 22 | I2C SDA | ADS1115 | pull-ups to 3.3 V, on the board or the module |
| 23 | Network status, blue | RGB LED, blue leg, through a series resistor | not used |
| 25 | Spare | none | the recentre button is not built (2026-12-07) |
| 32 | Joystick axis X | joystick VRx | analog input (ADC1), read as two switches by thresholds |
| 33 | Joystick axis Y | joystick VRy | analog input (ADC1), read as two switches by thresholds |

All other pins are spare.

## 3. By device

| Device | Interface | ESP32 pins | Other connections |
|---|---|---|---|
| ADS1115 ADC | I2C, address 0x48 (ADDR to ground) | 22 (SDA), 21 (SCL) | VDD 3.3 V. A0 steering potentiometer wiper, A1 throttle/brake wiper, A2 PRND wiper, A3 trim potentiometer wiper |
| Steering potentiometer | analog, to ADS1115 A0 | none | outer legs to 3.3 V and ground |
| Throttle/brake potentiometer | analog, to ADS1115 A1 | none | outer legs to 3.3 V and ground |
| PRND potentiometer | analog, to ADS1115 A2 | none | outer legs to 3.3 V and ground |
| Steering trim potentiometer | analog, to ADS1115 A3 | none | outer legs to 3.3 V and ground; a centre-detent type, so zero can be felt. The safety core limits it to +/-10% of the steering range |
| Analog joystick (two potentiometers and a switch), used as a digital one | 2 analog inputs, 1 digital input | 32 (VRx), 33 (VRy), 14 (SW) | supply pin to 3.3 V, never 5 V (the axes would exceed what the pins stand), and ground. Up/down: blinkers; forward/backward: cruise control; press: horn |
| On indicator | digital output | 2 | the dev board's own LED; nothing external |
| Network status LED | three digital outputs | 19 (red), 18 (green), 23 (blue) | an RGB LED like the cabin one on the vehicle: common cathode to ground, red through 330 ohm, green and blue through 47 ohm each (the vehicle board's values, not yet tried on these pins); blue is not used. Green: everything ok. Yellow (red and green together): danger, directly connected to the vehicle. Red: no connection found |
| Console | UART0 | 1 (TX), 3 (RX) | the dev board's USB port is the same port |

## 4. Power

- A slim power bank feeds the dev board's USB port. The board's own regulator makes
  the 3.3 V that the ADS1115 and the potentiometers use.
- The battery is not monitored.
- To program the board over its USB port, unplug the power bank first.

## 5. Open points

- The ESP32 board model, which fixes the drawing in section 1.
- The joystick's rest values, the thresholds, and which axis and direction is up and which is forward (depends on how it is mounted).
- How the yellow looks with red and green together (green is driven at half of red's duty, because its resistor is smaller). Blue is not used.
- The LED shows what the remote hears, not what obeys it: a broadcast has no acknowledgement (`esp32/remote/src/link_watch.hpp`, 500 ms). Seen on 2026-12-07, on the LED and on the console: red with the vehicle off (the safety core heard through the gateway), green with the vehicle on, yellow with the gateway unplugged from the Pi, green again when it was plugged back.
- Which GPIO the dev board's own LED is on. GPIO2 is expected for this board type and is to be confirmed on the board.
