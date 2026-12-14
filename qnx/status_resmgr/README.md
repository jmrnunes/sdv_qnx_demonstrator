# Status resource manager

Status: **built 2026-12-14** (branch `qnx_native_ipc`), on the Pi's card since 2026-12-14 (image 2d36af6): started at boot, both files served; all 63
fault injection tests passed with it running ([report](../../docs/safety/results/injection_report_2026-12-14_native_ipc.md)). A process on the QNX host that shows the
system as files, through the QNX resource manager framework (`dispatch_*`, `resmgr_attach`, `iofunc_*`):

| File | What it holds |
|---|---|
| `/dev/sdv/vehicle` | the safety core's vehicle state region, in the lines `state_dump` prints (both use [`state_text.hpp`](../safety_core/state_text.hpp)) |
| `/dev/sdv/guardian` | what the [partition guardian](../guardian/README.md) has done: its restarts, the last reason, whether the guest is switched off |

`cat /dev/sdv/vehicle` on the Pi's console, or any program that opens the file, reads the live state; nothing else is needed on the reader's side.

- **A reader only.** Each read maps the region read-only, makes the text and unmaps it, so a restarted safety core or guardian is seen without restarting this
  process. Opening a file for writing is refused with `EROFS`, root included (the files' mode alone does not stop root).
- **The text is made on every read.** A reader that takes a file in several reads can see two moments joined; `cat` reads it at once.
- **Where it runs.** Started by the demonstration script (`qnx/hypervisor/host/demo.sh`) at the default priority, as root (attaching a path needs it). It is
  not part of the safety path: if it ends, the supervisor starts it again and nothing else notices.

`build.sh <out>` builds it for the Pi; the hypervisor's `build.sh` builds it with the safety programs and puts it in the host image.

**Checked on the Pi (2026-12-14), from RAM beside the running system:** both files listed as `-r--r--r--`; `cat /dev/sdv/vehicle` gave the same lines as
`state_dump`; reads of 16 bytes at a time gave the same 116 bytes as one read; `echo x > /dev/sdv/vehicle` as root was refused; the files were gone when the
process ended. The text is the same as `state_dump`'s: compared on the laptop on a full and an empty region, identical apart from the ages.
