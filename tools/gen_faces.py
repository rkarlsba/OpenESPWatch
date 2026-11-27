#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders the bitmaps for the guilloché-style watch faces into main/faces/.
All styles (STYLES below) share one layout and differ in palette and
texture; for a style with prefix P:

  P_dial.bin           410x502 RGB565 (little endian), the static dial
  P_hour.bin           ARGB8888 (B,G,R,A bytes) hour hand, pointing up
  P_min.bin            ARGB8888 minute hand, pointing up

plus guilloche_assets.h with the shared sizes, pivots and dial geometry
for face_guilloche.c. Everything static (texture, indices, sub-dial, date
window) is baked into the dial so the watch only draws the hands at
runtime. The output is committed; rerun only when changing the design.
Needs Pillow and numpy.
"""

import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "main", "faces")
FONT = os.path.join(ROOT, "managed_components", "lvgl__lvgl", "scripts",
                    "built_in_font", "Montserrat-Medium.ttf")

W, H = 410, 502
CX, CY = W / 2, H / 2
SS = 4  # supersampling factor

# Dial geometry (screen pixels), shared with the C code via the header.
SUB_CX, SUB_CY, SUB_R = CX, CY + 96, 62
DATE_CX, DATE_CY, DATE_R = CX + 148, CY, 25

BASE = np.array([226, 224, 234], dtype=np.float32)  # pale silver-lavender


def texture_silver():
    """Guilloché base: fine wavy rings, soft light falloff, darker rim."""
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = x - CX, y - CY
    r = np.hypot(dx, dy)
    th = np.arctan2(dy, dx)

    waves = np.sin(r * 1.15 + 2.6 * np.sin(th * 11.0))
    waves += 0.6 * np.sin(r * 0.55 - 3.4 * np.sin(th * 7.0 + 1.3))
    shade = 0.035 * waves / 1.6

    # Light from the upper left.
    shade += 0.07 * ((-dx - dy) / (W + H)) * 2.0
    # Gentle vignette and a darker band outside the dial circle.
    shade -= 0.10 * np.clip((r - 150) / 120, 0, 1) ** 2

    # Concentric circular guilloché inside the small-seconds sub-dial.
    sr = np.hypot(x - SUB_CX, y - SUB_CY)
    inside = sr < SUB_R - 3
    sub = 0.03 * np.sin(sr * 2.4) - 0.03
    shade = np.where(inside, sub + 0.03 * ((-(x - SUB_CX) - (y - SUB_CY)) / (2 * SUB_R)), shade)

    img = BASE[None, None, :] * (1.0 + shade[..., None])
    return np.clip(img, 0, 255)


# Rose gold, from deep brown shadow to pale peach highlight.
ROSE_RAMP = [(0.00, (70, 40, 30)), (0.30, (138, 86, 64)), (0.55, (196, 140, 112)),
             (0.75, (226, 176, 148)), (1.00, (250, 222, 204))]


def ramp(t, stops):
    t = np.clip(t, 0, 1)
    out = np.zeros(t.shape + (3,), dtype=np.float32)
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        f = ((t - t0) / (t1 - t0))[..., None]
        m = ((t >= t0) & (t <= t1))[..., None]
        out = np.where(m, np.array(c0) * (1 - f) + np.array(c1) * f, out)
    return out


def texture_rose():
    """Warm rose gold: zigzag rings, a sunburst sheen, darker brown rim."""
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = x - CX, y - CY
    r = np.hypot(dx, dy)
    th = np.arctan2(dy, dx)

    # Rings that zigzag around the dial, crossed by a slower wave so the
    # pattern beats into soft rays like engine-turned metal.
    waves = np.sin(r * 1.45 + 1.8 * np.sin(th * 36.0))
    waves += 0.45 * np.sin(r * 0.7 - 2.4 * np.sin(th * 9.0 + 0.7))
    lum = 0.04 * waves / 1.45

    # Light from the upper left, a sheen along that diagonal, a warm glow in
    # the middle and a brown fall-off towards the rim.
    lum += 0.10 * ((-dx - dy) / (W + H)) * 2.0
    lum += 0.07 * np.cos(2 * (th + 0.75 * np.pi)) * np.clip(r / 180, 0, 1)
    lum += 0.06 * np.exp(-(r / 110) ** 2)
    lum -= 0.26 * np.clip((r - 140) / 120, 0, 1) ** 1.6

    sr = np.hypot(x - SUB_CX, y - SUB_CY)
    sub = 0.035 * np.sin(sr * 2.4) + 0.02 + 0.05 * ((-(x - SUB_CX) - (y - SUB_CY)) / (2 * SUB_R))
    lum = np.where(sr < SUB_R - 3, sub, lum)

    return ramp(0.74 + lum * 1.6, ROSE_RAMP)


SILVER = {
    "prefix": "guilloche",
    "texture": texture_silver,
    "shadow": (40, 40, 60),
    "index": [(120, 122, 136), (206, 208, 220), (255, 255, 255)],
    "track": (150, 150, 166),
    "bevel": [(255, 255, 255, 200), (110, 110, 130, 200)],
    "sub_ink": (70, 70, 86),
    "sub_num": (60, 60, 76),
    "date": [(244, 243, 248), (150, 150, 168), (255, 255, 255)],
    "brand": (58, 58, 74),
    "hand": [(236, 237, 244), (150, 152, 166), (80, 80, 96), (30, 30, 50, 120)],
}

ROSE = {
    "prefix": "rose",
    "texture": texture_rose,
    "shadow": (60, 30, 18),
    "index": [(130, 78, 56), (236, 190, 164), (255, 238, 226)],
    "track": (150, 96, 72),
    "bevel": [(255, 228, 210, 200), (120, 70, 50, 200)],
    "sub_ink": (98, 58, 42),
    "sub_num": (92, 54, 40),
    "date": [(246, 222, 206), (160, 104, 80), (255, 240, 230)],
    "brand": (100, 58, 42),
    "hand": [(252, 222, 202), (190, 124, 94), (106, 60, 42), (60, 30, 18, 120)],
}

STYLES = [SILVER, ROSE]


def draw_layer(fn, blur=0):
    """Draws fn(draw, s) on a transparent supersampled layer, returns RGBA."""
    layer = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    fn(ImageDraw.Draw(layer), SS)
    if blur:
        layer = layer.filter(ImageFilter.GaussianBlur(blur * SS))
    return layer.resize((W, H), Image.LANCZOS)


def polar(cx, cy, r, deg):
    a = math.radians(deg - 90)
    return cx + r * math.cos(a), cy + r * math.sin(a)


def baton(d, s, deg, r0, r1, width, fill, outline=None):
    """A rectangle from radius r0 to r1 along the given clock angle."""
    a = math.radians(deg - 90)
    ux, uy = math.cos(a), math.sin(a)
    px, py = -uy * width / 2, ux * width / 2
    pts = [(CX + ux * r0 + px, CY + uy * r0 + py), (CX + ux * r1 + px, CY + uy * r1 + py),
           (CX + ux * r1 - px, CY + uy * r1 - py), (CX + ux * r0 - px, CY + uy * r0 - py)]
    d.polygon([(x * s, y * s) for x, y in pts], fill=fill, outline=outline)


INDEX_HOURS = [h for h in range(12) if h != 3]  # 3 o'clock holds the date


def index_span(h):
    return (166, 192) if h == 6 else (150, 192)


def rgba(c, a=255):
    return tuple(c) if len(c) == 4 else tuple(c) + (a,)


def shadows(d, s, st):
    for h in INDEX_HOURS:
        r0, r1 = index_span(h)
        baton(d, s, h * 30, r0, r1, 11, rgba(st["shadow"], 110))
    d.ellipse([(SUB_CX - SUB_R) * s, (SUB_CY - SUB_R) * s,
               (SUB_CX + SUB_R) * s, (SUB_CY + SUB_R) * s], outline=rgba(st["shadow"], 90), width=3 * s)


def indices(d, s, st):
    dark, mid, hi = st["index"]
    for h in INDEX_HOURS:
        r0, r1 = index_span(h)
        baton(d, s, h * 30, r0, r1, 10, rgba(dark))
        baton(d, s, h * 30, r0 + 1, r1 - 1, 7, rgba(mid))
        baton(d, s, h * 30, r0 + 2, r1 - 2, 2.5, rgba(hi))
    # Minute track at the rim.
    for m in range(60):
        if m % 5 == 0:
            continue
        a, b = polar(CX, CY, 196, m * 6), polar(CX, CY, 201, m * 6)
        d.line([(a[0] * s, a[1] * s), (b[0] * s, b[1] * s)], fill=rgba(st["track"]), width=s)


def subdial(d, s, st):
    # Recessed ring: dark upper-left inner edge, light lower-right.
    box = [(SUB_CX - SUB_R) * s, (SUB_CY - SUB_R) * s, (SUB_CX + SUB_R) * s, (SUB_CY + SUB_R) * s]
    d.arc(box, 135, 315, fill=st["bevel"][0], width=3 * s)
    d.arc(box, 315, 135, fill=st["bevel"][1], width=3 * s)
    for m in range(60):
        long = m % 5 == 0
        r0 = SUB_R - (10 if long else 7)
        a, b = polar(SUB_CX, SUB_CY, r0, m * 6), polar(SUB_CX, SUB_CY, SUB_R - 4, m * 6)
        if m % 10 == 0:
            continue  # numerals instead
        d.line([(a[0] * s, a[1] * s), (b[0] * s, b[1] * s)], fill=rgba(st["sub_ink"]),
               width=int(1.5 * s) if long else s)
    font = ImageFont.truetype(FONT, 13 * s)
    for n in range(10, 70, 10):
        x, y = polar(SUB_CX, SUB_CY, SUB_R - 17, (n % 60) * 6)
        d.text((x * s, y * s), str(n), font=font, fill=rgba(st["sub_num"]), anchor="mm")


def date_window(d, s, st):
    fill, lo, hi = st["date"]
    box = [(DATE_CX - DATE_R) * s, (DATE_CY - DATE_R) * s, (DATE_CX + DATE_R) * s, (DATE_CY + DATE_R) * s]
    d.ellipse(box, fill=rgba(fill))
    d.arc(box, 135, 315, fill=rgba(lo), width=2 * s)
    d.arc(box, 315, 135, fill=rgba(hi), width=2 * s)


def brand(d, s, st):
    """Printed name between 12 o'clock and the center."""
    font = ImageFont.truetype(FONT, 30 * s)
    d.text((CX * s, (CY - 88) * s), "RoRaRo", font=font, fill=rgba(st["brand"]), anchor="mm")


def compose_dial(st=SILVER):
    def layer(fn, blur=0):
        return draw_layer(lambda d, s: fn(d, s, st), blur)
    base = Image.fromarray(st["texture"]().astype(np.uint8)).convert("RGBA")
    base.alpha_composite(layer(shadows, blur=2.5).transform(
        (W, H), Image.AFFINE, (1, 0, -2.5, 0, 1, -2.5)))
    base.alpha_composite(layer(date_window))
    base.alpha_composite(layer(subdial))
    base.alpha_composite(layer(indices))
    base.alpha_composite(layer(brand))
    return base.convert("RGB")


def to_rgb565(img):
    """Ordered dithering keeps the subtle gradients from banding."""
    a = np.asarray(img, dtype=np.float32)
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]],
                     dtype=np.float32) / 16.0 - 0.5
    t = np.tile(bayer, (a.shape[0] // 4 + 1, a.shape[1] // 4 + 1))[:a.shape[0], :a.shape[1]]
    r = np.clip(np.floor(a[..., 0] / 8 + t + 0.5), 0, 31).astype(np.uint16)
    g = np.clip(np.floor(a[..., 1] / 4 + t + 0.5), 0, 63).astype(np.uint16)
    b = np.clip(np.floor(a[..., 2] / 8 + t + 0.5), 0, 31).astype(np.uint16)
    return ((r << 11) | (g << 5) | b).astype("<u2").tobytes()


def hand(length, width, tail, st=SILVER):
    """Dauphine hand pointing up; pivot at the center of rotation."""
    pad = 4
    w = int(width + 2 * pad) | 1
    h = int(length + tail + 2 * pad)
    px, py = w / 2, pad + length
    s = SS
    img = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    wide_y = py - 0.2 * length
    tip = (px, py - length)
    left, right = (px - width / 2, wide_y), (px + width / 2, wide_y)
    tl, tr = (px - width / 4, py + tail), (px + width / 4, py + tail)
    sc = lambda pts: [(x * s, y * s) for x, y in pts]
    # Soft symmetric halo so the hand reads on the light dial at any angle.
    halo = Image.new("RGBA", img.size, (0, 0, 0, 0))
    light, dark, line, glow = st["hand"]
    ImageDraw.Draw(halo).polygon(sc([tip, right, tr, tl, left]), fill=rgba(glow))
    img.alpha_composite(halo.filter(ImageFilter.GaussianBlur(1.6 * s)))
    # Two facets with a ridge down the middle.
    d.polygon(sc([tip, left, tl, (px, py + tail)]), fill=rgba(light))
    d.polygon(sc([tip, right, tr, (px, py + tail)]), fill=rgba(dark))
    d.polygon(sc([tip, right, tr, tl, left]), outline=rgba(line), width=s)
    img = img.resize((w, h), Image.LANCZOS)
    a = np.asarray(img, dtype=np.uint8)
    bgra = a[..., [2, 1, 0, 3]].tobytes()
    return bgra, w, h, round(px), round(py)


HANDS = {"hour": (112, 17, 16), "min": (178, 14, 20)}


def main():
    os.makedirs(OUT, exist_ok=True)
    for st in STYLES:
        dial = compose_dial(st)
        with open(os.path.join(OUT, f"{st['prefix']}_dial.bin"), "wb") as f:
            f.write(to_rgb565(dial))
        for name, dims in HANDS.items():
            with open(os.path.join(OUT, f"{st['prefix']}_{name}.bin"), "wb") as f:
                f.write(hand(*dims, st)[0])
        dial.save(f"/tmp/{st['prefix']}_preview.png")

    hdr = ["/* SPDX-License-Identifier: AGPL-3.0-or-later */",
           "/* Generated by tools/gen_faces.py, do not edit. */",
           "#pragma once", "",
           f"#define GUILLOCHE_DIAL_W {W}", f"#define GUILLOCHE_DIAL_H {H}",
           f"#define GUILLOCHE_SUB_CX {SUB_CX:.0f}", f"#define GUILLOCHE_SUB_CY {SUB_CY:.0f}",
           f"#define GUILLOCHE_SUB_R {SUB_R}",
           f"#define GUILLOCHE_DATE_CX {DATE_CX:.0f}", f"#define GUILLOCHE_DATE_CY {DATE_CY:.0f}"]
    for name, dims in HANDS.items():
        _, w, h, px, py = hand(*dims)
        up = name.upper()
        hdr += [f"#define GUILLOCHE_{up}_W {w}", f"#define GUILLOCHE_{up}_H {h}",
                f"#define GUILLOCHE_{up}_PIVOT_X {px}", f"#define GUILLOCHE_{up}_PIVOT_Y {py}"]
    with open(os.path.join(OUT, "guilloche_assets.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")
    print("written to", OUT, "(previews: /tmp/<style>_preview.png)")


if __name__ == "__main__":
    main()
