# Linux guest for the Pi 4 hypervisor host

Status: boots and runs the shared-memory experiment (2026-11-12, [S05](../../../docs/studies/S05_linux_guest_on_the_pi4_hypervisor.md)).
Not verified: a root filesystem on a disk, networking, graphics, long runs.

The kernel and busybox are third-party and are not stored here; `fetch_linux_guest.sh` takes them from the Debian
mirror and checks their checksums. Debian's kernel is GPL-2.0, busybox GPL-2.0; their source is available from Debian.

## Build

```
./fetch_linux_guest.sh  <cache_dir>                   # Image + busybox (needs the network)
./make_linux_guest.sh   <cache_dir> <out_dir>         # out_dir: Image, initramfs.cpio.gz, linux_guest.qvmconf
```

`make_initramfs.py` builds the initramfs without root rights; `init` is its first process and runs the experiment.

With `SDV_BUILD=development ./make_linux_guest.sh ...` the guest also holds `fault_hook`, its part of [fault injection](../../../docs/architecture/fault_injection.md)
tests 60 and 64; without it the guest has no test code, and those tests are reported as not run. The user interface comes from `../build.sh`, which must have
run with the same `SDV_BUILD` (a development one has the Logs application); the script refuses a mismatch.

## The device tree (needs the Pi)

`qvm` generates the guest's device tree itself, but it describes a GICv3 interrupt controller and the Pi 4 has a GICv2:
the stock kernel then stops with an undefined-instruction fault (S05). `fdt.py` rewrites that one node (to a GIC-400 with
the distributor and the memory-mapped CPU interface that `qvm` lists in its own tree), and `qvm` is told to use the
rewritten tree instead of its own. The tree depends on the configuration (and on the size of the initramfs), so it is
made on the Pi, once per change:

```
# on the Pi, as root, in the folder with the guest files:
qvm @linux_guest.qvmconf set fdt-dump-file /tmp/gen.dtb dryrun
# copy /tmp/gen.dtb to the laptop, then:
python3 fdt.py gicv2 gen.dtb gen-v2.dtb
# copy gen-v2.dtb into the guest folder on the Pi, add the line "fdt load gen-v2.dtb" after "load Image" in a copy of
# the configuration (run.qvmconf), and start the guest:
qvm @run.qvmconf set fdt-merge-strategy replace > /tmp/linux.log 2>&1 < /dev/null &
```

The console output is in `/tmp/linux.log`; the experiment's lines start with `R2:`. `python3 fdt.py dump x.dtb` prints a tree.
