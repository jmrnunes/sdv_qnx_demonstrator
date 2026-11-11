"""Adds the tracks and vias of a Freerouting session (.ses) to a pcbnew board.

KiCad 7's ImportSpecctraSES cannot be pointed at a board built in a script, so this reads the
session's `network_out` section itself. Units: `(resolution um 10)` = 0.1 um per unit; the
session's y axis points up, the board's down.
"""
import re
import pcbnew
from pcbnew import FromMM, VECTOR2I


def _parse(text):
    """Minimal s-expression reader: returns nested lists of tokens (quotes removed)."""
    toks = re.findall(r'\(|\)|"[^"]*"|[^\s()]+', text)
    stack, cur = [], []
    for t in toks:
        if t == "(":
            stack.append(cur); cur = []
        elif t == ")":
            done, cur = cur, stack.pop(); cur.append(done)
        else:
            cur.append(t.strip('"'))
    return cur


def _find(node, head):
    return [c for c in node if isinstance(c, list) and c and c[0] == head]


def import_ses(board, path):
    """Returns (tracks added, vias added)."""
    tree = _parse(open(path).read())[0]
    res = _find(tree, "resolution")
    if not res:
        res = _find(_find(tree, "routes")[0], "resolution")
    per_um = float(res[0][2])
    mm = lambda v: float(v) / per_um / 1000.0 if res[0][1] == "um" else float(v) / per_um
    layer = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu}
    nets = board.GetNetsByName()
    routes = _find(tree, "routes")[0]
    n_tracks = n_vias = 0
    for net in _find(_find(routes, "network_out")[0], "net"):
        name = net[1]
        ni = nets.find(name).value()[1] if nets.find(name) != nets.end() else None
        assert ni is not None, f"net {name} not on the board"
        for wire in _find(net, "wire"):
            for path_ in _find(wire, "path"):
                lay, width, pts = path_[1], mm(path_[2]), path_[3:]
                xy = [(mm(pts[i]), -mm(pts[i + 1])) for i in range(0, len(pts), 2)]
                for (x0, y0), (x1, y1) in zip(xy, xy[1:]):
                    t = pcbnew.PCB_TRACK(board)
                    t.SetStart(VECTOR2I(FromMM(x0), FromMM(y0))); t.SetEnd(VECTOR2I(FromMM(x1), FromMM(y1)))
                    t.SetWidth(FromMM(width)); t.SetLayer(layer[lay]); t.SetNet(ni)
                    board.Add(t); n_tracks += 1
        for via in _find(net, "via"):
            stack, x, y = via[1], mm(via[2]), -mm(via[3])
            m = re.search(r"(\d+):(\d+)", stack)
            dia, drill = (float(m.group(1)) / 1000, float(m.group(2)) / 1000) if m else (0.9, 0.45)
            v = pcbnew.PCB_VIA(board)
            v.SetPosition(VECTOR2I(FromMM(x), FromMM(y)))
            v.SetWidth(FromMM(dia)); v.SetDrill(FromMM(drill)); v.SetNet(ni)
            v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
            board.Add(v); n_vias += 1
    return n_tracks, n_vias
