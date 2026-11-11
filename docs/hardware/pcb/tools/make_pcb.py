#!/usr/bin/env python3
"""Places the footprints of the vehicle board in a KiCad 7 board file (NOT routed).

Run with the system python3 (it has the pcbnew module). Writes kicad/vehicle_board.kicad_pcb,
kicad/placement.png (a preview with airwires) and prints overlap and edge checks.
Positions are millimetres from the board's top-left corner; (x, y) is the footprint origin
(pin 1 for connectors and headers), rotation in degrees counter-clockwise as pcbnew counts.
"""
import json, math, os, sys
import pcbnew
from pcbnew import FromMM, ToMM, VECTOR2I
from design_model import D, OUT, NAME, all_refs, pad_nets, footprint_and_value, build_nets, net

L = D.LAYOUT
BOARD_W, BOARD_H = L["w"], L["h"]
FIXED = set(L["fixed"])
FP_ROOT = "/usr/share/kicad/footprints"
REFMAP = json.load(open(f"{OUT}/refmap.json"))

# ---- placement: design ref -> (x, y, rotation), from the spec; auto_place.py overrides it ----
PLACE = dict(L["place"])
PLACE_FILE = os.environ.get("BOARD_PLACEMENT", "placement.json")
if os.path.exists(PLACE_FILE):
    PLACE.update({k: tuple(v) for k, v in json.load(open(PLACE_FILE)).items() if k not in FIXED})   # fixed parts stay as in the spec
MOUNT = list(L["mount"])


def save_board(board, path):
    """Saves the board, first copying any existing file to <out>/backup/ with a timestamp."""
    import shutil, time
    if os.path.exists(path):
        os.makedirs(f"{OUT}/backup", exist_ok=True)
        shutil.copy2(path, f"{OUT}/backup/{os.path.basename(path)}.{time.strftime('%Y%m%d-%H%M%S')}")
    pcbnew.SaveBoard(path, board)


def load_fp(libfp):
    lib, name = libfp.split(":")
    fp = pcbnew.FootprintLoad(f"{FP_ROOT}/{lib}.pretty", name)
    assert fp is not None, libfp
    return fp


def build():
    board = pcbnew.BOARD()
    netinfo = {}
    def get_net(name):
        if name not in netinfo:
            ni = pcbnew.NETINFO_ITEM(board, name)
            board.Add(ni); netinfo[name] = ni
        return netinfo[name]
    missing = [r for r in all_refs() if r not in PLACE]
    assert not missing, f"no placement for {missing}"
    fps = {}
    for ref in all_refs():
        x, y, rot = PLACE[ref]
        libfp, val = footprint_and_value(ref)
        fp = load_fp(libfp)
        fp.SetReference(REFMAP[ref])
        fp.SetValue(val if ref in L.get("show_value", []) else (ref if ref != REFMAP[ref] else val))   # shown labels carry the colour/use text
        fp.Value().SetVisible(ref in L.get("show_value", []))
        if ref in L.get("show_value", []):          # connector labels: the value text, moved to the silkscreen
            fp.Value().SetLayer(pcbnew.F_SilkS)
            fp.Value().SetTextSize(VECTOR2I(FromMM(1.0), FromMM(1.0))); fp.Value().SetTextThickness(FromMM(0.15))
        fp.SetPosition(VECTOR2I(FromMM(x), FromMM(y)))
        if ref not in L.get("bottom", []): fp.SetOrientationDegrees(rot)
        board.Add(fp)
        if ref in L.get("bottom", []):          # mounted on the underside (the board plugs onto something)
            fp.Flip(fp.GetPosition(), True); fp.SetOrientationDegrees(rot)
        nets = pad_nets(ref)
        for pad in fp.Pads():
            n = nets.get(pad.GetNumber())
            if n: pad.SetNet(get_net(n))
        fps[ref] = fp
    for i, (x, y) in enumerate(MOUNT, 1):
        fp = load_fp("MountingHole:MountingHole_3.2mm_M3")
        fp.SetReference(f"H{i}"); fp.Value().SetVisible(False); fp.Reference().SetVisible(False)
        fp.SetPosition(VECTOR2I(FromMM(x), FromMM(y)))
        board.Add(fp); fps[f"H{i}"] = fp
    # outline
    r = pcbnew.PCB_SHAPE(board)
    if L.get("outline"):                          # non-rectangular board (for example with a notch): corner list
        r.SetShape(pcbnew.SHAPE_T_POLY)
        r.SetPolyPoints([VECTOR2I(FromMM(x), FromMM(y)) for x, y in L["outline"]])
    else:
        r.SetShape(pcbnew.SHAPE_T_RECT)
        r.SetStart(VECTOR2I(0, 0)); r.SetEnd(VECTOR2I(FromMM(BOARD_W), FromMM(BOARD_H)))
    r.SetLayer(pcbnew.Edge_Cuts); r.SetWidth(FromMM(0.1))
    board.Add(r)
    for text, x, y, size in L.get("silk", []):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(text); t.SetPosition(VECTOR2I(FromMM(x), FromMM(y))); t.SetLayer(pcbnew.F_SilkS)
        t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size))); t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
        board.Add(t)
    # Etched text on the back copper: centred, mirrored so it reads from the back. Positions were
    # picked against the routed copper (see LAYOUT in the spec); a re-route can make them collide.
    for text, x, y, size, thick in L.get("copper_text", []):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(text); t.SetPosition(VECTOR2I(FromMM(x), FromMM(y))); t.SetLayer(pcbnew.B_Cu)
        t.SetMirrored(True); t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
        t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size))); t.SetTextThickness(FromMM(thick))
        board.Add(t)
    add_rules_and_plane(board, netinfo)
    return board, fps


TRACK_SIGNAL, TRACK_POWER, CLEARANCE = 0.30, 1.50, 0.25
VIA_DIA, VIA_DRILL = 0.90, 0.45


def add_rules_and_plane(board, netinfo):
    """Net classes (signal 0.3 mm, V5 1.5 mm) and a ground pour on both layers."""
    ds = board.GetDesignSettings()
    ns = ds.m_NetSettings
    dflt = ns.m_DefaultNetClass
    dflt.SetClearance(FromMM(CLEARANCE)); dflt.SetTrackWidth(FromMM(TRACK_SIGNAL))
    dflt.SetViaDiameter(FromMM(VIA_DIA)); dflt.SetViaDrill(FromMM(VIA_DRILL))
    power = pcbnew.NETCLASS("Power")
    power.SetClearance(FromMM(CLEARANCE)); power.SetTrackWidth(FromMM(TRACK_POWER))
    power.SetViaDiameter(FromMM(VIA_DIA)); power.SetViaDrill(FromMM(VIA_DRILL))
    ns.m_NetClasses["Power"] = power
    for n in L.get("power_nets", []):
        netinfo[n].SetNetClass(power)
    ds.m_MinClearance = FromMM(CLEARANCE)
    for layer in (pcbnew.B_Cu, pcbnew.F_Cu):          # ground pour on both layers; THT pads tie them together
        z = pcbnew.ZONE(board)
        z.SetLayer(layer); z.SetNet(netinfo["GND"])
        z.SetIsRuleArea(False)
        z.SetMinThickness(FromMM(0.25)); z.SetLocalClearance(FromMM(CLEARANCE))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)   # drop copper islands cut off from the pads
        ol = z.Outline(); ol.NewOutline()
        corners = L.get("pour") or ((0.3, 0.3), (BOARD_W - 0.3, 0.3), (BOARD_W - 0.3, BOARD_H - 0.3), (0.3, BOARD_H - 0.3))
        for x, y in corners:                      # "pour" = the outline pulled in by 0.3 mm, when the board is not a rectangle
            ol.Append(FromMM(x), FromMM(y))
        board.Add(z)


def bbox_mm(fp):
    b = fp.GetBoundingBox(False, False)
    return (ToMM(b.GetLeft()), ToMM(b.GetTop()), ToMM(b.GetRight()), ToMM(b.GetBottom()))


def checks(fps):
    problems = []
    boxes = {r: bbox_mm(f) for r, f in fps.items()}
    for r, (l, t, rr, b) in boxes.items():
        if l < 0.5 or t < 0.5 or rr > BOARD_W - 0.5 or b > BOARD_H - 0.5:
            if r not in FIXED:
                problems.append(f"{r} reaches the board edge or beyond: {tuple(round(v, 1) for v in (l, t, rr, b))}")
    refs = list(boxes)
    for i, a in enumerate(refs):
        for c in refs[i + 1:]:
            A, C = boxes[a], boxes[c]
            if A[0] < C[2] - 0.2 and C[0] < A[2] - 0.2 and A[1] < C[3] - 0.2 and C[1] < A[3] - 0.2:
                problems.append(f"{a} overlaps {c}")
    return problems, boxes


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    board, fps = build()
    save_board(board, f"{OUT}/{NAME}.kicad_pcb")
    problems, boxes = checks(fps)
    print("footprints:", len(fps), " problems:", len(problems))
    for p in problems: print(" -", p)
