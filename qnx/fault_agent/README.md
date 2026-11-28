# Fault agent

The test program that carries out the **faults inside the Pi** ([fault_injection.md](../../docs/architecture/fault_injection.md)). It is not part of the item: only a
development build holds it (`SDV_BUILD=development`, [qnx/hypervisor](../hypervisor/README.md)), where the boot script starts it beside the safety core.

`fault_agent [seconds]`: it reads the test code from the safety core's shared region, which a development build of the core copies there from the frames of the
injector board. For a test with a fault inside the Pi it acts once, when the code appears:

| Test | What it does |
|---|---|
| 20 | kills the safety core (`slay -9`) |
| 21 | one busy thread on every processor for 2 s, one priority below the core (49) |
| 22 | the same one priority above it (51) |
| 23 | for 2 s writes 70 % throttle over the remote's demands in the core's region, right after each write of the core; it does not sleep meanwhile |

It runs at priority 60, above the core, so that it keeps control while the processors are busy. Every load ends by itself, after 3 s at most.

**Report.** While it acts, and a little longer, it notes the test's number in its own region `/sdv_fault_report` (`fault_report.hpp`). A development build of the
core puts that number into the test tag of its commands. The injector board passes or fails such a test only with that report; without it, a test whose rule is
met is shown as NOT RUN.

Everything it does needs root: the priorities, killing the core and opening the core's region for writing. A program on the host with those rights can do all of
it; that is what test 23 shows, and it says nothing about the Linux guest, which cannot see the host's region at all.

## Files

`agent_logic.hpp/.cpp`: when to act and what to report, without operating system calls. `main.cpp`: the QNX side. `fault_report.hpp`: the report, shared with the
core. `build.sh <out>` builds it for the Pi; `build_selftest.sh` runs the laptop test of the decisions and the report. What the faults do to a real system is only
seen on the Pi.
