#!/usr/bin/env python3
"""Export the data sheet of each safety workbook to a CSV next to it.

The CSV is what version control diffs, so run this after every edit of a workbook:

    python3 export_csv.py            # hara.xlsx -> hara.csv and ftti.csv, fmea.xlsx -> fmea.csv, fmea_scales.csv and fmea_realisation.csv

The first sheet of each workbook is exported, and also the FTTI sheet of the HARA (its derivation, so a change in a value can be traced to its inputs) and the
Scales and Realisation sheets of the FMEA (see EXTRA_SHEETS). On the first sheet, rows that are completely empty are dropped; on the others they are kept.
Needs openpyxl.
"""
import csv
import sys
from pathlib import Path

from openpyxl import load_workbook

HERE = Path(__file__).resolve().parent
WORKBOOKS = ["hara.xlsx", "fmea.xlsx"]


def export(xlsx: Path, sheet: str | None = None, out: Path | None = None, keep_empty_rows: bool = False) -> int:
    """Writes one sheet (the first by default) to `out` (next to the workbook by default); returns the number of rows after the header."""
    workbook = load_workbook(xlsx, data_only=True)
    ws = workbook.worksheets[0] if sheet is None else workbook[sheet]
    rows = [[("" if v is None else v) for v in row] for row in ws.iter_rows(values_only=True)]
    width = max(len(r) for r in rows) if keep_empty_rows else len(rows[0])
    rows = [r[:width] for r in rows if keep_empty_rows or any(str(v).strip() for v in r[:width])]
    while keep_empty_rows and rows and not any(str(v).strip() for v in rows[-1]):
        rows.pop()   # the sheet's unused bottom rows
    out = out or xlsx.with_suffix(".csv")
    with out.open("w", newline="", encoding="utf-8") as f:
        csv.writer(f, lineterminator="\n").writerows(rows)
    return len(rows) - 1  # data rows


# The other sheets that are exported as well, as (workbook, sheet, csv name). They are laid out as text and tables, so their empty rows are kept.
EXTRA_SHEETS = [
    ("hara.xlsx", "FTTI", "ftti.csv"),
    ("fmea.xlsx", "Scales", "fmea_scales.csv"),
    ("fmea.xlsx", "Realisation", "fmea_realisation.csv"),
]

if __name__ == "__main__":
    for name in WORKBOOKS:
        path = HERE / name
        if not path.exists():
            sys.exit(f"missing {path}")
        print(f"{name}: {export(path)} data rows -> {path.with_suffix('.csv').name}")
        for workbook, sheet, csv_name in EXTRA_SHEETS:
            if workbook == name:
                print(f"{name} (sheet {sheet}): {export(path, sheet, path.with_name(csv_name), keep_empty_rows=True)} rows after the first -> {csv_name}")
