# Connector table (draft 2026-11-10)

KiCad reference -> design name -> what plugs in. Pin 1 is the square pad. 'ESP32 side' says where the signal goes on the ESP32 sockets (`J101` = left row, `J102` = right row).


## J1 = J1: 5 V input from the external step-down (screw terminal)

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V5 | 5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |

## J103 = J_I2C_PCA: PCA9685 module

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V3V3 | ESP32 3V3 pin (left row, pos 1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | SDA0 | ESP32 GPIO 21 (right row, pos 6) |
| 4 | SCL0 | ESP32 GPIO 22 (right row, pos 3) |

## J104 = J_I2C_IMU: MPU9250

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V3V3 | ESP32 3V3 pin (left row, pos 1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | SDA0 | ESP32 GPIO 21 (right row, pos 6) |
| 4 | SCL0 | ESP32 GPIO 22 (right row, pos 3) |

## J105 = J_I2C_INA: INA219

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V3V3 | ESP32 3V3 pin (left row, pos 1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | SDA0 | ESP32 GPIO 21 (right row, pos 6) |
| 4 | SCL0 | ESP32 GPIO 22 (right row, pos 3) |

## J106 = J_I2C_EX0: expansion, bus 0: the 1.3" OLED goes here (S19), or empty

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V3V3 | ESP32 3V3 pin (left row, pos 1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | SDA0 | ESP32 GPIO 21 (right row, pos 6) |
| 4 | SCL0 | ESP32 GPIO 22 (right row, pos 3) |

## J107 = J_I2C_AS: AS5600 speed, bus 1

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V3V3 | ESP32 3V3 pin (left row, pos 1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | SDA1 | ESP32 GPIO 16 (right row, pos 12) |
| 4 | SCL1 | ESP32 GPIO 17 (right row, pos 11) |

## J108 = J_I2C_EX1: expansion, bus 1, empty

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V3V3 | ESP32 3V3 pin (left row, pos 1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | SDA1 | ESP32 GPIO 16 (right row, pos 12) |
| 4 | SCL1 | ESP32 GPIO 17 (right row, pos 11) |

## J109 = J_PICO_I2C: Pico I2C (lidar later: footprint kept, empty)

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | GND | ESP32 GND pin (right row, pos 7) |
| 2 | SDA0 | ESP32 GPIO 21 (right row, pos 6) |
| 3 | SCL0 | ESP32 GPIO 22 (right row, pos 3) |

## J110 = J_PICO_PWR: Pico supply (lidar later)

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V5 | 5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |

## J111 = J_PICO_RUN: Pico RUN reset line (lidar later). NOT in the connector table yet

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | PICO_RUN | ESP32 GPIO 4 (right row, pos 13) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |

## J112 = J_SERVO: PCA9685 V+ servo rail

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V5 | 5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |

## J113 = J_US_F: ultrasonic front pair

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V5 | 5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | TRIG_FL | ESP32 GPIO 19 (right row, pos 8) |
| 4 | ECHO_FL_S | through the divider R32/R33 to ESP32 GPIO 35 (left row, pos 6); the sensor's echo is 5 V, the GPIO sees about 3.3 V |
| 5 | TRIG_FR | ESP32 GPIO 18 (right row, pos 9) |
| 6 | ECHO_FR_S | through the divider R30/R31 to ESP32 GPIO 34 (left row, pos 5); the sensor's echo is 5 V, the GPIO sees about 3.3 V |

## J114 = J_US_R: ultrasonic rear pair

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | V5 | 5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |
| 3 | TRIG_RL | ESP32 GPIO 25 (left row, pos 9) |
| 4 | ECHO_RL_S | through the divider R34/R35 to ESP32 GPIO 36 (left row, pos 3); the sensor's echo is 5 V, the GPIO sees about 3.3 V |
| 5 | TRIG_RR | ESP32 GPIO 23 (right row, pos 2) |
| 6 | ECHO_RR_S | through the divider R36/R37 to ESP32 GPIO 39 (left row, pos 4); the sensor's echo is 5 V, the GPIO sees about 3.3 V |

## J115 = J_BTS: BTS7960 control (R_EN and L_EN joined on the module cable)

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | TRAC_RPWM | ESP32 GPIO 14 (left row, pos 12) |
| 2 | TRAC_LPWM | ESP32 GPIO 27 (left row, pos 11) |
| 3 | TRAC_EN | ESP32 GPIO 26 (left row, pos 10) |
| 4 | V5 | 5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1) |
| 5 | GND | ESP32 GND pin (right row, pos 7) |

## J116 = J_BEEP: passive buzzer, connected directly to GPIO 13 (tone from the firmware, LEDC PWM). Piezo type assumed: an electromagnetic (coil) buzzer draws too much for a pin

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | BEEP | ESP32 GPIO 13 (left row, pos 15) |
| 2 | GND | ESP32 GND pin (right row, pos 7) |

## J117 = J_SPARE: unused strapping pins broken out for later use. Plain pins, nothing connected. IO12 must stay LOW at boot (no pull-up: a high level changes the flash voltage and the ESP32 will not boot); IO0 low at boot = download mode; IO2 low or floating at boot; IO5 and IO15 emit a signal at boot

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | GND | ESP32 GND pin (right row, pos 7) |
| 2 | SPARE_IO5 | ESP32 GPIO 5 (right row, pos 10) |
| 3 | SPARE_IO15 | ESP32 GPIO 15 (right row, pos 16) |
| 4 | SPARE_IO2 | ESP32 GPIO 2 (right row, pos 15) |
| 5 | SPARE_IO0 | ESP32 GPIO 0 (right row, pos 14) |
| 6 | SPARE_IO12 | ESP32 GPIO 12 (left row, pos 13) |

## J118 = J_UART2: reserved UART (GPIO 32/33) for a possible computer link

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | UART2_TX | ESP32 GPIO 32 (left row, pos 7) |
| 2 | UART2_RX | ESP32 GPIO 33 (left row, pos 8) |
| 3 | GND | ESP32 GND pin (right row, pos 7) |

## J119 = J_CON: debug console UART0

| Pin | Net | ESP32 side |
|---|---|---|
| 1 | CONSOLE_TX | ESP32 GPIO 1 (right row, pos 4) |
| 2 | CONSOLE_RX | ESP32 GPIO 3 (right row, pos 5) |
| 3 | GND | ESP32 GND pin (right row, pos 7) |
