#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Packs bitmap assets into one image for the "storage" flash partition.

Usage: pack_assets.py OUT.bin FILE.bin [FILE.bin ...]

Format (little endian), read by main/assets.c:
  magic   "RWA2"
  u32     count
  u32     total size of the image in bytes
  u32     resident size: the header and the UI icons (files in a ui_icons
          directory, packed first), mapped at boot; the rest (watch faces)
          is mapped one asset at a time while in use
  count x { char name[32] (NUL-padded, file name without .bin),
            u32 offset (from image start), u32 size }
  data    each blob 16-byte aligned

Runs at build time with the ESP-IDF Python; standard library only.
"""

import os
import struct
import sys

ENTRY = struct.Struct("<32sII")
HEADER = struct.Struct("<4sIII")
ALIGN = 16


def main():
    def resident(f):
        return os.path.basename(os.path.dirname(os.path.abspath(f))) == "ui_icons"
    out = sys.argv[1]
    files = sorted(sys.argv[2:], key=lambda f: (not resident(f), os.path.basename(f)))
    names = [os.path.splitext(os.path.basename(f))[0] for f in files]
    if len(set(names)) != len(names):
        sys.exit("pack_assets: duplicate asset names")
    off = HEADER.size + ENTRY.size * len(files)
    entries, blobs = [], []
    res_end = off
    for name, path in zip(names, files):
        if len(name.encode()) >= 32:
            sys.exit(f"pack_assets: name too long: {name}")
        data = open(path, "rb").read()
        off = (off + ALIGN - 1) // ALIGN * ALIGN
        entries.append(ENTRY.pack(name.encode(), off, len(data)))
        blobs.append((off, data))
        off += len(data)
        if resident(path):
            res_end = off
    image = bytearray(off)
    image[:HEADER.size] = HEADER.pack(b"RWA2", len(files), off, res_end)
    pos = HEADER.size
    for e in entries:
        image[pos:pos + ENTRY.size] = e
        pos += ENTRY.size
    for o, data in blobs:
        image[o:o + len(data)] = data
    tmp = out + ".tmp"
    with open(tmp, "wb") as f:
        f.write(image)
    os.replace(tmp, out)
    print(f"pack_assets: {len(files)} assets, {off // 1024} KB ({res_end // 1024} KB resident) -> {out}")


if __name__ == "__main__":
    main()
