#!/usr/bin/env python3
"""Compares the nets KiCad extracts from the generated schematic with the nets in design_spec.py."""
import re, subprocess, sys, collections
import design_spec as D
from design_model import build_nets, OUT, NAME, PIN_MAP as PINMAP
spec_nets = build_nets()

subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadsexpr", "--output",
                f"{OUT}/vb.net", f"{OUT}/{NAME}.kicad_sch"], check=True, capture_output=True)
txt = open(f"{OUT}/vb.net").read()
kicad = {}
for chunk in txt.split("(net (code")[1:]:
    name = re.search(r'\(name "([^"]*)"\)', chunk).group(1).lstrip("/")
    kicad[name] = set(re.findall(r'\(node \(ref "([^"]+)"\) \(pin "([^"]+)"\)', chunk))
# spec pin names for non-numeric pins -> symbol pin numbers
import json
REFMAP = json.load(open(f"{OUT}/refmap.json"))
spec = {n: {(REFMAP[r], PINMAP.get(p, p)) for r, p in pins} for n, pins in spec_nets.items()}
bad = 0
for n in sorted(set(spec) | set(kicad)):
    a, b = spec.get(n), kicad.get(n)
    if a is None and b and len(b) <= 1: continue            # unconnected-pin nets KiCad names itself
    if a != b:
        bad += 1; print("DIFF", n, "\n  spec  :", sorted(a or []), "\n  kicad :", sorted(b or []))
print("nets in spec:", len(spec), "nets in kicad:", len(kicad), "differences:", bad)
sys.exit(1 if bad else 0)
