#!/usr/bin/env python3
"""Export the data sheet of each safety workbook to a CSV next to it.

The CSV is what version control diffs, so run this after every edit of a workbook:

    python3 export_csv.py            # hara.xlsx -> hara.csv, fmea.xlsx -> fmea.csv

Only the first sheet is exported. Rows that are completely empty are dropped.
Needs openpyxl.
"""
import csv
import sys
from pathlib import Path

from openpyxl import load_workbook

HERE = Path(__file__).resolve().parent
WORKBOOKS = ["hara.xlsx", "fmea.xlsx"]


def export(xlsx: Path) -> int:
    ws = load_workbook(xlsx, data_only=True).worksheets[0]
    rows = [[("" if v is None else v) for v in row] for row in ws.iter_rows(values_only=True)]
    width = len(rows[0])
    rows = [r[:width] for r in rows if any(str(v).strip() for v in r[:width])]
    out = xlsx.with_suffix(".csv")
    with out.open("w", newline="", encoding="utf-8") as f:
        csv.writer(f, lineterminator="\n").writerows(rows)
    return len(rows) - 1  # data rows


if __name__ == "__main__":
    for name in WORKBOOKS:
        path = HERE / name
        if not path.exists():
            sys.exit(f"missing {path}")
        print(f"{name}: {export(path)} data rows -> {path.with_suffix('.csv').name}")
