"""Shared model built from design_spec.py: net aliasing, the netlist, and per-part pin->net maps.

Used by make_connection_list.py, make_schematic.py, check_schematic.py and make_pcb.py, so
that every output comes from the same netlist. No output is written here.
"""
import collections
import importlib, os
if "BOARD_SPEC" not in os.environ:      # no default: a forgotten setting once overwrote the board under review
    raise SystemExit("set BOARD_SPEC=design_spec (vehicle board) or BOARD_SPEC=led_spec in the same command")
D = importlib.import_module(os.environ["BOARD_SPEC"])
OUT = os.environ.get("BOARD_OUT", D.OUT)
NAME = D.NAME
HAS_ESP = hasattr(D, "LEFT")

# V5 is one electrical net; V5_SERVO and V5_LOGIC are layout branches of it.
ALIAS = getattr(D, "NET_ALIAS", {})
# pin names used in design_spec.PART_PINS -> pin/pad numbers (symbols and footprints use the same)
PIN_MAP = {"+": "1", "-": "2", "K": "1", "A": "2", "G": "1", "D": "2", "S": "3"}


def net(name):
    return ALIAS.get(name, name)


def pad_nets(ref):
    """{pad number: net name or None} for one design reference."""
    nets = {}
    if HAS_ESP and ref in ("J_ESP_L", "J_ESP_R"):
        side = D.LEFT if ref == "J_ESP_L" else D.RIGHT
        for i, g in enumerate(side, 1):
            n = D.GPIO_NET.get(g)
            nets[str(i)] = net(n) if n else None
    elif ref in D.PORTS:
        for i, n in enumerate(D.PORTS[ref][1], 1):
            nets[str(i)] = net(n)
    elif ref in D.PART_PINS:
        for p, n in D.PART_PINS[ref].items():
            nets[PIN_MAP.get(p, p)] = net(n)
    else:
        raise KeyError(ref)
    return nets


def all_refs():
    return (["J_ESP_L", "J_ESP_R"] if HAS_ESP else []) + list(D.PORTS) + [r for r in D.PARTS if not r.startswith("J_ESP")]


def build_nets():
    """{net: [(design ref, pad key as written in the spec)]} (spec pin names kept, as in the report)."""
    nets = collections.defaultdict(list)
    for side, ref in (((D.LEFT, "J_ESP_L"), (D.RIGHT, "J_ESP_R")) if HAS_ESP else ()):
        for i, g in enumerate(side, 1):
            n = D.GPIO_NET.get(g)
            if n:
                nets[net(n)].append((ref, str(i)))
    for ref, (_, pins, _) in D.PORTS.items():
        for i, n in enumerate(pins, 1):
            nets[net(n)].append((ref, str(i)))
    for ref, pins in D.PART_PINS.items():
        for p, n in pins.items():
            nets[net(n)].append((ref, p))
    return nets


def footprint_and_value(ref):
    """(KiCad 'lib:name' footprint, value text) for one design reference."""
    if ref in D.PORTS:
        return D.PORTS[ref][0], D.PORTS[ref][2][:40]
    v, fp, _ = D.PARTS[ref]
    return fp, v
