# QNX build files

Everything that builds the QNX side of the demonstrator from the SDP, so it can be rebuilt on any
machine that has a QNX SDP 8.0 and a licence. Nothing from the SDP or its BSPs is copied into this
repository: the scripts patch or use the builder's own installation.

| Folder | What it builds | State on 2026-12-03 |
|---|---|---|
| [safety_core/](safety_core/README.md) | the safety core: link input, frame rules, shared vehicle-state region, drive command, emergency braking, rear-steering stability control; a reader and a laptop test | starts at boot on the Pi; safety functions tried on injected data only |
| [core_watch/](core_watch/README.md) | the core watch: ends a safety core that has stopped commanding without ending | built 2026-12-03, starts at boot |
| [guardian/](guardian/README.md) | the partition guardian: restarts, and after too many switches off, a Linux guest that stops drawing or exceeds its processor budget | built 2026-12-03, started with the scene; since 2026-12-14 it also tells the auditor of each action by QNX message passing |
| [auditor/](auditor/README.md) | the auditor: a read-only observer of the core's region that records refusals, stale sources, mode changes and flaws | starts at boot, locked to one processor and not as root |
| [status_resmgr/](status_resmgr/README.md) | a resource manager: the vehicle state and the guardian's actions as read-only files, `/dev/sdv/vehicle` and `/dev/sdv/guardian` | built 2026-12-14, on the card, starts with the scene |
| [fault_agent/](fault_agent/README.md) | the test program that carries out the faults inside the Pi | development builds only |
| [pi_bridge/](pi_bridge/README.md) | a test program: the gateway's failsafe done on the Pi (remote to drive command to truck, read back), with the link measured | measured 2026-12-10, run by hand |
| [hypervisor/](hypervisor/README.md) | the Pi 4 hypervisor host image, the guests, the cluster and the infotainment, the SD card | boots into cluster and infotainment; the host image of the other three is built here |

`hypervisor/build.sh` builds all of it into the Pi's host image; `SDV_BUILD=development` adds the fault injection's test code. Each folder with a `build_selftest.sh`
or `build_live_selftest.sh` has checks that run on the build computer.
