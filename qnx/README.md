# QNX build files

Everything that builds the QNX side of the demonstrator from the SDP, so it can be rebuilt on any
machine that has a QNX SDP 8.0 and a licence. Nothing from the SDP or its BSPs is copied into this
repository: the scripts patch or use the builder's own installation.

| Folder | What it builds | Status |
|---|---|---|
| [safety_core/](safety_core/README.md) | The safety core, version 1 (receive path): link input, frame rules, shared vehicle-state region, a reader, a laptop test | first version 2026-11-22, run by hand on the Pi |
| [hypervisor/](hypervisor/README.md) | The Pi 4 hypervisor host image, the first QNX guest, and the SD card | first guest boots (2026-11-12), see [S01](../docs/studies/S01_hypervisor_boot_and_first_guest.md) |
