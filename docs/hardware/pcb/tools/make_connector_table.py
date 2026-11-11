#!/usr/bin/env python3
"""Writes kicad/connector_table.md: for each connector, its KiCad reference, what it is for, and for
every pin the net and where that net goes on the ESP32 side. From the same data as the board."""
import json
import design_spec as D
from design_model import net

REFMAP = json.load(open("kicad/refmap.json"))
side = lambda s, pos: f"socket {s} pin {pos}"
gpio_of = {}
for sname, lst in (("left", D.LEFT), ("right", D.RIGHT)):
    for i, g in enumerate(lst, 1):
        n = D.GPIO_NET.get(g)
        if n: gpio_of[net(n)] = (g, sname, i)

def esp_side(n):
    if n in gpio_of:
        g, s, i = gpio_of[n]
        return f"ESP32 {'GPIO ' + g if g.isdigit() else g + ' pin'} ({s} row, pos {i})"
    if n.startswith("ECHO_") and n.endswith("_S"):
        base = n[:-2]
        g, s, i = gpio_of[base]
        div = {"FR": "R30/R31", "FL": "R32/R33", "RL": "R34/R35", "RR": "R36/R37"}[base.split("_")[1]]
        return f"through the divider {div} to ESP32 GPIO {g} ({s} row, pos {i}); the sensor's echo is 5 V, the GPIO sees about 3.3 V"
    return {"V5": "5 V rail from J1 (not an ESP32 pin; the ESP32's own 5V pin is fed from it through D1)",
            "GND": "ground"}.get(n, "no ESP32 connection (board only)")

rows = []
out = ["# Connector table (draft 2026-11-10)\n",
       "KiCad reference -> design name -> what plugs in. Pin 1 is the square pad. 'ESP32 side' says where the signal goes on the ESP32 sockets "
       "(`J101` = left row, `J102` = right row).\n"]
order = ["J1"] + list(D.PORTS)
for ref in ["J_ESP_L", "J_ESP_R"] + order:
    if ref in ("J_ESP_L", "J_ESP_R"): continue
    if ref == "J1":
        pins = ["V5", "GND"]; note = "5 V input from the external step-down (screw terminal)"
    else:
        pins = [net(n) for n in D.PORTS[ref][1]]; note = D.PORTS[ref][2]
    out.append(f"\n## {REFMAP[ref]} = {ref}: {note}\n")
    out.append("| Pin | Net | ESP32 side |\n|---|---|---|")
    for i, n in enumerate(pins, 1):
        out.append(f"| {i} | {n} | {esp_side(n)} |")
open("kicad/connector_table.md", "w").write("\n".join(out) + "\n")
print("written", len(out), "lines")
