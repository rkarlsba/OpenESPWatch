#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Makes the watch's sounds from public-domain recordings: downloads them,
prepares them for the small speaker with ffmpeg (mono, no bass it can't
play, gentler dynamics so a quiet opening is still heard, a fade at the
cut) and encodes them as 8-bit G.711 mu-law (about 37 dB signal to noise,
against 24 dB for 4-bit ADPCM) into main/sounds/<name>.bin, which
tools/pack_assets.py packs with the other assets.

Format (little endian), read by main/beeper.c:
  magic "ULAW", u32 sample rate, u32 sample count, one byte per sample.

Needs ffmpeg. Standard library only. The downloads are cached in /tmp.
"""

import os
import struct
import subprocess
import urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "main", "sounds")
CACHE = "/tmp/openespwatch-sounds"
RATE = 16000

SOUNDS = {
    # Grieg: Peer Gynt Suite No. 1, I. Morning Mood. Musopen Symphony,
    # public domain (Wikimedia Commons). The opening, up to the end of the
    # first full-orchestra climax.
    "morning": {
        "url": "https://upload.wikimedia.org/wikipedia/commons/c/c2/"
               "Grieg_-_Peer_Gynt_Suite_No._1%2C_Op._46_-_I._Morning_Mood_%28Musopen_Symphony%29.flac",
        "start": 0.0, "length": 77.5, "fade": 1.5,
    },
}

def ulaw(sample):
    """G.711 mu-law, as the decoder in main/beeper.c expects."""
    sign = 0x80 if sample < 0 else 0
    sample = min(32635, -sample if sample < 0 else sample) + 0x84
    exp = 7
    while exp > 0 and not sample & (0x4000 >> (7 - exp)):
        exp -= 1
    return ~(sign | exp << 4 | (sample >> (exp + 3)) & 0x0F) & 0xFF


def fetch(name, url):
    os.makedirs(CACHE, exist_ok=True)
    path = os.path.join(CACHE, name + os.path.splitext(url)[1])
    if not os.path.exists(path):
        print("downloading", url)
        req = urllib.request.Request(url, headers={"User-Agent": "openespwatch gen_sounds.py"})
        with urllib.request.urlopen(req) as r, open(path + ".part", "wb") as f:
            f.write(r.read())
        os.rename(path + ".part", path)
    return path


def prepare(src, s):
    end = s["length"] - s["fade"]
    filters = ",".join([
        "pan=mono|c0=0.5*c0+0.5*c1",
        "highpass=f=280", "highpass=f=280",
        "acompressor=threshold=-30dB:ratio=3:attack=30:release=400:makeup=4",
        f"afade=t=in:d=0.05,afade=t=out:st={end}:d={s['fade']}",
        "alimiter=limit=0.89:level=false",
    ])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", str(s["start"]), "-t", str(s["length"]),
                          "-i", src, "-af", filters, "-ar", str(RATE), "-f", "s16le", "-"],
                         check=True, capture_output=True).stdout
    pcm = struct.unpack(f"<{len(raw) // 2}h", raw)
    peak = max(1, max(abs(x) for x in pcm))
    gain = 0.89 * 32767 / peak
    return [int(x * gain) for x in pcm]


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, s in SOUNDS.items():
        pcm = prepare(fetch(name, s["url"]), s)
        data = struct.pack("<4sII", b"ULAW", RATE, len(pcm)) + bytes(ulaw(x) for x in pcm)
        with open(os.path.join(OUT, name + ".bin"), "wb") as f:
            f.write(data)
        print(f"{name}: {len(pcm) / RATE:.1f} s, {len(data) // 1024} KB")


if __name__ == "__main__":
    main()
