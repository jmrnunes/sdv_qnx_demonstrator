# S01: QNX hypervisor on the Pi 4, and a first guest

Status: first guest boots, 2026-11-12. Open: stability, second guest, shared memory, Linux guest.
Risk register: R1 (hypervisor does not boot on the Pi 4, or the board cannot be recovered).

## Hypothesis

The QNX hypervisor in SDP 8.0 can be enabled on the Pi 4 by building a host image from the BSP's
own Pi 4 build file with the hypervisor switched on, and a QNX guest built from the SDP's
hypervisor guest BSP can then be started with `qvm`.

## Test

Hardware: Pi 4 with **2 GB of RAM** (the memory map shows 0 to 0x7fffffff, of which about 76 MB
belongs to the GPU), Ethernet, a USB-serial adapter on the UART header (115200 8N1), SD card.
Software, from the SDP on the build laptop: Pi 4 BSP (SVN 1032634), hypervisor guest BSP
(SVN 1018940), kernel (`procnto`) built 2026-06-05, `qvm` built 2026-08-07.

1. Build the host image. The BSP's stock Pi 4 build file is patched at build time (nothing from the
   BSP is copied into this repository): `-Q enable,el1-host` is added to the startup line (the
   host runs at EL1, because the Pi 4's CPU lacks the extensions for the other mode), and the host
   image gets `qvm`, `qvm-check`, `vpctl` and five virtual-device libraries. Source for the recipe:
   QNX's public Pi 4 sample (<https://gitlab.com/qnx/hypervisor/getting-started>) and the
   hypervisor user's guide
   (<https://www.qnx.com/developers/docs/8.0/com.qnx.doc.hypervisor.user/topic/config/hyp.html>).
2. Build the guest: unzip the guest BSP and run `make`; it produces a guest image (an ELF file) and
   a sample configuration. A minimal configuration of my own was used (name, 512 MB of RAM at
   0x80000000, one virtual CPU, the guest image, a console on the host's terminal, a watchdog).
3. Write a fresh SD card with one FAT partition (firmware files, `config.txt`, the host image),
   boot, check the hypervisor, start the guest.

The scripts are in [`qnx/hypervisor/`](../../qnx/hypervisor/README.md).

## Result

Observed on the Pi:

- The UART log shows "Enabling EL1 host hypervisor support" and the boot reaches a shell; the
  kernel's system page lists a hypervisor section (`virt:ARM`, flags 1); `qvm-check` exits 0.
- Ethernet comes up by DHCP and `sshd` runs; login works.
- **The first start of the guest failed** with
  `Unable to map guest memory for qnx800-guest-1.ifs: No such device or address`
  (exit status 64), at the configuration line that loads the guest image.
- **With the guest image kept out of the host image (problem 1 below) the guest boots**: the
  console shows `Welcome to QNX 8.0.0 on ARMv8_Foundation_Model !` and a prompt in the guest.
  Messages about a missing virtual console, network and block device appear because the minimal
  configuration does not define those devices; they are not faults.
- Checked end to end on 2026-11-12: a copy of `qnx/hypervisor/` in an empty folder, built with only
  the SDP environment, gave a host image and guest files; those, put on the card in the layout
  the SD card script uses, booted the guest. The SD card script itself has not been run with the
  final layout.

### Problems found and what solved them

| # | Problem | Cause | Solution | How we know |
|---|---|---|---|---|
| 1 | `qvm` refuses to load the guest image: "Unable to map guest memory ... No such device or address" | The guest image is an ELF file. When it is packed into the host image, the image builder rewrites the physical address in its header to the file's own position inside the host image (0x02301200 instead of 0x80000200 in the original). `qvm` places the guest by that address, which is not in the guest's RAM | Do not pack the guest image into the host image. Keep it, unchanged, on the SD card's FAT partition; a startup script in the host image mounts that partition on `/boot` and the guest runs from `/boot/guests/qnx-guest` | Every copy that came out of the host image failed (the packed file, a copy in RAM, a copy on the FAT partition); the original file, straight from the build, loaded from RAM and from the FAT partition and booted. The headers differ in that one field (compared byte by byte). **Why QNX's sample puts guests on a separate data partition was not checked**; this is the likely reason, not confirmed |
| 2 | `reboot` does not exist in the host image | The BSP's build file does not include it | `shutdown -b` | Pi rebooted with it |
| 3 | SSH warns that the host key changed after every boot | The image runs from RAM and generates new host keys at each boot | Use a throw-away known-hosts file for this board; never trust the key for anything else | Key differed between two boots |
| 4 | The Pi's address changed (192.168.1.3 earlier, .6 now) | DHCP lease, not a fixed address | Read it from the UART (`ifconfig genet0`) | Same MAC, new address |
| 5 | After the guest exited, the UART shell was gone | The image starts one shell on the console and does not restart it; the guest had been started in the foreground of that shell and its console was attached to it | Start the guest in the background with its output in a file; log in over SSH and use `su` for root when the shell is gone | Observed once |

### How problem 1 was narrowed (each line is a run on the Pi)

| Test | Outcome |
|---|---|
| Guest image packed in the host image; its copy in RAM; its copy on the FAT partition | the error in all three |
| Guest RAM 512 MB, then 128 MB | the error: size does not matter |
| Kernel module `gicv2` removed from the host image (QNX's sample does not load it) | the error; the module is not the cause. Whether removing it matters for anything else is **not tested** |
| No guest image, 64 MB of RAM, one CPU | `qvm` starts, no error: mapping guest RAM works |
| Raw load (headers ignored) of the packed copy at 0x80000000 | no error |
| ELF load of the packed copy, with or without an address | the error |
| ELF load of a copy straight from the laptop, with its alignment field changed from 0x200 to 0x1000 | no error (see the correction below) |
| ELF load of the original copy straight from the laptop, not changed | no error |
| Original copy on the FAT partition, full configuration | the guest boots |
| Clean build, guest on the FAT partition, host image without the guest | the guest boots |

**Correction, same day.** The first version of this study blamed the segment alignment (0x200,
smaller than a page) and "fixed" it by changing that field. The test behind it was confounded: the
changed file came straight from the laptop, so it also had the right physical address. The
unchanged original loads as well, so the alignment is irrelevant. The alignment explanation, and
the script that applied it, were removed.

Also looked at and not the cause: the kernel is in hypervisor mode (see above); the system page
has no `gicv`/`gich` entries, but the guest boots without them.

## Decision

Keep the recipe: patched stock build file with `-Q enable,el1-host`, minimal guest configuration,
guest files on the card's FAT partition and not inside the host image. Build steps are scripts in
`qnx/hypervisor/` (written fresh; the BSP and guest files are not copied, each builder uses their
own SDP).

## Superseded by

Nothing yet.

## Later test

- Leave a guest running for a long time and check the host and guest stay up.
- Start a second QNX guest and check the memory: the Pi has 2 GB, the host plus guests must fit.
- Shared memory between guests and between a guest and the host (risk R2/R3).
- A Linux guest (risk R2); its graphics and audio are not available through the hypervisor
  (no virtual GPU in the SDP), so the display stays with the host (risk R4).
- Run the SD card script with the final layout on a real card.
- Whether the image builder has an option to pack an ELF file without changing its address,
  which would allow guests inside the host image.
- Recovery after a hang with the debug probe (part of R1): not tested yet.
