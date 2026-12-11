# Hypervisor host for the Pi 4

Builds the QNX hypervisor host image for the Raspberry Pi 4 with everything that runs in it, the guests, and writes the SD card.
What was tried and what went wrong on the way is in the [studies](../../docs/studies/README.md), starting with
[S01](../../docs/studies/S01_hypervisor_boot_and_first_guest.md). State on 2026-12-02: the Pi starts by itself into the instrument cluster (host) and the
infotainment with touch and sound (Linux guest), with the safety core and the auditor ([the vehicle chain](#the-vehicle-chain-at-boot-hostvehicle_chainsh)).
Not verified: `write_sd_card.sh` with the final layout (the author's card is updated by copying a new host image onto it), and a run longer than 5 h 42 min.

## What you need

- A QNX SDP 8.0 with the Raspberry Pi 4 BSP, the hypervisor guest BSP (both as zip files in `<sdp>/bsp`)
  and the hypervisor package (`qvm` in the SDP's target tree). Built and tested with the Pi 4 BSP
  SVN 1032634, the guest BSP SVN 1018940 and the SDP's `qvm` built 2026-08-07.
- The quickstart image in the SDP, unpacked (`<sdp>/images/rpi4`, run `unpack_rpi4_image.sh` there,
  about 12 GB): only the Pi firmware files and `config.txt` are taken from it.
- A Linux machine with `unzip`, `make`, `sfdisk`, `partprobe`, `mkfs.vfat`, `wipefs`, `lsblk` and root
  rights (for the SD card only).
- A Pi 4 with a UART adapter on the header pins (115200 8N1) is recommended: the host image runs one
  shell on that console.

## Build

```
source <sdp>/qnxsdp-env.sh
./build.sh                  # output in build/ (ignored by git)
SDV_BUILD=development ./build.sh   # the same with the fault injection's test code on the Pi
```

The default is a **production** build, without any test code. A **development** build compiles the fault injection's hooks into the safety core and adds the fault
agent ([qnx/fault_agent](../fault_agent/README.md)) to the image; the tests that need a fault inside the Pi run only against it.

This unzips both BSPs under `build/`, runs `make` in each, and calls `make_host_ifs.sh`, which patches
the BSP's own Pi 4 build file (hypervisor switched on in startup, `qvm`, the virtual devices, a startup
script that mounts the SD card's FAT partition on `/boot`, the display driver and Screen with a two-panel
configuration, and the test reader `shm_host`) and builds `build/host/ifs-rpi4-hyp.bin`. The guest image from the guest BSP and `guests/qnx-guest/guest1.qvmconf`
(a minimal configuration written for this project) are collected, unchanged, in `build/guest/`. A second guest
image, `qnx800-shm.ifs` with `guest_shm.qvmconf`, is the same guest with the shared-memory test program added and
started at boot (`make_guest_ifs.sh`, programs in `tests/`).

The guest image must **not** be packed into the host image: the image builder rewrites the address in
its ELF header and `qvm` then cannot load it (S01, problem 1).

## Write the SD card

Destroys everything on the card. Check the device name twice; the script refuses anything that is not a
removable device of 8 to 130 GB, is mounted, or is the root disk, and does a dry run unless `--yes` is given.

```
sudo QSTI_IMG=<sdp>/images/rpi4/rpi4/rpi4.img ./write_sd_card.sh /dev/sdX          # dry run
sudo QSTI_IMG=<sdp>/images/rpi4/rpi4/rpi4.img ./write_sd_card.sh /dev/sdX --yes
```

The card gets one FAT partition: the Pi firmware files, `config.txt`, the host image as `qnx_sdp.ifs`, and
`guests/qnx-guest/` with the `.ifs` and `.qvmconf` files from `build/guest/` (both guest images and their
configurations).

## Run the guest

Boot the Pi. On the UART (or over SSH with `su`, user `qnxuser`; the SDP's documented default
credentials apply to this image) start the guest in the background, so the console shell survives:

```
cd /boot/guests/qnx-guest
qvm @guest1.qvmconf > /tmp/guest.log 2>&1 < /dev/null &
```

The guest's console output is in `/tmp/guest.log`; it ends with the prompt `[armv8 guest QNX 8.x guest 1]%`.
The host's address comes from DHCP; read it with `ifconfig genet0` on the UART. The host key and the address
can change at every boot. There is no `reboot` command in this image: use `shutdown -b`.

## Shared-memory frame test (S04)

Starts the shared-memory test guest and, in the host, a reader that checks the frames the guest writes
(1280 x 800, 60 frames per second, two slots). Start the reader first; it waits for the region. The reader is in
the host image (`/bin/shm_host`); the guest runs the writer by itself at boot for 30 s.

```
(shm_host QVMSHM-fb0 25 > /tmp/host.log 2>&1 &)
cd /boot/guests/qnx-guest && (qvm @guest_shm.qvmconf > /tmp/guest.log 2>&1 < /dev/null &)
sleep 40; cat /tmp/host.log; grep "guest" /tmp/guest.log
```

Graphics: Screen and the display driver start from `/scripts/graphics_start.sh` at boot. Run as root, e.g.
`LD_LIBRARY_PATH=/proc/boot:/usr/lib/graphics/drm-rpi5 gles2-gears -display=1` (display 1 is the 10.1 inch panel on
HDMI-A-1, display 2 the 7 inch panel on HDMI-A-2). As `qnxuser` it crashes: the graphics device files belong to
group 36.

Show the guest's frames on the 10.1 inch panel (the picture guest, `guest_shm_show.qvmconf`, draws colour bars and a
moving box for 15 minutes; the viewer is in the host image). Run as root, detached, because the processes end with
the SSH session otherwise:

```
export LD_LIBRARY_PATH=/proc/boot:/usr/lib/graphics/drm-rpi5
nohup shm_show QVMSHM-fb0 0 300 > /tmp/show.log 2>&1 < /dev/null &              # display index 0 = 10.1 inch
nohup gles2-gears -display=2 > /tmp/gears.log 2>&1 < /dev/null &                 # stand-in for the cluster, 7 inch
cd /boot/guests/qnx-guest && nohup qvm @guest_shm_show.qvmconf > /tmp/guest.log 2>&1 < /dev/null &
```

If no frame arrives for 0.5 s the viewer shows a dark red picture with a white cross, and it opens the region again by
name every 0.5 s until a new guest's frames appear. Stop a guest with `slay -f qvm` (without `-f` it asks).

## What Linux is told of the vehicle (since 2026-12-03)

The guest has no way to the safety core's data. `host/vehicle_view.cpp` reads it, read-only, and copies the vehicle's accelerations, pitch and roll into a region
the guest made (`tests/shm_vehicle.h`), every 5 ms (for the rear steering's delay; it was 30 times a second); data older than 0.5 s is not passed on, and the attitude screen then says there is none. The vehicle
sends no heading, so the screen shows none. The signs of roll and pitch are not decided; today roll is drawn positive right side down and pitch positive nose up ([link_frame.md](../../docs/architecture/link_frame.md));
the injector board's simulated vehicle makes both up with a simple body that leans under its accelerations. The cluster shows what the safety functions do: an AEB and an ESC telltale, lit while the function acts and struck through while it
cannot (since 2026-12-04 blinking while it acts or is about to, [driver warnings](../../docs/architecture/driver_warnings.md)), with a message.

## What Linux may ask for: cruise control (since 2026-12-05)

The infotainment writes one word into its region (off, on or a set speed). `host/vehicle_view.cpp` passes on only a new word of a known kind, at most five a
second (`host/cruise_proposals.hpp`), into an object that the safety core reads; the core decides ([cruise control](../../docs/architecture/cruise_control.md)).

## Driver warnings (since 2026-12-04)

`host/warning_player` reads the safety core's region, read-only, and sounds the warnings of [driver_warnings.md](../../docs/architecture/driver_warnings.md) through
a player of its own on `io-snd`'s mixer; while one sounds it has `audio_sink` play the music low, and ends `audio_sink` if that fails. The cluster's telltales
follow the same rules (`host/driver_warnings.*`). `host/demo.sh` starts it with the sound, after the scene; its log is `/tmp/warning.log`. Checked on the laptop
by `host/build_live_selftest.sh`, which writes the sounds to `$WAV_DIR` as raw 44.1 kHz stereo if that is set.

## The Logs application (development builds, since 2026-12-03)

`host/log_view.cpp` follows the auditor's record (`/tmp/auditor.log`) and writes it, as short lines with a colour (`host/log_board.hpp`), into a second region the
guest makes (`tests/shm_log.h`); the guest's Logs application shows them ([infotainment design](../../docs/architecture/infotainment_design.md)). One way, like
the vehicle's motion above. A restarted guest gets the kept lines again. Only `SDV_BUILD=development` builds it: a production image has no `log_view` and a
production guest no Logs application. `build.sh` and `linux-guest/make_linux_guest.sh` must be run with the same `SDV_BUILD`; the second refuses a user interface
built the other way. Since 2026-12-04 the application also has buttons that ask for the fault injection ([fault injection](../../docs/architecture/fault_injection.md#run-and-stress-from-the-infotainment-2026-12-04)). Since 2026-12-05 a single message
lost outside a test is only counted, under the lines (`host/log_board.hpp`). Checked on the laptop by `host/build_live_selftest.sh`.

## The safety path's processor (since 2026-12-03)

Processor 3 is the safety path's: the safety core, the gateway's serial driver and the USB stack run there. The screens, the cluster, the guest, the sound, the
auditor and the fault agent are kept to processors 0 to 2, a cluster declared to the start-up program (`-c others:0x7`; QNX 8 binds a program to one processor,
to all, or to a declared cluster). The USB stack and the serial driver run at priority 52, above the core: below it, a program busy just under the core stopped
the gateway's data for as long as it ran. `make_host_ifs.sh` and `host/vehicle_chain.sh` set all of this. What it does not cover: a program that moves itself to
processor 3, the system services that the BSP starts and anything started from a remote login, which are not restricted, and a driver on processor 3 that runs
away. Measured effects: [fault_injection.md](../../docs/architecture/fault_injection.md).

## The vehicle chain at boot (`host/vehicle_chain.sh`)

`build.sh` puts `safety_core`, `state_dump`, `auditor` and `devc-serusb` into the host image, and the startup script runs `host/vehicle_chain.sh` as soon as the SD card is
mounted, before the screens and independently of them. It starts the serial driver for the radio gateway and starts it again if its process is gone (since 2026-12-03), the safety core whenever `/dev/serusb1` exists, and the
auditor; it starts the core again as soon as it exits (after a second if it had run for less than 5 s) and the auditor a second after it exits (in a development
image also the fault agent). The cluster starts in live mode: it shows what the core publishes, and NO LINK until there is
something to show.

| What | Where |
|---|---|
| Starts and exits | `/tmp/chain.log` |
| The core's counters, the serial driver | `/tmp/safety_core.log`, `/tmp/serusb.log` |
| The auditor's record, its errors | `/tmp/auditor.log`, `/tmp/auditor.out` |
| The fault agent's record (development image) | `/tmp/fault_agent.log` |
| Flaw files, one directory per boot | `/boot/flaws/boot_<n>/` on the card |
| Priorities | core watch 53, serial driver and USB stack 52, safety core 50, auditor 40, cluster 25 |
| The core watch's record | `/tmp/core_watch.log` ([core_watch](../core_watch/README.md)) |
| The partition guardian's record | `/tmp/guardian.log`; it replaced the scene script's watchdog on 2026-12-03 ([guardian](../guardian/README.md)) |
| The auditor's limits | locked to processor 2, user and group 60 ([auditor.md](../../docs/architecture/auditor.md)) |

Switches: a file `/boot/no-vehicle` on the card turns the chain off; `cluster_MODE=` (empty) in `/boot/demo.local` gives the cluster random data that needs no
vehicle; `/tmp/chain.stop` stops the supervisors once their processes exit. Everything the chain starts runs as root except the auditor.

Programs put into `/tmp/dev` are used before the image's, but a shell remembers where it found a program: to use them in a running system, start the script
again (a copy without its `devc-serusb` line, after `/tmp/chain.stop` has stopped the running one), as was done for the development programs on 2026-11-28.

Automatic restart is a convenience of this demonstrator: a restarted core begins with an empty state, and is in its safe state for 1 s if any input is not yet there at its first decision. It is not the
reaction of the safety concept to a lost core, in which the gateway tells the vehicle to follow the remote; that is not built.

Tried on the Pi:

- **2026-12-02, development image copied to the card over SSH and booted from it:** the core, the auditor and the fault agent started by themselves, the auditor as user 60 on
  processor 3; one run of all 46 fault injection tests gave 38 passes and 8 failures, the auditor wrote flaw files to the card, and with the auditor made to run away test 40
  still passed.
- **2026-11-26, from its memory disk, on the previous image**, with the gateway on a USB port in its simulation build: the script started the three programs, the core was
  in its normal mode within seconds, the cluster in live mode read the region, and a killed core was started again within a second (the auditor wrote the flaw file).
- **2026-11-26, same setup, the gateway unplugged and plugged in again:** the core exited when the port disappeared and was started again when it came back (10 s after
  the exit, the time unplugged included), in its normal mode, about 51 frames a second, none missing. The auditor reported flaws that were not there
  (`qnx/auditor/README.md`).
- **2026-11-27, start from the card with the gateway plugged in**, read 3 h 8 min after the boot: the auditor and the core had started 6 s and 7 s after the boot, with no
  restart of either since. The core was in its normal mode: 577,757 frames accepted, none missing, 226,555 commands sent, none failed, and 52 frames refused (`bad encoding`),
  all counted before its first status line and none after (cause not checked). The auditor had written no flaw file. The cluster, the viewer, the Linux guest and
  `audio_sink` were running, with no exit in `/tmp/demo.log` (what the screens showed and whether sound came out were not checked from the logs). 1069 MB of 2048 MB
  were free. Read again at 5 h 42 min: 1,046,559 frames accepted, none missing, still no restart, no further refusal and no flaw file.
- **2026-11-27, a second start from the card, with the auditor fixed and the gateway unplugged during the boot:** the core was started only when the port appeared, 22 s after
  the boot. The gateway was then unplugged and plugged in again twice, 25 s and 47 min after the boot: each time the core exited and was started again when the port came
  back (8 s and 11 s later, the time unplugged included), with no frames missing. The auditor reported no counter going backwards.

Frame rates in the first run from the card: the viewer logged 29.5 to 30.6 (the guest draws 30). The cluster, in live mode, logged a mean of 56.5 and a lowest value of
30.0, with 651 of 5614 values below 50, in every part of the run; not investigated. Not tried: a run longer than 5 h 42 min.

## Crude cluster, Linux infotainment and touch (S06)

`build.sh` also builds `ui/`: `cluster_app` for the QNX host, a native `selftest` that draws the cluster scene into an image file on the
laptop, and, from `ui/guest/` (C++17, S12), `lx_ui` for the Linux guest and a native `infotainment_selftest` for the infotainment scenes.
`lx_ui` needs the aarch64 Linux C++ cross compiler (Ubuntu: `sudo apt install g++-aarch64-linux-gnu`); without it the step says so and skips
`lx_ui`. Put `lx_ui` into the Linux guest with `linux-guest/make_linux_guest.sh <cache> <out> <ui_dir>`; its `init` starts it
(`lx_ui <factory-hex> <frames-name> <touch-name> <seconds> <fps> [full] [verify] [track=<file.mp3|file.wav>] [autoplay]`, see the head of `ui/guest/lx_ui.cpp`).
The sound goes through `host/audio_sink` on the host (S11; built with the other host programs by `host/build_host.sh`: `cluster_app`, `shm_show`, `shm_latest`, `audio_sink`, `warning_player`, C++, S12). `host/demo.sh` starts `io-snd`, `warning_player` and `audio_sink` at boot, after the scene.

On the Pi, as root and detached (the processes end with the SSH session otherwise), after `shm_*` regions were removed with
`rm -f /dev/shmem/QVMSHM-*` and with the Linux guest's device tree made as in `linux-guest/README.md`:

```
export LD_LIBRARY_PATH=/proc/boot:/usr/lib/graphics/drm-rpi5
nohup cluster_app 1 900 > /tmp/cluster.log 2>&1 < /dev/null &                      # 7 inch panel (display index 1)
nohup shm_show QVMSHM-lxfb 0 900 QVMSHM-lxtouch > /tmp/show.log 2>&1 < /dev/null &  # 10.1 inch panel, with touch
cd /boot/guests/linux-guest && nohup qvm @run.qvmconf set fdt-merge-strategy replace > /tmp/linux.log 2>&1 < /dev/null &
```

The host image starts `io-hid` and `mtouch` itself. `touch_probe <display> <seconds>` prints the events a window receives.

## Tools for polishing the screens (S08)

- `tools/panel_screenshot.sh <pi> <1|2> <out.png>`: a screenshot of the 10.1 inch (1) or the 7 inch (2) panel, as Screen composes it,
  saved as a PNG here. Uses the SDP's `screenshot` tool, which the host image carries; it must run as root, so the script asks for the
  Pi's passwords. `tools/bmp_to_png.py` reads the tool's BMP (the image library cannot read every layout it writes); the colours are as captured, and they
  are what the panel shows (S08: an earlier version of this tool swapped red and blue because of a mistake of mine in the pixel macro).
- `tools/push_cluster.sh <pi> <cluster_app>`: put a freshly built `cluster_app` on the running Pi and restart the cluster, without a rebuild
  or a reboot. The supervisor runs programs in `/tmp/dev` before the ones in the image; the file is in RAM and disappears at a reboot.
- `ui/selftest`: draws both scenes to image files on the build machine, for a first look.
- Frame rate of the Linux UI: `lxfps=N` on the kernel command line in `guests/linux-guest/linux_guest.qvmconf` (default 30).
- File transfers to and from the Pi: use `ssh ... cat file` rather than `scp`; `scp` stalled on files from a few hundred KB up on this image.

