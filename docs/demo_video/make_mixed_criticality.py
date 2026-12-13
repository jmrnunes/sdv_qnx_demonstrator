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
SENSOR = dict(fill=(16, 52, 72, 255), line=(80, 190, 230, 255))
WHEELS = dict(fill=(21, 51, 37, 255), line=(76, 195, 138, 255))


def font(size, bold=False):
    return ImageFont.truetype(str(FONTS / ("LiberationSans-Bold.ttf" if bold else "LiberationSans-Regular.ttf")), size)


def box(d, x, y, w, h, style, title, kind, lines, s, title_pt=54):
    """A rounded box: a bold title, a line saying what kind of part it is, then plain lines, all centred."""
    d.rounded_rectangle((x, y, x + w, y + h), radius=int(22 * s), fill=style["fill"], outline=style["line"], width=max(4, int(5 * s)))
    rows = [(t, font(int(title_pt * s), True), TEXT, int((title_pt + 10) * s)) for t in title]
    if kind:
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


def panel(width, height, rows, title, subtitle):
    """The background, the title and the subtitle, and where the three boxes go. rows: the title's and the subtitle's top, the boxes'
    top and height, and the gap to the label below; a lower image gets them closer together, and the letters keep their size."""
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    s = 1.0                                  # the letters' scale: the same in every image
    d.rounded_rectangle((0, 0, width - 1, height - 1), radius=int(32 * s), fill=BG)
    margin = int(44 * s)
    title_y, subtitle_y, top, h, label_gap = rows
    d.text((width // 2, int(title_y * s)), title, font=font(int(56 * s), True), fill=TEXT, anchor="ma")
    d.text((width // 2, int(subtitle_y * s)), subtitle, font=font(int(42 * s)), fill=MUTED, anchor="ma")

    gap = int(170 * s)                       # room for the arrows
    wheels_w = int(330 * s)
    left_w = int((width - 2 * margin - 2 * gap - wheels_w) * 0.45)
    core_w = width - 2 * margin - 2 * gap - wheels_w - left_w
    lx = margin
    cx = lx + left_w + gap
    wx = cx + core_w + gap
    return image, d, s, dict(top=int(top * s), h=int(h * s), label_gap=label_gap, lx=lx, left_w=left_w, cx=cx, core_w=core_w, wx=wx, wheels_w=wheels_w)


def save(image, path):
    image.save(path)
    print(f"wrote {path} ({image.width} x {image.height})")


def make_proposal(width, height, path, rows, title, subtitle, app, core, right, arrows):
    """The infotainment's application asks across the hypervisor's line, the safety core decides and acts.
    app: the guest's plain lines; core: (kind, lines); right: (title rows, kind); arrows: the two labels."""
    image, d, s, g = panel(width, height, rows, title, subtitle)
    top, h, lx, left_w, cx, core_w, wx = g["top"], g["h"], g["lx"], g["left_w"], g["cx"], g["core_w"], g["wx"]
    box(d, lx, top, left_w, h, GUEST, ["INFOTAINMENT", "GUEST"], "not safety related", app, s, title_pt=44)
    box(d, cx, top, core_w, h, CORE, ["QNX", "SAFETY CORE"], core[0], core[1], s)
    box(d, wx, top, g["wheels_w"], h, WHEELS, right[0], right[1], [], s)

    # the hypervisor's line between the two partitions, just right of the infotainment box; the labels above the arrows, clear of it
    hx = lx + left_w + int(34 * s)
    d.line((hx, top - int(24 * s), hx, top + h + int(24 * s)), fill=HYPERVISOR, width=max(5, int(7 * s)))
    d.text((hx, top + h + int(g["label_gap"] * s)), "QNX Hypervisor keeps them apart", font=font(int(38 * s), True), fill=HYPERVISOR, anchor="ma")
    mid = top + h // 2
    arrow(d, hx + int(14 * s), cx - int(6 * s), mid, GUEST["line"], s, dashed=True)
    d.text(((hx + cx) // 2, mid - int(58 * s)), arrows[0], font=font(int(36 * s), True), fill=GUEST["line"], anchor="ma")
    d.line((lx + left_w + int(6 * s), mid, hx, mid), fill=GUEST["line"], width=max(4, int(6 * s)))
    arrow(d, cx + core_w + int(8 * s), wx - int(6 * s), mid, CORE["line"], s)
    d.text(((cx + core_w + wx) // 2, mid - int(58 * s)), arrows[1], font=font(int(36 * s), True), fill=CORE["line"], anchor="ma")
    save(image, path)


def make(width, height, path, rows=(40, 124, 225, 480, 40)):
    """The rear-steering scene: the infotainment's app asks, the core decides, the hypervisor keeps them apart."""
    make_proposal(width, height, path, rows, "The infotainment proposes, the safety core decides", "mixed criticality on one board",
                  ["rear-steering", "app"], ("safety related", ["checks it, then", "applies or overrides"]), (["REAR", "WHEELS"], "the vehicle"),
                  ("asks", "steers"))


def make_cruise(width, height, path, rows):
    """The cruise-control scene (docs/architecture/cruise_control.md): the infotainment's app proposes on, off or a speed; the core decides, holds the
    driver's throttle at engaging, and ends it on the brake and the other conditions; nothing that ends it goes through the infotainment."""
    make_proposal(width, height, path, rows, "Cruise control", "the safety core decides",
                  ["cruise app:", "on, off, speed"], ("cruise control", ["holds the throttle;", "the brake ends it"]), (["THROTTLE"], "the vehicle"),
                  ("asks", "holds"))


def make_chain(width, height, path, rows, title, subtitle, left, core, right, arrows, footer):
    """Three boxes in a row, an input, the safety core and what it acts on, with solid arrows and a muted line below.
    left, core, right: (style, title rows, kind, lines); arrows: the two labels; footer: the line under the boxes."""
    image, d, s, g = panel(width, height, rows, title, subtitle)
    top, h, lx, left_w, cx, core_w, wx = g["top"], g["h"], g["lx"], g["left_w"], g["cx"], g["core_w"], g["wx"]
    box(d, lx, top, left_w, h, *left, s)
    box(d, cx, top, core_w, h, *core, s)
    box(d, wx, top, g["wheels_w"], h, *right, s)
    mid = top + h // 2
    arrow(d, lx + left_w + int(8 * s), cx - int(6 * s), mid, left[0]["line"], s)
    d.text(((lx + left_w + cx) // 2, mid - int(58 * s)), arrows[0], font=font(int(36 * s), True), fill=left[0]["line"], anchor="ma")
    arrow(d, cx + core_w + int(8 * s), wx - int(6 * s), mid, core[0]["line"], s)
    d.text(((cx + core_w + wx) // 2, mid - int(58 * s)), arrows[1], font=font(int(36 * s), True), fill=core[0]["line"], anchor="ma")
    d.text((width // 2, top + h + int(g["label_gap"] * s)), footer, font=font(int(38 * s), True), fill=MUTED, anchor="ma")
    save(image, path)


def make_stability(width, height, path, rows):
    """The stability-control scene: driving straight, the motion sensor feels the vehicle turn, so the core steers the rear wheels against it
    (docs/architecture/stability_control.md: driving straight, any unwanted yaw counts; from 35 km/h full-size)."""
    make_chain(width, height, path, rows, "Rear wheels twitching? That is the stability control",
               "no curve asked, yet the vehicle turns a little: the core corrects it",
               (SENSOR, ["MOTION", "SENSOR"], "on the vehicle", ["feels it turn"]),
               (CORE, ["QNX", "SAFETY CORE"], "stability control", ["front wheels straight:", "steers against the turn"]),
               (WHEELS, ["REAR", "WHEELS"], "the vehicle", []),
               ("turning", "corrects"), "active from 35 km/h (full size)")


def make_braking(width, height, path, rows):
    """The emergency-braking scene (docs/architecture/emergency_braking.md): from the distance ahead and the speed, the stopping distance; within twice it
    the throttle is eased and the driver warned, within it the brake rises in proportion, full at the margin."""
    make_chain(width, height, path, rows, "Emergency braking on the safety core",
               "from the speed, the distance it needs to stop",
               (SENSOR, ["SENSORS"], "on the vehicle", ["distance ahead", "and speed"]),
               (CORE, ["QNX", "SAFETY CORE"], "emergency braking", ["eases the throttle,", "then brakes in proportion"]),
               (WHEELS, ["THROTTLE", "& BRAKE"], "the vehicle", []),
               ("sees", "acts"), "the driver is warned before it brakes")


def make_injection(width, height, path, rows, part):
    """The fault-injection scenes (docs/architecture/fault_injection.md, README): the tests are written from the failure analysis before the code meets them; a
    board of its own stands in for the truck and the remote and injects the faults. Part 1, before the fixes: 50 of the first 58 passed, 8 failed (kept on the
    branch before-fixes). Part 2, after them: all 63 pass (report of 2026-12-12)."""
    before = part == 1
    make_chain(width, height, path, rows, "Fault injection, part 1: before the fixes" if before else "Fault injection, part 2: after the fixes",
               "the tests come from the failure analysis, written before the code",
               (SENSOR, ["FAULT", "INJECTOR"], "a board of its own", ["stands in for the truck", "and the remote"]),
               (CORE, ["QNX", "SAFETY CORE"], "under test", ["broken frames, lost data,", "killed and loaded programs"]),
               ((CORE, ["50 PASS", "8 FAIL"], "of 58 tests", []) if before else (WHEELS, ["63 PASS"], "of 63 tests", [])),
               ("injects", "verdict"),
               "the failures are kept on the branch before-fixes" if before else "the same tests and five more: all pass")


def make_hara(width, height, path, rows):
    """The hazard analysis (docs/safety/hara.xlsx): 69 hazardous events of the vehicle functions, rated by severity, exposure and controllability to an ASIL
    (10 D, 11 C, 27 B, 12 A, 9 QM), and 23 safety goals. An unreviewed draft."""
    make_chain(width, height, path, rows, "Hazard analysis (HARA)", "the hazards first, then the architecture, with ISO 26262 as the guide",
               (SENSOR, ["VEHICLE", "FUNCTIONS"], "what can go wrong", ["braking, steering,", "gear, warnings"]),
               (CORE, ["69 HAZARDOUS", "EVENTS"], "rated S, E, C to an ASIL", ["10 D, 11 C, 27 B,", "12 A, 9 QM"]),
               (WHEELS, ["23", "SAFETY", "GOALS"], "with safe states", []),
               ("hazards", "goals"), "a draft for this demonstrator, not yet reviewed")


def make_fmea(width, height, path, rows):
    """The failure analysis (docs/safety/fmea.xlsx): 53 failure modes of the parts; the fault injection tests are written from it before the code
    (docs/architecture/fault_injection.md), and found 8 faults, fixed on 2026-12-03. An unreviewed draft."""
    make_chain(width, height, path, rows, "Failure analysis (FMEA)", "how each part can fail, and what must catch it",
               (SENSOR, ["53 FAILURE", "MODES"], "of the system's parts", ["frames, timing,", "programs, processors"]),
               (CORE, ["63 FAULT", "INJECTION TESTS"], "written before the code", ["from the failure modes,", "run on the real system"]),
               (WHEELS, ["8 FAULTS", "FIXED"], "in the software", []),
               ("tests", "found"), "a draft for this demonstrator, not yet reviewed")


def make_row(width, height, path, rows, title, subtitle, boxes, footer, title_pt=40):
    """A row of boxes read left to right, as the columns of a table, joined by plain arrows; a muted line below. boxes: (style, title rows, kind, lines).
    Every line is measured: a text that would not fit its box stops the script."""
    image, d, s, g = panel(width, height, rows, title, subtitle)
    gap = int(44 * s)
    w = (width - 2 * g["lx"] - (len(boxes) - 1) * gap) // len(boxes)
    for k, (style, rows_, kind, lines) in enumerate(boxes):
        x = g["lx"] + k * (w + gap)
        for text, f in [(r, font(int(title_pt * s), True)) for r in rows_] + [(kind, font(int(36 * s), True))] + [(l, font(int(40 * s))) for l in lines]:
            if d.textlength(text, font=f) > w - int(24 * s):
                raise SystemExit(f"{path.name}: '{text}' does not fit a box {w} px wide")
        box(d, x, g["top"], w, g["h"], style, rows_, kind, lines, s, title_pt=title_pt)
        if k + 1 < len(boxes):
            arrow(d, x + w + int(8 * s), x + w + gap - int(6 * s), g["top"] + g["h"] // 2, style["line"], s)
    d.text((width // 2, g["top"] + g["h"] + int(g["label_gap"] * s)), footer, font=font(int(38 * s), True), fill=MUTED, anchor="ma")
    save(image, path)


def make_hara_reading(width, height, path, rows):
    """How to read one row of the hazard analysis (docs/safety/hara.xlsx, its columns in order)."""
    make_row(width, height, path, rows, "How to read the hazard analysis", "one row, left to right",
             [(SENSOR, ["FUNCTION"], "malfunctioning", ["e.g. braking", "too late"]),
              (SENSOR, ["HAZARDOUS", "EVENT"], "in a situation", ["what happens,", "to whom"]),
              (CORE, ["S  E  C"], "rated", ["how bad, how", "often, how", "avoidable"]),
              (CORE, ["ASIL"], "QM, A to D", ["the rigour", "it calls for"]),
              (WHEELS, ["SAFETY", "GOAL"], "safe state, FTTI", ["and how fast", "to react"])],
             "69 rows like this, 23 safety goals")


def make_fmea_reading(width, height, path, rows):
    """How to read one row of the failure analysis (docs/safety/fmea.xlsx, its columns in order)."""
    make_row(width, height, path, rows, "How to read the failure analysis", "one row, left to right",
             [(SENSOR, ["PART"], "its function", ["e.g. the", "receive path"]),
              (SENSOR, ["FAILURE", "MODE"], "and its cause", ["how it can", "fail, and why"]),
              (CORE, ["EFFECT"], "to the vehicle", ["local, next", "level, end"]),
              (CORE, ["S  O  D"], "rated", ["severity,", "occurrence,", "detection"]),
              (WHEELS, ["CONTROL"], "its test", ["what catches", "it, and the", "test for it"])],
             "53 rows like this; the fault injection tests come from them")


def make_agility(width, height, path):
    """The agility-mode card: the title and two boxes, with the author's wording (2026-12-13)."""
    image, d, s, g = panel(width, height, (16, 0, 92, 186, 0), "Agility mode", "")
    gap = int(60 * s)
    w = (width - 2 * g["lx"] - gap) // 2
    box(d, g["lx"], g["top"], w, g["h"], WHEELS, ["REAR WHEELS"], None, ["turn the same direction"], s)
    box(d, g["lx"] + w + gap, g["top"], w, g["h"], SENSOR, ["SPEED"], None, ["below 30 km/h"], s)
    save(image, path)


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    make(1800, 900, out / "mixed_criticality_2x1.png")
    make(1800, 783, out / "mixed_criticality_23x10.png", rows=(28, 104, 190, 480, 24))
    make(1800, 600, out / "mixed_criticality_3x1.png", rows=(18, 88, 150, 340, 32))
    make(1600, 900, out / "mixed_criticality_16x9.png")
    make_stability(1800, 600, out / "stability_control_3x1.png", rows=(18, 88, 150, 340, 32))
    make_agility(1800, 300, out / "agility_mode_6x1.png")
    make_braking(1800, 600, out / "emergency_braking_3x1.png", rows=(18, 88, 150, 340, 32))
    make_cruise(1800, 600, out / "cruise_control_3x1.png", rows=(18, 88, 150, 340, 32))
    make_injection(1800, 600, out / "fault_injection_pt1_3x1.png", (18, 88, 150, 340, 32), 1)
    make_injection(1800, 600, out / "fault_injection_pt2_3x1.png", (18, 88, 150, 340, 32), 2)
    make_hara(1800, 600, out / "hara_3x1.png", (18, 88, 150, 340, 32))
    make_fmea(1800, 600, out / "fmea_3x1.png", (18, 88, 150, 340, 32))
    make_hara_reading(1800, 600, out / "hara_reading_3x1.png", (18, 88, 150, 340, 32))
    make_fmea_reading(1800, 600, out / "fmea_reading_3x1.png", (18, 88, 150, 340, 32))
