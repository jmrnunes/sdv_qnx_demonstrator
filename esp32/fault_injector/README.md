# Fault injector

The second ESP32 board. It stands in for the vehicle and the remote control over the radio, feeds the system made-up data, and runs fault injection tests that
you can watch and save. What the tests do and what their results mean: [fault_injection.md](../../docs/architecture/fault_injection.md).

## Try the system without the vehicle

You do not need the RC truck. You need:

| Item | Role |
|---|---|
| Raspberry Pi 4 (the author's has 2 GB), SD card, power supply | runs QNX with the safety core and the auditor |
| ESP32 development board (`esp32dev`) | gateway, plugged into a USB port of the Pi |
| A second ESP32 development board | this fault injector, powered and read over USB by your computer |
| Computer with PlatformIO, Python 3 and pyserial | builds, flashes and shows the console |
| QNX SDP 8.0 with a licence | to build the Pi's image |

1. **Pi.** Build the image and write the SD card as described in [qnx/hypervisor/README.md](../../qnx/hypervisor/README.md). Build with
   `SDV_BUILD=development` to have the four tests inside the Pi (group `pi`); with a production image they are reported as NOT RUN. It starts the safety core and
   the auditor at boot.
2. **Gateway.** With the board on your computer: `pio run -d esp32/gateway -e gateway -t upload --upload-port <port>`. Then plug it into the Pi.
3. **Injector.** With the second board on your computer: `pio run -d esp32/fault_injector -t upload --upload-port <port>`.
4. **Console.** `python3 esp32/fault_injector/injector_console.py <port>` (`pip install pyserial` if it is missing; Ctrl+C leaves).

The menu should say `safety core: answering`. Choose 3 to run all tests (about eight minutes), then 5 to save the report. **Some tests are expected to fail:**
they say what the analysis requires, so a weakness of the software or a function that is not built shows as FAIL
([the results so far](../../docs/architecture/fault_injection.md)). Keep the two boards within radio range of each other.

```
 FAULT INJECTOR                    safety core: answering

   1  Run one test
   2  Run a group
   3  Run all tests
   4  Live data
   5  Save report
   6  Chaos run
 >
```

**What has been tried:** the console, the menu, the tests and the report with the author's two boards and Pi, from a Linux computer (2026-11-27). Nobody has yet
followed these steps from an empty setup. On 2026-12-03 all 55 tests were run this way, with the development image on the author's card and a newer fault agent put into the Pi's memory. The console program has not been tried on Windows or macOS, and which displays show the instrument cluster has not
been checked beyond the author's own.

## If something does not show

- `safety core: not heard`: the Pi is not up, the gateway is not on its USB port, or the boards are out of range. Enter shows the menu again with the present state.
- No menu: press the board's reset button (EN) and read its start messages. A fast blinking LED means the start-up check or the radio start failed.
- Without the Python program: `pio device monitor -d esp32/fault_injector -p <port>` shows the menu in colour but saves nothing. A terminal that does not show
  ANSI colours shows their codes as text.

## Files

| File | What it is |
|---|---|
| `src/main.cpp` | the firmware: radio, serial port and the loop; the menu, the tests and the report are in [`../../injection/`](../../injection/) |
| `injector_console.py` | the console on the computer; saves reports to `reports/` (not kept in git) |
| `injector_console_selftest.py` | its test, without a board |
