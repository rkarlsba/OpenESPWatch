#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders the bitmaps for the "guilloche" watch face into main/faces/:

  guilloche_dial.bin   410x502 RGB565 (little endian), the static dial
  guilloche_hour.bin   ARGB8888 (B,G,R,A bytes) hour hand, pointing up
  guilloche_min.bin    ARGB8888 minute hand, pointing up
  guilloche_assets.h   sizes, pivots and dial geometry for face_guilloche.c

Everything static (texture, indices, sub-dial, date window) is baked into
the dial so the watch only draws the hands at runtime. The output is
committed; rerun only when changing the design. Needs Pillow and numpy.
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


def texture():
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


def shadows(d, s):
    for h in INDEX_HOURS:
        r0, r1 = index_span(h)
        baton(d, s, h * 30, r0, r1, 11, (40, 40, 60, 110))
    d.ellipse([(SUB_CX - SUB_R) * s, (SUB_CY - SUB_R) * s,
               (SUB_CX + SUB_R) * s, (SUB_CY + SUB_R) * s], outline=(40, 40, 60, 90), width=3 * s)


def indices(d, s):
    for h in INDEX_HOURS:
        r0, r1 = index_span(h)
        baton(d, s, h * 30, r0, r1, 10, (120, 122, 136, 255))
        baton(d, s, h * 30, r0 + 1, r1 - 1, 7, (206, 208, 220, 255))
        baton(d, s, h * 30, r0 + 2, r1 - 2, 2.5, (255, 255, 255, 255))
    # Minute track at the rim.
    for m in range(60):
        if m % 5 == 0:
            continue
        a, b = polar(CX, CY, 196, m * 6), polar(CX, CY, 201, m * 6)
        d.line([(a[0] * s, a[1] * s), (b[0] * s, b[1] * s)], fill=(150, 150, 166, 255), width=s)


def subdial(d, s):
    # Recessed ring: dark upper-left inner edge, light lower-right.
    box = [(SUB_CX - SUB_R) * s, (SUB_CY - SUB_R) * s, (SUB_CX + SUB_R) * s, (SUB_CY + SUB_R) * s]
    d.arc(box, 135, 315, fill=(255, 255, 255, 200), width=3 * s)
    d.arc(box, 315, 135, fill=(110, 110, 130, 200), width=3 * s)
    for m in range(60):
        long = m % 5 == 0
        r0 = SUB_R - (10 if long else 7)
        a, b = polar(SUB_CX, SUB_CY, r0, m * 6), polar(SUB_CX, SUB_CY, SUB_R - 4, m * 6)
        if m % 10 == 0:
            continue  # numerals instead
        d.line([(a[0] * s, a[1] * s), (b[0] * s, b[1] * s)], fill=(70, 70, 86, 255),
               width=int(1.5 * s) if long else s)
    font = ImageFont.truetype(FONT, 13 * s)
    for n in range(10, 70, 10):
        x, y = polar(SUB_CX, SUB_CY, SUB_R - 17, (n % 60) * 6)
        d.text((x * s, y * s), str(n), font=font, fill=(60, 60, 76, 255), anchor="mm")


def date_window(d, s):
    box = [(DATE_CX - DATE_R) * s, (DATE_CY - DATE_R) * s, (DATE_CX + DATE_R) * s, (DATE_CY + DATE_R) * s]
    d.ellipse(box, fill=(244, 243, 248, 255))
    d.arc(box, 135, 315, fill=(150, 150, 168, 255), width=2 * s)
    d.arc(box, 315, 135, fill=(255, 255, 255, 255), width=2 * s)


def brand(d, s):
    """Printed name between 12 o'clock and the center."""
    font = ImageFont.truetype(FONT, 30 * s)
    d.text((CX * s, (CY - 88) * s), "RoRaRo", font=font, fill=(58, 58, 74, 255), anchor="mm")


def compose_dial():
    base = Image.fromarray(texture().astype(np.uint8)).convert("RGBA")
    base.alpha_composite(draw_layer(shadows, blur=2.5).transform(
        (W, H), Image.AFFINE, (1, 0, -2.5, 0, 1, -2.5)))
    base.alpha_composite(draw_layer(date_window))
    base.alpha_composite(draw_layer(subdial))
    base.alpha_composite(draw_layer(indices))
    base.alpha_composite(draw_layer(brand))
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


def hand(length, width, tail):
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
    ImageDraw.Draw(halo).polygon(sc([tip, right, tr, tl, left]), fill=(30, 30, 50, 120))
    img.alpha_composite(halo.filter(ImageFilter.GaussianBlur(1.6 * s)))
    # Two facets with a ridge down the middle.
    d.polygon(sc([tip, left, tl, (px, py + tail)]), fill=(236, 237, 244, 255))
    d.polygon(sc([tip, right, tr, (px, py + tail)]), fill=(150, 152, 166, 255))
    d.polygon(sc([tip, right, tr, tl, left]), outline=(80, 80, 96, 255), width=s)
    img = img.resize((w, h), Image.LANCZOS)
    a = np.asarray(img, dtype=np.uint8)
    bgra = a[..., [2, 1, 0, 3]].tobytes()
    return bgra, w, h, round(px), round(py)


def main():
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "guilloche_dial.bin"), "wb") as f:
        f.write(to_rgb565(compose_dial()))

    hdr = ["/* SPDX-License-Identifier: AGPL-3.0-or-later */",
           "/* Generated by tools/gen_faces.py, do not edit. */",
           "#pragma once", "",
           f"#define GUILLOCHE_DIAL_W {W}", f"#define GUILLOCHE_DIAL_H {H}",
           f"#define GUILLOCHE_SUB_CX {SUB_CX:.0f}", f"#define GUILLOCHE_SUB_CY {SUB_CY:.0f}",
           f"#define GUILLOCHE_SUB_R {SUB_R}",
           f"#define GUILLOCHE_DATE_CX {DATE_CX:.0f}", f"#define GUILLOCHE_DATE_CY {DATE_CY:.0f}"]
    for name, (length, width, tail) in {"hour": (112, 17, 16), "min": (178, 14, 20)}.items():
        data, w, h, px, py = hand(length, width, tail)
        with open(os.path.join(OUT, f"guilloche_{name}.bin"), "wb") as f:
            f.write(data)
        up = name.upper()
        hdr += [f"#define GUILLOCHE_{up}_W {w}", f"#define GUILLOCHE_{up}_H {h}",
                f"#define GUILLOCHE_{up}_PIVOT_X {px}", f"#define GUILLOCHE_{up}_PIVOT_Y {py}"]
    with open(os.path.join(OUT, "guilloche_assets.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")
    compose_dial().save("/tmp/guilloche_preview.png")
    print("written to", OUT, "(preview: /tmp/guilloche_preview.png)")


if __name__ == "__main__":
    main()
