#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders small UI bitmaps into main/ui_icons/ as ARGB8888 (B,G,R,A bytes):

  flag_<lang>.bin   36x24 language flags for the watch's language chooser
                    (the watch has no colour emoji font, so the Unicode
                    flags used by the app and web page are drawn here)
  app_<name>.bin    64x64 launcher icons (debug, weather, snake, settings)
  wx_<cat>_{96,40}.bin  weather icons, order = wx_icon_t in main/weather.h

plus ui_icons_assets.h with sizes. Output is committed; rerun after
changing a design or adding a language. Needs Pillow and numpy.
"""

import os

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "main", "ui_icons")
SS = 8
FW, FH = 36, 24

RED, WHITE, BLUE = (200, 16, 46), (255, 255, 255), (0, 40, 104)


def nordic(w, h, bg, cross, cx, cw, inner=None, iw=0):
    """Nordic cross flag on a w x h grid; cross centred on column cx."""
    def draw(d, sx, sy):
        d.rectangle([0, 0, w * sx, h * sy], fill=bg)
        cy = h / 2
        d.rectangle([(cx - cw / 2) * sx, 0, (cx + cw / 2) * sx, h * sy], fill=cross)
        d.rectangle([0, (cy - cw / 2) * sy, w * sx, (cy + cw / 2) * sy], fill=cross)
        if inner:
            d.rectangle([(cx - iw / 2) * sx, 0, (cx + iw / 2) * sx, h * sy], fill=inner)
            d.rectangle([0, (cy - iw / 2) * sy, w * sx, (cy + iw / 2) * sy], fill=inner)
    return w, h, draw


def stripes(colors, vertical=False):
    def draw(d, sx, sy):
        n = len(colors)
        for i, c in enumerate(colors):
            if vertical:
                d.rectangle([i * 3 / n * sx, 0, (i + 1) * 3 / n * sx, 2 * sy], fill=c)
            else:
                d.rectangle([0, i * 2 / n * sy, 3 * sx, (i + 1) * 2 / n * sy], fill=c)
    return 3, 2, draw


def union_jack():
    def draw(d, sx, sy):
        W, H = 60 * sx, 30 * sy
        d.rectangle([0, 0, W, H], fill=BLUE)
        d.line([(0, 0), (W, H)], fill=WHITE, width=int(6 * sy))
        d.line([(0, H), (W, 0)], fill=WHITE, width=int(6 * sy))
        d.line([(0, 0), (W, H)], fill=RED, width=int(2 * sy))
        d.line([(0, H), (W, 0)], fill=RED, width=int(2 * sy))
        d.rectangle([25 * sx, 0, 35 * sx, H], fill=WHITE)
        d.rectangle([0, 10 * sy, W, 20 * sy], fill=WHITE)
        d.rectangle([27 * sx, 0, 33 * sx, H], fill=RED)
        d.rectangle([0, 12 * sy, W, 18 * sy], fill=RED)
    return 60, 30, draw


def stars_and_stripes():
    def draw(d, sx, sy):
        red, blue = (178, 34, 52), (60, 59, 110)
        for i in range(13):
            d.rectangle([0, i * sy, 19 * sx, (i + 1) * sy], fill=red if i % 2 == 0 else WHITE)
        d.rectangle([0, 0, 7.6 * sx, 7 * sy], fill=blue)
        for r in range(4):
            for c in range(5):
                x, y = (0.9 + c * 1.5) * sx, (0.9 + r * 1.75) * sy
                d.ellipse([x - 0.3 * sx, y - 0.3 * sy, x + 0.3 * sx, y + 0.3 * sy], fill=WHITE)
    return 19, 13, draw


FLAGS = {
    "en": union_jack(),
    "en-US": stars_and_stripes(),
    "nb": nordic(22, 16, RED, WHITE, 8, 4, BLUE, 2),
    "nn": nordic(22, 16, RED, WHITE, 8, 4, BLUE, 2),
    "is": nordic(25, 18, (2, 82, 156), WHITE, 9, 4, (220, 30, 53), 2),
    "de": stripes([(0, 0, 0), (221, 0, 0), (255, 206, 0)]),
    "sv": nordic(16, 10, (0, 106, 167), (254, 204, 0), 6, 2),
    "da": nordic(37, 28, (200, 16, 46), WHITE, 14, 4),
    "pl": stripes([WHITE, (220, 20, 60)]),
    "nl": stripes([(174, 28, 40), WHITE, (33, 70, 139)]),
    "fi": nordic(18, 11, WHITE, (0, 47, 108), 6.5, 3),
}


def flag(spec):
    gw, gh, draw = spec
    W, H = FW * SS, FH * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    art = Image.new("RGBA", (W, H))
    draw(ImageDraw.Draw(art), W / gw, H / gh)
    mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 1], radius=3 * SS, fill=255)
    img.paste(art, (0, 0), mask)
    ImageDraw.Draw(img).rounded_rectangle([0, 0, W - 1, H - 1], radius=3 * SS,
                                          outline=(255, 255, 255, 90), width=SS)
    return img.resize((FW, FH), Image.LANCZOS)


def app_debug():
    S = 64 * SS
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    # Rounded tile with a vertical teal gradient.
    grad = Image.new("RGBA", (S, S))
    top, bot = np.array([38, 166, 154]), np.array([0, 96, 100])
    t = np.linspace(0, 1, S)[:, None, None]
    arr = (top * (1 - t) + bot * t).astype(np.uint8)
    grad = Image.fromarray(np.dstack([np.repeat(arr, S, axis=1), np.full((S, S, 1), 255, np.uint8)]))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=14 * SS, fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    # Oscilloscope grid and trace: "live readings".
    for i in (16, 32, 48):
        d.line([(10 * SS, i * SS), (54 * SS, i * SS)], fill=(255, 255, 255, 50), width=SS)
        d.line([(i * SS, 10 * SS), (i * SS, 54 * SS)], fill=(255, 255, 255, 50), width=SS)
    pts = [(10, 34), (20, 34), (25, 20), (31, 46), (37, 26), (42, 34), (54, 34)]
    d.line([(x * SS, y * SS) for x, y in pts], fill=(255, 255, 255, 255), width=4 * SS, joint="curve")
    return img.resize((64, 64), Image.LANCZOS)


def tile(top, bot):
    """Rounded launcher tile with a vertical gradient, at SS resolution."""
    S = 64 * SS
    t = np.linspace(0, 1, S)[:, None, None]
    arr = (np.array(top) * (1 - t) + np.array(bot) * t).astype(np.uint8)
    grad = Image.fromarray(np.dstack([np.repeat(arr, S, axis=1), np.full((S, S, 1), 255, np.uint8)]))
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=14 * SS, fill=255)
    img.paste(grad, (0, 0), mask)
    return img


# --- Weather drawing, in a 100x100 design space scaled by k ---

SUN, MOON = (255, 196, 0, 255), (225, 228, 240, 255)
CLOUD, DARK_CLOUD = (236, 239, 244, 255), (150, 156, 170, 255)
DROP, FLAKE, BOLT, FOGC = (80, 160, 255, 255), (255, 255, 255, 255), (255, 214, 0, 255), (190, 196, 206, 255)


def sun(d, k, cx, cy, r):
    import math
    for i in range(8):
        a = i * math.pi / 4
        d.line([(cx + math.cos(a) * r * 1.35) * k, (cy + math.sin(a) * r * 1.35) * k,
                (cx + math.cos(a) * r * 1.75) * k, (cy + math.sin(a) * r * 1.75) * k],
               fill=SUN, width=int(r * 0.28 * k))
    d.ellipse([(cx - r) * k, (cy - r) * k, (cx + r) * k, (cy + r) * k], fill=SUN)


def moon(img, k, cx, cy, r):
    m = Image.new("L", img.size, 0)
    md = ImageDraw.Draw(m)
    md.ellipse([(cx - r) * k, (cy - r) * k, (cx + r) * k, (cy + r) * k], fill=255)
    md.ellipse([(cx - r * 0.35) * k, (cy - r * 1.15) * k, (cx + r * 1.45) * k, (cy + r * 0.65) * k], fill=0)
    img.paste(Image.new("RGBA", img.size, MOON), (0, 0), m)


def cloud(d, k, x, y, w, color):
    """Cloud whose bottom-left is at (x, y), width w."""
    h = w * 0.5
    d.ellipse([(x + w * 0.05) * k, (y - h * 0.9) * k, (x + w * 0.5) * k, (y) * k], fill=color)
    d.ellipse([(x + w * 0.28) * k, (y - h * 1.35) * k, (x + w * 0.8) * k, (y - h * 0.1) * k], fill=color)
    d.ellipse([(x + w * 0.55) * k, (y - h * 0.85) * k, (x + w) * k, (y) * k], fill=color)
    d.rounded_rectangle([(x + w * 0.2) * k, (y - h * 0.5) * k, (x + w * 0.85) * k, y * k],
                        radius=h * 0.25 * k, fill=color)


def drops(d, k, n, x0=30, y0=72):
    for i in range(n):
        x = x0 + i * 16
        d.line([(x + 4) * k, y0 * k, x * k, (y0 + 14) * k], fill=DROP, width=int(5 * k))


def flakes(d, k, xs, y=80):
    for x in xs:
        for a in (0, 60, 120):
            import math
            r = 6
            dx, dy = math.cos(math.radians(a)) * r, math.sin(math.radians(a)) * r
            d.line([(x - dx) * k, (y - dy) * k, (x + dx) * k, (y + dy) * k], fill=FLAKE, width=int(2.5 * k))


def weather_icon(cat, size):
    k = size * SS / 100
    img = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    if cat == "clear_day":
        sun(d, k, 50, 50, 20)
    elif cat == "clear_night":
        moon(img, k, 50, 50, 28)
    elif cat == "partly_day":
        sun(d, k, 38, 38, 15)
        cloud(d, k, 28, 82, 64, CLOUD)
    elif cat == "partly_night":
        moon(img, k, 38, 36, 20)
        d = ImageDraw.Draw(img)
        cloud(d, k, 28, 82, 64, CLOUD)
    elif cat == "cloudy":
        cloud(d, k, 8, 60, 56, DARK_CLOUD)
        cloud(d, k, 26, 80, 66, CLOUD)
    elif cat == "fog":
        cloud(d, k, 16, 56, 68, CLOUD)
        for y in (68, 80):
            d.rounded_rectangle([14 * k, (y - 3) * k, 86 * k, (y + 3) * k], radius=3 * k, fill=FOGC)
    elif cat in ("rain", "sleet", "snow", "thunder"):
        cloud(d, k, 14, 64, 72, DARK_CLOUD if cat == "thunder" else CLOUD)
        if cat == "rain":
            drops(d, k, 3)
        elif cat == "sleet":
            drops(d, k, 1, 32)
            flakes(d, k, [64])
        elif cat == "snow":
            flakes(d, k, [34, 52, 70])
        else:
            d.polygon([(54 * k, 62 * k), (40 * k, 82 * k), (50 * k, 82 * k), (44 * k, 98 * k),
                       (62 * k, 74 * k), (52 * k, 74 * k), (58 * k, 62 * k)], fill=BOLT)
    return img.resize((size, size), Image.LANCZOS)


WX_CATS = ["clear_day", "clear_night", "partly_day", "partly_night", "cloudy",
           "fog", "rain", "sleet", "snow", "thunder"]


def app_weather():
    img = tile((66, 133, 244), (21, 87, 176))
    w = weather_icon("partly_day", 64 * SS // SS * 1)
    big = weather_icon("partly_day", 52).resize((52 * SS, 52 * SS), Image.LANCZOS)
    img.alpha_composite(big, (6 * SS, 8 * SS))
    return img.resize((64, 64), Image.LANCZOS)


def app_snake():
    img = tile((102, 187, 106), (46, 125, 50))
    d = ImageDraw.Draw(img)
    k = SS
    body = [(14, 46), (14, 30), (30, 30), (30, 44), (46, 44), (46, 22)]
    d.line([(x * k, y * k) for x, y in body], fill=(255, 255, 255, 255), width=8 * k, joint="curve")
    for x, y in (body[0],):
        d.ellipse([(x - 4) * k, (y - 4) * k, (x + 4) * k, (y + 4) * k], fill=(255, 255, 255, 255))
    hx, hy = body[-1]
    d.ellipse([(hx - 6) * k, (hy - 6) * k, (hx + 6) * k, (hy + 6) * k], fill=(255, 255, 255, 255))
    d.ellipse([(hx - 2) * k, (hy - 3) * k, (hx + 1) * k, (hy) * k], fill=(30, 60, 30, 255))
    d.ellipse([(50 - 4) * k, (50 - 4) * k, (50 + 4) * k, (50 + 4) * k], fill=(229, 57, 53, 255))
    return img.resize((64, 64), Image.LANCZOS)


def app_settings():
    import math
    img = tile((120, 144, 156), (55, 71, 79))
    d = ImageDraw.Draw(img)
    k = SS
    cx = cy = 32
    # Gear: 8 teeth around a ring, with a hole in the middle.
    pts = []
    teeth, r_out, r_in = 8, 23, 17
    for i in range(teeth * 4):
        a = 2 * math.pi * i / (teeth * 4) - math.pi / (teeth * 4) * 1.5
        r = r_out if (i % 4) in (1, 2) else r_in
        pts.append(((cx + r * math.cos(a)) * k, (cy + r * math.sin(a)) * k))
    d.polygon(pts, fill=(255, 255, 255, 255))
    d.ellipse([(cx - 7) * k, (cy - 7) * k, (cx + 7) * k, (cy + 7) * k], fill=(88, 108, 118, 255))
    return img.resize((64, 64), Image.LANCZOS)


def save(img, name):
    a = np.asarray(img.convert("RGBA"), dtype=np.uint8)
    with open(os.path.join(OUT, name + ".bin"), "wb") as f:
        f.write(a[..., [2, 1, 0, 3]].tobytes())


def main():
    os.makedirs(OUT, exist_ok=True)
    for lang, spec in FLAGS.items():
        save(flag(spec), f"flag_{lang}")
    save(app_debug(), "app_debug")
    save(app_weather(), "app_weather")
    save(app_snake(), "app_snake")
    save(app_settings(), "app_settings")
    for cat in WX_CATS:
        for size in (96, 40):
            save(weather_icon(cat, size), f"wx_{cat}_{size}")
    hdr = ["/* SPDX-License-Identifier: AGPL-3.0-or-later */",
           "/* Generated by tools/gen_ui_icons.py, do not edit. */",
           "#pragma once", "",
           f"#define UI_FLAG_W {FW}", f"#define UI_FLAG_H {FH}",
           "#define UI_APP_ICON_SIZE 64", "",
           "/* Languages with a flag, as \"code\" list for CMake and C. */",
           "#define UI_FLAG_LANGS " + " ".join(f'"{l}"' for l in FLAGS)]
    open(os.path.join(OUT, "ui_icons_assets.h"), "w").write("\n".join(hdr) + "\n")
    print("icons written to", OUT, ":", ", ".join(FLAGS))


if __name__ == "__main__":
    main()
