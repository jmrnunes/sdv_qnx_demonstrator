# Custom boards

Status: built and in use on the bench, 2026-11. The LED carrier was powered with the vehicle board and
every light group works as commanded (constant, dim, blink, RGB colour cycle; the owner's report of 2026-11-21, spike S20).
The rest of the vehicle board (sensors, motor driver, servos) is not covered by that test, and the electrical
margins listed under "Not done" below are still open. This folder holds the design files so the boards can be
rebuilt, changed or read without the tools that produced them. It is a proof of concept: a
small hand-assembled board pair for the demonstrator vehicle, not a production design.

| Board | Folder | What it is |
|---|---|---|
| Vehicle board | [vehicle_board/](vehicle_board/) | Carries the ESP32 dev board and one keyed connector per device: I2C modules, ultrasonic sensors, motor driver, Pico, beeper. 140 x 95 mm, 2 layers, through-hole parts. |
| LED carrier | [led_carrier/](led_carrier/) | Plugs onto the 16-channel PCA9685 module (HW-170 type), holds one series resistor per LED and one plug per light group. 62 x 90 mm, 2 layers, with a notch so the servo pins stay free. |

Each folder has the KiCad 7 project (`.kicad_pro`, `.kicad_sch`, `.kicad_pcb`), PDFs of the schematic
and of the front and back of the board, the manufacturing files in `gerbers/` (Gerber layers, drill files and
a zip of them), and a table of the connectors (vehicle board) or resistors
(LED carrier). Pictures go in [renders/](renders/README.md); the scripts that generate both boards are in [tools/](tools/README.md).

## How they fit together

```
5 V step-down -> vehicle board -> ESP32, Pico, ultrasonic sensors, BTS7960 logic, PCA9685 servo rail
vehicle board -(I2C bus 0)-> PCA9685 module <- LED carrier (plugged on) -> light plugs -> LEDs
                                              <- servos plug on the module's group 4 pins (notch)
```

The pin plan behind the vehicle board is [vehicle_pinout.md](../vehicle_pinout.md); that document
and these files must agree, and the pinout is the place for the reasoning.

## Vehicle board: decisions

- The ESP32 is the ESP32-DevKitC V4 dev board (38 pins), in two 19-pin female sockets.
- 5 V is the only supply that enters the board (screw terminal J1, from an external step-down).
  There is no converter, battery input or reverse-polarity protection on the board; a fuse and
  polarity protection belong outside it. A Schottky diode (D1) feeds the ESP32's 5 V pin.
- I2C bus 0 (GPIO 21/22) carries the PCA9685, MPU9250, INA219, the Pico and the OLED (expansion
  port). Bus 1 (GPIO 16/17) carries only the AS5600 speed sensor, so a slow or stuck device on
  bus 0 cannot delay the speed reads. 4.7 kOhm pull-ups to 3.3 V on each bus, once, on the board.
  If a module also carries pull-ups the combined value may be too low; check with the real modules.
- Pull-downs on the traction enable and both PWM lines keep the motor off while the ESP32 resets.
- Ultrasonic echo lines (5 V sensors) go through dividers to the input-only pins.
- Lidar ports are drawn and left unpopulated (stretch goal).
- Both boards carry a credit text on the front silkscreen and the same text etched on the back copper.
  The etched line is 0.15 mm wide: check it against the fabricator's minimum if the boards come back
  with that text missing.

## LED carrier: plugs and channels

One plug per function and area, so each cable runs to one place. Pins are one per LED plus a
common ground. The resistor values are starting values from typical LED voltages at 3.3 V and are
**untested**; the spike sets the real ones (a 0 ohm link fits the same holes).

| Plug | LEDs | PCA9685 channel | Resistor |
|---|---|---|---|
| BLINK FR, BLINK RR (right, front/rear) | 1 amber each | 0 | 330 |
| BLINK FL, BLINK RL (left, front/rear) | 1 amber each | 1 | 330 |
| BRAKE+POS (rear) | 2 red; dim = presence, full = brake | 2 | 330 |
| LOW BEAM (front) | 2 white; dimmed = front presence | 3 | 47 |
| HIGH BEAM (front) | 2 white | 4 | 47 |
| FOG FRONT | 4 white | 5 | 100 |
| FOG REAR | 2 red, on the same channel 5 as the front fog | 5 | 470 |
| REVERSE (rear) | 2 white | 6 | 47 |
| RGB (cabin, common cathode) | red, green, blue | 7, 8, 9 | 330 / 47 / 47 |
| SPARE 1, SPARE 2 | 1 LED each, with a series resistor | 10, 11 | 330 (placeholder) |

Channels 12 to 15 (module group 4) stay free: the servos plug onto them from above, through the
notch in the carrier (steering servos and the Park lock on 13 to 15). The front plugs are on the
left edge of the carrier and the rear plugs on the right edge; which side is the truck's front
depends on how the carrier sits in the vehicle and is not fixed by the design.
Full list: [led_carrier/resistor_table.md](led_carrier/resistor_table.md).

## Pin labels added after the order (2026-11-12)

`vehicle_board/vehicle_board.kicad_pcb` now carries the ESP32 pin names as front silkscreen between the
two socket rows (38 texts, added with `tools/add_esp32_silk.py`), so each terminal can be identified in a
later review of the board. Nothing else in the file changed (same footprints, tracks and nets; the design-rule
check gives the same result). **The gerbers, the PDFs and the renders in this folder were made before this and do not
show the labels**; they are to be regenerated from the `.kicad_pcb`. Until then, the `.kicad_pcb` is the
current design and the gerbers are the files sent to the fabricator. The dev board covers these labels once
it is plugged in.

## Checks done (2026-11-11) and not done

Done, on the files in this folder: the Gerber layers and the hole counts (150 vehicle, 107 LED) match
a fresh export from the committed `.kicad_pcb`; and KiCad's design-rule check shows 0 unconnected pads and no
clearance or edge errors. The only items left are library notes (the footprints are generated
locally) and two silkscreen text-size warnings for the small credit text. The schematic and the board
agree on the nets (compared by script before the copy).

**Done on the bench (2026-11-21, owner's report, spike S20):** the LED carrier on the PCA9685 module, driven by
the vehicle board's ESP32 over I2C: all light groups light and switch as commanded. The first RGB LED had a faulty blue die; a
different RGB LED worked. The four front fog LEDs lit with other lights on and seemed fine by eye.

**Not done:**

- The vehicle board's other functions (sensors, motor driver, servos, ultrasonic ports) were not part of that test.
- No LED current or forward voltage was measured, so the resistor values stay starting values. The six-LED fog channel (channel 5, calculated
  about 17 mA against an output limit thought to be about 10 mA) was not tested with all six LEDs and is an accepted open risk.
- The load on the ESP32 board's 3.3 V regulator with every light on and the radio active was not measured (calculated about 0.5 A worst case).
- The Gerber zips in `gerbers/` are the files sent to the fabricator, as the owner reports; that they
  are the ones the fabricator accepted rests on that report, not on anything I could check.
- The real module's group 4 pin positions, servo plug size and the notch clearance are
  unverified on the physical module.
- The carrier hangs about 85 mm off the module's pins; mechanical support, heights against the
  module's parts and plug-in fit are not checked.
- LED currents are not measured. One PCA9685 output is thought to source only about 10 mA
  (to check in the datasheet); channel 5 feeds six LEDs.
- Servo stall currents and the step-down's rating: the 5 V input terminal rating, trace width and
  bulk capacitor are sized by assumption.
- The ESP32 socket row spacing is assumed to be 25.4 mm (caliper check pending).
