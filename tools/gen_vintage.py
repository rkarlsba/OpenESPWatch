#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders the bitmaps for the "vintage" analog faces into main/faces/,
loosely after well-known watch types (no names or logos):

  diver    dive watch: unidirectional-looking bezel with a 60-minute
           scale, lume dots, "Mercedes" hour hand, date with a cyclops.
           One dial per palette (the palette picks dial, bezel and metal).
  pilot    observer's watch (type A): matte black, large numerals,
           triangle with two dots at 12.
  bauhaus  plain cream dial, thin numerals and track; the hands are
           drawn at runtime.
  nixie    four nixie tubes (hours above minutes): nixie_<d>.bin is a
           whole tube with digit d lit, the other cathodes faintly
           visible behind it; the background is nixie_dial.bin.

  <face>[_<palette>]_dial.bin   410x502 RGB565
  <face>[_<palette>]_hour.bin   ARGB8888 hand pointing up (B,G,R,A)
  <face>[_<palette>]_min.bin

plus vintage_assets.h (hand sizes and pivots, diver palette colours) for
face_vintage.c. The output is committed; rerun only when changing the
design. Preview: python3 tools/gen_vintage.py --preview FACE [PALETTE]
"""

import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_faces import FONT, OUT, SS, H, W, draw_layer, polar, rgba, to_rgb565  # noqa: E402

CX, CY = W / 2, H / 2

# Diver: dial, bezel insert, metal (light, mid, dark), bezel print, date
# disc, accent text (the red line on the dial).
STEEL = ((236, 238, 244), (168, 172, 182), (88, 92, 102))
YELLOW = ((250, 226, 150), (204, 166, 76), (120, 88, 30))
ROSE = ((248, 204, 180), (200, 136, 110), (118, 70, 54))
DIVER = {
    "silver": {"dial": (14, 14, 16), "bezel": (18, 18, 20), "metal": STEEL, "print": (226, 228, 232)},
    "rose": {"dial": (58, 34, 24), "bezel": (54, 32, 24), "metal": ROSE, "print": (240, 196, 170)},
    "champagne": {"dial": (14, 14, 16), "bezel": (18, 18, 20), "metal": YELLOW, "print": (236, 206, 130)},
    "blue": {"dial": (14, 34, 92), "bezel": (16, 36, 96), "metal": STEEL, "print": (226, 230, 240)},
    "green": {"dial": (12, 70, 40), "bezel": (10, 76, 42), "metal": STEEL, "print": (222, 236, 226)},
    "anthracite": {"dial": (14, 14, 16), "bezel": (70, 72, 78), "metal": STEEL, "print": (236, 238, 242)},
}
LUME = (236, 238, 226)
RED = (200, 34, 40)

BEZEL_OUT, BEZEL_IN, DIAL_R = 204, 166, 166


def font(size):
    return ImageFont.truetype(FONT, size)


def pts(s, p):
    return [(x * s, y * s) for x, y in p]


def radial_poly(cx, cy, deg, shape):
    """shape: (r, offset) pairs along the radius at clock angle deg."""
    a = math.radians(deg - 90)
    ux, uy = math.cos(a), math.sin(a)
    return [(cx + ux * r - uy * o, cy + uy * r + ux * o) for r, o in shape]


def rotated_text(img, text, f, fill, cx, cy, deg, stroke=0):
    """Text centred at (cx, cy), rotated so its top faces outwards."""
    s = SS
    box = f.getbbox(text, stroke_width=stroke)
    w, h = box[2] - box[0] + 8 * s, box[3] - box[1] + 8 * s
    t = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(t).text((w / 2, h / 2), text, font=f, fill=rgba(fill), anchor="mm",
                           stroke_width=stroke, stroke_fill=rgba(fill))
    t = t.rotate(-deg, resample=Image.BICUBIC, expand=True)
    img.alpha_composite(t, (int(cx * s - t.width / 2), int(cy * s - t.height / 2)))


def hand_image(length, tail, width, draw_fn):
    """Hand pointing up; draw_fn(d, s, px, py) draws it. Returns BGRA."""
    pad = 5
    w = int(width + 2 * pad) | 1
    h = int(length + tail + 2 * pad)
    px, py = w / 2, pad + length
    s = SS
    img = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    # A soft dark halo first, so the hand stands out on any dial.
    halo = Image.new("RGBA", img.size, (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(halo), s, px, py, shadow=True)
    img.alpha_composite(halo.filter(ImageFilter.GaussianBlur(1.5 * s)))
    draw_fn(ImageDraw.Draw(img), s, px, py, shadow=False)
    img = img.resize((w, h), Image.LANCZOS)
    a = np.asarray(img, dtype=np.uint8)
    return a[..., [2, 1, 0, 3]].tobytes(), w, h, round(px), round(py)


# ---------------------------------------------------------------- diver

DIVER_DATE = (CX + 128, CY)        # date window centre
DIVER_DATE_WH = (46, 36)


def diver_dial(p):
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = x - CX, y - CY
    r = np.hypot(dx, dy)
    th = np.arctan2(dy, dx)
    light = np.cos(th + math.radians(135))          # light from the upper left
    img = np.zeros((H, W, 3), np.float32)
    dial = np.array(p["dial"], np.float32)
    # Glossy lacquer: brighter centre, a broad soft highlight.
    sheen = 1.0 + 0.35 * np.clip(1 - r / DIAL_R, 0, 1) ** 1.5 + 0.25 * light * (r / DIAL_R)
    img = np.where((r <= DIAL_R)[..., None], dial * sheen[..., None] + 4, img)
    bezel = np.array(p["bezel"], np.float32)
    gloss = 1.0 + 0.5 * np.clip(light, 0, 1) ** 3 + 0.15 * light
    m = (r > BEZEL_IN) & (r <= BEZEL_OUT - 6)
    img = np.where(m[..., None], bezel * gloss[..., None] + 6, img)
    hi, mid, lo = (np.array(c, np.float32) for c in p["metal"])
    t = (light * 0.5 + 0.5)[..., None]
    metal = lo * (1 - t) + hi * t
    ring = ((r > BEZEL_OUT - 6) & (r <= BEZEL_OUT)) | ((r > BEZEL_IN - 2) & (r <= BEZEL_IN))
    img = np.where(ring[..., None], metal, img)
    # Coin edge of the bezel.
    knurl = (np.sin(th * 120) > 0)
    img = np.where(((r > BEZEL_OUT) & (r <= BEZEL_OUT + 1.5))[..., None],
                   np.where(knurl[..., None], hi, lo), img)
    base = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert("RGBA")
    s = SS
    hi, mid, lo = p["metal"]

    big = Image.new("RGBA", (W * s, H * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    ink = p["print"]
    # Bezel: minute ticks for the first 15 minutes, bars every 5, numerals every 10.
    rb = (BEZEL_IN + BEZEL_OUT - 6) / 2
    for m in range(60):
        deg = m * 6
        if m == 0:
            tri = radial_poly(CX, CY, 0, [(BEZEL_OUT - 12, -13), (BEZEL_OUT - 12, 13), (BEZEL_IN + 8, 0)])
            d.polygon(pts(s, tri), fill=rgba(ink))
            cx, cy = polar(CX, CY, BEZEL_OUT - 20, 0)
            d.ellipse([(cx - 5) * s, (cy - 5) * s, (cx + 5) * s, (cy + 5) * s], fill=rgba(LUME),
                      outline=rgba(lo), width=s)
        elif m % 10 == 0:
            continue
        elif m % 5 == 0:
            d.polygon(pts(s, radial_poly(CX, CY, deg, [(rb - 10, -3.5), (rb + 10, -3.5), (rb + 10, 3.5), (rb - 10, 3.5)])),
                      fill=rgba(ink))
        elif m < 15:
            d.polygon(pts(s, radial_poly(CX, CY, deg, [(rb - 4, -1.3), (rb + 8, -1.3), (rb + 8, 1.3), (rb - 4, 1.3)])),
                      fill=rgba(ink))
    for n in range(10, 60, 10):
        x, yy = polar(CX, CY, rb, n * 6)
        rotated_text(big, str(n), font(25 * s), ink, x, yy, n * 6, stroke=s)
    # Minute track on the dial.
    for m in range(60):
        r0 = DIAL_R - (10 if m % 5 == 0 else 6)
        a, b = polar(CX, CY, r0, m * 6), polar(CX, CY, DIAL_R - 3, m * 6)
        d.line([(a[0] * s, a[1] * s), (b[0] * s, b[1] * s)], fill=rgba((220, 222, 226)),
               width=int(2 * s if m % 5 == 0 else 1.2 * s))
    # Lume plots in metal surrounds.
    R = 128
    for h in range(12):
        deg = h * 30
        if h == 3:
            continue
        if h == 0:
            shape = [(R + 26, -21), (R + 26, 21), (R - 12, 0)]
            d.polygon(pts(s, radial_poly(CX, CY, deg, shape)), fill=rgba(mid))
            d.polygon(pts(s, radial_poly(CX, CY, deg, [(R + 23, -16.5), (R + 23, 16.5), (R - 6, 0)])), fill=rgba(LUME))
        elif h in (6, 9):
            d.polygon(pts(s, radial_poly(CX, CY, deg, [(R - 16, -9), (R + 26, -9), (R + 26, 9), (R - 16, 9)])),
                      fill=rgba(mid))
            d.polygon(pts(s, radial_poly(CX, CY, deg, [(R - 13, -6), (R + 23, -6), (R + 23, 6), (R - 13, 6)])),
                      fill=rgba(LUME))
        else:
            cx, cy = polar(CX, CY, R + 10, deg)
            d.ellipse([(cx - 13) * s, (cy - 13) * s, (cx + 13) * s, (cy + 13) * s], fill=rgba(mid))
            d.ellipse([(cx - 10) * s, (cy - 10) * s, (cx + 10) * s, (cy + 10) * s], fill=rgba(LUME))
    # Date window with a metal frame and the cyclops' rim.
    wx, wy = DIVER_DATE
    ww, wh = DIVER_DATE_WH
    d.rounded_rectangle([(wx - ww / 2 - 7) * s, (wy - wh / 2 - 7) * s, (wx + ww / 2 + 7) * s, (wy + wh / 2 + 7) * s],
                        radius=10 * s, outline=rgba((255, 255, 255), 70), width=2 * s)
    d.rectangle([(wx - ww / 2 - 3) * s, (wy - wh / 2 - 3) * s, (wx + ww / 2 + 3) * s, (wy + wh / 2 + 3) * s],
                fill=rgba(mid))
    d.rectangle([(wx - ww / 2) * s, (wy - wh / 2) * s, (wx + ww / 2) * s, (wy + wh / 2) * s], fill=rgba((248, 248, 244)))
    # Print.
    text = (230, 230, 234) if p["metal"] is STEEL else hi
    d.text((CX * s, (CY - 70) * s), "OpenESPWatch", font=font(18 * s), fill=rgba(text), anchor="mm")
    d.text((CX * s, (CY - 46) * s), "AUTOMATIC", font=font(12 * s), fill=rgba(text), anchor="mm")
    d.text((CX * s, (CY + 50) * s), "DIVER", font=font(15 * s), fill=rgba(RED if p["metal"] is STEEL else hi), anchor="mm")
    d.text((CX * s, (CY + 70) * s), "300 m = 1000 ft", font=font(12 * s), fill=rgba(text), anchor="mm")
    base.alpha_composite(big.resize((W, H), Image.LANCZOS))
    return base.convert("RGB")


def diver_hands(p):
    hi, mid, lo = p["metal"]

    def hour(d, s, px, py, shadow):
        c = (0, 0, 0, 150) if shadow else None
        cy = py - 62
        shaft = [(px - 4, py + 16), (px + 4, py + 16), (px + 4, cy + 14), (px - 4, cy + 14)]
        tip = [(px - 9, cy - 13), (px + 9, cy - 13), (px, py - 96)]
        d.polygon(pts(s, shaft), fill=c or rgba(mid))
        d.ellipse([(px - 17) * s, (cy - 17) * s, (px + 17) * s, (cy + 17) * s], fill=c or rgba(mid))
        d.polygon(pts(s, tip), fill=c or rgba(mid))
        if shadow:
            return
        d.polygon(pts(s, [(px - 2, py + 14), (px - 2, cy + 14), (px, cy + 14), (px, py + 14)]), fill=rgba(hi))
        d.ellipse([(px - 13) * s, (cy - 13) * s, (px + 13) * s, (cy + 13) * s], fill=rgba(LUME))
        for deg in (0, 120, 240):            # three spokes
            a = math.radians(deg - 90)
            d.line([(px * s, cy * s), ((px + math.cos(a) * 13) * s, (cy + math.sin(a) * 13) * s)],
                   fill=rgba(mid), width=3 * s)
        d.ellipse([(px - 3) * s, (cy - 3) * s, (px + 3) * s, (cy + 3) * s], fill=rgba(mid))
        d.polygon(pts(s, [(px - 5.5, cy - 15), (px + 5.5, cy - 15), (px, py - 90)]), fill=rgba(LUME))

    def minute(d, s, px, py, shadow):
        c = (0, 0, 0, 150) if shadow else None
        body = [(px - 3, py + 22), (px + 3, py + 22), (px + 3, py - 20), (px + 7.5, py - 30),
                (px + 7.5, py - 140), (px, py - 156), (px - 7.5, py - 140), (px - 7.5, py - 30), (px - 3, py - 20)]
        d.polygon(pts(s, body), fill=c or rgba(mid))
        if shadow:
            return
        d.polygon(pts(s, [(px - 4.5, py - 34), (px + 4.5, py - 34), (px + 4.5, py - 139), (px, py - 149),
                          (px - 4.5, py - 139)]), fill=rgba(LUME))
        d.line([(px * s, (py + 20) * s), (px * s, (py - 22) * s)], fill=rgba(hi), width=2 * s)

    return hand_image(96, 16, 36, hour), hand_image(156, 22, 17, minute)


# ---------------------------------------------------------------- pilot

def pilot_dial():
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    r = np.hypot(x - CX, y - CY)
    v = 22 - 8 * np.clip(r / 260, 0, 1) ** 2
    img = np.stack([v, v, v + 1], -1)
    base = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert("RGBA")
    s = SS
    big = Image.new("RGBA", (W * s, H * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    white = (238, 238, 232)
    R = 194
    for m in range(60):
        if m % 5 == 0:
            d.polygon(pts(s, radial_poly(CX, CY, m * 6, [(R - 16, -2.6), (R, -2.6), (R, 2.6), (R - 16, 2.6)])),
                      fill=rgba(white))
        else:
            d.polygon(pts(s, radial_poly(CX, CY, m * 6, [(R - 9, -1.1), (R, -1.1), (R, 1.1), (R - 9, 1.1)])),
                      fill=rgba(white))
    d.ellipse([(CX - R - 4) * s, (CY - R - 4) * s, (CX + R + 4) * s, (CY + R + 4) * s],
              outline=rgba(white), width=int(1.5 * s))
    f = font(54 * s)
    for h in range(1, 12):
        x, yy = polar(CX, CY, 140, h * 30)
        d.text((x * s, yy * s), str(h), font=f, fill=rgba(white), anchor="mm", stroke_width=int(1.6 * s),
               stroke_fill=rgba(white))
    d.polygon(pts(s, [(CX - 22, CY - 172), (CX + 22, CY - 172), (CX, CY - 128)]), fill=rgba(white))
    for sx in (-38, 38):
        d.ellipse([(CX + sx - 6) * s, (CY - 166 - 6) * s, (CX + sx + 6) * s, (CY - 166 + 6) * s], fill=rgba(white))
    d.text((CX * s, (CY + 62) * s), "OpenESPWatch", font=font(15 * s), fill=rgba((150, 150, 146)), anchor="mm")
    base.alpha_composite(big.resize((W, H), Image.LANCZOS))
    return base.convert("RGB")


def pilot_hands():
    blue, lume = (44, 70, 140), (236, 236, 222)

    def sword(length, width, tail):
        def fn(d, s, px, py, shadow):
            body = [(px - 3, py + tail), (px + 3, py + tail), (px + width / 2, py - length * 0.25),
                    (px, py - length), (px - width / 2, py - length * 0.25)]
            d.polygon(pts(s, body), fill=(0, 0, 0, 170) if shadow else rgba(blue))
            if not shadow:
                inner = [(px + width / 2 - 3.5, py - length * 0.26), (px, py - length + 9),
                         (px - width / 2 + 3.5, py - length * 0.26), (px, py - length * 0.12)]
                d.polygon(pts(s, inner), fill=rgba(lume))
                d.ellipse([(px - 7) * s, (py - 7) * s, (px + 7) * s, (py + 7) * s], fill=rgba(blue))
        return fn

    return hand_image(118, 22, 24, sword(118, 24, 22)), hand_image(176, 26, 20, sword(176, 20, 26))


# -------------------------------------------------------------- bauhaus

def bauhaus_dial():
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    r = np.hypot(x - CX, y - CY)
    shade = 1.0 - 0.06 * np.clip(r / 260, 0, 1) ** 2 + 0.02 * ((CX - x) + (CY - y)) / (W + H)
    img = np.array((240, 235, 224), np.float32) * shade[..., None]
    base = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert("RGBA")
    s = SS
    big = Image.new("RGBA", (W * s, H * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    ink = (40, 40, 42)
    R = 192
    for m in range(60):
        long = m % 5 == 0
        a, b = polar(CX, CY, R - (14 if long else 8), m * 6), polar(CX, CY, R, m * 6)
        d.line([(a[0] * s, a[1] * s), (b[0] * s, b[1] * s)], fill=rgba(ink), width=int((2.2 if long else 1.2) * s))
    f = font(28 * s)
    for h in range(1, 13):
        x, yy = polar(CX, CY, 152, h * 30)
        d.text((x * s, yy * s), str(h), font=f, fill=rgba(ink), anchor="mm")
    d.text((CX * s, (CY - 70) * s), "OpenESPWatch", font=font(17 * s), fill=rgba(ink), anchor="mm")
    base.alpha_composite(big.resize((W, H), Image.LANCZOS))
    return base.convert("RGB")


# ---------------------------------------------------------------- nixie

TUBE_W, TUBE_H = 150, 214
TUBES = [(38, 22), (222, 22), (38, 266), (222, 266)]   # top-left corners
NIXIE_ORDER = "1630287954"     # cathode stack, front to back
LIGHT_FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts", "Montserrat-ExtraLight.ttf")


def nixie_dial():
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    v = np.full(x.shape, 13.0)   # flat: every tube bitmap must match its surroundings
    img = np.stack([v * 1.1, v * 0.9, v * 0.8], -1)
    base = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert("RGBA")
    s = SS
    big = Image.new("RGBA", (W * s, H * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    # A dark brass plinth under each row of tubes.
    for _, ty in TUBES[::2]:
        y0 = ty + TUBE_H - 14
        d.rounded_rectangle([18 * s, y0 * s, (W - 18) * s, (y0 + 18) * s], radius=6 * s, fill=(70, 52, 30, 255))
        d.rectangle([18 * s, y0 * s, (W - 18) * s, (y0 + 3) * s], fill=(130, 100, 60, 255))
    base.alpha_composite(big.resize((W, H), Image.LANCZOS))
    return base.convert("RGB")


def nixie_tube(digit, bg):
    """The tube at TUBES[0] over the background, with `digit` lit."""
    s = SS
    w, h = TUBE_W, TUBE_H
    x0, y0 = TUBES[0]
    tube = bg.crop((x0, y0, x0 + w, y0 + h)).convert("RGBA").resize((w * s, h * s), Image.LANCZOS)
    glass = [8 * s, 4 * s, (w - 8) * s, (h - 18) * s]
    lay = Image.new("RGBA", tube.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    d.rounded_rectangle(glass, radius=60 * s, fill=(22, 12, 8, 235))
    # Anode mesh: a fine hexagonal grid.
    mesh = (60, 50, 44, 110)
    step = 9 * s
    for row, yy in enumerate(range(glass[1] + 20 * s, glass[3] - 10 * s, step)):
        for xx in range(glass[0] + 10 * s + (row % 2) * step // 2, glass[2] - 10 * s, step):
            d.regular_polygon((xx, yy, 4 * s), 6, outline=mesh)
    tube.alpha_composite(lay)
    f = ImageFont.truetype(LIGHT_FONT, 168 * s)
    cx, cy = w / 2 * s, (h / 2 - 6) * s
    # Unlit cathodes, faint copper wire.
    ghost = Image.new("RGBA", tube.size, (0, 0, 0, 0))
    gd = ImageDraw.Draw(ghost)
    for c in NIXIE_ORDER:
        if c != str(digit):
            gd.text((cx, cy), c, font=f, fill=(120, 70, 40, 42), anchor="mm")
    tube.alpha_composite(ghost)
    # The lit digit: wide orange glow, then a hot core.
    lit = Image.new("RGBA", tube.size, (0, 0, 0, 0))
    ImageDraw.Draw(lit).text((cx, cy), str(digit), font=f, fill=(255, 110, 20, 255), anchor="mm",
                             stroke_width=4 * s, stroke_fill=(255, 110, 20, 255))
    tube.alpha_composite(lit.filter(ImageFilter.GaussianBlur(12 * s)))
    tube.alpha_composite(lit.filter(ImageFilter.GaussianBlur(4 * s)))
    core = Image.new("RGBA", tube.size, (0, 0, 0, 0))
    ImageDraw.Draw(core).text((cx, cy), str(digit), font=f, fill=(255, 214, 150, 255), anchor="mm")
    tube.alpha_composite(core)
    # Glass: rim and a soft reflection on the left.
    top = Image.new("RGBA", tube.size, (0, 0, 0, 0))
    td = ImageDraw.Draw(top)
    td.rounded_rectangle(glass, radius=60 * s, outline=(200, 190, 180, 70), width=2 * s)
    td.rounded_rectangle([glass[0] + 12 * s, glass[1] + 30 * s, glass[0] + 22 * s, glass[3] - 40 * s],
                         radius=5 * s, fill=(255, 255, 255, 34))
    tube.alpha_composite(top.filter(ImageFilter.GaussianBlur(1.2 * s)))
    # Base with pins.
    bd = ImageDraw.Draw(tube)
    bd.rounded_rectangle([14 * s, (h - 22) * s, (w - 14) * s, (h - 8) * s], radius=4 * s, fill=(28, 26, 24, 255))
    return tube.resize((w, h), Image.LANCZOS).convert("RGB")


# ------------------------------------------------------------------ main

def write_bin(name, data):
    with open(os.path.join(OUT, name + ".bin"), "wb") as f:
        f.write(data)


def hex6(rgb):
    return "0x%02X%02X%02X" % tuple(rgb)


def preview(face, pid="silver"):
    if face == "diver":
        img, hands = diver_dial(DIVER[pid]), diver_hands(DIVER[pid])
    elif face == "pilot":
        img, hands = pilot_dial(), pilot_hands()
    elif face == "nixie":
        img = nixie_dial()
        for (x, y), dg in zip(TUBES, "1009"):
            img.paste(nixie_tube(int(dg), img), (x, y))
        hands = None
    else:
        img, hands = bauhaus_dial(), None
    img = img.convert("RGBA")
    if hands:
        for (data, w, h, px, py), deg in zip(hands, (10 * 30 + 9 * 0.5, 9 * 6)):
            arr = np.frombuffer(data, np.uint8).reshape(h, w, 4)[..., [2, 1, 0, 3]]
            layer = Image.new("RGBA", (500, 500), (0, 0, 0, 0))
            layer.paste(Image.fromarray(arr.copy()), (250 - px, 250 - py))
            img.alpha_composite(layer.rotate(-deg, center=(250, 250), resample=Image.BICUBIC),
                                (int(CX) - 250, int(CY) - 250))
    return img.convert("RGB")


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "--preview":
        args = sys.argv[2:]
        path = "/tmp/" + "_".join(args) + ".png"
        preview(*args).save(path)
        print("preview:", path)
        return
    hdr = ["/* SPDX-License-Identifier: AGPL-3.0-or-later */",
           "/* Generated by tools/gen_vintage.py, do not edit. */",
           "#pragma once", ""]

    def dims(prefix, hands):
        for name, (_, w, h, px, py) in zip(("HOUR", "MIN"), hands):
            hdr.extend([f"#define {prefix}_{name}_W {w}", f"#define {prefix}_{name}_H {h}",
                        f"#define {prefix}_{name}_PX {px}", f"#define {prefix}_{name}_PY {py}"])

    for pid, p in DIVER.items():
        write_bin(f"diver_{pid}_dial", to_rgb565(diver_dial(p)))
        hands = diver_hands(p)
        write_bin(f"diver_{pid}_hour", hands[0][0])
        write_bin(f"diver_{pid}_min", hands[1][0])
        print("  diver", pid)
    dims("DIVER", hands)
    hdr += [f"#define DIVER_DATE_CX {DIVER_DATE[0]:.0f}", f"#define DIVER_DATE_CY {DIVER_DATE[1]:.0f}",
            f"#define DIVER_DATE_W {DIVER_DATE_WH[0]}", f"#define DIVER_DATE_H {DIVER_DATE_WH[1]}",
            "/* { palette id, seconds hand, lume } */", "#define DIVER_COLOURS \\"]
    for pid, p in DIVER.items():
        hdr.append(f'    {{ "{pid}", {hex6(p["metal"][1])}, {hex6(LUME)} }}, \\')
    hdr[-1] = hdr[-1][:-3]
    hdr.append("")
    write_bin("pilot_dial", to_rgb565(pilot_dial()))
    hands = pilot_hands()
    write_bin("pilot_hour", hands[0][0])
    write_bin("pilot_min", hands[1][0])
    dims("PILOT", hands)
    print("  pilot")
    write_bin("bauhaus_dial", to_rgb565(bauhaus_dial()))
    print("  bauhaus")
    bg = nixie_dial()
    write_bin("nixie_dial", to_rgb565(bg))
    for dg in range(10):
        write_bin(f"nixie_{dg}", to_rgb565(nixie_tube(dg, bg)))
    hdr += [f"#define NIXIE_TUBE_W {TUBE_W}", f"#define NIXIE_TUBE_H {TUBE_H}",
            "#define NIXIE_TUBES " + ", ".join(f"{{ {x}, {y} }}" for x, y in TUBES)]
    print("  nixie")
    with open(os.path.join(OUT, "vintage_assets.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")
    print("written to", OUT)


if __name__ == "__main__":
    main()
