"""LED carrier board: the design as data (draft 1, 2026-11-11).

A small board that plugs onto the 16-channel PCA9685 module (the HW-170 type) and carries one
series resistor per LED plus the plugs for the lights. Same structure as design_spec.py (parts, ports,
pin lists, layout), so the same scripts build it: BOARD_SPEC=led_spec python3 make_schematic.py ...

Facts used, from Jorge (2026-11-11): bare LEDs, one resistor per LED, resistor value open; the LEDs run
from the PCA9685 signal outputs (about 3.3 V), in parallel per channel; a plug per group with one pin
per LED and a common ground; all white except the blinkers (amber) and the rear brake/presence (red);
rear fog is TWO red LEDs (on the front fog channel 5, added back 2026-11-11); brake and presence are one channel (dim = presence, full = brake); no front presence
(the low beams do it, dimmed); the module's group 4 (channels 12-15) stays free for the servos.
Module: 16 sets of 3 pins (rows PWM, V+, GND from the chip side), 2.54 mm in both directions, in 4
groups of 4 sets with 1, 2 and 1 empty pin positions between groups; mounting holes 56 x 19 mm apart.
"""

OUT = "kicad_led"
NAME = "led_carrier"
TITLE = "LED carrier board"
NET_ALIAS = {}

# ---- module channels (carrier covers groups 1-3 = channels 0-11) ----
# column of each channel on the module's pin grid (1 empty position, 2 empty, 1 empty between groups)
COLUMN = {0: 0, 1: 1, 2: 2, 3: 3, 4: 5, 5: 6, 6: 7, 7: 8, 8: 11, 9: 12, 10: 13, 11: 14}
CHANNEL_USE = {0: "right blinker", 1: "left blinker", 2: "brake / rear presence", 3: "low beam (+ front presence, dimmed)",
               4: "high beam", 5: "fog (front white x4 + rear red x2)", 6: "reverse", 7: "RGB red", 8: "RGB green", 9: "RGB blue",
               10: "spare plug 1", 11: "spare plug 2"}
# group -> LEDs: name, channel, colour, count of LEDs (one resistor and one plug pin each)
# Starting resistor values (ohms), NOT TESTED: from typical forward voltages (red/amber about 2.0 V, white
# about 3.0-3.2 V) with the 3.3 V of a PCA9685 output, aiming at about 5 mA per LED on two-LED channels
# (about 2.5-3 mA on the four-LED fog channel), because one output sources only about 10 mA (datasheet to
# check). White LEDs have almost no headroom at 3.3 V, so their resistors are small and sensitive.
# The spike will set the real values.
# Silkscreen labels are short on purpose (long ones collided): FR/FL/RR/RL = front/rear, right/left; area is
# implied for the single-ended lights; colours and counts are in resistor_table.md.
# One plug per function AND area (Jorge, 2026-11-11), so each cable runs to one place: the blinkers are
# one plug per corner (a channel can feed two plugs), the beams and fog are front only, brake and reverse
# rear only. The two-LED plugs carry the left and right LED of the pair, one wire each.
GROUPS = [
    ("J_BLINK_R_F", "BLINK FR", 0, 1, 330), ("J_BLINK_R_R", "BLINK RR", 0, 1, 330),
    ("J_BLINK_L_F", "BLINK FL", 1, 1, 330), ("J_BLINK_L_R", "BLINK RL", 1, 1, 330),
    ("J_BRAKE", "BRAKE+POS", 2, 2, 330), ("J_LOW", "LOW BEAM", 3, 2, 47),
    ("J_HIGH", "HIGH BEAM", 4, 2, 47), ("J_FOG", "FOG FRONT", 5, 4, 100),
    ("J_REV", "REVERSE", 6, 2, 47),
    ("J_FOG_REAR", "FOG REAR", 5, 2, 470),             # same channel as the front fog (Jorge); red about 2.0 V; 470 not 330 because the channel now feeds 6 LEDs
    # Spare plugs for the two free channels (Jorge: "just in case"): one LED each, WITH a series resistor so an
    # LED can never be plugged straight onto an output; the value is a placeholder, change it for the LED used.
    ("J_SPARE1", "SPARE 1", 10, 1, 330), ("J_SPARE2", "SPARE 2", 11, 1, 330),
]
RGB = ("J_RGB", "RGB", (7, 8, 9), (330, 47, 47))      # common-cathode RGB: red about 2.0 V, green and blue about 3.0 V

XH = "Connector_JST:JST_XH_B{n}B-XH-A_1x{n:02d}_P2.50mm_Vertical"
SOCK4 = "Connector_PinSocket_2.54mm:PinSocket_1x04_P2.54mm_Vertical"
RES = "Resistor_THT:R_Axial_DIN0204_L3.6mm_D1.6mm_P7.62mm_Horizontal"
def xh(n): return XH.format(n=n)

PARTS, PORTS, PART_PINS = {}, {}, {}
# sockets that plug onto the module: signal row and ground row of each group (V+ row has no socket)
for g, chans in enumerate(((0, 1, 2, 3), (4, 5, 6, 7), (8, 9, 10, 11)), 1):
    PORTS[f"J_SIG{g}"] = (SOCK4, [f"SIG{c}" for c in chans], f"PWM row ch{chans[0]}-{chans[-1]}")
    PORTS[f"J_GND{g}"] = (SOCK4, ["GND"] * 4, f"GND row ch{chans[0]}-{chans[-1]}")
# one resistor per LED, one plug per group
n = 0
for ref, label, ch, count, ohms in GROUPS:
    leds = [f"{ref[2:]}_{i + 1}" for i in range(count)]                # e.g. BLINK_R_1
    PORTS[ref] = (xh(count + 1), leds + ["GND"], label)
    for led in leds:
        n += 1
        PARTS[f"R{n}"] = (f"{ohms}", RES, f"{led}: series resistor, starting value, untested (0 ohm link = a wire)")
        PART_PINS[f"R{n}"] = {"1": f"SIG{ch}", "2": led}
ref, label, chans, rgb_ohms = RGB
PORTS[ref] = (xh(4), ["RGB_R", "RGB_G", "RGB_B", "GND"], label)
for ch, led, ohms in zip(chans, ("RGB_R", "RGB_G", "RGB_B"), rgb_ohms):
    n += 1
    PARTS[f"R{n}"] = (f"{ohms}", RES, f"{led}: series resistor, starting value, untested")
    PART_PINS[f"R{n}"] = {"1": f"SIG{ch}", "2": led}

# ---- layout (mm from the board's top-left corner) ----
PIN = 2.54
X0, Y_SIG = 7.0, 4.6                          # first module column, and the PWM row
def _col_x(col): return round(X0 + PIN * col, 2)
_place = {}
for g in (1, 2, 3):
    first_col = COLUMN[(g - 1) * 4]
    _place[f"J_SIG{g}"] = (_col_x(first_col), Y_SIG, 270)              # on the underside (see "bottom"): 270 makes pins run along +x
    _place[f"J_GND{g}"] = (_col_x(first_col), round(Y_SIG + 2 * PIN, 2), 270)   # skips the V+ row
# everything else: start in a row below the sockets; auto_place.py then moves it
_x = 6.0
for ref in list(PORTS) + list(PARTS):
    if ref not in _place:
        _place[ref] = (_x, 30.0, 0); _x += 4.0
BOARD_H = 90.0                                # was 72; taller to fit the plugs on two sides with their captions
NOTCH_X, NOTCH_Y = 45.5, 14.0                  # the notch: x from NOTCH_X to the right edge, y from 0 to NOTCH_Y
LAYOUT = dict(
    w=62.0, h=BOARD_H, place=_place,
    # The carrier must NOT cover group 4 (channels 12-15, module columns 16-19, x 47.6-55.3 mm): the servo
    # plugs go onto those pins from above. So the outline has a notch over them (2026-11-11, after the first
    # version covered them). Edge at x 45.5: column 14 (channel 11) is at 42.56, column 16 at 47.64.
    outline=[(0, 0), (NOTCH_X, 0), (NOTCH_X, NOTCH_Y), (62.0, NOTCH_Y), (62.0, BOARD_H), (0, BOARD_H)],
    pour=[(0.3, 0.3), (NOTCH_X - 0.3, 0.3), (NOTCH_X - 0.3, NOTCH_Y + 0.3), (61.7, NOTCH_Y + 0.3), (61.7, BOARD_H - 0.3), (0.3, BOARD_H - 0.3)],
    # (pour = the outline pulled in 0.3 mm: at the notch the board lies BELOW y=NOTCH_Y, so the inset there is + 0.3)
    fixed=[f"J_SIG{g}" for g in (1, 2, 3)] + [f"J_GND{g}" for g in (1, 2, 3)],
    bottom=[f"J_SIG{g}" for g in (1, 2, 3)] + [f"J_GND{g}" for g in (1, 2, 3)],   # sockets face down onto the module
    mount=[],                                 # held by the sockets; no mounting holes yet
    keepout=[(4.0, 2.5, 46.0, 12.0), (NOTCH_X - 1.5, 0.0, 62.0, NOTCH_Y + 1.5),
             (3.0, BOARD_H - 7.2, 31.0, BOARD_H - 1.0)],                # last item: the sentence and "claude" texts at the bottom
    # Front lights on the left edge, rear lights on the right edge (Jorge, 2026-11-11), so each cable bundle leaves
    # from one side. Which side is the truck's front is NOT known yet: swap the two lists if needed.
    sides={"left": ["J_BLINK_R_F", "J_BLINK_L_F", "J_LOW", "J_HIGH", "J_FOG"],
           "right": ["J_BLINK_R_R", "J_BLINK_L_R", "J_BRAKE", "J_REV", "J_FOG_REAR"]},            # the socket rows (the placer measures them on the wrong side, so block their area)
    power_nets=[],
    cable=[r for r in PORTS if not r.startswith("J_SIG") and not r.startswith("J_GND")],
    silk=[("JNunes for QNX Hackaton", 4.0, BOARD_H - 3.0, 1.3), ("claude", 11.0, BOARD_H - 4.5, 0.6)],
    copper_text=[("JNunes for QNX Hackaton", 20.0, BOARD_H - 3.5, 0.9, 0.15), ("claude", 23.8, BOARD_H - 5.1, 0.8, 0.15)],
    show_value=[r for r in PORTS if not r.startswith("J_SIG") and not r.startswith("J_GND")],
)


def resistor_table():
    """[(ref, LED, channel, use, ohms)] for the resistor list."""
    rows = []
    for ref, (val, fp, note) in PARTS.items():
        ch = int(PART_PINS[ref]["1"][3:])
        rows.append((ref, PART_PINS[ref]["2"], ch, CHANNEL_USE[ch], val))
    return rows
