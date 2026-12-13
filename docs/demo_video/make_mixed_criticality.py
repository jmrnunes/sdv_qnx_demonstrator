#!/usr/bin/env python3
"""Makes the small overlay for the rear-steering scene of the video: the infotainment guest proposes the rear angle, the safety core decides (mixed criticality).

Writes mixed_criticality_2x1.png (1800 x 900), mixed_criticality_23x10.png (1800 x 783, 2.3 : 1) and mixed_criticality_3x1.png (1800 x 600), the same letters
with less room between the rows, and mixed_criticality_16x9.png (1600 x 900): a dark, slightly see-through panel, to be put over the footage.
Colours as in make_architecture_diagram.py. What the boxes say is what the code does (docs/architecture/rear_steering.md): the infotainment's application computes
the angle, the core applies it only while it is recent and within the servo's range, the stability control overrides it, and otherwise the rear goes back
to the centre. The video names no third-party product (the rules), so the guest is called the infotainment guest, not by its operating system. Needs Pillow and the Liberation Sans fonts (Debian/Ubuntu: fonts-liberation). Usage: python3 make_mixed_criticality.py [out_dir]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONTS = Path("/usr/share/fonts/truetype/liberation")
BG = (11, 16, 32, 215)          # see-through, so the footage shows a little
TEXT = (234, 240, 246, 255)
MUTED = (159, 179, 200, 255)
GUEST = dict(fill=(58, 36, 96, 255), line=(195, 155, 240, 255))
HYPERVISOR = (59, 130, 196, 255)
CORE = dict(fill=(138, 42, 20, 255), line=(255, 138, 92, 255))
WHEELS = dict(fill=(21, 51, 37, 255), line=(76, 195, 138, 255))


def font(size, bold=False):
    return ImageFont.truetype(str(FONTS / ("LiberationSans-Bold.ttf" if bold else "LiberationSans-Regular.ttf")), size)


def box(d, x, y, w, h, style, title, kind, lines, s, title_pt=54):
    """A rounded box: a bold title, a line saying what kind of part it is, then plain lines, all centred."""
    d.rounded_rectangle((x, y, x + w, y + h), radius=int(22 * s), fill=style["fill"], outline=style["line"], width=max(4, int(5 * s)))
    rows = [(t, font(int(title_pt * s), True), TEXT, int((title_pt + 10) * s)) for t in title]
    rows += [(kind, font(int(36 * s), True), style["line"], int(66 * s))]
    rows += [(t, font(int(40 * s)), TEXT, int(50 * s)) for t in lines]
    total = sum(r[3] for r in rows)
    ty = y + (h - total) // 2
    for text, f, colour, step in rows:
        d.text((x + w // 2, ty), text, font=f, fill=colour, anchor="ma")
        ty += step


def arrow(d, x0, x1, y, colour, s, dashed=False):
    width = max(4, int(6 * s))
    if dashed:
        step = int(22 * s)
        x = x0
        while x < x1 - int(30 * s):
            d.line((x, y, min(x + step * 0.6, x1 - int(30 * s)), y), fill=colour, width=width)
            x += step
    else:
        d.line((x0, y, x1 - int(24 * s), y), fill=colour, width=width)
    head = int(26 * s)
    d.polygon([(x1, y), (x1 - head, y - head * 0.6), (x1 - head, y + head * 0.6)], fill=colour)


def make(width, height, path, rows=(40, 124, 225, 480, 40)):
    """rows: the title's and the subtitle's top, the boxes' top and height, and the gap to the hypervisor's label; a lower image
    gets them closer together, and the letters keep their size."""
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    s = 1.0                                  # the letters' scale: the same in every image
    d.rounded_rectangle((0, 0, width - 1, height - 1), radius=int(32 * s), fill=BG)
    margin = int(44 * s)
    title_y, subtitle_y, top, h, label_gap = rows
    d.text((width // 2, int(title_y * s)), "The infotainment proposes, the safety core decides", font=font(int(56 * s), True), fill=TEXT, anchor="ma")
    d.text((width // 2, int(subtitle_y * s)), "mixed criticality on one board", font=font(int(42 * s)), fill=MUTED, anchor="ma")

    top = int(top * s)
    h = int(h * s)
    gap = int(170 * s)                       # room for the arrows
    wheels_w = int(330 * s)
    left_w = int((width - 2 * margin - 2 * gap - wheels_w) * 0.45)
    core_w = width - 2 * margin - 2 * gap - wheels_w - left_w
    lx = margin
    cx = lx + left_w + gap
    wx = cx + core_w + gap

    box(d, lx, top, left_w, h, GUEST, ["INFOTAINMENT", "GUEST"], "not safety related", ["rear-steering", "app"], s, title_pt=44)
    box(d, cx, top, core_w, h, CORE, ["QNX", "SAFETY CORE"], "safety related", ["checks it, then", "applies or overrides"], s)
    box(d, wx, top, wheels_w, h, WHEELS, ["REAR", "WHEELS"], "the vehicle", [], s)

    # the hypervisor's line between the two partitions, just right of the infotainment box; the labels above the arrows, clear of it
    hx = lx + left_w + int(34 * s)
    d.line((hx, top - int(24 * s), hx, top + h + int(24 * s)), fill=HYPERVISOR, width=max(5, int(7 * s)))
    d.text((hx, top + h + int(label_gap * s)), "QNX Hypervisor keeps them apart", font=font(int(38 * s), True), fill=HYPERVISOR, anchor="ma")
    mid = top + h // 2
    arrow(d, hx + int(14 * s), cx - int(6 * s), mid, GUEST["line"], s, dashed=True)
    d.text(((hx + cx) // 2, mid - int(58 * s)), "asks", font=font(int(36 * s), True), fill=GUEST["line"], anchor="ma")
    d.line((lx + left_w + int(6 * s), mid, hx, mid), fill=GUEST["line"], width=max(4, int(6 * s)))
    arrow(d, cx + core_w + int(8 * s), wx - int(6 * s), mid, CORE["line"], s)
    d.text(((cx + core_w + wx) // 2, mid - int(58 * s)), "steers", font=font(int(36 * s), True), fill=CORE["line"], anchor="ma")
    image.save(path)
    print(f"wrote {path} ({width} x {height})")


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    make(1800, 900, out / "mixed_criticality_2x1.png")
    make(1800, 783, out / "mixed_criticality_23x10.png", rows=(28, 104, 190, 480, 24))
    make(1800, 600, out / "mixed_criticality_3x1.png", rows=(18, 88, 150, 340, 32))
    make(1600, 900, out / "mixed_criticality_16x9.png")
