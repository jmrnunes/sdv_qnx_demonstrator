#!/usr/bin/env python3
"""The fault injector's console on the laptop: a serial terminal that shows the board's menu in colour and saves its reports to files.

Usage: injector_console.py PORT [--reports FOLDER]        for example: injector_console.py /dev/ttyUSB0

The board does the menu and the tests (injection/console.hpp). This program only passes the keys and the text, with the terminal that comes with pyserial
(serial.tools.miniterm). When the board prints a report (menu choice 5), the text between its two marker lines is written to a new Markdown file in the
reports folder (default: reports/ beside this file). Ctrl+C leaves. Needs Python 3 and pyserial (pip install pyserial).

On opening, whatever is waiting on the port is thrown away until the board has been quiet for a moment, and the menu is then asked for. (The first opening
after the board was flashed delivers a long run of unreadable old bytes, seen on Linux.) If no menu appears, press the board's reset button (EN) to see its
start messages."""
import argparse
import datetime
import pathlib
import sys
import time

import serial
from serial.tools import miniterm

# the two marker lines of injection/report.hpp
REPORT_BEGIN = "--- report begin ---"
REPORT_END = "--- report end ---"

QUIET_S = 1.2        # longer than the board takes from a reset to its menu
LONGEST_WAIT_S = 4   # a board that never falls quiet (its live data view) is not waited for longer


class ReportSaver(miniterm.Transform):
    """Watches the text from the board as it goes to the screen; saves each report and says where."""

    def __init__(self, folder, now=datetime.datetime.now):
        self.folder = pathlib.Path(folder)
        self.now = now
        self.line = ""        # the part of a line that has arrived
        self.report = None    # the lines of a report that is arriving

    def rx(self, text):
        """Takes a piece of the board's text, of any length; returns what to show: the same, with a note after each saved report."""
        shown = []
        for part in text.splitlines(keepends=True):
            shown.append(part)
            self.line += part
            if not self.line.endswith("\n"):
                continue
            line = self.line.rstrip("\r\n")
            self.line = ""
            if line == REPORT_BEGIN:
                self.report = []
            elif line == REPORT_END and self.report is not None:
                shown.append(self._save(self.report))
                self.report = None
            elif self.report is not None:
                self.report.append(line)
        return "".join(shown)

    def _save(self, lines):
        moment = self.now()
        footer = f"Saved by injector_console.py on {moment:%Y-%m-%d %H:%M:%S} (laptop time)."
        content = "\n".join(lines + ["", footer, ""])
        try:
            self.folder.mkdir(parents=True, exist_ok=True)
            stem = f"injection_report_{moment:%Y%m%d_%H%M%S}"
            number = 1
            while True:
                path = self.folder / (f"{stem}.md" if number == 1 else f"{stem}_{number}.md")
                try:
                    with open(path, "x", encoding="utf-8") as file:   # "x": never over an earlier report
                        file.write(content)
                    break
                except FileExistsError:
                    number += 1
        except OSError as error:
            return f" Could not save the report: {error}\r\n"
        return f" Report saved to {path}\r\n"


def discard_waiting(port):
    """Reads and drops what arrives until nothing has come for QUIET_S, at most for LONGEST_WAIT_S."""
    port.timeout = QUIET_S
    end = time.monotonic() + LONGEST_WAIT_S
    while time.monotonic() < end and port.read(max(1, port.in_waiting)):
        pass
    port.timeout = 1


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("port", help="the injector board's serial port, for example /dev/ttyUSB0 or COM3")
    parser.add_argument("--reports", default=pathlib.Path(__file__).resolve().parent / "reports", help="folder for the saved reports")
    arguments = parser.parse_args()

    try:
        # exclusive: a second program reading the same port would take part of the text
        port = serial.Serial(arguments.port, 115200, timeout=1, exclusive=True)
        discard_waiting(port)
    except (serial.SerialException, OSError) as error:
        sys.exit(f"cannot open {arguments.port}: {error}")

    terminal = miniterm.Miniterm(port, echo=False, eol="lf", filters=["direct"])
    terminal.exit_character = "\x03"   # Ctrl+C
    terminal.menu_character = None     # miniterm's own menu is not used
    terminal.rx_transformations.append(ReportSaver(arguments.reports))
    terminal.set_rx_encoding("UTF-8")
    terminal.set_tx_encoding("UTF-8")
    print(f"Injector console on {arguments.port}. Enter shows the menu, Ctrl+C leaves.")
    port.write(b"\r")   # ask for the menu
    terminal.start()
    try:
        terminal.join(True)
    except KeyboardInterrupt:
        pass
    terminal.join()
    terminal.close()
    print()


if __name__ == "__main__":
    main()
