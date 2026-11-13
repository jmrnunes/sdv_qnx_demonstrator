#!/bin/bash
# Fetch the two third-party pieces of the Linux guest from the Debian mirror: the arm64 kernel (a plain `Image`) and a
# static busybox. They are not stored in this repository. Both are checked against the SHA-256 in Debian's package
# index (fetched over HTTPS; the index's own signature is not checked here).
# Usage: fetch_linux_guest.sh <cache_dir>      -> <cache_dir>/Image, <cache_dir>/busybox, <cache_dir>/VERSIONS
# Needs: curl, xz, python3, dpkg-deb, sha256sum. The newest packages of Debian "stable" are taken; the pair this was
# tested with is kernel 6.12.107+deb13 and busybox-static 1:1.37.0-6+b9 (docs/studies/S05).
set -euo pipefail
OUT=$(realpath -m "${1:?cache directory}"); mkdir -p "$OUT"; cd "$OUT"
MIRROR=https://deb.debian.org/debian
curl -fsS "$MIRROR/dists/stable/main/binary-arm64/Packages.xz" | xz -dc > Packages
# the kernel meta package depends on the versioned image package; the unsigned build holds the same kernel without the
# Secure Boot signature wrapper
read -r KFILE KSHA KNAME BFILE BSHA BNAME < <(python3 - <<'PY'
import re
pk = {}
for blk in open("Packages").read().split("\n\n"):
    m = re.search(r"^Package: (.+)$", blk, re.M)
    if m: pk[m.group(1)] = blk
def f(blk, k): return re.search(r"^%s: (.+)$" % k, blk, re.M).group(1)
meta = pk["linux-image-arm64"]
real = re.search(r"linux-image-[0-9][^ ,()]*-arm64", f(meta, "Depends")).group(0)
k = pk[real + "-unsigned"]; b = pk["busybox-static"]
print(f(k, "Filename"), f(k, "SHA256"), real, f(b, "Filename"), f(b, "SHA256"), f(b, "Version").replace(" ", ""))
PY
)
for pair in "$KFILE $KSHA" "$BFILE $BSHA"; do
  set -- $pair; deb=$(basename "$1")
  [ -f "$deb" ] || curl -fsS -O "$MIRROR/$1"
  echo "$2  $deb" | sha256sum -c - >/dev/null || { echo "checksum mismatch for $deb"; exit 1; }
done
rm -rf kdeb bdeb; mkdir kdeb bdeb
dpkg-deb -x "$(basename "$KFILE")" kdeb; dpkg-deb -x "$(basename "$BFILE")" bdeb
cp kdeb/boot/vmlinuz-* Image; cp bdeb/usr/bin/busybox busybox
[ "$(xxd -s 56 -l 4 -p Image)" = 41524d64 ] || { echo "Image is not an arm64 boot image"; exit 1; }   # "ARMd" at offset 56
printf 'kernel %s (%s)\nbusybox-static %s\nmirror %s, fetched %s\n' "$KNAME" "$(basename "$KFILE")" "$BNAME" "$MIRROR" "$(date -u +%F)" > VERSIONS
cat VERSIONS; ls -la Image busybox
