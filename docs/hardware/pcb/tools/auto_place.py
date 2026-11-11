#!/usr/bin/env python3
"""Simulated-annealing placer for a board (pure geometry, no routing).

Fixed: the two ESP32 sockets and the mounting holes. Moves: x, y and rotation (0/90/180/270)
of every other part. Cost: half-perimeter wire length of the signal nets (GND and V5 are
weighted low), plus a pull toward the board edge for the connectors that take cables, plus
hard penalties for overlap, leaving the board, and the keep-out under the ESP32 module.
Writes placement.json (design ref -> [x, y, rot]); make_pcb.py reads it when present.
Run with the system python3 (pcbnew gives the footprint geometry). Seeded, so it repeats.
"""
import json, math, random, sys
import pcbnew
from pcbnew import FromMM, ToMM, VECTOR2I
import make_pcb as M
from design_model import all_refs, pad_nets, footprint_and_value

random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 1)
ITER = int(sys.argv[2]) if len(sys.argv) > 2 else 60000
MARGIN = 1.2          # mm kept between footprint boxes
EDGE = 2.0            # mm from the board edge to a box (keeps silk and text clear of the edge)
FIXED = set(M.FIXED)
CABLE = set(M.L["cable"]) if M.L.get("cable") else \
    ({r for r in all_refs() if r.startswith("J_") and r not in FIXED} | {"J1"})
SIDE_X = 20.0         # a plug on a chosen side keeps its centre within this many mm of that side's edge
WEIGHT = {"GND": 0.05, "V5": 0.3, "V3V3": 0.3}

# geometry per (ref, rotation): bbox and pad offsets relative to the footprint origin
geo = {}
for ref in all_refs():
    for rot in (0, 90, 180, 270):
        libfp, val = footprint_and_value(ref)
        fp = M.load_fp(libfp)
        fp.SetReference(M.REFMAP[ref])              # the captions count as part of the part: same text as make_pcb.py
        fp.SetValue(val if ref in M.L.get("show_value", []) else (ref if ref != M.REFMAP[ref] else val))
        fp.Value().SetVisible(ref in M.L.get("show_value", []))
        if ref in M.L.get("show_value", []):
            fp.Value().SetLayer(pcbnew.F_SilkS)
            fp.Value().SetTextSize(VECTOR2I(FromMM(1.0), FromMM(1.0))); fp.Value().SetTextThickness(FromMM(0.15))
        fp.SetPosition(VECTOR2I(0, 0)); fp.SetOrientationDegrees(rot)
        b = fp.GetBoundingBox(True, False)          # includes the visible texts (reference, value)
        nets = pad_nets(ref)
        pads = [(nets.get(p.GetNumber()), ToMM(p.GetPosition().x), ToMM(p.GetPosition().y)) for p in fp.Pads()]
        geo[(ref, rot)] = ((ToMM(b.GetLeft()), ToMM(b.GetTop()), ToMM(b.GetRight()), ToMM(b.GetBottom())), pads)
hole = M.load_fp("MountingHole:MountingHole_3.2mm_M3").GetBoundingBox(False, False)
HB = (ToMM(hole.GetLeft()), ToMM(hole.GetTop()), ToMM(hole.GetRight()), ToMM(hole.GetBottom()))
holes = [(x + HB[0], y + HB[1], x + HB[2], y + HB[3]) for x, y in M.MOUNT]

pos = {r: list(M.PLACE[r]) for r in all_refs()}
KEEPS = [tuple(k) for k in M.L["keepout"]]      # rectangles no movable part may enter

def box(ref, st):
    (l, t, r, b), _ = geo[(ref, st[2])]
    return (st[0] + l, st[1] + t, st[0] + r, st[1] + b)

def overlap(a, b, m=0.0):
    return a[0] < b[2] + m and b[0] < a[2] + m and a[1] < b[3] + m and b[1] < a[3] + m

def hpwl_cost(pos):
    nets = {}
    for ref in pos:
        _, pads = geo[(ref, pos[ref][2])]
        for n, px, py in pads:
            if n: nets.setdefault(n, []).append((pos[ref][0] + px, pos[ref][1] + py))
    c = 0.0
    for n, pts in nets.items():
        xs, ys = [p[0] for p in pts], [p[1] for p in pts]
        c += WEIGHT.get(n, 1.0) * ((max(xs) - min(xs)) + (max(ys) - min(ys)))
    return c

def penalty(pos):
    p = 0.0
    boxes = {r: box(r, pos[r]) for r in pos}
    for r, b in boxes.items():
        if b[0] < EDGE: p += (EDGE - b[0]) * 500
        if b[1] < EDGE: p += (EDGE - b[1]) * 500
        if b[2] > M.BOARD_W - EDGE: p += (b[2] - (M.BOARD_W - EDGE)) * 500
        if b[3] > M.BOARD_H - EDGE: p += (b[3] - (M.BOARD_H - EDGE)) * 500
        if r not in FIXED:
            if any(overlap(b, k) for k in KEEPS): p += 400
            for h in holes:
                if overlap(b, h, 1.5): p += 400
        for side, refs in M.L.get("sides", {}).items():    # e.g. front plugs on the left, rear plugs on the right
            if r in refs:
                cx = (b[0] + b[2]) / 2
                if side == "left": p += max(0.0, cx - SIDE_X) * 40
                if side == "right": p += max(0.0, (M.BOARD_W - SIDE_X) - cx) * 40
        if r in CABLE:          # cables come in from the edge: stay near one
            d = min(b[0], b[1], M.BOARD_W - b[2], M.BOARD_H - b[3])
            p += max(0.0, d - 6.0) * 4
    names = list(boxes)
    for i, a in enumerate(names):
        for c in names[i + 1:]:
            if a in FIXED and c in FIXED: continue
            if overlap(boxes[a], boxes[c], MARGIN): p += 400
    return p

def cost(pos): return hpwl_cost(pos) + penalty(pos)

movable = [r for r in pos if r not in FIXED]
cur = cost(pos); best = cur; best_pos = json.loads(json.dumps(pos))
T0, T1 = 40.0, 0.2
for it in range(ITER):
    T = T0 * (T1 / T0) ** (it / ITER)
    r = random.choice(movable)
    old = list(pos[r])
    kind = random.random()
    if kind < 0.6:
        pos[r][0] += random.gauss(0, 6 * (1 - it / ITER) + 1); pos[r][1] += random.gauss(0, 6 * (1 - it / ITER) + 1)
    elif kind < 0.8:
        pos[r][2] = random.choice((0, 90, 180, 270))
    else:
        pos[r][0] = random.uniform(5, M.BOARD_W - 5); pos[r][1] = random.uniform(5, M.BOARD_H - 5)
    pos[r][0] = round(pos[r][0] * 2) / 2; pos[r][1] = round(pos[r][1] * 2) / 2   # 0.5 mm grid
    new = cost(pos)
    if new <= cur or random.random() < math.exp((cur - new) / T):
        cur = new
        if cur < best: best, best_pos = cur, json.loads(json.dumps(pos))
    else:
        pos[r] = old
OUTF = sys.argv[3] if len(sys.argv) > 3 else "placement.json"
json.dump(best_pos, open(OUTF, "w"), indent=1, sort_keys=True)
pos = best_pos
print(f"best cost {best:.0f}: wire {hpwl_cost(pos):.0f}, penalty {penalty(pos):.0f}")
