#!/usr/bin/env python3
"""Draws kicad/placement.png from the saved board: outline, footprint boxes, pads, references,
and airwires (minimum spanning tree per net; GND and V5 are drawn as thin lines, they become
a ground plane and a heavy trace). Run with the system python3 (pcbnew module)."""
import sys, collections, math
import pcbnew
from pcbnew import ToMM
from design_model import OUT, NAME
from PIL import Image, ImageDraw, ImageFont

path = sys.argv[1] if len(sys.argv) > 1 else f"{OUT}/{NAME}.kicad_pcb"
out = sys.argv[2] if len(sys.argv) > 2 else f"{OUT}/placement.png"
S = 9  # pixels per mm
board = pcbnew.LoadBoard(path)
W = ToMM(max(b.GetEnd().x for b in board.GetDrawings())) if list(board.GetDrawings()) else 140
H = ToMM(max(b.GetEnd().y for b in board.GetDrawings())) if list(board.GetDrawings()) else 95
img = Image.new("RGB", (int((W + 6) * S), int((H + 6) * S)), (250, 250, 245))
d = ImageDraw.Draw(img)
font = ImageFont.load_default()
def P(x, y): return ((x + 3) * S, (y + 3) * S)
d.rectangle([P(0, 0), P(W, H)], outline=(200, 160, 0), width=3)
palette = [(200, 30, 30), (30, 90, 200), (20, 140, 60), (150, 40, 150), (220, 120, 0), (0, 140, 150),
           (120, 80, 20), (200, 30, 120), (80, 80, 200), (100, 160, 0)]
netpads = collections.defaultdict(list)
for fp in board.GetFootprints():
    b = fp.GetBoundingBox(False, False)
    x0, y0, x1, y1 = (ToMM(b.GetLeft()), ToMM(b.GetTop()), ToMM(b.GetRight()), ToMM(b.GetBottom()))
    d.rectangle([P(x0, y0), P(x1, y1)], outline=(150, 150, 150))
    d.text(P(x0 + 0.3, y0 + 0.2), fp.GetReference(), fill=(0, 0, 0), font=font)
    for pad in fp.Pads():
        pos = pad.GetPosition(); sz = pad.GetSize()
        cx, cy = ToMM(pos.x), ToMM(pos.y)
        rx, ry = ToMM(sz.x) / 2, ToMM(sz.y) / 2
        fill = (60, 60, 60) if pad.GetNetname() else (190, 190, 190)
        if pad.GetShape() == pcbnew.PAD_SHAPE_RECT:
            d.rectangle([P(cx - rx, cy - ry), P(cx + rx, cy + ry)], fill=fill)
        else:
            d.ellipse([P(cx - rx, cy - ry), P(cx + rx, cy + ry)], fill=fill)
        if pad.GetNetname(): netpads[pad.GetNetname()].append((cx, cy))
def mst(pts):
    if len(pts) < 2: return []
    inT, edges = {0}, []
    while len(inT) < len(pts):
        best = None
        for i in inT:
            for j in range(len(pts)):
                if j in inT: continue
                dd = math.dist(pts[i], pts[j])
                if best is None or dd < best[0]: best = (dd, i, j)
        edges.append((best[1], best[2])); inT.add(best[2])
    return edges
total = 0.0
for k, (name, pts) in enumerate(sorted(netpads.items())):
    col = palette[k % len(palette)]
    thin = name in ("GND", "V5")
    for i, j in mst(pts):
        d.line([P(*pts[i]), P(*pts[j])], fill=(170, 170, 170) if thin else col, width=1 if thin else 2)
        if not thin: total += math.dist(pts[i], pts[j])
print(f"airwire length, signal nets (excluding GND and V5): {total:.0f} mm")
img.save(out); print("wrote", out, img.size)
