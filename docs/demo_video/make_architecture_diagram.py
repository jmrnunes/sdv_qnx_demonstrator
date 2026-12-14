#!/usr/bin/env python3
"""The architecture diagram for the demo video: two 16:9 slides in one PowerPoint file, and a preview image of each.

Slide 1 is the subject of the entry, QNX on the Raspberry Pi 4, in full. Slide 2 zooms out: the same Pi, shrunk, with the vehicle side around it. Every box,
label and arrow is its own shape, ungrouped and named, so that each can be animated on its own; the Pi's shapes carry the same names ("!!...") on both slides
and slide 2 has a Morph transition, so PowerPoint shows the change from slide 1 to slide 2 as a zoom out.

Usage: python3 make_architecture_diagram.py [out_dir]     (default: this folder)
Needs python-pptx and Pillow (pip), and the Liberation Sans fonts for the preview (Debian/Ubuntu: fonts-liberation). The deck uses Arial; Liberation Sans has the
same widths, so the preview shows how the text fits. The preview is drawn here from the same layout, not by PowerPoint: Morph is not shown in it.

The facts on the slides come from qnx/hypervisor/README.md, qnx/hypervisor/host/vehicle_chain.sh, qnx/safety_core/README.md, qnx/guardian/README.md,
docs/architecture/auditor.md, qnx/status_resmgr/README.md, docs/architecture/qm_requests.md, esp32/README.md and docs/studies/S17_trio_redo.md. Change them here when those change.
"""
import copy
import os
import sys
import zipfile

from lxml import etree
from PIL import Image, ImageDraw, ImageFont
from pptx import Presentation
from pptx.dml.color import RGBColor
from pptx.enum.dml import MSO_LINE_DASH_STYLE
from pptx.enum.shapes import MSO_CONNECTOR, MSO_SHAPE
from pptx.enum.text import MSO_ANCHOR, PP_ALIGN
from pptx.oxml.ns import qn
from pptx.util import Emu, Inches, Pt

SLIDE_W, SLIDE_H = 13.333, 7.5    # inches, 16:9
FONT = "Arial"
MARGIN = 0.08                       # text inset inside a box, inches
BULLET_INDENT = 0.14                # inches

# Colours (hex): one per domain.
BG = "0B1020"
TEXT = "EAF0F6"
MUTED = "9FB3C8"
PI = dict(fill="111827", line="8899AA")
HOST = dict(fill="10213A", line="3B82C4")
SAFETY_ZONE = dict(fill="2A1212", line="E4572E")
SAFETY_BOX = dict(fill="5A1E12", line="F08A6A")
CORE = dict(fill="8A2A14", line="FF8A5C")
STATE = dict(fill="0E3B3C", line="2EC4B6")
OTHERS_ZONE = dict(fill="14263F", line="5DA9E9")
OTHERS_BOX = dict(fill="1B3352", line="7FBCEF")
GUEST_ZONE = dict(fill="22163A", line="A06CD5")
GUEST_BOX = dict(fill="3A2460", line="C39BF0")
DEV = dict(fill=None, line="F2C14E", dash=True)
VEHICLE = dict(fill="153325", line="4CC38A")
RADIO = dict(fill="1B2A3A", line="9FB3C8")
GATEWAY = dict(fill="33280C", line="E0A93B")
TEST = dict(fill=None, line="F2C14E", dash=True)


def box(name, x, y, w, h, style, title=None, lines=(), bullets=True, title_pt=11, body_pt=10, title_color=TEXT, radius=0.08):
    return dict(kind="box", name=name, x=x, y=y, w=w, h=h, style=style, title=title, lines=list(lines), bullets=bullets, title_pt=title_pt,
                body_pt=body_pt, title_color=title_color, radius=radius, scale=1.0)


def label(name, x, y, w, h, text, pt=11, color=TEXT, bold=False, align="left"):
    return dict(kind="label", name=name, x=x, y=y, w=w, h=h, text=text, pt=pt, color=color, bold=bold, align=align)


def arrow(name, x1, y1, x2, y2, color, width=2.0, head=True, tail=False, dash=False):
    return dict(kind="arrow", name=name, x1=x1, y1=y1, x2=x2, y2=y2, color=color, width=width, head=head, tail=tail, dash=dash)


# ---- slide 1: QNX on the Raspberry Pi 4 --------------------------------------------------------------------------------------------------------------------

def slide1_pi():
    """The Pi and everything in it, in slide 1's coordinates. Slide 2 shows the same shapes, shrunk."""
    e = []
    e.append(box("!!pi_frame", 0.4, 1.25, 12.53, 6.0, PI, radius=0.03))
    e.append(label("!!pi_label", 0.55, 1.29, 7.0, 0.3, "RASPBERRY PI 4  ·  four processor cores", pt=11, color=MUTED, bold=True))
    e.append(box("!!host_zone", 0.6, 1.65, 8.65, 5.4, HOST, radius=0.03))
    e.append(label("!!host_label", 0.75, 1.69, 8.3, 0.3, "QNX HYPERVISOR HOST  ·  QNX 8.0  ·  the safety partition", pt=12, bold=True))

    # CPU 3: the safety path
    e.append(box("!!cpu3_zone", 0.8, 2.05, 3.55, 4.6, SAFETY_ZONE, radius=0.04))
    e.append(label("!!cpu3_label", 0.92, 2.08, 3.3, 0.3, "CPU 3  ·  the safety path", pt=11, color="F08A6A", bold=True))
    e.append(box("!!box_serial", 0.95, 2.45, 3.25, 0.72, SAFETY_BOX, "USB stack + serial driver  ·  priority 52",
                 ["the gateway's frames at 921600 baud"], bullets=False))
    e.append(box("!!box_core", 0.95, 3.35, 3.25, 2.25, CORE, "SAFETY CORE  ·  priority 50",
                 ["checks every frame: check value, unit, counter, sender's time, lateness",
                  "decides from its own private copy",
                  "safe state, gear guard, emergency braking",
                  "rear-steering stability, cruise control, lights",
                  "a drive command on each motion sample, else every 30 ms",
                  "counts every refusal; restarted by the chain if it exits"], title_pt=13))
    e.append(box("!!box_watch", 0.95, 5.75, 3.25, 0.78, SAFETY_BOX, "CORE WATCH  ·  priority 53",
                 ["ends a core that stops commanding; the chain starts a new one"], bullets=False))

    # The middle: the shared state, and what only development builds have
    e.append(box("!!box_dev", 4.55, 2.05, 2.0, 1.1, DEV, "DEVELOPMENT BUILDS ONLY",
                 ["fault agent: faults in the Pi", "log view: the record to the Logs app"], title_pt=10, body_pt=9.5,
                 title_color="F2C14E"))
    e.append(box("!!box_state", 4.55, 3.35, 2.0, 1.65, STATE, "SHARED VEHICLE STATE",
                 ["/sdv_vehicle_state", "one writer: the safety core", "sequence-locked slots", "everyone else reads only"], title_pt=12))
    e.append(box("!!box_status", 4.55, 5.2, 2.0, 0.85, OTHERS_BOX, "STATUS FILES",
                 ["resource manager: /dev/sdv/vehicle, /dev/sdv/guardian, read-only"], bullets=False, title_pt=10, body_pt=9.5))

    # CPUs 0 to 2: everything else on the host
    e.append(box("!!cpus_zone", 6.75, 2.05, 2.35, 4.6, OTHERS_ZONE, radius=0.04))
    e.append(label("!!cpus_label", 6.87, 2.08, 2.1, 0.3, "CPUs 0–2", pt=11, color="7FBCEF", bold=True))
    readers = [
        ("!!box_auditor", "AUDITOR  ·  CPU 2  ·  prio 40", "reads only, own thresholds, own user; flaw files on the SD card"),
        ("!!box_cluster", "CLUSTER  ·  7\" panel  ·  prio 25", "speed, gear, lights, telltales, cruise"),
        ("!!box_warning", "WARNING PLAYER", "warning sounds through io-snd, the music lowered"),
        ("!!box_guardian", "PARTITION GUARDIAN", "draws every 3 s, under 85 % CPU; tells the auditor"),
        ("!!box_view", "VEHICLE VIEW", "a one-way copy to the guest, 30×/s; proposals back"),
    ]
    for i, (name, title, text) in enumerate(readers):
        e.append(box(name, 6.87, 2.42 + i * 0.84, 2.13, 0.78, OTHERS_BOX, title, [text], bullets=False, title_pt=10, body_pt=9.5))
    e.append(label("!!host_footnote", 4.55, 6.72, 4.6, 0.28,
                   "At boot vehicle_chain.sh starts the chain, restarts what exits", pt=9.5, color=MUTED))

    # The Linux guest
    e.append(box("!!guest_zone", 9.45, 1.65, 3.28, 5.4, GUEST_ZONE, radius=0.03))
    e.append(label("!!guest_label", 9.57, 1.69, 3.1, 0.3, "LINUX GUEST  ·  under qvm  ·  CPUs 0–2", pt=12, bold=True))
    e.append(label("!!guest_sublabel", 9.57, 1.98, 3.0, 0.28, "not safety related", pt=10, color=MUTED))
    e.append(box("!!box_infotainment", 9.6, 2.42, 2.98, 1.7, GUEST_BOX, "INFOTAINMENT  ·  10.1\" touch",
                 ["music, the sound through the host", "attitude screen: pitch and roll", "cruise control proposals", "Logs app (development builds)"],
                 title_pt=13))
    e.append(box("!!box_isolation", 9.6, 4.3, 2.98, 2.27, GUEST_ZONE, "KEPT APART BY THE HYPERVISOR",
                 ["no way to the safety core's data: it gets a copy", "its requests are suggestions: the core decides",
                  "frozen or too busy: restarted; after 3 restarts in 5 min switched off, the cluster says so"], title_pt=11, body_pt=10,
                 title_color="C39BF0"))

    # Arrows
    red, teal, blue, purple = "F08A6A", "2EC4B6", "7FBCEF", "C39BF0"
    e.append(label("!!usb_label", 0.02, 2.5, 0.4, 0.25, "USB", pt=9, color=red, bold=True))
    e.append(arrow("!!arrow_usb_in", 0.05, 2.81, 0.95, 2.81, red, width=2.5))
    e.append(arrow("!!arrow_serial_core", 2.575, 3.17, 2.575, 3.35, red))
    e.append(arrow("!!arrow_watch_core", 2.575, 5.75, 2.575, 5.6, red))
    e.append(arrow("!!arrow_core_state", 4.2, 4.2, 4.55, 4.2, teal, width=2.5))
    e.append(arrow("!!arrow_state_auditor", 6.55, 3.5, 6.87, 2.81, teal))
    e.append(arrow("!!arrow_state_cluster", 6.55, 3.95, 6.87, 3.65, teal))
    e.append(arrow("!!arrow_state_warning", 6.55, 4.49, 6.87, 4.49, teal))
    e.append(arrow("!!arrow_state_view", 6.55, 4.85, 6.87, 6.17, teal))
    e.append(arrow("!!arrow_state_status", 5.55, 5.0, 5.55, 5.2, teal))
    e.append(arrow("!!arrow_notice_1", 9.0, 5.12, 9.17, 5.12, blue, head=False))
    e.append(arrow("!!arrow_notice_2", 9.17, 5.12, 9.17, 2.6, blue, head=False))
    e.append(arrow("!!arrow_notice_3", 9.17, 2.6, 9.0, 2.6, blue))
    e.append(label("!!notice_label", 7.6, 2.1, 1.5, 0.24, "message passing", pt=9, color=blue, align="right"))
    e.append(arrow("!!arrow_guardian_guest", 9.0, 5.33, 9.6, 5.33, blue))
    e.append(arrow("!!arrow_view_guest", 9.0, 6.0, 9.6, 6.0, teal))
    e.append(arrow("!!arrow_guest_view", 9.6, 6.38, 9.0, 6.38, purple, dash=True))
    e.append(arrow("!!arrow_request_1", 6.87, 6.47, 4.4, 6.47, purple, head=False, dash=True))
    e.append(arrow("!!arrow_request_2", 4.4, 6.47, 4.4, 5.35, purple, head=False, dash=True))
    e.append(arrow("!!arrow_request_3", 4.4, 5.35, 4.2, 5.35, purple, dash=True))
    e.append(label("!!request_label", 4.55, 6.2, 2.2, 0.24, "cruise proposals only, filtered", pt=9, color=purple))
    return e


def slide1():
    e = [label("title_qnx", 0.4, 0.22, 12.5, 0.55, "QNX on the Raspberry Pi 4", pt=28, bold=True),
         label("subtitle_qnx", 0.4, 0.76, 12.5, 0.36,
               "QNX SDP 8.0 and the QNX Hypervisor: a safety partition and a Linux guest on one board", pt=14, color=MUTED)]
    return e + slide1_pi()


SLIDE1_NOTES = ("Build order for an animation: the Pi frame; the hypervisor host and the Linux guest; CPU 3 and the safety core; the USB arrow and the serial "
                "driver; the shared vehicle state and the core's write arrow; the readers on CPUs 0-2 one by one with their arrows; the core watch; the "
                "infotainment and the one-way copy; the cruise proposals' path back; the development-only box last. Every shape is named (Selection Pane).")


# ---- slide 2: the zoom out --------------------------------------------------------------------------------------------------------------------------------

PI_SCALE = 6.3 / 12.53
PI_X = (SLIDE_W - 6.3) / 2
PI_Y = 4.3


def shrink(el):
    """Slide 1's Pi element at its slide 2 place and size (same name, so Morph pairs them)."""
    el = copy.deepcopy(el)
    s = PI_SCALE
    tx = lambda x: PI_X + (x - 0.4) * s
    ty = lambda y: PI_Y + (y - 1.25) * s
    if el["kind"] == "arrow":
        el["x1"], el["y1"], el["x2"], el["y2"] = tx(el["x1"]), ty(el["y1"]), tx(el["x2"]), ty(el["y2"])
        el["width"] = max(0.75, el["width"] * s * 1.5)
        return el
    el["x"], el["y"], el["w"], el["h"] = tx(el["x"]), ty(el["y"]), el["w"] * s, el["h"] * s
    if el["kind"] == "box":
        el["title_pt"] *= s
        el["body_pt"] *= s
        el["scale"] *= s
        el["radius"] *= s
    else:
        el["pt"] *= s
    return el


def slide2():
    green, amber, grey, yellow = "4CC38A", "E0A93B", "9FB3C8", "F2C14E"
    e = [label("title_overview", 0.4, 0.22, 12.5, 0.55, "Around QNX: the truck, its remote and the gateway", pt=28, bold=True),
         label("subtitle_overview", 0.4, 0.76, 12.5, 0.36,
               "Three ESP32 boards on an ESP-NOW radio; the gateway reaches the Pi over USB", pt=14, color=MUTED)]
    e.append(box("box_remote", 0.4, 1.3, 3.4, 1.25, VEHICLE, "REMOTE  ·  ESP32",
                 ["steering, throttle and brake pedal, gear lever, trim", "joystick: blinkers, beams, horn", "an LED for what it hears"], title_pt=14))
    e.append(box("box_truck", 9.53, 1.3, 3.4, 1.7, VEHICLE, "TRUCK  ·  ESP32",
                 ["front and rear steering, motor, lights", "speed, motion, battery, four ultrasonic corners, display",
                  "brake and throttle inertia", "its own safe state: 500 ms without a command, hazards on and motor off"], title_pt=14))
    e.append(box("box_radio", 4.2, 1.35, 4.93, 0.8, RADIO, "ESP-NOW RADIO  ·  channel 13",
                 ["broadcast; one frame per sender every 30 ms"], bullets=False, title_pt=13))
    e.append(box("box_gateway", 4.67, 2.55, 4.0, 1.3, GATEWAY, "GATEWAY  ·  ESP32",
                 ["the latest truck and remote frames to the Pi every 30 ms", "the Pi's command on each remote frame",
                  "failsafe: the Pi quiet for 500 ms, it commands from the remote"], title_pt=14))
    e.append(box("box_injector", 0.4, 4.3, 2.5, 1.05, TEST, "FAULT INJECTOR  ·  test tool",
                 ["an ESP32 that stands in for the truck and the remote during the fault tests"], bullets=False, title_pt=12, title_color=yellow))
    e.append(arrow("arrow_remote_radio", 3.8, 1.75, 4.2, 1.75, green, width=2.5, tail=True))
    e.append(arrow("arrow_truck_radio", 9.53, 1.75, 9.13, 1.75, green, width=2.5, tail=True))
    e.append(arrow("arrow_gateway_radio", 6.67, 2.55, 6.67, 2.15, amber, width=2.5, tail=True))
    # USB: from the gateway down and round into the Pi's own USB entry (its arrow on the left, as on slide 1)
    usb_y = PI_Y + (2.81 - 1.25) * PI_SCALE
    usb_x = PI_X + (0.05 - 0.4) * PI_SCALE
    e.append(arrow("arrow_usb_1", 5.0, 3.85, 5.0, 4.05, amber, width=2.5, head=False, tail=True))
    e.append(arrow("arrow_usb_2", 5.0, 4.05, 3.15, 4.05, amber, width=2.5, head=False))
    e.append(arrow("arrow_usb_3", 3.15, 4.05, 3.15, usb_y, amber, width=2.5, head=False))
    e.append(arrow("arrow_usb_4", 3.15, usb_y, usb_x, usb_y, amber, width=2.5, head=False))
    e.append(label("usb_overview_label", 3.25, 3.75, 1.7, 0.27, "USB  ·  921600 baud", pt=10, color=amber, bold=True))
    e.append(arrow("arrow_injector_radio", 2.0, 4.3, 4.35, 2.15, yellow, width=1.75, tail=True, dash=True))
    # Legend
    legend = [("safety path (CPU 3)", CORE), ("QNX host, CPUs 0–2", OTHERS_BOX), ("shared vehicle state", STATE), ("Linux guest", GUEST_BOX),
              ("vehicle side", VEHICLE), ("gateway", GATEWAY), ("test tool, development builds", TEST)]
    for i, (text, style) in enumerate(legend):
        y = 4.85 + i * 0.3
        e.append(box(f"legend_swatch_{i}", 10.15, y + 0.04, 0.22, 0.18, style, radius=0.02))
        e.append(label(f"legend_text_{i}", 10.45, y, 2.6, 0.27, text, pt=10, color=MUTED))
    return e + [shrink(el) for el in slide1_pi()]


SLIDE2_NOTES = ("Slide 2 has a Morph transition: the Pi of slide 1 shrinks into the frame at the bottom (zoom out). Then the vehicle side can be built up: "
                "the gateway and its USB link; the radio; the remote and the truck with their radio arrows; the fault injector, dashed, last; the legend.")


# ---- PowerPoint ------------------------------------------------------------------------------------------------------------------------------------------

def rgb(h):
    return RGBColor.from_string(h)


def style_line(line, color, width_pt, dash):
    line.color.rgb = rgb(color)
    line.width = Pt(width_pt)
    if dash:
        line.dash_style = MSO_LINE_DASH_STYLE.DASH


def add_run(paragraph, text, pt, color, bold=False):
    run = paragraph.add_run()
    run.text = text
    run.font.name = FONT
    run.font.size = Pt(pt)
    run.font.bold = bold
    run.font.color.rgb = rgb(color)


def bulletize(paragraph, scale):
    pPr = paragraph._p.get_or_add_pPr()
    pPr.set("marL", str(Inches(BULLET_INDENT * scale)))
    pPr.set("indent", str(-Inches(BULLET_INDENT * scale)))
    bu = etree.SubElement(pPr, qn("a:buChar"))
    bu.set("char", "•")


def add_box(slide, el):
    shape = slide.shapes.add_shape(MSO_SHAPE.ROUNDED_RECTANGLE, Inches(el["x"]), Inches(el["y"]), Inches(el["w"]), Inches(el["h"]))
    shape.name = el["name"]
    shape.adjustments[0] = min(0.5, el["radius"] / max(0.01, min(el["w"], el["h"])))
    st = el["style"]
    if st["fill"]:
        shape.fill.solid()
        shape.fill.fore_color.rgb = rgb(st["fill"])
    else:
        shape.fill.background()
    style_line(shape.line, st["line"], 1.25 if el["scale"] > 0.7 else 0.75, st.get("dash", False))
    shape.shadow.inherit = False
    tf = shape.text_frame
    tf.word_wrap = True
    tf.vertical_anchor = MSO_ANCHOR.TOP
    for side in ("margin_left", "margin_right", "margin_top", "margin_bottom"):
        setattr(tf, side, Inches(MARGIN * el["scale"]))
    first = True
    if el["title"]:
        p = tf.paragraphs[0]
        p.alignment = PP_ALIGN.LEFT
        add_run(p, el["title"], el["title_pt"], el["title_color"], bold=True)
        first = False
    for text in el["lines"]:
        p = tf.paragraphs[0] if first else tf.add_paragraph()
        first = False
        p.alignment = PP_ALIGN.LEFT
        p.space_before = Pt(el["body_pt"] * 0.25)
        if el["bullets"]:
            bulletize(p, el["scale"])
        add_run(p, text, el["body_pt"], TEXT)


def add_label(slide, el):
    tb = slide.shapes.add_textbox(Inches(el["x"]), Inches(el["y"]), Inches(el["w"]), Inches(el["h"]))
    tb.name = el["name"]
    tf = tb.text_frame
    tf.word_wrap = True
    for side in ("margin_left", "margin_right", "margin_top", "margin_bottom"):
        setattr(tf, side, 0)
    p = tf.paragraphs[0]
    p.alignment = PP_ALIGN.CENTER if el["align"] == "center" else PP_ALIGN.LEFT
    add_run(p, el["text"], el["pt"], el["color"], bold=el["bold"])


def add_arrow(slide, el):
    c = slide.shapes.add_connector(MSO_CONNECTOR.STRAIGHT, Inches(el["x1"]), Inches(el["y1"]), Inches(el["x2"]), Inches(el["y2"]))
    c.name = el["name"]
    style_line(c.line, el["color"], el["width"], el["dash"])
    ln = c.line._get_or_add_ln()
    if el["tail"]:
        etree.SubElement(ln, qn("a:headEnd")).set("type", "triangle")
    if el["head"]:
        etree.SubElement(ln, qn("a:tailEnd")).set("type", "triangle")


def build_pptx(path, slides):
    prs = Presentation()
    prs.slide_width = Inches(SLIDE_W)
    prs.slide_height = Inches(SLIDE_H)
    for elements, notes in slides:
        slide = prs.slides.add_slide(prs.slide_layouts[6])
        slide.background.fill.solid()
        slide.background.fill.fore_color.rgb = rgb(BG)
        for el in elements:
            {"box": add_box, "label": add_label, "arrow": add_arrow}[el["kind"]](slide, el)
        slide.notes_slide.notes_text_frame.text = notes
    prs.save(path)


MORPH = ('<mc:AlternateContent xmlns:mc="http://schemas.openxmlformats.org/markup-compatibility/2006">'
         '<mc:Choice xmlns:p159="http://schemas.microsoft.com/office/powerpoint/2015/09/main" Requires="p159">'
         '<p:transition xmlns:p14="http://schemas.microsoft.com/office/powerpoint/2010/main" spd="slow" p14:dur="2000"><p159:morph option="byObject"/></p:transition>'
         '</mc:Choice><mc:Fallback><p:transition spd="slow"><p:fade/></p:transition></mc:Fallback></mc:AlternateContent>')


def add_morph(path, slide_part="ppt/slides/slide2.xml"):
    """python-pptx writes no transitions: put PowerPoint's Morph (with a fade for older versions) into slide 2, after its colour map."""
    tmp = path + ".tmp"
    with zipfile.ZipFile(path) as zin, zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
        for item in zin.infolist():
            data = zin.read(item.filename)
            if item.filename == slide_part:
                xml = data.decode("utf-8")
                assert "</p:clrMapOvr>" in xml and "<p:transition" not in xml
                xml = xml.replace("</p:clrMapOvr>", "</p:clrMapOvr>" + MORPH, 1)
                data = xml.encode("utf-8")
            zout.writestr(item, data)
    os.replace(tmp, path)


# ---- preview image ---------------------------------------------------------------------------------------------------------------------------------------

PX = 144   # pixels per inch: 13.333 x 7.5 in = 1920 x 1080
FONT_DIR = "/usr/share/fonts/truetype/liberation"


def font(pt, bold):
    return ImageFont.truetype(os.path.join(FONT_DIR, "LiberationSans-Bold.ttf" if bold else "LiberationSans-Regular.ttf"), max(1, round(pt * PX / 72)))


def wrap(draw, text, fnt, width_px):
    words, lines, cur = text.split(), [], ""
    for w in words:
        trial = (cur + " " + w).strip()
        if draw.textlength(trial, font=fnt) <= width_px or not cur:
            cur = trial
        else:
            lines.append(cur)
            cur = w
    if cur:
        lines.append(cur)
    return lines


def dashed_rect(draw, xy, color, width):
    x0, y0, x1, y1 = xy
    dash, gap = 10, 7
    for (ax, ay, bx, by) in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)):
        length = max(abs(bx - ax), abs(by - ay))
        steps = int(length // (dash + gap)) + 1
        for i in range(steps):
            s, t = i * (dash + gap) / length, min(1.0, (i * (dash + gap) + dash) / length)
            draw.line((ax + (bx - ax) * s, ay + (by - ay) * s, ax + (bx - ax) * t, ay + (by - ay) * t), fill=color, width=width)


def render(path, elements, problems, slide_name):
    img = Image.new("RGB", (round(SLIDE_W * PX), round(SLIDE_H * PX)), "#" + BG)
    d = ImageDraw.Draw(img)
    for el in elements:
        if el["kind"] == "box":
            xy = (el["x"] * PX, el["y"] * PX, (el["x"] + el["w"]) * PX, (el["y"] + el["h"]) * PX)
            st = el["style"]
            lw = 2 if el["scale"] > 0.7 else 1
            if st.get("dash"):
                if st["fill"]:
                    d.rectangle(xy, fill="#" + st["fill"])
                dashed_rect(d, xy, "#" + st["line"], lw)
            else:
                d.rounded_rectangle(xy, radius=el["radius"] * PX, fill=("#" + st["fill"]) if st["fill"] else None, outline="#" + st["line"], width=lw)
            m = MARGIN * el["scale"] * PX
            x, y, inner = xy[0] + m, xy[1] + m, el["w"] * PX - 2 * m
            if el["title"]:
                f = font(el["title_pt"], True)
                for ln in wrap(d, el["title"], f, inner):
                    d.text((x, y), ln, font=f, fill="#" + el["title_color"])
                    y += el["title_pt"] * PX / 72 * 1.2
            for text in el["lines"]:
                f = font(el["body_pt"], False)
                y += el["body_pt"] * PX / 72 * 0.25
                indent = BULLET_INDENT * el["scale"] * PX if el["bullets"] else 0
                for i, ln in enumerate(wrap(d, text, f, inner - indent)):
                    if el["bullets"] and i == 0:
                        d.text((x, y), "•", font=f, fill="#" + TEXT)
                    d.text((x + indent, y), ln, font=f, fill="#" + TEXT)
                    y += el["body_pt"] * PX / 72 * 1.2
            if el["title"] and el["title_pt"] >= 8 and y > xy[3] - m * 0.5 + 1:
                problems.append(f"{slide_name}: text overflows {el['name']} by {(y - xy[3]) / PX:.2f} in")
        elif el["kind"] == "label":
            f = font(el["pt"], el["bold"])
            lines = wrap(d, el["text"], f, el["w"] * PX)
            y = el["y"] * PX
            for ln in lines:
                x = el["x"] * PX if el["align"] == "left" else el["x"] * PX + (el["w"] * PX - d.textlength(ln, font=f)) / 2
                d.text((x, y), ln, font=f, fill="#" + el["color"])
                y += el["pt"] * PX / 72 * 1.2
            if el["pt"] >= 8 and (len(lines) > 1 and y > (el["y"] + el["h"]) * PX + 2):
                problems.append(f"{slide_name}: label {el['name']} wraps past its box ({len(lines)} lines)")
        else:
            x1, y1, x2, y2 = (v * PX for v in (el["x1"], el["y1"], el["x2"], el["y2"]))
            w = max(1, round(el["width"] * PX / 72))
            if el["dash"]:
                import math
                length = math.hypot(x2 - x1, y2 - y1)
                n = int(length // 14) + 1
                for i in range(n):
                    s, t = i * 14 / length, min(1.0, (i * 14 + 8) / length)
                    d.line((x1 + (x2 - x1) * s, y1 + (y2 - y1) * s, x1 + (x2 - x1) * t, y1 + (y2 - y1) * t), fill="#" + el["color"], width=w)
            else:
                d.line((x1, y1, x2, y2), fill="#" + el["color"], width=w)
            for (ax, ay, bx, by, on) in ((x1, y1, x2, y2, el["head"]), (x2, y2, x1, y1, el["tail"])):
                if not on:
                    continue
                import math
                ang = math.atan2(by - ay, bx - ax)
                size = 4 + w * 3
                pts = [(bx, by), (bx - size * math.cos(ang - 0.45), by - size * math.sin(ang - 0.45)),
                       (bx - size * math.cos(ang + 0.45), by - size * math.sin(ang + 0.45))]
                d.polygon(pts, fill="#" + el["color"])
    img.save(path)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    slides = [(slide1(), SLIDE1_NOTES), (slide2(), SLIDE2_NOTES)]
    deck = os.path.join(out, "architecture_diagram.pptx")
    build_pptx(deck, slides)
    add_morph(deck)
    problems = []
    render(os.path.join(out, "architecture_qnx.png"), slides[0][0], problems, "slide 1")
    render(os.path.join(out, "architecture_overview.png"), slides[1][0], problems, "slide 2")
    print("\n".join(problems) if problems else "text fits in every box and label")
    print("wrote", deck)


if __name__ == "__main__":
    main()
