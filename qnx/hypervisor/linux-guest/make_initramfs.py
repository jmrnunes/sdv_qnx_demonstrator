#!/usr/bin/env python3
"""Build a small Linux initramfs (gzip-compressed 'newc' cpio) without root rights.

    make_initramfs.py <busybox> <init_script> <out.cpio.gz> [name=file ...]

The archive holds /init (the given script), /bin/busybox (the given static busybox), empty /proc /sys /dev /tmp,
and the two device nodes the kernel needs before /init runs (/dev/console, /dev/null). cpio(1) cannot create
device nodes without root, which is why this is a script. Extra files can be added as path=file (e.g. bin/x=./x).
Written for this project (docs/studies/S05)."""
import gzip, os, stat, struct, sys

ents = []          # (path, mode, data, rdev_major, rdev_minor)

def add(path, mode, data=b"", rmaj=0, rmin=0):
    ents.append((path, mode, data, rmaj, rmin))

def newc(ino, path, mode, data, rmaj, rmin):
    name = path.encode() + b"\0"
    hdr = "070701" + "".join("%08X" % v for v in (
        ino, mode, 0, 0, 1, 0, len(data), 0, 0, rmaj, rmin, len(name), 0))
    out = hdr.encode() + name
    out += b"\0" * (-len(out) % 4)
    out += data
    out += b"\0" * (-len(data) % 4)
    return out

def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    busybox, init, out = sys.argv[1:4]
    for d in ("bin", "proc", "sys", "dev", "tmp", "etc", "music"):
        add(d, stat.S_IFDIR | 0o755)
    add("dev/console", stat.S_IFCHR | 0o600, rmaj=5, rmin=1)
    add("dev/null", stat.S_IFCHR | 0o666, rmaj=1, rmin=3)
    add("bin/busybox", stat.S_IFREG | 0o755, open(busybox, "rb").read())
    add("init", stat.S_IFREG | 0o755, open(init, "rb").read())
    for spec in sys.argv[4:]:
        path, src = spec.split("=", 1)
        add(path, stat.S_IFREG | 0o755, open(src, "rb").read())
    blob = b"".join(newc(i + 1, *e) for i, e in enumerate(ents))
    blob += newc(0, "TRAILER!!!", 0, b"", 0, 0)
    with gzip.GzipFile(out, "wb", mtime=0) as f:      # mtime 0: the same inputs give the same file
        f.write(blob)
    print("wrote %s: %d entries, %d bytes uncompressed" % (out, len(ents), len(blob)))

main()
