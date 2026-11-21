"""Add ESP32-DevKitC V4 pin names as front silkscreen between the two socket rows.
Usage: python3 add_esp32_silk.py in.kicad_pcb out.kicad_pcb
Only adds text; nothing else on the board is touched."""
import sys, pcbnew
LEFT  = ["3V3","EN","IO36","IO39","IO34","IO35","IO32","IO33","IO25","IO26","IO27","IO14","IO12","GND","IO13","SD2","SD3","CMD","5V"]
RIGHT = ["GND","IO23","IO22","IO1 TX","IO3 RX","IO21","GND","IO19","IO18","IO5","IO17","IO16","IO4","IO0","IO2","IO15","SD1","SD0","CLK"]
GAP, H, T = 1.6, 1.0, 0.15   # mm: text start from the pad centre, text height, stroke
b = pcbnew.LoadBoard(sys.argv[1])
n = 0
for ref, names, side in (("J101", LEFT, +1), ("J102", RIGHT, -1)):
    fp = b.FindFootprintByReference(ref)
    pads = sorted(fp.Pads(), key=lambda p: int(p.GetNumber()))
    assert len(pads) == 19
    for p, name in zip(pads, names):
        t = pcbnew.PCB_TEXT(b)
        t.SetText(name); t.SetLayer(pcbnew.F_SilkS)
        t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(H), pcbnew.FromMM(H)))
        t.SetTextThickness(pcbnew.FromMM(T))
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT if side > 0 else pcbnew.GR_TEXT_H_ALIGN_RIGHT)
        t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
        t.SetPosition(pcbnew.VECTOR2I(p.GetPosition().x + pcbnew.FromMM(GAP*side), p.GetPosition().y))
        b.Add(t); n += 1
b.Save(sys.argv[2]); print("added", n)
