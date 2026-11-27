#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Regenerates main/fonts/watch_font_{20,24,32}.c with lv_font_conv.

Text is UTF-8 everywhere; a bitmap font can only hold a chosen set of
Unicode code points, so the set is derived from what the watch must show:

  * printable ASCII (digits, SSIDs, passwords),
  * the full alphabet of every supported language (LANG_LETTERS),
  * every character that occurs in the translation table (main/i18n.c),
  * common typography (dashes, quotes, ellipsis, euro, degree, arrows),
  * LVGL's LV_SYMBOL_* icons from FontAwesome.

To add a language: add its letters below and its column in i18n.c, then
rerun this script (needs node/npx). Characters outside the set render
as blanks.
"""

import os
import re
import subprocess

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "managed_components", "lvgl__lvgl", "scripts", "built_in_font")
OUT = os.path.join(ROOT, "main", "fonts")
SIZES = (20, 24, 32)

# Letters beyond ASCII, upper and lower case, per supported language.
LANG_LETTERS = {
    "en": "",
    "en-US": "",
    "nb": "ÆØÅæøåÉéÈèÊêÓóÒòÔôÜü",
    "nn": "ÆØÅæøåÉéÈèÊêÓóÒòÔôÜü",
    "is": "ÁáÐðÉéÍíÓóÚúÝýÞþÆæÖö",
    "de": "ÄäÖöÜüßẞ",
    "sv": "ÅåÄäÖöÉé",
    "da": "ÆæØøÅåÉé",
    "pl": "ĄąĆćĘęŁłŃńÓóŚśŹźŻż",
    "nl": "ÁáÉéÍíÓóÚúËëÏïÖöÜüÈèĲĳ",
    "fi": "ÄäÖöÅåŠšŽž",
}

TYPOGRAPHY = "–—‘’‚“”„«»‹›…•·°±×÷€£$¢%‰©®™←↑→↓"

# LV_SYMBOL_* code points, as in LVGL's built_in_font_gen.py.
SYMBOLS = ("61441,61448,61451,61452,61453,61457,61459,61461,61465,61468,61473,61478,"
           "61479,61480,61502,61507,61512,61515,61516,61517,61521,61522,61523,61524,"
           "61543,61544,61550,61552,61553,61556,61559,61560,61561,61563,61587,61589,"
           "61636,61637,61639,61641,61664,61671,61674,61683,61724,61732,61787,61931,"
           "62016,62017,62018,62019,62020,62087,62099,62212,62189,62810,63426,63650")


def i18n_chars():
    src = open(os.path.join(ROOT, "main", "i18n.c"), encoding="utf-8").read()
    chars = set()
    for lit in re.findall(r'"((?:[^"\\]|\\.)*)"', src):
        chars.update(c for c in lit if ord(c) > 0x7E)
    return chars


def main():
    chars = set(TYPOGRAPHY) | i18n_chars()
    for letters in LANG_LETTERS.values():
        chars.update(letters)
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


if __name__ == "__main__":
    main()
