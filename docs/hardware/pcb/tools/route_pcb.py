#!/usr/bin/env python3
"""Routes the board with Freerouting and checks it.

Steps (all in one pcbnew process so the net classes survive): build the board from
design_spec + placement.json, export a Specctra DSN, run the downloaded Freerouting CLI,
import the session (.ses) it writes, fill the ground plane, save kicad/vehicle_board.kicad_pcb,
and write kicad/drc.rpt from KiCad's own design-rule check.
Usage: route_pcb.py [passes]   Run with the system python3. Freerouting v2.5.0 (a separate, third-party
program, not part of this repository) and a JRE are expected in the folder named by the environment
variable FREEROUTING_DIR, laid out as jar/freerouting-2.5.0.jar and jre25/unpacked/jdk-25.0.5+8-jre/.
"""
import os, re, subprocess, sys, time
import pcbnew
import make_pcb as M
import ses_import

TOOLS = os.environ.get("FREEROUTING_DIR") or sys.exit("set FREEROUTING_DIR to the Freerouting folder (see the docstring)")
# The v2.5.0 native CLI binary crashes in its routing thread (GraalVM serialization error), so the
# jar is run with a local Temurin JRE 25 instead. Both downloads were checksum-verified.
FR = [f"{TOOLS}/jre25/unpacked/jdk-25.0.5+8-jre/bin/java", "-jar", f"{TOOLS}/jar/freerouting-2.5.0.jar",
      "--gui.enabled=false"]
passes = sys.argv[1] if len(sys.argv) > 1 else "40"
dsn, ses = f"{M.OUT}/route.dsn", f"{M.OUT}/route.ses"

board, fps = M.build()
problems, _ = M.checks(fps)
assert not problems, problems
assert pcbnew.ExportSpecctraDSN(board, dsn), "DSN export failed"
# KiCad 7 writes the net-class membership from the project file, which this script has none of, so the
# power nets land in the default class. Move them into the (empty) Power class so they get the wide track.
if M.L.get("power_nets"):
    txt = open(dsn).read()
    m = re.search(r'\(class kicad_default "" (.*?)\n\s+\(circuit', txt, re.S)
    assert m and "\n    (class Power\n" in txt, "DSN layout changed: patch not applied"
    names = m.group(1).split()
    assert all(n in names for n in M.L["power_nets"]), "power net missing from the default class"
    rest = [n for n in names if n not in M.L["power_nets"]]
    txt = txt.replace(m.group(1), " ".join(rest), 1)
    txt = txt.replace("\n    (class Power\n", "\n    (class Power " + " ".join(M.L["power_nets"]) + "\n", 1)
    open(dsn, "w").write(txt)
# The router keeps tracks only about 0.35 mm from the board edge, but the edge rule here is 0.5 mm. When the
# spec gives "pour" (the outline pulled in by 0.3 mm), use it as the routing boundary so tracks stay clear.
if M.L.get("pour"):
    txt = open(dsn).read()
    pts = " ".join(f"{round(x * 1000)} {-round(y * 1000)}" for x, y in list(M.L["pour"]) + [M.L["pour"][0]])
    txt, n = re.subn(r"\(boundary\s*\(path pcb 0[^)]*\)\s*\)", f"(boundary (path pcb 0 {pts}))", txt, count=1)
    assert n == 1, "DSN boundary not found: patch not applied"
    open(dsn, "w").write(txt)
for f in (ses,):
    if os.path.exists(f): os.remove(f)
t0 = time.time()
r = subprocess.run(FR + ["-de", dsn, "-do", ses, "-mp", passes], capture_output=True, text=True, timeout=1500, stdin=subprocess.DEVNULL)
open(f"{M.OUT}/freerouting.log", "w").write(r.stdout + r.stderr)
print(f"freerouting exit {r.returncode}, {time.time() - t0:.0f} s; log: {M.OUT}/freerouting.log")
assert os.path.exists(ses), "no .ses written"
n_tr, n_vi = ses_import.import_ses(board, ses)
print(f"imported from the session: {n_tr} track segments, {n_vi} vias")
M.save_board(board, f"{M.OUT}/{M.NAME}.kicad_pcb")       # fill works on a board loaded from a file
board = pcbnew.LoadBoard(f"{M.OUT}/{M.NAME}.kicad_pcb")
board.BuildConnectivity()
filler = pcbnew.ZONE_FILLER(board)
filler.Fill(board.Zones())
M.save_board(board, f"{M.OUT}/{M.NAME}.kicad_pcb")
tracks = [t for t in board.GetTracks()]
vias = [t for t in tracks if t.Type() == pcbnew.PCB_VIA_T]
length = sum(pcbnew.ToMM(t.GetLength()) for t in tracks if t.Type() == pcbnew.PCB_TRACE_T)
print(f"tracks: {len(tracks) - len(vias)}, vias: {len(vias)}, copper length: {length:.0f} mm")
pcbnew.WriteDRCReport(board, f"{M.OUT}/drc.rpt", pcbnew.EDA_UNITS_MILLIMETRES, True)
