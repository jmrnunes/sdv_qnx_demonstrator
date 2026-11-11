#!/usr/bin/env python3
"""Vehicle board: the design as data (draft 1, 2026-11-10).

One source for the connection list (make_connection_list.py) and, later, the KiCad
project. Pin plan source: docs/hardware/vehicle_pinout.md. Anything marked TBD
or 'pending' is a decision or a measurement still missing; nothing here is final.
"""

# ---- ESP32-DevKitC V4, 38 pins, antenna end up, USB end down (Jorge, 2026-11-09) ----
LEFT = ["3V3", "EN", "36", "39", "34", "35", "32", "33", "25", "26", "27", "14", "12",
        "GND", "13", "9", "10", "11", "5V"]
RIGHT = ["GND", "23", "22", "1", "3", "21", "GND", "19", "18", "5", "17", "16", "4", "0",
         "2", "15", "8", "7", "6"]
ROW_SPACING_MM = 25.4   # from memory of the V4 drawing; Jorge measured about 25: confirm

# GPIO -> net on the board side of the socket (None = left unconnected)
GPIO_NET = {
    "3V3": "V3V3", "5V": "V5_ESP", "GND": "GND", "EN": None,
    "1": "CONSOLE_TX", "3": "CONSOLE_RX",
    "4": "PICO_RUN",
    "13": "BEEP",
    "14": "TRAC_RPWM", "27": "TRAC_LPWM", "26": "TRAC_EN",
    "16": "SDA1", "17": "SCL1",
    "18": "TRIG_FR", "19": "TRIG_FL", "23": "TRIG_RR", "25": "TRIG_RL",
    "21": "SDA0", "22": "SCL0",
    "32": "UART2_TX", "33": "UART2_RX",    # reserved for a possible computer link; header only
    "34": "ECHO_FR", "35": "ECHO_FL", "36": "ECHO_RL", "39": "ECHO_RR",
    # strapping pins: broken out to the spare header J_SPARE, nothing attached to them
    "5": "SPARE_IO5", "15": "SPARE_IO15", "2": "SPARE_IO2", "0": "SPARE_IO0", "12": "SPARE_IO12",
    # flash pins: never connected
    "6": None, "7": None, "8": None, "9": None, "10": None, "11": None,
}

# ---- Parts: ref -> (value, KiCad footprint, note) ----
XH = "Connector_JST:JST_XH_B{n}B-XH-A_1x{n:02d}_P2.50mm_Vertical"
SOCK19 = "Connector_PinSocket_2.54mm:PinSocket_1x19_P2.54mm_Vertical"
RES = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal"
PARTS = {
    "J_ESP_L": ("socket 1x19", SOCK19, "ESP32 left row, pin 1 = 3V3"),
    "J_ESP_R": ("socket 1x19", SOCK19, "ESP32 right row, pin 1 = GND"),
    "J1": ("5 V in, 2-pole 5 mm", "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal",
           "5 V input from the external step-down: the entry point. The only screw terminal; footprint pitch 5.08 mm is a stand-in for 5 mm: TBD with the part. Current rating = servo + logic load (unmeasured)"),
    "D1": ("Schottky 1N5819", "Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal",
           "ESP32 5 V feed, stops back-feeding USB. Suggestion, to confirm"),
    "C1": ("1000 uF 16 V", "Capacitor_THT:CP_Radial_D10.0mm_P5.00mm", "servo rail bulk, near J_SERVO"),
    "C2": ("470 uF 16 V", "Capacitor_THT:CP_Radial_D8.0mm_P3.50mm", "logic 5 V bulk"),
    "C3": ("100 nF", "Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm", "servo rail HF"),
    "C4": ("100 nF", "Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm", "logic 5 V HF"),
    "C5": ("100 nF", "Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm", "3V3 rail HF"),
}
# I2C pull-ups 4.7k, once per bus, on the board
for i, net in enumerate(["SDA0", "SCL0", "SDA1", "SCL1"]):
    PARTS[f"R{10+i}"] = ("4k7", RES, f"pull-up {net} to 3V3")
# traction pull-downs
for i, net in enumerate(["TRAC_RPWM", "TRAC_LPWM", "TRAC_EN"]):
    PARTS[f"R{20+i}"] = ("10k", RES, f"pull-down {net}")
# echo dividers: sensor side ECHO_xx_S -> R(top) -> ECHO_xx -> R(bottom) -> GND
for i, pos in enumerate(["FR", "FL", "RL", "RR"]):
    PARTS[f"R{30+2*i}"] = ("1k", RES, f"echo {pos} divider, top")
    PARTS[f"R{31+2*i}"] = ("2k", RES, f"echo {pos} divider, bottom (to GND)")

# ---- Ports: ref -> (connector, [net per pin 1..n], note) ----
def xh(n): return XH.format(n=n)
PORTS = {
    "J_I2C_PCA": (xh(4), ["V3V3", "GND", "SDA0", "SCL0"], "PCA9685 module"),
    "J_I2C_IMU": (xh(4), ["V3V3", "GND", "SDA0", "SCL0"], "MPU9250"),
    "J_I2C_INA": (xh(4), ["V3V3", "GND", "SDA0", "SCL0"], "INA219"),
    "J_I2C_EX0": (xh(4), ["V3V3", "GND", "SDA0", "SCL0"], "expansion, bus 0: the 1.3\" OLED goes here (S19), or empty"),
    "J_I2C_AS": (xh(4), ["V3V3", "GND", "SDA1", "SCL1"], "AS5600 speed, bus 1"),
    "J_I2C_EX1": (xh(4), ["V3V3", "GND", "SDA1", "SCL1"], "expansion, bus 1, empty"),
    "J_PICO_I2C": (xh(3), ["GND", "SDA0", "SCL0"], "Pico I2C (lidar later: footprint kept, empty)"),
    "J_PICO_PWR": (xh(2), ["V5_LOGIC", "GND"], "Pico supply (lidar later)"),
    "J_PICO_RUN": (xh(2), ["PICO_RUN", "GND"], "Pico RUN reset line (lidar later). NOT in the connector table yet"),
    "J_SERVO": (xh(2), ["V5_SERVO", "GND"], "PCA9685 V+ servo rail"),
    "J_US_F": (xh(6), ["V5_LOGIC", "GND", "TRIG_FL", "ECHO_FL_S", "TRIG_FR", "ECHO_FR_S"], "ultrasonic front pair"),
    "J_US_R": (xh(6), ["V5_LOGIC", "GND", "TRIG_RL", "ECHO_RL_S", "TRIG_RR", "ECHO_RR_S"], "ultrasonic rear pair"),
    "J_BTS": (xh(5), ["TRAC_RPWM", "TRAC_LPWM", "TRAC_EN", "V5_LOGIC", "GND"], "BTS7960 control (R_EN and L_EN joined on the module cable)"),
    "J_BEEP": (xh(2), ["BEEP", "GND"], "passive buzzer, connected directly to GPIO 13 (tone from the firmware, LEDC PWM). Piezo type assumed: an electromagnetic (coil) buzzer draws too much for a pin"),
    "J_SPARE": ("Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Vertical",
                ["GND", "SPARE_IO5", "SPARE_IO15", "SPARE_IO2", "SPARE_IO0", "SPARE_IO12"],
                "unused strapping pins broken out for later use. Plain pins, nothing connected. IO12 must stay LOW at boot (no pull-up: a high level changes the flash voltage and the ESP32 will not boot); IO0 low at boot = download mode; IO2 low or floating at boot; IO5 and IO15 emit a signal at boot"),
    "J_UART2": ("Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical", ["UART2_TX", "UART2_RX", "GND"], "reserved UART (GPIO 32/33) for a possible computer link"),
    "J_CON": ("Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical", ["CONSOLE_TX", "CONSOLE_RX", "GND"], "debug console UART0"),
}

# ---- Extra nets on parts ----
PART_PINS = {   # ref -> {pin: net}
    "J1": {"1": "V5_IN", "2": "GND"},
    "D1": {"A": "V5_LOGIC", "K": "V5_ESP"},
    "C1": {"+": "V5_SERVO", "-": "GND"}, "C3": {"1": "V5_SERVO", "2": "GND"},
    "C2": {"+": "V5_LOGIC", "-": "GND"}, "C4": {"1": "V5_LOGIC", "2": "GND"},
    "C5": {"1": "V3V3", "2": "GND"},
}
for i, n in enumerate(["SDA0", "SCL0", "SDA1", "SCL1"]):
    PART_PINS[f"R{10+i}"] = {"1": n, "2": "V3V3"}
for i, n in enumerate(["TRAC_RPWM", "TRAC_LPWM", "TRAC_EN"]):
    PART_PINS[f"R{20+i}"] = {"1": n, "2": "GND"}
for i, pos in enumerate(["FR", "FL", "RL", "RR"]):
    PART_PINS[f"R{30+2*i}"] = {"1": f"ECHO_{pos}_S", "2": f"ECHO_{pos}"}
    PART_PINS[f"R{31+2*i}"] = {"1": f"ECHO_{pos}", "2": "GND"}

# One 5 V net: V5_SERVO and V5_LOGIC are layout branches of V5 (aliases in make_connection_list.py)
RAIL_JOINS = [("V5_RAW", "V5_SERVO"), ("V5_RAW", "V5_LOGIC")]

# GPIOs added to the pin plan in this design (reported, not an error)
ADDED_TO_PIN_PLAN = {"5", "15", "2", "0", "12"}


# ---- board file settings and layout (used by make_pcb.py, auto_place.py, route_pcb.py) ----
NET_ALIAS = {"V5_IN": "V5", "V5_SERVO": "V5", "V5_LOGIC": "V5"}      # one electrical net, split by layout
OUT = "kicad"
NAME = "vehicle_board"
TITLE = "Vehicle board"
_ESP_Y0, _ESP_XL, _ESP_XR = 40.0, 60.0, 85.4
_PLACE = {
    # ESP32 sockets: antenna end up, USB end at the bottom edge
    "J_ESP_L": (60.0, 40.0, 0), "J_ESP_R": (85.4, 40.0, 0),
    # top band: harnesses and ports
    "J_US_F": (8.0, 10.0, 0), "J_US_R": (28.0, 10.0, 0), "J_BTS": (48.0, 10.0, 0),
    "J_BEEP": (64.0, 10.0, 0), "J_UART2": (74.0, 10.0, 0), "J_CON": (86.0, 10.0, 0),
    "J_SPARE": (98.0, 10.0, 0),
    "J_I2C_PCA": (8.0, 24.0, 0), "J_I2C_IMU": (23.0, 24.0, 0), "J_I2C_INA": (38.0, 24.0, 0),
    "J_I2C_EX0": (53.0, 24.0, 0), "J_I2C_AS": (68.0, 24.0, 0), "J_I2C_EX1": (83.0, 24.0, 0),
    "J_PICO_I2C": (98.0, 24.0, 0), "J_PICO_PWR": (111.0, 24.0, 0), "J_PICO_RUN": (121.0, 24.0, 0),
    # left zone: echo dividers, pull-downs, 3V3 capacitor
    "R30": (36.0, 44.0, 0), "R31": (36.0, 48.0, 0), "R32": (36.0, 52.0, 0), "R33": (36.0, 56.0, 0),
    "R34": (36.0, 60.0, 0), "R35": (36.0, 64.0, 0), "R36": (36.0, 68.0, 0), "R37": (36.0, 72.0, 0),
    "R20": (8.0, 44.0, 0), "R21": (8.0, 48.0, 0), "R22": (8.0, 52.0, 0),
    "C5": (45.0, 38.0, 0),
    # right zone: I2C pull-ups
    "R10": (96.0, 44.0, 0), "R11": (96.0, 48.0, 0), "R12": (96.0, 52.0, 0), "R13": (96.0, 56.0, 0),
    # bottom: 5 V input, servo rail, bulk capacitors, ESP32 feed diode
    "J1": (10.0, 84.0, 0), "J_SERVO": (30.0, 88.0, 0), "C1": (22.0, 70.0, 0), "C3": (40.0, 80.0, 0),
    "C2": (112.0, 70.0, 0), "C4": (112.0, 84.0, 0), "D1": (40.0, 88.0, 0),
}
LAYOUT = dict(
    w=140.0, h=95.0, place=_PLACE, fixed=["J_ESP_L", "J_ESP_R"],
    mount=[(4.0, 4.0), (136.0, 4.0), (4.0, 91.0), (136.0, 91.0)],
    keepout=[(_ESP_XL - 1, _ESP_Y0 - 5, _ESP_XR + 1, _ESP_Y0 + 18 * 2.54 + 5)],    # under the ESP32 module
    cable=None,                      # None: every J_* port except the ESP32 sockets, plus J1
    silk=[("JNunes for QNX Hackaton", 95.0, 91.5, 1.5), ("claude", 103.2, 89.9, 0.6)],
    copper_text=[("JNunes for QNX Hackaton", 95.0, 91.0, 1.0, 0.15), ("claude", 99.2, 89.4, 0.8, 0.15)],
    show_value=[],
    power_nets=["V5"],               # routed with the wide "Power" net class (1.5 mm)
)
