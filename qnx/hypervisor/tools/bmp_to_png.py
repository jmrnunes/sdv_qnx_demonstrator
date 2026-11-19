#!/usr/bin/env python3
"""Convert a 32-bit BMP written by QNX's `screenshot` tool to a PNG, following the channel masks in the file's header.

    bmp_to_png.py <in.bmp> <out.png>

The image library does not accept every mask layout `screenshot` writes (for example with -format=bgrx8888), so the pixels are read here
from the masks in the file's header. The colours are taken as captured: on the Pi 4 under QNX 8.0 the capture shows exactly what the panel
shows. (An earlier version of this tool swapped red and blue, on the wrong belief that the tool had them backwards; the colours were wrong in
the UI code and on the panel, and the tool was right. See docs/studies/S08.)
Written for this project."""
import struct, sys
from PIL import Image

def read_bmp(path):
    d = open(path, "rb").read()
    if d[:2] != b"BM":
        raise SystemExit("not a BMP file")
    off, hdr = struct.unpack_from("<II", d, 10)
    w, h, planes, bpp, comp = struct.unpack_from("<iiHHI", d, 18)
    if bpp != 32:
        raise SystemExit("expected 32 bits per pixel, got %d" % bpp)
    masks = struct.unpack_from("<4I", d, 14 + 40) if comp == 3 else (0xFF0000, 0xFF00, 0xFF, 0)       # BI_BITFIELDS: R, G, B, A masks after the 40-byte header
    top_down = h < 0; h = abs(h)
    shifts = []
    for m in masks[:3]:
        if m == 0: raise SystemExit("empty colour mask")
        shifts.append((m & -m).bit_length() - 1)
    rows = []
    for y in range(h):
        sy = y if top_down else h - 1 - y
        row = d[off + sy * w * 4: off + (sy + 1) * w * 4]
        px = struct.unpack("<%dI" % w, row)
        rows.append(b"".join(bytes(((p & masks[0]) >> shifts[0], (p & masks[1]) >> shifts[1], (p & masks[2]) >> shifts[2])) for p in px))
    return Image.frombytes("RGB", (w, h), b"".join(rows)), masks

if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    img, masks = read_bmp(sys.argv[1])
    img.save(sys.argv[2])
    print("masks (R, G, B, A): " + ", ".join("0x%08x" % m for m in masks))
