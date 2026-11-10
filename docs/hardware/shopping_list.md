# Hardware shopping list

Status: draft, started 2026-11-04. It follows the decisions in section 6 and the
decision log (section 9) of the [README](../../README.md), and it changes as the
hardware is settled. No prices are listed because none were checked. The "Have"
column records what is already in hand. Quantities include one spare where a part is
cheap and a missing one would stop the work.

## Purchase decisions still open

1. **Ultrasonic modules.** A 3.3 V-capable type (3-5.5 V supply, 3.3 V echo), or a
   5 V type, which needs a divider or level shifter on each echo line.
2. **Lights.** Bare LEDs (resistors on the board) or pre-wired modules. A module's rated
   voltage has to match: a 2-cell LiPo is 6.6-8.4 V, so a 5 V module needs its own
   regulator.
3. **ESP32 development board.** The model sets the pin names and the socket width.
4. **PWM driver.** One PCA9685 for lights and servos (lights on or off, a few dimmed
   at 50 Hz; the flicker is to be tested on camera early). A second chip is only
   needed to dim lights without flicker. The list assumes one, plus a spare.
5. **Remote.** A custom board, or a perfboard with modules.

## Vehicle: compute and radio

| Item | Qty | Notes | Have |
|---|---|---|---|
| ESP32 development board (WROOM-32U type, no PSRAM) | 2 | 1 + spare. The -32U has an external antenna connector, so check that the antenna is included | |
| Raspberry Pi Pico H (headers pre-soldered) | 2 | 1 + spare. Lidar reader, I2C slave to the ESP32 | |
| Female headers, 2.54 mm, for the ESP32 and Pico sockets | per PCB | sized when the PCB is drawn | |

## Vehicle: sensors

| Item | Qty | Notes | Have |
|---|---|---|---|
| Ultrasonic modules | 5 | 4 corners + 1 spare; type per decision 1 | |
| AS5600 breakout | 3 | speed, lidar angle, + spare | |
| Diametric magnets for the AS5600 (6x2.5 mm typical) | 3 | check the size the breakout asks for | |
| MPU9250 breakout (GY-9250) | 1 | **to buy.** Check availability: the part may be discontinued | no |
| VL53L0X breakout | 3 | 2 for the lidar + spare | |
| INA219 module | 1 | battery voltage only. Its default I2C address 0x40 clashes with a PCA9685, so set another address with the module's pads. No motor current through its shunt | |

## Vehicle: drivers and actuators

| Item | Qty | Notes | Have |
|---|---|---|---|
| BTS7960 module | 2 | traction driver + spare | |
| PCA9685 16-channel PWM module | 2 | 1 + spare. Servos and lights share one chip at 50 Hz. The lidar motor PWM comes from the Pico | |
| Servo, front steering | 1 | reuse an existing one if it fits | |
| Servo, rear steering | 1 | torque and size to be defined | |
| Servo, Park lock | 1 | torque to be defined, with the linkage into the transmission | |
| Small DC motor for the lidar | 1 | speed is set once. PWM from the Pico through a MOSFET with a flyback diode on the board | |
| Slip ring, 6 wire (2 power + 4 signal) | 2 | 1 + spare. Check the current rating per circuit | |
| Passive piezo buzzer (horn) | 2 | 1 + spare. Driven directly from GPIO 13 with a tone from the firmware: no transistor. Check its current against the pin's limit | |

## Vehicle: lights

| Item | Qty | Notes | Have |
|---|---|---|---|
| Spread / fog LEDs, in the four upper front holes | 4 | series strings, hidden next to the sensors | |
| Low-beam LEDs | 2 | | |
| High-beam LEDs | 2 | separate from the low beam, aimed differently | |
| Front blinkers (amber) | 2 | | |
| Rear blinkers (amber) | 2 | | |
| Brake / presence LEDs (red) | 2 | | |
| Reverse LEDs (white) | 2 | | |
| Rear fog (red), optional | 1 | | |

## Vehicle: PCB and board parts

The board is to be ordered assembled where the maker offers it, so the SMD parts are
not hand-soldered. Cost and lead time have not been checked.

| Item | Qty | Notes | Have |
|---|---|---|---|
| Custom PCB | 1 (+1 spare) | assembled | |
| Logic-level N-MOSFETs (lidar motor only; the beeper needs none) | 2 | 1 + 1 spare; gate resistor and pull-down on each. The lights need none: the LEDs are driven from the PCA9685 module's outputs | |
| Resistors: LED limiting, echo dividers if needed, pull-ups and pull-downs | per design | | |
| Schottky flyback diode and a small capacitor for the lidar motor | 1 | | |
| Bulk capacitors for the servo rail and the BTS7960 supply | 2-3 | | |
| JST-XH connectors (2.5 mm, keyed) for the I2C devices, the ultrasonic sensors, the Pico, the motor driver control and the beeper | per design | a crimp tool for them is needed. All wires colour-coded. Servos and lights do not use the board's ports (they connect to the PCA9685 module) | |
| Screw terminal block, 5 mm, 2-pole, for the 5 V input | 1 (+1 spare) | the only screw terminal on the board. The 5 V comes from the external step-down. Check its current rating against the 5 V current (servos and logic) | |
| Fuse holder and fuse; main switch; emergency stop | 1 each | handled separately | |
| Step-down converter | | handled separately | |
| 2-cell LiPo, 5 Ah, with connectors | 1 | | yes |

## Remote

| Item | Qty | Notes | Have |
|---|---|---|---|
| ESP32 development board | 2 | 1 + spare | |
| ADS1115 module | 1 | steering, throttle/brake, PRND and the steering trim, on its four channels | |
| Potentiometers (steering, throttle/brake, PRND) | 3 | reuse existing ones if good | |
| Steering trim potentiometer | 1 | centre-detent type, so zero can be felt | |
| Joystick with push button (5 digital inputs) | 1 | pull-ups on the board | |
| Recentre push button | 1 | | |
| Slim power bank with a USB port | 1 (+1 spare) | powers the remote through the dev board's USB port. Needs an always-on or low-current mode, or must stay on at about 100-150 mA: test it | have |
| Short USB cable | 1 | power bank to the dev board | |

## Gateway and fault injector

| Item | Qty | Notes | Have |
|---|---|---|---|
| ESP32 development board with USB-UART (CP2102 type) | 1 | gateway, connected to the Pi by USB | |
| ESP32 development board | 1 | fault injector. Standalone: it talks to the gateway board over ESP-NOW and is not plugged into the Pi | |

## Raspberry Pi side

| Item | Qty | Notes | Have |
|---|---|---|---|
| Raspberry Pi 4, 2 GB now and 8 GB later | 1 + 1 | | |
| Official 5 V 3 A power supply | 1 | | |
| Case with heatsink or fan | 1 | | |
| microSD card, quality brand | 2 | one for QNX, one spare | |
| USB-UART debug probe or adapter (3.3 V) | 1 | | yes |
| USB audio dongle | 1 | drives the speakers directly | yes |
| Passive speakers, 5 cm | 2 | wired to the dongle's output | |
| Ultrawide touchscreen with touch over USB | 1 | not chosen. Check the touch controller and the HDMI mode first | |
| Micro-HDMI to HDMI cable | 1 | | |
| Ethernet cable or small switch | 1 | | |

## Later (autonomy, stretch)

| Item | Notes |
|---|---|
| Raspberry Pi 5, Hailo accelerator, camera | on the car, UART to the vehicle ESP32 |

## Tools worth having

| Item | Notes |
|---|---|
| USB logic analyser, 8 channels | for I2C and UART faults on the bench |
| Spare USB cables, jumper wires | |
