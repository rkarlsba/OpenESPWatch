#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders small UI bitmaps into main/ui_icons/ as ARGB8888 (B,G,R,A bytes):

  flag_<lang>.bin   36x24 language flags for the watch's language chooser
                    (the watch has no colour emoji font, so the Unicode
                    flags used by the app and web page are drawn here)
  app_<name>.bin    64x64 launcher icons (debug, weather, snake, settings,
                    messages, reader, stopwatch, alarm, steps, about)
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


def with_shield(base, fill, border, inner=None, x=1.1):
    """A tricolour with a small coat-of-arms shield near the hoist."""
    _, _, draw0 = base

    def draw(d, sx, sy):
        draw0(d, sx, sy)
        l, r, t, m, b = (x - 0.38) * sx, (x + 0.38) * sx, 0.45 * sy, 1.15 * sy, 1.55 * sy
        pts = [(l, t), (r, t), (r, m), ((l + r) / 2, b), (l, m)]
        d.polygon(pts, fill=fill, outline=border, width=max(1, int(0.05 * sx)))
        if inner:
            inner(d, sx, sy, l, r, t, b)
    return 3, 2, draw


def white_cross(d, sx, sy, l, r, t, b):
    cx, w = (l + r) / 2, (r - l) * 0.12
    d.rectangle([cx - w, t + 0.12 * sy, cx + w, b - 0.2 * sy], fill=WHITE)
    d.rectangle([l + 0.12 * sx, t + 0.35 * sy, r - 0.12 * sx, t + 0.35 * sy + 2 * w], fill=WHITE)


def checkers(d, sx, sy, l, r, t, b):
    n = 5
    cw, ch = (r - l) / n, (b - t) * 0.75 / n
    for i in range(n):
        for j in range(n):
            if (i + j) % 2 == 0:
                d.rectangle([l + i * cw, t + j * ch, l + (i + 1) * cw, t + (j + 1) * ch], fill=RED)


def czech(d, sx, sy):
    d.rectangle([0, 0, 3 * sx, sy], fill=WHITE)
    d.rectangle([0, sy, 3 * sx, 2 * sy], fill=(215, 20, 26))
    d.polygon([(0, 0), (1.5 * sx, sy), (0, 2 * sy)], fill=(17, 69, 126))


def portugal(d, sx, sy):
    d.rectangle([0, 0, 1.2 * sx, 2 * sy], fill=(4, 106, 56))
    d.rectangle([1.2 * sx, 0, 3 * sx, 2 * sy], fill=(218, 41, 28))
    d.ellipse([0.8 * sx, 0.6 * sy, 1.6 * sx, 1.4 * sy], fill=(255, 225, 0))
    d.ellipse([0.98 * sx, 0.78 * sy, 1.42 * sx, 1.24 * sy], fill=(218, 41, 28))


def vatican(d, sx, sy):
    """Latin: the Holy See, the one state where it is still official."""
    d.rectangle([0, 0, 1.5 * sx, 2 * sy], fill=(255, 224, 0))
    d.rectangle([1.5 * sx, 0, 3 * sx, 2 * sy], fill=WHITE)
    d.line([(2.0 * sx, 0.6 * sy), (2.5 * sx, 1.4 * sy)], fill=(200, 160, 40), width=max(1, int(0.12 * sx)))
    d.line([(2.5 * sx, 0.6 * sy), (2.0 * sx, 1.4 * sy)], fill=(160, 160, 170), width=max(1, int(0.12 * sx)))


def ikurrina(d, sx, sy):
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=(213, 43, 30))
    d.line([(0, 0), (3 * sx, 2 * sy)], fill=(0, 155, 72), width=int(0.3 * sy))
    d.line([(0, 2 * sy), (3 * sx, 0)], fill=(0, 155, 72), width=int(0.3 * sy))
    d.rectangle([1.4 * sx, 0, 1.6 * sx, 2 * sy], fill=WHITE)
    d.rectangle([0, 0.9 * sy, 3 * sx, 1.1 * sy], fill=WHITE)


def bosnia(d, sx, sy):
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=(0, 35, 149))
    d.polygon([(0.75 * sx, 0), (2.25 * sx, 0), (2.25 * sx, 2 * sy)], fill=(254, 203, 0))
    for i in range(7):
        x, y = (0.55 + i * 0.25) * sx, (0.1 + i * 0.28) * sy
        r = 0.08 * sx
        d.ellipse([x - r, y - r, x + r, y + r], fill=WHITE)


def macedonia(d, sx, sy):
    import math
    gold = (248, 224, 30)
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=(206, 32, 39))
    cx, cy = 1.5 * sx, sy
    for i in range(8):
        a = math.radians(i * 45 + 22.5)
        w = math.radians(9)
        far = 2.2 * sx
        d.polygon([(cx, cy), (cx + far * math.cos(a - w), cy + far * math.sin(a - w)),
                   (cx + far * math.cos(a + w), cy + far * math.sin(a + w))], fill=gold)
    r = 0.32 * sy
    d.ellipse([cx - r * 1.25, cy - r * 1.25, cx + r * 1.25, cy + r * 1.25], fill=(206, 32, 39))
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=gold)


def belarus(d, sx, sy):
    d.rectangle([0, 0, 3 * sx, 4 / 3 * sy], fill=(200, 49, 62))
    d.rectangle([0, 4 / 3 * sy, 3 * sx, 2 * sy], fill=(0, 122, 61))
    d.rectangle([0, 0, 0.33 * sx, 2 * sy], fill=WHITE)
    for i in range(6):
        y = (i + 0.5) / 6 * 2 * sy
        h = 0.12 * sy
        d.polygon([(0.165 * sx, y - h), (0.28 * sx, y), (0.165 * sx, y + h), (0.05 * sx, y)], fill=(200, 49, 62))


def latvia(d, sx, sy):
    car = (158, 48, 57)
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=car)
    d.rectangle([0, 0.8 * sy, 3 * sx, 1.2 * sy], fill=WHITE)


def saltire(d, sx, sy):
    """Scotland (Scots and Scottish Gaelic)."""
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=(0, 94, 184))
    w = int(0.35 * sy)
    d.line([(0, 0), (3 * sx, 2 * sy)], fill=WHITE, width=w)
    d.line([(0, 2 * sy), (3 * sx, 0)], fill=WHITE, width=w)


def star(d, cx, cy, r, fill):
    import math
    pts = []
    for i in range(10):
        a = math.radians(-90 + i * 36)
        rr = r if i % 2 == 0 else r * 0.4
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=fill)


def romani(d, sx, sy):
    import math
    d.rectangle([0, 0, 3 * sx, sy], fill=(0, 102, 204))
    d.rectangle([0, sy, 3 * sx, 2 * sy], fill=(0, 153, 51))
    red, cx, cy, r = (230, 0, 0), 1.5 * sx, sy, 0.6 * sy
    w = max(1, int(0.09 * sy))
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=red, width=w)
    for i in range(16):
        a = math.radians(i * 22.5)
        d.line([(cx, cy), (cx + r * math.cos(a), cy + r * math.sin(a))], fill=red, width=max(1, w // 2))


def wales(d, sx, sy):
    d.rectangle([0, 0, 3 * sx, sy], fill=WHITE)
    d.rectangle([0, sy, 3 * sx, 2 * sy], fill=(0, 177, 64))
    red = (212, 33, 61)
    # A stylised dragon: body, neck and head, raised wing, tail.
    d.ellipse([1.0 * sx, 0.85 * sy, 2.0 * sx, 1.35 * sy], fill=red)
    d.polygon([(1.9 * sx, 1.0 * sy), (2.25 * sx, 0.45 * sy), (2.5 * sx, 0.5 * sy), (2.1 * sx, 1.1 * sy)], fill=red)
    d.polygon([(1.3 * sx, 0.9 * sy), (1.5 * sx, 0.3 * sy), (1.75 * sx, 0.9 * sy)], fill=red)
    d.polygon([(1.05 * sx, 1.1 * sy), (0.55 * sx, 0.8 * sy), (0.6 * sx, 1.0 * sy), (1.0 * sx, 1.3 * sy)], fill=red)
    d.rectangle([1.2 * sx, 1.3 * sy, 1.3 * sx, 1.6 * sy], fill=red)
    d.rectangle([1.7 * sx, 1.3 * sy, 1.8 * sx, 1.6 * sy], fill=red)


def brittany(d, sx, sy):
    for i in range(9):
        y0, y1 = i * 2 / 9 * sy, (i + 1) * 2 / 9 * sy
        d.rectangle([0, y0, 3 * sx, y1], fill=(0, 0, 0) if i % 2 == 0 else WHITE)
    d.rectangle([0, 0, 1.3 * sx, 10 / 9 * sy], fill=WHITE)
    for r in range(3):
        for c in range(3):
            x, y = (0.25 + c * 0.4) * sx, (0.2 + r * 0.33) * sy
            d.polygon([(x, y - 0.1 * sy), (x + 0.07 * sx, y + 0.08 * sy), (x - 0.07 * sx, y + 0.08 * sy)], fill=(0, 0, 0))


def albania(d, sx, sy):
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=(228, 30, 32))
    k = (0, 0, 0)
    cx, cy = 1.5 * sx, sy
    d.ellipse([cx - 0.18 * sx, cy - 0.35 * sy, cx + 0.18 * sx, cy + 0.45 * sy], fill=k)
    for sgn in (-1, 1):
        d.polygon([(cx, cy - 0.2 * sy), (cx + sgn * 0.85 * sx, cy - 0.65 * sy),
                   (cx + sgn * 0.75 * sx, cy + 0.05 * sy), (cx, cy + 0.2 * sy)], fill=k)
        d.ellipse([cx + sgn * 0.22 * sx - 0.12 * sx, cy - 0.75 * sy, cx + sgn * 0.22 * sx + 0.12 * sx,
                   cy - 0.5 * sy], fill=k)
    d.polygon([(cx - 0.25 * sx, cy + 0.4 * sy), (cx + 0.25 * sx, cy + 0.4 * sy), (cx, cy + 0.8 * sy)], fill=k)


def frisian(d, sx, sy):
    blue, red = (0, 88, 168), (220, 30, 40)
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=WHITE)
    for i in (0, 2, 4, 6):
        a, b = i * 3 / 7, (i + 1) * 3 / 7
        d.polygon([(a * sx, 0), (b * sx, 0), ((b - 1.2) * sx, 2 * sy), ((a - 1.2) * sx, 2 * sy)], fill=blue)
    for x, y in ((0.9, 0.5), (1.75, 0.5), (1.3, 1.45), (2.2, 1.45)):
        d.ellipse([(x - 0.1) * sx, (y - 0.12) * sy, (x + 0.1) * sx, (y + 0.12) * sy], fill=red)


def sami(d, sx, sy):
    red, blue, green, yellow = (213, 43, 30), (0, 56, 168), (0, 122, 61), (255, 206, 0)
    d.rectangle([0, 0, 1.25 * sx, 2 * sy], fill=red)
    d.rectangle([1.25 * sx, 0, 1.45 * sx, 2 * sy], fill=green)
    d.rectangle([1.45 * sx, 0, 1.65 * sx, 2 * sy], fill=yellow)
    d.rectangle([1.65 * sx, 0, 3 * sx, 2 * sy], fill=blue)
    cx, cy, r, w = 1.45 * sx, sy, 0.6 * sy, max(1, int(0.12 * sy))
    d.arc([cx - r, cy - r, cx + r, cy + r], 90, 270, fill=blue, width=w)
    d.arc([cx - r, cy - r, cx + r, cy + r], 270, 90, fill=red, width=w)


def esperanto(d, sx, sy):
    green = (0, 153, 0)
    d.rectangle([0, 0, 3 * sx, 2 * sy], fill=green)
    d.rectangle([0, 0, sy, sy], fill=WHITE)
    star(d, 0.5 * sy, 0.52 * sy, 0.38 * sy, green)


TRI_SK = stripes([WHITE, (11, 78, 162), (238, 28, 37)])
TRI_SI = stripes([WHITE, (0, 93, 164), (237, 28, 36)])
TRI_HR = stripes([(255, 0, 0), WHITE, (23, 23, 150)])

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
    "es": stripes([(170, 21, 27), (241, 191, 0), (241, 191, 0), (170, 21, 27)]),
    "pt": (3, 2, portugal),
    "it": stripes([(0, 146, 70), WHITE, (206, 43, 55)], vertical=True),
    "la": (3, 2, vatican),
    "eu": (3, 2, ikurrina),
    "hu": stripes([(205, 42, 62), WHITE, (67, 111, 77)]),
    "et": stripes([(0, 114, 206), (0, 0, 0), WHITE]),
    "lv": (3, 2, latvia),
    "lt": stripes([(253, 185, 19), (0, 106, 68), (193, 39, 45)]),
    "cs": (3, 2, czech),
    "sk": with_shield(TRI_SK, (238, 28, 37), WHITE, white_cross),
    "sl": with_shield(TRI_SI, (0, 93, 164), (237, 28, 36), x=0.9),
    "hr": with_shield(TRI_HR, WHITE, (23, 23, 150), checkers, x=1.5),
    "sr": stripes([(198, 54, 60), (12, 64, 118), WHITE]),
    "bs": (3, 2, bosnia),
    "mk": (3, 2, macedonia),
    "ru": stripes([WHITE, (0, 57, 166), (213, 43, 30)]),
    "uk": stripes([(0, 87, 183), (255, 215, 0)]),
    "be": (3, 2, belarus),
    "bg": stripes([WHITE, (0, 150, 110), (214, 38, 18)]),
    "ga": stripes([(22, 155, 98), WHITE, (255, 136, 62)], vertical=True),
    "gd": (3, 2, saltire),
    "sco": (3, 2, saltire),
    "fo": nordic(22, 16, WHITE, (0, 101, 189), 8, 4, (237, 41, 57), 2),
    "rmy": (3, 2, romani),
    "cy": (3, 2, wales),
    "br": (3, 2, brittany),
    "sq": (3, 2, albania),
    "fy": (3, 2, frisian),
    "se": (3, 2, sami),
    "eo": (3, 2, esperanto),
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


def app_messages():
    img = tile((58, 118, 240), (31, 69, 170))   # Signal-ish blue
    d = ImageDraw.Draw(img)
    k = SS
    d.rounded_rectangle([12 * k, 14 * k, 52 * k, 44 * k], radius=10 * k, fill=(255, 255, 255, 255))
    d.polygon([(20 * k, 42 * k), (16 * k, 54 * k), (30 * k, 43 * k)], fill=(255, 255, 255, 255))
    for x in (22, 32, 42):
        d.ellipse([(x - 3) * k, (29 - 3) * k, (x + 3) * k, (29 + 3) * k], fill=(58, 118, 240, 255))
    return img.resize((64, 64), Image.LANCZOS)


def app_reader():
    img = tile((255, 167, 38), (230, 100, 20))
    d = ImageDraw.Draw(img)
    k = SS
    d.rounded_rectangle([14 * k, 10 * k, 50 * k, 54 * k], radius=4 * k, fill=(255, 255, 255, 255))
    for i, y in enumerate((18, 25, 32, 39, 46)):
        d.line([(20 * k, y * k), ((44 if i < 4 else 34) * k, y * k)], fill=(150, 80, 20, 255), width=2 * k)
    return img.resize((64, 64), Image.LANCZOS)


def app_stopwatch():
    img = tile((70, 200, 120), (24, 130, 70))
    d = ImageDraw.Draw(img)
    k = SS
    d.rounded_rectangle([28 * k, 8 * k, 36 * k, 15 * k], radius=2 * k, fill=(255, 255, 255, 255))
    d.ellipse([12 * k, 14 * k, 52 * k, 54 * k], outline=(255, 255, 255, 255), width=4 * k)
    d.line([(32 * k, 34 * k), (32 * k, 21 * k)], fill=(255, 255, 255, 255), width=4 * k)
    d.line([(32 * k, 34 * k), (41 * k, 40 * k)], fill=(255, 255, 255, 255), width=3 * k)
    return img.resize((64, 64), Image.LANCZOS)


def app_alarm():
    img = tile((236, 84, 72), (170, 36, 40))
    d = ImageDraw.Draw(img)
    k = SS
    w = (255, 255, 255, 255)
    d.ellipse([8 * k, 8 * k, 22 * k, 22 * k], fill=w)
    d.ellipse([42 * k, 8 * k, 56 * k, 22 * k], fill=w)
    d.ellipse([14 * k, 14 * k, 50 * k, 50 * k], fill=(200, 50, 50, 255), outline=w, width=4 * k)
    d.line([(32 * k, 32 * k), (32 * k, 21 * k)], fill=w, width=3 * k)
    d.line([(32 * k, 32 * k), (40 * k, 36 * k)], fill=w, width=3 * k)
    d.line([(20 * k, 48 * k), (16 * k, 55 * k)], fill=w, width=3 * k)
    d.line([(44 * k, 48 * k), (48 * k, 55 * k)], fill=w, width=3 * k)
    return img.resize((64, 64), Image.LANCZOS)


def app_steps():
    """Two footprints on an orange tile."""
    img = tile((255, 166, 40), (225, 95, 10))
    d = ImageDraw.Draw(img)
    k = SS
    w = (255, 255, 255, 255)
    for x, y in ((14, 24), (34, 10)):
        d.ellipse([x * k, y * k, (x + 14) * k, (y + 22) * k], fill=w)            # sole
        d.ellipse([(x + 2) * k, (y + 24) * k, (x + 12) * k, (y + 33) * k], fill=w)  # heel
    return img.resize((64, 64), Image.LANCZOS)


def app_about():
    """The information source sign, ℹ (U+2139), white on a blue tile: a
    serif "i" with a dot, a flag at the top left of the stem and a foot.
    Drawn rather than taken from a font, as few fonts have the glyph."""
    img = tile((90, 160, 255), (30, 90, 200))
    d = ImageDraw.Draw(img)
    k = SS
    w = (255, 255, 255, 255)
    d.ellipse([27 * k, 8 * k, 37 * k, 18 * k], fill=w)                         # dot
    d.rectangle([28 * k, 24 * k, 36 * k, 50 * k], fill=w)                       # stem
    d.rectangle([21 * k, 24 * k, 36 * k, 29 * k], fill=w)                       # flag
    d.rounded_rectangle([20 * k, 49 * k, 44 * k, 55 * k], radius=1 * k, fill=w)  # foot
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
    save(app_messages(), "app_messages")
    save(app_reader(), "app_reader")
    save(app_stopwatch(), "app_stopwatch")
    save(app_alarm(), "app_alarm")
    save(app_steps(), "app_steps")
    save(app_about(), "app_about")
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
