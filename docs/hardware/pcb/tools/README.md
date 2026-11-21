# Board generators

Python scripts that build both boards from one data file each, so the schematic, the board and the
tables cannot disagree. The committed KiCad files in `../vehicle_board/` and `../led_carrier/` are the
reference: they were produced by these scripts and then checked and adjusted. Re-running the chain
**re-places and re-routes** the board, so the result is a new board, not a byte-for-byte copy (a test
run of the LED carrier gave 203 track segments and no via, against 202 and one via in the committed
file). Do not overwrite the committed files without reviewing the new board.

| File | Role |
|---|---|
| `design_spec.py` | The vehicle board as data: parts, ports, pins, layout. |
| `led_spec.py` | The LED carrier as data (plugs, channels, resistors, outline with the notch). |
| `design_model.py` | Builds the netlist from the chosen spec. Needs `BOARD_SPEC`. |
| `make_schematic.py`, `check_schematic.py` | Write the KiCad schematic; compare its nets with the spec. |
| `auto_place.py` | Optional seeded placement search; writes a placement file. |
| `make_pcb.py` | Places the footprints (reads the placement file) and checks overlaps and edges. |
| `route_pcb.py`, `ses_import.py` | Route with Freerouting, import the result, fill the ground plane, run KiCad's design-rule check. |
| `render_pcb.py` | Draws a preview image of a board file. |
| `add_esp32_silk.py` | Adds the ESP32 pin names as silkscreen to the vehicle board file (`python3 add_esp32_silk.py in.kicad_pcb out.kicad_pcb`). Run on the committed file after routing; the generators above do not produce these labels. |
| `make_connector_table.py`, `make_resistor_table.py`, `make_connection_list.py` | Write the connector table (vehicle), resistor table (LED) and the connection list (vehicle). |
| `placement.json`, `led_placement.json` | Saved placements (reference to x, y, rotation). |

## Running

Needs KiCad 7 (`kicad-cli`, and the system `python3` with the `pcbnew` module), `Pillow` for the preview,
and, for routing only, a Freerouting 2.5.0 jar with a Java runtime. Freerouting is a separate
third-party program and is not included; check its licence before redistributing it. Run from this folder.
Output goes to `kicad/` (vehicle) or `kicad_led/` (LED carrier) next to the scripts, not to the committed folders.

```
# vehicle board
export BOARD_SPEC=design_spec BOARD_PLACEMENT=placement.json
python3 make_schematic.py && python3 check_schematic.py && python3 make_pcb.py
FREEROUTING_DIR=/path/to/freerouting-2.5.0 python3 route_pcb.py 40
python3 make_connector_table.py && python3 make_connection_list.py

# LED carrier
export BOARD_SPEC=led_spec BOARD_PLACEMENT=led_placement.json
python3 make_schematic.py && python3 check_schematic.py && python3 make_pcb.py
FREEROUTING_DIR=/path/to/freerouting-2.5.0 python3 route_pcb.py 20
python3 make_resistor_table.py
```

`BOARD_SPEC` has no default on purpose: a forgotten setting once overwrote the wrong board.
`make_connection_list.py` and `make_connector_table.py` are for the vehicle board only; never run them
with `BOARD_SPEC=led_spec`. `FREEROUTING_DIR` must contain `jar/freerouting-2.5.0.jar` and
`jre25/unpacked/jdk-25.0.5+8-jre/bin/java`.

Verified 2026-11-11 in a clean copy of this folder: schematic nets equal the spec for both boards (0
differences), `make_pcb.py` reports 0 problems for both, and `route_pcb.py` ran end to end for the LED
carrier. The vehicle board was not re-routed in the clean copy, and `auto_place.py`, `render_pcb.py` and
the table scripts were not re-run from the repository copy.
