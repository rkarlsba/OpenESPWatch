#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders the bitmaps for the textured watch faces into main/faces/.

A dial is a TEXTURE (a luminance pattern) seen through a PALETTE (colour
ramps and ink). Every texture is rendered in every palette, so the
palette can be changed on the watch without rendering anything there:

  <texture>_<palette>_dial.bin  410x502 RGB565 (little endian)
  hand_<palette>_hour.bin       ARGB8888 (B,G,R,A bytes), pointing up
  hand_<palette>_min.bin        ARGB8888 minute hand

plus faces_assets.h with the shared geometry, hand pivots and the palette
table (ids, name strings, runtime colours) for face_textured.c. Static
parts (texture, indices, sub-dial, date window, name) are baked into the
dial so the watch only draws the hands at runtime.

To add a palette, add it to PALETTES and S_PAL_<ID> to i18n/*.json. The
output is committed; rerun only when changing the design. Needs Pillow and
numpy. Preview: python3 tools/gen_faces.py --preview TEXTURE PALETTE
"""

import math
import os
import sys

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

# Luminance of a texture is centred around DIAL_T on the palette ramp.
DIAL_T = 0.74


def grid():
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = x - CX, y - CY
    return x, y, dx, dy, np.hypot(dx, dy), np.arctan2(dy, dx)


def subdial_texture(x, y, lum, offset):
    """Concentric circular guilloché inside the small-seconds sub-dial."""
    sr = np.hypot(x - SUB_CX, y - SUB_CY)
    sub = 0.03 * np.sin(sr * 2.4) + offset + 0.03 * ((-(x - SUB_CX) - (y - SUB_CY)) / (2 * SUB_R))
    return np.where(sr < SUB_R - 3, sub, lum)


def texture_guilloche():
    """Fine wavy rings, soft light from the upper left, darker rim."""
    x, y, dx, dy, r, th = grid()
    waves = np.sin(r * 1.15 + 2.6 * np.sin(th * 11.0))
    waves += 0.6 * np.sin(r * 0.55 - 3.4 * np.sin(th * 7.0 + 1.3))
    shade = 0.035 * waves / 1.6
    shade += 0.07 * ((-dx - dy) / (W + H)) * 2.0
    shade -= 0.10 * np.clip((r - 150) / 120, 0, 1) ** 2
    shade = subdial_texture(x, y, shade, -0.03)
    return DIAL_T + shade * 1.6


def texture_sunburst():
    """Fine engine-turned rings that zigzag gently around the dial. The
    zigzags line up radially, so soft, uneven rays appear in the pattern
    itself, as on a real sunburst guilloché; broad sectors of light and
    shade sit underneath."""
    x, y, dx, dy, r, th = grid()
    rng = np.random.default_rng(11)

    # Uneven ray spacing: the angle is warped by slow noise, so some rays
    # crowd together and others drift apart.
    warp = np.zeros_like(th)
    for k in (3, 5, 7, 11):
        warp += rng.uniform(0.02, 0.05) * np.sin(k * th + rng.uniform(0, 2 * np.pi))
    rays = 72
    u = rays * (th + warp) / (2 * np.pi) + 0.0015 * r
    # Softened zigzag: rounded kinks instead of sharp chevrons.
    zig = np.arcsin(0.97 * np.sin(2 * np.pi * u)) / np.arcsin(0.97)
    # Its depth varies from ray to ray and grows towards the rim.
    depth = 5.0 + 1.8 * np.sin(5 * th + 1.3) * np.sin(3 * th + 0.4)
    depth *= np.clip(r / 70, 0.15, 1)

    # Fine rings (period ~3.5 px) bent by the zigzag, plus a slower second
    # set that beats against them for the shimmer.
    ring = np.sin(r * 1.8 + depth * zig)
    ring += 0.5 * np.sin(r * 0.9 + 0.6 * depth * zig + 0.8)
    lum = 0.032 * ring / 1.5
    # The two flanks of each zigzag face the light differently, a soft
    # tone step along every ray.
    lum += 0.010 * np.cos(2 * np.pi * u) * np.cos(th + 0.25 * np.pi) * np.clip(r / 60, 0, 1)

    # Broad sunburst reflection, smooth and slightly irregular.
    sheen = np.cos(2 * (th + 0.80 * np.pi)) + 0.35 * np.cos(4 * th + 0.6 + 0.4 * np.sin(3 * th))
    lum += 0.085 * sheen * np.clip(r / 120, 0, 1)
    # Light from the upper left, warm glow in the middle, darker rim.
    lum += 0.06 * ((-dx - dy) / (W + H)) * 2.0
    lum += 0.05 * np.exp(-(r / 90) ** 2)
    lum -= 0.24 * np.clip((r - 150) / 110, 0, 1) ** 1.6
    lum = subdial_texture(x, y, lum, 0.02)
    return DIAL_T + lum * 1.7


TEXTURES = {"guilloche": texture_guilloche, "sunburst": texture_sunburst}


def ramp(t, stops):
    """Piecewise linear colour ramp; t may be a scalar or an array."""
    t = np.clip(np.asarray(t, dtype=np.float32), 0, 1)
    out = np.zeros(t.shape + (3,), dtype=np.float32)
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        f = ((t - t0) / (t1 - t0))[..., None]
        m = ((t >= t0) & (t <= t1))[..., None]
        out = np.where(m, np.array(c0) * (1 - f) + np.array(c1) * f, out)
    return out


def c(stops, t):
    return tuple(int(round(v)) for v in ramp(t, stops))


def ramp5(*colors):
    return list(zip((0.0, 0.30, 0.55, 0.75, 1.0), colors))


STEEL = ramp5((40, 42, 50), (120, 122, 134), (180, 182, 194), (214, 216, 226), (255, 255, 255))

# dial: ramp the texture is seen through; metal: indices, hands, date
# disc (defaults to dial); ink: printed text, "dark" or "light".
PALETTES = {
    "silver": {"dial": ramp5((60, 60, 74), (162, 160, 174), (196, 194, 206), (226, 224, 234), (252, 252, 255)),
               "ink": "dark"},
    "rose": {"dial": ramp5((70, 40, 30), (138, 86, 64), (196, 140, 112), (226, 176, 148), (250, 222, 204)),
             "ink": "dark"},
    "champagne": {"dial": ramp5((66, 52, 30), (146, 124, 84), (200, 182, 142), (230, 214, 178), (252, 244, 224)),
                  "ink": "dark"},
    "blue": {"dial": ramp5((6, 16, 40), (22, 48, 100), (40, 80, 148), (66, 112, 186), (160, 196, 240)),
             "metal": STEEL, "ink": "light"},
    "green": {"dial": ramp5((6, 26, 16), (18, 62, 40), (32, 98, 64), (56, 132, 92), (150, 206, 170)),
              "metal": STEEL, "ink": "light"},
    "anthracite": {"dial": ramp5((10, 10, 12), (34, 36, 40), (60, 62, 68), (88, 91, 98), (170, 172, 180)),
                   "metal": STEEL, "ink": "light"},
}


def style(pal):
    """Every colour the drawing code needs, derived from a palette."""
    dial, metal = pal["dial"], pal.get("metal", pal["dial"])
    dark = pal["ink"] == "dark"
    ink = c(dial, 0.12) if dark else (238, 238, 244)
    return {
        "shadow": c(dial, 0.0),
        "index": [c(metal, 0.35), c(metal, 0.86), c(metal, 1.0)],
        "track": c(dial, 0.38) if dark else c(dial, 0.95),
        "bevel": [c(dial, 1.0) + (200,), c(dial, 0.3) + (200,)],
        "sub_ink": ink,
        "sub_num": ink,
        "date": [c(metal, 0.93), c(metal, 0.45), c(metal, 1.0)],
        "brand": ink,
        "hand": [c(metal, 1.0), c(metal, 0.55), c(metal, 0.15), c(dial, 0.0) + (120,)],
        # Drawn at runtime by face_textured.c.
        "rt_date": c(metal, 0.15),
        "rt_sec": ink,
        "rt_cap": c(metal, 0.86),
        "rt_cap_border": c(metal, 0.3),
        "rt_pin": c(metal, 0.08),
        # The classic face is drawn entirely at runtime in these colours.
        "cl_bg": tuple(int(v * 0.3) for v in c(dial, 0.0)) if dark else c(dial, 0.15),
        "cl_tick": c(metal, 0.7),
        "cl_hand": c(metal, 1.0),
    }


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
    font = ImageFont.truetype(FONT, 22 * s)
    d.text((CX * s, (CY - 88) * s), "OpenESPWatch", font=font, fill=rgba(st["brand"]), anchor="mm")


def compose_dial(lum, pal):
    st = style(pal)

    def layer(fn, blur=0):
        return draw_layer(lambda d, s: fn(d, s, st), blur)
    base = Image.fromarray(np.clip(ramp(lum, pal["dial"]), 0, 255).astype(np.uint8)).convert("RGBA")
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


def hand(length, width, tail, st):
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


def hex6(rgb):
    return "0x%02X%02X%02X" % rgb


def write_header():
    _, hw, hh, hpx, hpy = hand(*HANDS["hour"], style(PALETTES["silver"]))
    _, mw, mh, mpx, mpy = hand(*HANDS["min"], style(PALETTES["silver"]))
    hdr = ["/* SPDX-License-Identifier: AGPL-3.0-or-later */",
           "/* Generated by tools/gen_faces.py, do not edit. */",
           "#pragma once", "",
           f"#define FACE_DIAL_W {W}", f"#define FACE_DIAL_H {H}",
           f"#define FACE_SUB_CX {SUB_CX:.0f}", f"#define FACE_SUB_CY {SUB_CY:.0f}",
           f"#define FACE_SUB_R {SUB_R}",
           f"#define FACE_DATE_CX {DATE_CX:.0f}", f"#define FACE_DATE_CY {DATE_CY:.0f}",
           f"#define FACE_HOUR_W {hw}", f"#define FACE_HOUR_H {hh}",
           f"#define FACE_HOUR_PIVOT_X {hpx}", f"#define FACE_HOUR_PIVOT_Y {hpy}",
           f"#define FACE_MIN_W {mw}", f"#define FACE_MIN_H {mh}",
           f"#define FACE_MIN_PIVOT_X {mpx}", f"#define FACE_MIN_PIVOT_Y {mpy}", "",
           f"#define FACE_PALETTE_COUNT {len(PALETTES)}",
           "/* { id, name, date, small seconds, cap, cap border, pin,",
           " *   classic background, classic ticks, classic hands } */",
           "#define FACE_PALETTES \\"]
    for pid, pal in PALETTES.items():
        st = style(pal)
        cols = ", ".join(hex6(st[k]) for k in ("rt_date", "rt_sec", "rt_cap", "rt_cap_border", "rt_pin",
                                                "cl_bg", "cl_tick", "cl_hand"))
        hdr.append(f'    {{ "{pid}", S_PAL_{pid.upper()}, {cols} }}, \\')
    hdr[-1] = hdr[-1][:-3]
    with open(os.path.join(OUT, "faces_assets.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")


def preview(tex, pid):
    """Dial with hands at 10:09, a date and the small seconds, as PNG."""
    pal = PALETTES[pid]
    st = style(pal)
    img = compose_dial(TEXTURES[tex](), pal).convert("RGBA")
    d = ImageDraw.Draw(img)
    d.text((DATE_CX, DATE_CY), "28", font=ImageFont.truetype(FONT, 24), fill=st["rt_date"] + (255,), anchor="mm")
    a = math.radians(32 * 6 - 90)
    d.line([(SUB_CX - 10 * math.cos(a), SUB_CY - 10 * math.sin(a)),
            (SUB_CX + 50 * math.cos(a), SUB_CY + 50 * math.sin(a))], fill=st["rt_sec"] + (255,), width=2)
    for name, deg in (("hour", 10 * 30 + 9 * 0.5), ("min", 9 * 6)):
        data, w, h, px, py = hand(*HANDS[name], st)
        arr = np.frombuffer(data, np.uint8).reshape(h, w, 4)[..., [2, 1, 0, 3]]
        layer = Image.new("RGBA", (400, 400), (0, 0, 0, 0))
        layer.paste(Image.fromarray(arr.copy()), (200 - px, 200 - py))
        img.alpha_composite(layer.rotate(-deg, center=(200, 200), resample=Image.BICUBIC),
                            (int(CX) - 200, int(CY) - 200))
    d = ImageDraw.Draw(img)
    d.ellipse([CX - 8, CY - 8, CX + 8, CY + 8], fill=st["rt_cap"] + (255,), outline=st["rt_cap_border"] + (255,))
    d.ellipse([CX - 2.5, CY - 2.5, CX + 2.5, CY + 2.5], fill=st["rt_pin"] + (255,))
    return img.convert("RGB")


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "--preview":
        path = f"/tmp/{sys.argv[2]}_{sys.argv[3]}.png"
        preview(sys.argv[2], sys.argv[3]).save(path)
        print("preview:", path)
        return
    os.makedirs(OUT, exist_ok=True)
    for pid, pal in PALETTES.items():
        st = style(pal)
        for name, dims in HANDS.items():
            with open(os.path.join(OUT, f"hand_{pid}_{name}.bin"), "wb") as f:
                f.write(hand(*dims, st)[0])
    for tex, fn in TEXTURES.items():
        lum = fn()
        for pid, pal in PALETTES.items():
            with open(os.path.join(OUT, f"{tex}_{pid}_dial.bin"), "wb") as f:
                f.write(to_rgb565(compose_dial(lum, pal)))
            print(" ", tex, pid)
    write_header()
    print("written to", OUT)


if __name__ == "__main__":
    main()
