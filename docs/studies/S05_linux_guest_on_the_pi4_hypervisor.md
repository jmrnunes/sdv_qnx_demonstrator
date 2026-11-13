# S05: a Linux guest on the Pi 4 hypervisor host

Status: **a Linux guest boots and uses the shared-memory device** (2026-11-12 to 13), after a workaround for the
interrupt controller. Open: bulk accesses to the shared region, a disk root filesystem, networking, graphics, long runs.
Risk register: R2 (a Linux guest cannot read the shared region), and the plan's Linux infotainment guest.

## Hypothesis

A plain arm64 Linux kernel and a small initramfs can run as a guest under `qvm` on the Pi 4, using the device
tree that `qvm` generates for ARM guests, with the same virtual console and shared-memory device as the QNX guests.

## Test

- Sources (not stored in the repository, fetched at build time): Debian 13 ("trixie") arm64 kernel package
  `linux-image-6.12.107+deb13-arm64-unsigned` (the `vmlinuz` inside it is a plain arm64 `Image`) and
  `busybox-static`, both from the Debian mirror; the package checksums were compared with the ones in Debian's
  package index (over HTTPS; the index signature was not checked).
- `qnx/hypervisor/linux-guest/make_initramfs.py` builds a gzip `newc` cpio archive with `/init`, `busybox` and the two
  device nodes the kernel needs (no root rights); `init` mounts the pseudo filesystems, prints what it sees and reads
  the shared-memory device's signature with `busybox devmem`.
- `guests/linux-guest/linux_guest.qvmconf`: 512 MB at 0x80000000, one CPU, `load Image`, `initrd load`, a `cmdline`
  for the PL011 console, the virtual PL011 and the shmem vdev at the addresses used for the QNX guests.
- Documentation used: the `qvm` usage text of the SDP (`fdt generate` is the default for ARM guests; `load`
  recognises Linux boot images; `initrd load`, `cmdline`), and QNX's guide "Building Linux and Android guests".
  QNX's public example for Linux guests is x86 only.

## Result

| Step | Observed |
|---|---|
| `cmdline` with two words on the next line | `Unknown option 'earlycon=...'`: the option takes one token; a quoted string works (the x86 example in QNX's repository quotes it too) |
| `qvm ... set fdt-dump-file <file> dryrun` | works; the generated device tree has a GICv3 (`arm,gic-v3` at 0x2f000000), the timer, PSCI, one CPU, the memory, the PL011 at 0x1c090000, the `chosen` node with the command line and the initramfs, and the shared-memory device as `qnx,guest_shm@1c050000`. `qvm` also prints "GICv3: using memory-mapped interface, full software emulation not supported" |
| Boot | the kernel starts, prints its banner and runs up to the interrupt controller ("GICv3: 988 SPIs implemented"), then stops with "Internal error: Oops - Undefined instruction" in `gic_cpu_sys_reg_enable` and "Kernel panic - not syncing: Attempted to kill the idle task" |

First attempt, with the tree as `qvm` generated it: the instruction that faults (code `d538cca0`, decoded by hand) is a
read of the system register `ICC_SRE_EL1`, which belongs to the GICv3 CPU interface. The Pi 4's own boot log says
"GICv2 cpu interface".

My reading, an inference and not a verified cause: the guest is given a GICv3, `qvm` runs it over the Pi's GICv2 without
emulating the GICv3 system registers (that is what its message appears to say), and Linux's GICv3 driver has no
mode without those registers, so it faults. The QNX guest is not affected; it boots on the same host.

What was not found: any option to give a guest a GICv2, or any statement in QNX's public documentation about
GIC versions for guests (the supported-guests page and the guide chapter do not mention them; the release notes need a
login). QNX's Pi 4 sample repository mentions a Linux guest but only points to a Yocto build of a large reference
image and an x86 example file.

### The workaround, and where it came from

The stock kernel needs a GICv2 description. The way round (rewrite the interrupt controller node of the generated
tree as a GIC-400 and tell `qvm` to use the rewritten tree) came from earlier private notes of the project author, not
from QNX's documentation; the idea was not found in any public source. What was checked here, on the Pi:

- `qvm`'s own generated tree already lists a third register region of the interrupt controller, 8 KB at
  0x2c000000, which is the size of a GICv2 memory-mapped CPU interface (the first region, 0x2f000000, is the
  distributor, the second a redistributor). `fdt.py gicv2` takes both addresses from the tree it is given.
- With the node rewritten (compatible `arm,gic-400`, distributor 0x2f000000 / 4 KB, CPU interface 0x2c000000 / 8 KB) and
  the tree loaded with `fdt load` and `set fdt-merge-strategy replace`, the kernel gets past the interrupt controller
  and runs `/init`.
- A small device-tree file in my own simple overlay format (only that node, `fdt-merge-strategy` at its default) had
  **no effect**: the guest faulted as before. `qvm`'s overlay format was not looked into, so the full replacement is used.
- The tree depends on the configuration and on the initramfs size, so it is generated on the Pi (`qvm ... set
  fdt-dump-file ... dryrun`), rewritten on the laptop, and loaded; see `qnx/hypervisor/linux-guest/README.md`.

### Result after the workaround

Checked twice: first with files from my working folder, then with files built from a clean copy of `qnx/` (empty
folder, `fetch_linux_guest.sh` and `make_linux_guest.sh`; the kernel image was byte for byte the same).

| What | Observed |
|---|---|
| Boot | `Run /init as init process`, then the guest prints its kernel (6.12.107, aarch64), 1 CPU, 478 MB of memory |
| Factory page, read with `busybox devmem` through `/dev/mem` | signature 0x4D534732474D5651, equal to `GUEST_SHM_SIGNATURE` in `guest_shm.h` |
| Create a region from Linux (name and size written to the factory page) | status 0; the region appears on the QNX host as `/dev/shmem/QVMSHM-lnx0`, 17 pages (16 plus the control page); the control page is at guest-physical 0x1000 |
| Scalar writes and read-backs in the region, 64, 32, 16 and 8 bits | all read back equal; the QNX host reads the same bytes at offset 0x1000 of its view (`88 77 66 55 44 33 22 11 a5 a5 a5 a5 ef be 5a`) |
| A 4 KB write with `dd` to `/dev/mem` | `dd: /dev/mem: Bad address`, nothing written. This is the kernel's read/write path for `/dev/mem`, not a test of bulk access through a mapping; that was **not tested** (it needs a compiled program and this laptop has no aarch64 Linux compiler) |

So for R2: a Linux guest can read the factory registers and read and write the region with scalar accesses through
a mapping (`devmem` maps the page), and the host sees them. Whether bulk or vectorised accesses through a mapping
fault is still open. STRICT_DEVMEM is enabled in this kernel and did not block the access (the region and the
factory page are not RAM and no driver claims them).

### Linux and QNX guests at the same time (2026-11-13, one run of about 40 s)

Both guests were started together: the QNX picture guest (frames at 60 per second into shared memory, shown by the host
viewer on the 10.1 inch panel), the Linux guest (booting and running the experiment above), and `gles2-gears` on the
7 inch panel. Each guest has 512 MB and one CPU; each created its own region (`QVMSHM-fb0`, `QVMSHM-lnx0`).

| What | Observed |
|---|---|
| Linux guest | booted and ran the whole experiment, same results as alone |
| QNX guest | wrote frames at 60 per second; lowest 5 s interval 57.5 |
| Viewer on the 10.1 inch panel | lowest 5 s interval 48.5 frames per second (while Linux booted), 60 afterwards; 50 frames skipped by the end of the Linux boot |
| Gears on the 7 inch panel | lowest 5 s interval 50.3, others 57 to 60 |
| Host free memory | 1619 MB before, 548 MB with both guests running, of 2048 MB |

So both run together with a visible but short dip while Linux boots. Not tested: a longer run, load from both guests
at once after boot, a third guest (548 MB free would not hold another 512 MB guest with margin), and whether the
Linux guest could write frames at the same time.

## Decision

Linux guests run on this host with the interrupt controller workaround; the Linux infotainment guest stays in the
plan. Kept: Debian's stock kernel and busybox, fetched at build time (not stored), a tiny initramfs, and the
device-tree step on the Pi. An earlier version of this study recommended giving up on Linux; that was premature.

## Superseded by

Nothing yet.

## Later test

- Bulk and vectorised accesses to the shared region through a mapping (a program compiled for aarch64 Linux).
- Frames written from Linux into the shared region and shown by the host viewer (S04), and the achievable rate.
- Whether `qvm` has a way to present a GICv2 to a guest without rewriting the tree.
- A disk root filesystem, virtio networking, a second CPU.
