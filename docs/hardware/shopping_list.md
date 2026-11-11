# Hardware bought

Status: rewritten 2026-11-11. This file lists only what has been **ordered or is in hand**. Ideas that
were not bought are not listed here: the decisions are in the [README](../../README.md) and
the tests and assessments behind them in [docs/studies/](../studies/README.md). The pin plan is in
[vehicle_pinout.md](vehicle_pinout.md) and the custom boards in [pcb/](pcb/README.md).
No prices are recorded. Models are described by type, not by maker or seller.

## Ordered (order list of 2026-11-11, plus the earlier orders named below)

| Item | Qty | Use |
|---|---|---|
| Custom boards: vehicle board and LED carrier | 1 set (see the pcb notes for the count) | files accepted by the fabricator; delivery expected about a week later |
| JST-XH connector kit, 2.5 mm, 2 to 6 poles, housings and contacts | 1 kit (460 pieces) | the board's keyed ports and the LED plugs |
| Crimp tool kit, 21 styles, 0.03 to 0.5 mm2 (AWG 32 to 20) | 1 | crimping the plugs |
| Flat ribbon cable, 22 AWG, 6 colours, 6 conductors, about 12 m (39.4 ft), braided tinned copper | 1 reel | harnesses; ordered 2026-11-11 |
| Rainbow flat ribbon cable, 40 conductors, 1.27 mm pitch, 5 m | 1 | harnesses; ordered 2026-11-11 |
| PCB screw terminal blocks, 5 mm, 2 to 4 poles | 100 | the 5 V input terminal J1 |
| Carbon film resistor assortment, 1/4 W, 25 values | 1 kit (1000 pieces) | the LED carrier resistors, dividers, pull-ups and pull-downs |
| HC-SR04 ultrasonic distance sensor | 5 | corner sensors; the echo line goes through a divider on the board |
| MPU9250 breakout (GY-9250) | 1 | IMU on I2C bus 0 |
| INA219 module | 3 | battery voltage; set a non-default I2C address, as 0x40 clashes with the PCA9685 |
| 10.1 inch 1280 x 800 capacitive touchscreen, HDMI | 1 | infotainment screen |
| Micro-HDMI to HDMI cable, 0.3 m | 2 | Pi 4 to the screens |
| HDMI U-shaped adapter, male to female | 2 | cable routing at the screens |
| USB audio adapter with 3.5 mm output | 1 | audio output owned by QNX; one similar adapter is already in hand |
| 3.5 mm stereo audio cable, 30 cm, one end angled | 2 | adapter to the speakers |
| Powered USB 3.0 hub, 4 ports | 1 | USB devices on the Pi side |

## In hand (from the owner's statements, no order needed)

| Item | Qty | Note |
|---|---|---|
| 7 inch 1024 x 600 screen | 1 | cluster |
| ESP32 development boards | in stock | count not recorded |
| Servos | in stock | count not recorded |
| Raspberry Pi Pico boards | in stock | count not recorded |
| AS5600 speed sensor | 1 | already installed |
| 2-cell LiPo, 5 Ah | 1 | |
| USB-UART debug probe (3.3 V) | 1 | |
| Slim power bank with a USB port | 1 | for the remote |

## Also in hand (confirmed by the owner, 2026-11-11: all the hardware is present)

Counts are not recorded; rows follow the earlier plan.

| Item | Note |
|---|---|
| HC-SR05 ultrasonic sensors | 3 |
| BTS7960 traction driver modules | |
| PCA9685 16-channel PWM modules | |
| LEDs for the lights | white, amber and red, plus an RGB LED |
| Step-down converter (5 V) | |
| Raspberry Pi 4, with its power supply and microSD card | |
| Speakers | |
| VL53L0X time-of-flight breakouts | lidar, later |
| Lidar motor, slip ring and magnets for the AS5600 | lidar, later |
| Remote parts: ADS1115 module, potentiometers, joystick, push button | |
| Passive piezo buzzer | |
| Fuse holder, main switch and emergency stop | |
| USB audio dongle | one in hand, besides the adapter ordered |
