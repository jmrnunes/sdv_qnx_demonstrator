#!/usr/bin/env python3
"""Test of the report saving of injector_console.py, without a board. Prints PASS or FAIL for each check and exits 1 on any failure."""
import datetime
import pathlib
import sys
import tempfile

import injector_console as console

failures = 0


def check(ok, what):
    global failures
    print(("PASS  " if ok else "FAIL  ") + what)
    failures += 0 if ok else 1


def fixed_time():
    return datetime.datetime(2026, 1, 2, 3, 4, 5)


def feed(saver, text, piece):
    """Gives the text in pieces of `piece` characters, as a serial port may; returns what would be shown."""
    return "".join(saver.rx(text[i:i + piece]) for i in range(0, len(text), piece))


REPORT = "\r\n--- report begin ---\r\n# Fault injection report\r\n\r\n| 1 | PASS |\r\n--- report end ---\r\n > "
SAVED = "# Fault injection report\n\n| 1 | PASS |\n\nSaved by injector_console.py on 2026-01-02 03:04:05 (laptop time).\n"

with tempfile.TemporaryDirectory() as temporary:
    for piece in (1, 7, len(REPORT)):
        folder = pathlib.Path(temporary) / f"pieces_{piece}"
        shown = feed(console.ReportSaver(folder, fixed_time), "menu\r\n" + REPORT, piece)
        files = sorted(folder.glob("*.md"))
        check(len(files) == 1 and files[0].read_text(encoding="utf-8") == SAVED,
              f"pieces of {piece}: one file, with what stands between the markers and the time it was saved")
        note = f" Report saved to {folder / 'injection_report_20260102_030405.md'}\r\n"
        check(shown.replace(note, "") == "menu\r\n" + REPORT and shown.index("--- report end ---") < shown.index(note) < shown.index(" > "),
              f"pieces of {piece}: the text is shown unchanged, with the file's name after the end marker")

    folder = pathlib.Path(temporary) / "twice"
    saver = console.ReportSaver(folder, fixed_time)
    feed(saver, REPORT + "\r\n" + REPORT, 11)
    check(sorted(p.name for p in folder.glob("*.md")) == ["injection_report_20260102_030405.md", "injection_report_20260102_030405_2.md"],
          "two reports in the same second: two files, none written over")

    folder = pathlib.Path(temporary) / "none"
    saver = console.ReportSaver(folder, fixed_time)
    feed(saver, "text\r\n--- report end ---\r\n--- report begin ---\r\nhalf a report\r\n", 5)
    check(not folder.exists(), "an end without a beginning and a report without an end save nothing")
    feed(saver, REPORT, 9)
    check(len(list(folder.glob("*.md"))) == 1 and "half a report" not in next(folder.glob("*.md")).read_text(encoding="utf-8"),
          "a report after a broken one is saved whole, without the broken one")

    blocked = pathlib.Path(temporary) / "a_file"
    blocked.write_text("not a folder", encoding="utf-8")
    shown = feed(console.ReportSaver(blocked, fixed_time), REPORT, 13)
    check("Could not save the report" in shown, "a folder that cannot be made: the console says so and goes on")

print("all checks passed" if failures == 0 else "SOME CHECKS FAILED")
sys.exit(0 if failures == 0 else 1)
