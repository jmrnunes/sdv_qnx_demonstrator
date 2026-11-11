#!/usr/bin/env python3
"""Writes <OUT>/resistor_table.md for the LED carrier from led_spec.py (run with BOARD_SPEC=led_spec)."""
import json
import led_spec as L

refmap = json.load(open(f"{L.OUT}/refmap.json"))
plug = {}
for ref, label, ch, count, ohms in L.GROUPS:
    for i in range(count):
        plug[f"{ref[2:]}_{i + 1}"] = label
for led in ("RGB_R", "RGB_G", "RGB_B"):
    plug[led] = L.RGB[1]
rows = ["# LED carrier: resistor list (starting values, NOT tested)", "",
        "Values are placeholders from typical LED voltages at 3.3 V; the spike sets the real values. "
        "A 0 ohm link fits the same holes.", "",
        "| Ref (KiCad) | LED | Plug | PCA9685 channel | Use | Ohms |", "|---|---|---|---|---|---|"]
for ref, led, ch, use, ohms in L.resistor_table():
    rows.append(f"| {refmap.get(ref, ref)} | {led} | {plug[led]} | {ch} | {use} | {ohms} |")
open(f"{L.OUT}/resistor_table.md", "w").write("\n".join(rows) + "\n")
print(len(rows) - 6, "resistors")
