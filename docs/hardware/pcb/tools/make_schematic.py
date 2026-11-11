#!/usr/bin/env python3
"""Writes the KiCad 7 schematic for the vehicle board from design_spec.py.

Every pin gets a net label at its connection point (no wires), which KiCad treats as
connected by name. Unconnected ESP32 pins get a no-connect flag. Run
`kicad-cli sch erc` and the netlist comparison in check_schematic.py afterwards.
"""
import re, uuid, sys, os
from design_model import D, OUT as OUT_DIR, NAME, HAS_ESP, pad_nets, footprint_and_value

SYM_DIR = "/usr/share/kicad/symbols"

def uid(): return str(uuid.uuid4())

# ---------- library symbols ----------
_cache = {}
def lib_block(lib, name):
    s = open(f"{SYM_DIR}/{lib}.kicad_sym").read()
    i = s.index(f'(symbol "{name}"')
    depth = 0
    for j in range(i, len(s)):
        if s[j] == "(": depth += 1
        elif s[j] == ")":
            depth -= 1
            if depth == 0: return s[i:j + 1]
    raise ValueError(name)

def symbol(lib, name):
    key = (lib, name)
    if key not in _cache:
        b = lib_block(lib, name)
        assert "(extends" not in b, f"{lib}:{name} extends another symbol"
        pins = {}
        for m in re.finditer(r'\(pin (\w+) (\w+)\s*\(at ([-\d.]+) ([-\d.]+) (\d+)\)\s*\(length ([\d.]+)\)(.*?)\(number "([^"]+)"', b, re.S):
            pins[m.group(8)] = (float(m.group(3)), float(m.group(4)), int(m.group(5)))
        emb = b.replace(f'(symbol "{name}"', f'(symbol "{lib}:{name}"', 1)
        _cache[key] = (emb, pins)
    return _cache[key]

def conn(n): return ("Connector_Generic", f"Conn_01x{n:02d}")
def sym_for(ref):
    """((lib, name), {pin number: net or None}) for each design reference."""
    nets = pad_nets(ref)
    if ref in ("J_ESP_L", "J_ESP_R"): return conn(19), nets
    if ref in D.PORTS: return conn(len(D.PORTS[ref][1])), nets
    if ref == "D1": return ("Device", "D_Schottky"), nets
    if ref in ("C1", "C2"): return ("Device", "C_Polarized"), nets
    if ref.startswith("C"): return ("Device", "C"), nets
    if ref.startswith("R"): return ("Device", "R"), nets
    if ref == "J1": return conn(len(nets)), nets
    raise KeyError(ref)

# ---------- layout ----------
def rot_pt(x, y, rot):
    return (x, y) if rot == 0 else (-y, x)   # 90 degrees counter-clockwise in library space

order_esp = ["J_ESP_L", "J_ESP_R"]
ports = [r for r in D.PORTS] + (["J1"] if "J1" in D.PART_PINS else [])
passives = [r for r in D.PARTS if r not in order_esp and r not in ports]
placement = {}      # ref -> (x, y, rot)
labels_info = []

def height_of(ref):
    (lib, name), nets = sym_for(ref)
    return (len(nets) if name.startswith("Conn") else 3) * 2.54 + 10

if HAS_ESP:
    placement["J_ESP_L"] = (80, 110, 0)
    placement["J_ESP_R"] = (200, 110, 0)
y = 40
col = 0
col_x = [330, 430]
for r in ports:
    h = height_of(r)
    if y + h > 560: col, y = col + 1, 40
    placement[r] = (col_x[col], y + 6, 0); y += h
px, py = 530, 40
for r in passives:
    (lib, name), nets = sym_for(r)
    if name == "R":    # horizontal resistor, labels outward on both sides
        placement[r] = (px + 40, py, 90); step = 10
    else:
        placement[r] = (px + 40, py, 0); step = 24
    py += step
    if py > 540: px, py = px + 110, 40

# KiCad's connection grid is 1.27 mm: place every symbol on a 2.54 mm multiple so that all pin ends
# (and so all labels) land on the grid. Off-grid pins are what its rules check reports first.
def snap(v): return round(round(v / 2.54) * 2.54, 2)
placement = {r: (snap(x), snap(y), rot) for r, (x, y, rot) in placement.items()}

# ---------- KiCad references: prefix + number (descriptive names would count as annotation errors) ----------
import json
REFMAP, _next = {}, {}
for r in list(placement):
    if re.fullmatch(r"[A-Z]+\d+", r): REFMAP[r] = r
for r in list(placement):
    if r not in REFMAP:
        pre = re.match(r"[A-Z]+", r).group(0)
        _next[pre] = _next.get(pre, 100) + 1
        REFMAP[r] = f"{pre}{_next[pre]}"
os.makedirs(OUT_DIR, exist_ok=True)
json.dump(REFMAP, open(f"{OUT_DIR}/refmap.json", "w"), indent=1, sort_keys=True)

# ---------- write ----------
def esc(s): return s.replace('"', "'")
lib_syms, items, nocon = {}, [], []
root = uid()
def prop(key, val, x, y, hide=False):
    return (f'    (property "{key}" "{esc(val)}" (at {x:.2f} {y:.2f} 0) (effects (font (size 1.27 1.27))'
            f'{" hide" if hide else ""}))\n')

for ref, (x, y, rot) in placement.items():
    (lib, name), nets = sym_for(ref)
    emb, pins = symbol(lib, name)
    lib_syms[f"{lib}:{name}"] = emb
    fp, val = footprint_and_value(ref)
    s = (f'  (symbol (lib_id "{lib}:{name}") (at {x:.2f} {y:.2f} {rot}) (unit 1) (in_bom yes) (on_board yes) '
         f'(dnp no) (uuid {uid()})\n')
    kref = REFMAP[ref]
    s += prop("Reference", kref, x, y - 6)
    s += prop("Value", (ref + ": " + val) if ref != kref else val, x, y + 8)
    s += prop("Footprint", fp, x, y, True)
    s += prop("Datasheet", "~", x, y, True)
    for pn in pins: s += f'    (pin "{pn}" (uuid {uid()}))\n'
    s += (f'    (instances (project "{NAME}" (path "/{root}" (reference "{kref}") (unit 1))))\n  )\n')
    items.append(s)
    for pn, (px_, py_, ang) in pins.items():
        net = nets.get(pn)
        rx, ry = rot_pt(px_, py_, rot)
        ax, ay = x + rx, y - ry
        # outward direction = opposite of the pin's own direction, rotated with the symbol
        out = {0: 180, 90: 270, 180: 0, 270: 90}[ang]
        out = (out + rot) % 360
        if net is None:
            if ref in ("J_ESP_L", "J_ESP_R"):
                nocon.append(f'  (no_connect (at {ax:.2f} {ay:.2f}) (uuid {uid()}))\n')
            continue
        just = "right" if out == 180 else "left"
        items.append(f'  (label "{net}" (at {ax:.2f} {ay:.2f} {out if out in (0,180) else 0}) '
                     f'(effects (font (size 1.27 1.27)) (justify {just} bottom)) (uuid {uid()}))\n')

# block titles and notes
def text(t, x, y, size=2.5):
    return f'  (text "{esc(t)}" (at {x} {y} 0) (effects (font (size {size} {size})) (justify left)) (uuid {uid()}))\n'
notes = [text(f"{D.TITLE} (draft, 2026-11-11). Generated from the design data. NOT reviewed.", 20, 14, 3.5),
         text("Ports and power parts", 320, 30), text("Passives", 520, 30),
         text("Labels carry the connections; there are no wires on this sheet.", 20, 39)]
if HAS_ESP:
    notes += [
        text("ESP32-DevKitC V4: two 19-pin female sockets, rows 25.4 mm apart (to confirm). Left row: pin 1 = 3V3.", 20, 24),
        text("Right row: pin 1 = GND. Flash pins (6-11) are not connected.", 20, 29),
        text("J_ESP_L (ESP32 left row)", 40, 70), text("J_ESP_R (ESP32 right row)", 160, 70),
        text("V5 is ONE net. Layout: heavy trace from J1 to J_SERVO + C1; separate branch for logic.", 20, 34)]
body = "".join(sorted(lib_syms.values(), key=len))
sch = (f'(kicad_sch (version 20230121) (generator eeschema)\n  (uuid {root})\n  (paper "A1")\n'
       f'  (title_block (title "{D.TITLE}") (date "2026-11-10") (rev "draft 1") '
       f'(comment 1 "Generated from design_spec.py; not reviewed"))\n'
       f'  (lib_symbols\n{body}\n  )\n' + "".join(items) + "".join(nocon) + "".join(notes) +
       f'  (sheet_instances (path "/" (page "1")))\n)\n')
os.makedirs(OUT_DIR, exist_ok=True)
open(f"{OUT_DIR}/{NAME}.kicad_sch", "w").write(sch)
if not os.path.exists(f"{OUT_DIR}/{NAME}.kicad_pro"):       # never overwrite the project file KiCad has written
    open(f"{OUT_DIR}/{NAME}.kicad_pro", "w").write('{\n  "meta": {"filename": "vehicle_board.kicad_pro", "version": 1}\n}\n')
print("parts placed:", len(placement), "symbols:", len(lib_syms))
