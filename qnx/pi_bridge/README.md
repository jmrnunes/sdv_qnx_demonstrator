# Pi bridge (test program)

Status: **measured 2026-12-10, a successful test** ([S17](../../docs/studies/S17_trio_redo.md#the-pi-bridge-the-link-measured-on-the-pi-without-the-core-2026-12-10)).
A small program on the Pi's QNX hypervisor host that does the gateway's failsafe job from the Pi side, and nothing else: no safety core, no shared region.

- It opens the gateway ESP32's USB port raw (8N1, no echo, no translation; 921600 baud by default) and decodes the link frames.
- On each remote frame (unit 2, type 3) it builds at once the drive command (unit 3, type 4) with the gateway's own mapping,
  [failsafe_relay](../../esp32/common/failsafe_relay.hpp), error code 0, and writes it to the gateway, which puts it on the air for the truck.
- It reads the truck's frames (unit 1) and the gateway's status (type 16) back.
- Once a second and at the end it prints, per sender: frames, missing (counter gaps), the longest gap, and the worst extra delay (arrival minus the sender's
  timestamp, above the smallest seen: the clocks are not synchronised, so only a varying delay shows). Also the commands written, failed writes, the longest
  write, the longest time from a remote frame to its command written, the round trip on a steering change (to the truck's applied front angle), and the
  gateway's counters.

It was written to find out whether the Pi's side (the hypervisor host, its USB driver) adds latency or loses frames. It does not: the loss and the seconds
of delay seen with the safety core in its place come from the core's handling of the link, not from the platform.

`build.sh <out>` builds it. Run on the Pi as root, with the safety core stopped (it takes the same port):
`pi_bridge /dev/serusb1 60` (port, seconds, optional baud).
