#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Regenerates main/fonts/watch_font_{20,24,32}.c with lv_font_conv.

Text is UTF-8 everywhere; a bitmap font can only hold a chosen set of
Unicode code points, so the set is derived from what the watch must show:

  * printable ASCII (digits, SSIDs, passwords),
  * the full alphabet of every supported language ("letters" in
    i18n/<lang>.json),
  * every character in the watch strings of i18n/<lang>.json,
  * common typography (dashes, quotes, ellipsis, euro, degree, arrows),
  * LVGL's LV_SYMBOL_* icons from FontAwesome.

Rerun after adding a language or characters (needs node/npx). Characters
outside the set render as blanks.
"""

import json
import os
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "managed_components", "lvgl__lvgl", "scripts", "built_in_font")
OUT = os.path.join(ROOT, "main", "fonts")
SIZES = (20, 24, 32)

TYPOGRAPHY = "–—‘’‚“”„«»‹›…•·°±×÷€£$¢%‰©®™←↑→↓"

# Whole blocks, so web pages in the Reader app render: Latin-1, Latin
# Extended-A and basic Cyrillic.
BLOCKS = [(0xA0, 0xFF), (0x100, 0x17F), (0x400, 0x45F)]

KOTLIN = os.path.join(ROOT, "android", "app", "src", "main", "java", "no", "roraro", "openespwatch", "WatchGlyphs.kt")

# LV_SYMBOL_* code points, as in LVGL's built_in_font_gen.py.
SYMBOLS = ("61441,61448,61451,61452,61453,61457,61459,61461,61465,61468,61473,61478,"
           "61479,61480,61502,61507,61512,61515,61516,61517,61521,61522,61523,61524,"
           "61543,61544,61550,61552,61553,61556,61559,61560,61561,61563,61587,61589,"
           "61636,61637,61639,61641,61664,61671,61674,61683,61724,61732,61787,61931,"
           "62016,62017,62018,62019,62020,62087,62099,62212,62189,62810,63426,63650,"
           # Stand-ins for emoji in messages (messages.c): heart, smile, thumbs up/down.
           "61444,61720,61796,61797")


def i18n_chars():
    """Every non-ASCII character in the watch strings and language letters."""
    src = os.path.join(ROOT, "i18n")
    chars = set()
    for code in json.load(open(os.path.join(src, "languages.json"), encoding="utf-8")):
        lang = json.load(open(os.path.join(src, code + ".json"), encoding="utf-8"))
        for text in [lang["name"], lang.get("letters", ""), *lang.get("watch", {}).values()]:
            chars.update(c for c in text if ord(c) > 0x7E)
    return chars


# Large digit fonts for the digital faces, all SIL OFL (tools/fonts/):
# name, file, size, characters. DSEG segment fonts: "8" (DSEG7) and "~"
# (DSEG14) light every segment, "!" is a blank digit. Montserrat Bold and
# ExtraLight for the modern face.
SEGMENT_FONTS = [
    ("watch_seg7i_88", "DSEG7Classic-BoldItalic.ttf", 88, "0123456789:!-"),
    ("watch_seg7i_44", "DSEG7Classic-BoldItalic.ttf", 44, "0123456789:!-"),
    ("watch_seg14i_40", "DSEG14Classic-Bold.ttf", 40, "ABCDEFGHIJKLMNOPQRSTUVWXYZ~!"),
    ("watch_seg7_80", "DSEG7Classic-Bold.ttf", 80, "0123456789:!- "),
    ("watch_seg7_40", "DSEG7Classic-Bold.ttf", 40, "0123456789:!-"),
    ("watch_big_bold_130", "Montserrat-Bold.ttf", 130, "0123456789"),
    ("watch_big_light_130", "Montserrat-ExtraLight.ttf", 130, "0123456789"),
]


def segment_fonts():
    for name, file, size, chars in SEGMENT_FONTS:
        subprocess.run([
            "npx", "--yes", "lv_font_conv@1.5.3",
            "--bpp", "4", "--no-compress", "--size", str(size), "--format", "lvgl", "--lv-include", "lvgl.h",
            "--font", os.path.join(ROOT, "tools", "fonts", file), "--symbols", chars,
            "--lv-font-name", name, "-o", os.path.join(OUT, f"{name}.c"),
        ], check=True)


def main():
    if sys.argv[1:] == ["--segments"]:
        segment_fonts()
        return
    segment_fonts()
    chars = set(TYPOGRAPHY) | i18n_chars()
    for lo, hi in BLOCKS:
        chars.update(chr(c) for c in range(lo, hi + 1))
    chars.discard("\u00ad")
    extra = "".join(sorted(chars))
    print(f"{len(extra)} code points beyond ASCII: {extra}")

    os.makedirs(OUT, exist_ok=True)
    for size in SIZES:
        subprocess.run([
            "npx", "--yes", "lv_font_conv@1.5.3",
            # Uncompressed: LVGL is built without LV_USE_FONT_COMPRESSED, and
            # plain bitmaps also draw faster.
            "--bpp", "4", "--no-compress", "--size", str(size), "--format", "lvgl", "--lv-include", "lvgl.h",
            "--font", os.path.join(SRC, "Montserrat-Medium.ttf"), "-r", "0x20-0x7E", "--symbols", extra,
            "--font", os.path.join(SRC, "FontAwesome5-Solid+Brands+Regular.woff"), "-r", SYMBOLS,
            "--lv-font-name", f"watch_font_{size}",
            "-o", os.path.join(OUT, f"watch_font_{size}.c"),
        ], check=True)
    print("fonts written to", OUT)

    # The phone app replaces anything else before sending text to the watch.
    with open(KOTLIN, "w", encoding="utf-8") as f:
        f.write("// SPDX-License-Identifier: AGPL-3.0-or-later\n"
                "// Generated by tools/gen_fonts.py -- do not edit.\n"
                "package no.roraro.openespwatch\n\n"
                "/** Characters beyond ASCII that the watch's fonts can draw. */\n"
                "object WatchGlyphs {\n"
                f"    const val EXTRA = \"{extra.replace(chr(92), chr(92)*2).replace(chr(34), chr(92)+chr(34)).replace('$', chr(92)+'$')}\"\n"
                "}\n")
    print("glyph list written to", KOTLIN)


if __name__ == "__main__":
    main()
