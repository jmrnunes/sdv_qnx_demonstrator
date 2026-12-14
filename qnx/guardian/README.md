# Partition guardian, version 1

Status: **built 2026-12-03.** A process on the QNX host that keeps the Linux guest inside two limits and contains it when it goes beyond them. The design, and
what is still only planned: [partition_guardian.md](../../docs/architecture/partition_guardian.md). It looks after the non-safety side only; the safety core has
its own [core watch](../core_watch/README.md).

| It watches | Limit (chosen from measurements on the Pi, 2026-12-03, not derived from the analysis) |
|---|---|
| the guest produces frames | the first within 45 s of its start (measured: about 16 s), then never more than 3 s apart (it draws 30 a second) |
| the processor time of the guest's virtual machine | at most 85 % of one processor over 10 s, judged once it draws (measured drawing normally: 43 to 46 %) |

- **Action:** the guest's `qvm` is ended and the scene's supervisor starts it again. The process is the `qvm` started with the guest's file, checked again just
  before it is ended; never by name alone ([S14](../../docs/studies/S14_placement_of_the_safety_core_timing.md)).
- **Giving up:** if a fourth restart would fall within five minutes of the first of the last three, the guest is switched off instead, until the Pi is restarted
  (the file `/tmp/guest.off`). The cluster then shows `INFOTAINM. OFF`, below the safety messages. There is no sound.
- **Notices by message passing** (since 2026-12-14, branch `qnx_native_ipc`; [`guardian_notice.hpp`](guardian_notice.hpp), [`notice_server.cpp`](notice_server.cpp)):
  a thread of the guardian attaches the name `sdv_guardian` (`name_attach`). A subscriber, the auditor, opens it, registers an updateable pulse event
  (`MsgRegisterEvent`) and sends it; on each restart or switch-off the guardian delivers it with the notice in its value (`MsgDeliverEvent`). Delivering never
  waits for the subscriber, so a subscriber that hangs or runs away cannot hold the guardian up. Checked on the Pi from RAM with a test sender that uses the same
  class and a second auditor run as the real one is (an ordinary user, processor 2): the notices arrived; delivering took 0.02 to 0.03 ms, also while the auditor
  ran away for 16 s. From the card (image 2d36af6, 2026-12-14), during a run of all 63 fault injection tests: the guardian restarted the guest twice (its
  frames stopped; over its processor budget), told 1 subscriber each time, and the auditor wrote `guardian_told` in the same millisecond as `guest_restarted`;
  after the auditor was killed by its test it subscribed again at once. All 63 tests passed
  ([report](../../docs/safety/results/injection_report_2026-12-14_native_ipc.md)).
- **Record:** its own log, `/tmp/guardian.log`; the [auditor](../auditor/README.md) writes `guest_restarted` and `guest_off` into its record. It publishes its
  state in the region `/sdv_guardian` (`guardian_state.hpp`), which only it writes.
- It is started by the demonstration script (`qnx/hypervisor/host/demo.sh`) at priority 30, below the safety path, on processors 0 to 2. It runs as root, which
  ending the machine and reading its processor time need. It replaces the script's earlier watchdog, which restarted a guest after 8 s without a new frame.

`build.sh <out>` builds it for the Pi, `build_selftest.sh` checks its decisions on the build computer.

Not covered: floods of the sound and touch rings, requests to the vehicle (not built), a guest that stays within both limits and misbehaves, and the guardian
itself failing or hanging (a guardian that ends is started again, and counts its restarts from zero).
