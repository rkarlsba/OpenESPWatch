#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Renders the Google Play store graphics into fastlane/metadata/android:
the 512x512 app icon (from tools/gen_icon.py) and the 1024x500 feature
graphic (three watch faces from tools/gen_faces.py and gen_vintage.py).
Needs Pillow and numpy, and managed_components (for the Montserrat font).
"""

import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_faces as g  # noqa: E402
import gen_icon  # noqa: E402
import gen_vintage  # noqa: E402

META = os.path.join(g.ROOT, "fastlane", "metadata", "android")
LOCALES = ("en-US", "nb-NO")
BOLD = os.path.join(g.ROOT, "tools", "fonts", "Montserrat-Bold.ttf")
TAGLINE = {
    "en-US": "Open firmware for the ESP32-C6 watch",
    "nb-NO": "Åpen firmware for ESP32-C6-klokka",
}


def icon():
    fg = gen_icon.round_icon()
    full = Image.new("RGBA", fg.size, gen_icon.BACKGROUND)
    full.alpha_composite(fg)
    # The adaptive icon is 108 dp; show the middle 96 dp so the bezel fits.
    c = gen_icon.FG * 6 // 108
    return full.crop((c, c, gen_icon.FG - c, gen_icon.FG - c)).resize((512, 512), Image.LANCZOS).convert("RGB")


def watch(face, height):
    """A face as the watch shows it: rounded AMOLED screen in a dark case."""
    ss = 2
    img = face.resize((g.W * ss, g.H * ss), Image.LANCZOS).convert("RGBA")
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, img.width - 1, img.height - 1], radius=70 * ss, fill=255)
    pad = 14 * ss
    case = Image.new("RGBA", (img.width + 2 * pad, img.height + 2 * pad), (0, 0, 0, 0))
    ImageDraw.Draw(case).rounded_rectangle([0, 0, case.width - 1, case.height - 1], radius=84 * ss,
                                           fill=(58, 58, 66, 255), outline=(110, 110, 122, 255), width=3 * ss)
    case.paste(img, (pad, pad), mask)
    w = round(case.width * height / case.height)
    return case.resize((w, height), Image.LANCZOS)


def feature(locale):
    out = Image.new("RGBA", (1024, 500), gen_icon.BACKGROUND)
    side_l, mid, side_r = (g.preview("sunburst", "blue"), g.preview("guilloche", "silver"),
                           gen_vintage.preview("diver", "anthracite"))
    # Two smaller watches behind a larger one in the middle.
    for face, cx, h in ((side_l, 630, 300), (side_r, 890, 300), (mid, 760, 390)):
        w = watch(face, h)
        out.alpha_composite(w, (cx - w.width // 2, (500 - h) // 2))
    d = ImageDraw.Draw(out)
    d.text((44, 215), "OpenESPWatch", font=ImageFont.truetype(BOLD, 50), fill=(240, 240, 246, 255), anchor="lm")
    d.text((46, 272), TAGLINE[locale], font=ImageFont.truetype(g.FONT, 22), fill=(170, 170, 186, 255), anchor="lm")
    return out.convert("RGB")


def main():
    ic = icon()
    for loc in LOCALES:
        d = os.path.join(META, loc, "images")
        os.makedirs(d, exist_ok=True)
        ic.save(os.path.join(d, "icon.png"), optimize=True)
        feature(loc).save(os.path.join(d, "featureGraphic.png"), optimize=True)
    print("store graphics written to", META)


if __name__ == "__main__":
    main()
