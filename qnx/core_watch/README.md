# Core watch

Status: **built 2026-12-03.** A small process on the QNX host with one job: to end a safety core that has stopped commanding without ending, so that the boot
script starts a new one. A core that ends is started again by the boot script itself ([hypervisor](../hypervisor/README.md)); a core that hangs was left in place
until this (fault injection test 62: 3.0 s without a command, the whole length of the injected stop).

- **Alive** means the core's count of commands, sent or failed, moves. It commands at least every 45 ms; after 150 ms without a change it is ended. A core that
  has just started has 1 s for its first command. Both limits were chosen, not derived.
- It ends **the one process whose number the core wrote into its region**, after checking that this process is still the safety core; never by name alone
  ([S14](../../docs/studies/S14_placement_of_the_safety_core_timing.md)).
- It runs above the core (priority 53) on the core's processor, so that a core that loops cannot keep it from running. It reads the region read-only and writes
  only its log. It runs as root, which ending the core needs.
- It is not the [partition guardian](../../docs/architecture/partition_guardian.md), which looks after the non-safety side only, and not the gateway's monitor
  outside the Pi, which is not built. It shares the platform with the core: a fault of the kernel or of the processor takes both.

`build.sh <out>` builds it for the Pi, `build_selftest.sh` checks its decisions on the build computer.

Not covered: a core that goes on sending commands that are wrong; a hang of the watch itself, which nothing watches (the boot script starts it again if it ends).
