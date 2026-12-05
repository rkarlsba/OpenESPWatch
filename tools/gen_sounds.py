#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Makes the watch's sounds from public-domain recordings: downloads them,
prepares them for the small speaker with ffmpeg (mono, no bass it can't
play, gentler dynamics so a quiet opening is still heard, a fade at the
cut; pieces of one recording joined with a short crossfade) and encodes
them into main/sounds/<name>.bin, which tools/pack_assets.py packs with
the other assets: 8-bit G.711 mu-law (about 37 dB signal to noise) for
quiet music, or 4-bit IMA ADPCM (about 24 dB, half the size) for loud
music, where the noise is masked.

Format (little endian), read by main/beeper.c:
  magic "ULAW" or "IMA1", u32 sample rate, u32 sample count, then
  ULAW: one byte per sample;
  IMA1: two samples per byte, the first in the low nibble, decoded from
  predictor 0, step index 0.

Needs ffmpeg. Standard library only. The downloads are cached in /tmp.
"""

import os
import struct
import subprocess
import urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "main", "sounds")
CACHE = "/tmp/openespwatch-sounds"
RATE = 16000   # unless a sound sets "rate"

SOUNDS = {
    # Grieg: Peer Gynt Suite No. 1, Musopen Symphony, public domain
    # (Wikimedia Commons). The alarm plays them in this order.
    # I. Morning Mood: from the start through both climaxes, until it
    # settles.
    "morning": {
        "url": "https://upload.wikimedia.org/wikipedia/commons/c/c2/"
               "Grieg_-_Peer_Gynt_Suite_No._1%2C_Op._46_-_I._Morning_Mood_%28Musopen_Symphony%29.flac",
        "parts": [(0.0, 121.0)], "fade_in": 0.05, "fade": 2.0,
    },
    # IV. In the Hall of the Mountain King: all of it, from its quiet
    # start to the final chords, for whoever is still asleep.
    "mountain": {
        "url": "https://upload.wikimedia.org/wikipedia/commons/8/84/"
               "Grieg_-_Peer_Gynt_Suite_No._1%2C_Op._46_-_IV._In_the_Hall_of_the_Mountain_King_%28Musopen_Symphony%29.flac",
        "parts": [(0.0, 154.09)], "fade_in": 0.05, "fade": 0.3, "rate": 12000, "codec": "ima",
    },
    # Grieg: Peer Gynt Suite No. 2, I. Bruderovet (The Abduction of the
    # Bride). A MuseScore 4 rendering by Omega13a, CC BY-SA 4.0 (Wikimedia
    # Commons), so the clip is CC BY-SA 4.0 too. The two opening blows,
    # then the full-orchestra climax: the last resort.
    "bruderovet": {
        "url": "https://upload.wikimedia.org/wikipedia/commons/4/41/"
               "Peer_Gynt_Suite_No.2%2C_Op.55_%E2%80%93_Edvard_Grieg.ogg",
        "parts": [(0.0, 15.0), (72.0, 13.0)], "fade_in": 0.02, "fade": 0.5, "rate": 12000, "codec": "ima",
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


STEPS = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def ima(samples):
    """IMA ADPCM, as the decoder in main/beeper.c expects."""
    pred, idx, out, low = 0, 0, bytearray(), None
    for s in samples:
        step = STEPS[idx]
        diff, code = s - pred, 0
        if diff < 0:
            code, diff = 8, -diff
        delta = step >> 3
        for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
            if diff >= part:
                code |= bit
                diff -= part
                delta += part
        pred = max(-32768, min(32767, pred - delta if code & 8 else pred + delta))
        idx = max(0, min(88, idx + INDEX[code & 7]))
        if low is None:
            low = code
        else:
            out.append(low | code << 4)
            low = None
    if low is not None:
        out.append(low)
    return bytes(out)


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


def prepare(src, s, rate):
    xfade = 0.3
    length = sum(n for _, n in s["parts"]) - xfade * (len(s["parts"]) - 1)
    inputs, joined = [], "[0:a]"
    for i, (start, n) in enumerate(s["parts"]):
        inputs += ["-ss", str(start), "-t", str(n), "-i", src]
        if i:
            joined = f"{joined}[{i}:a]acrossfade=d={xfade}[j{i}];[j{i}]"
    filters = ",".join([
        "pan=mono|c0=0.5*c0+0.5*c1",
        "highpass=f=280", "highpass=f=280",
        "acompressor=threshold=-30dB:ratio=3:attack=30:release=400:makeup=4",
        f"afade=t=in:d={s['fade_in']},afade=t=out:st={length - s['fade']}:d={s['fade']}",
        "alimiter=limit=0.89:level=false",
    ])
    raw = subprocess.run(["ffmpeg", "-v", "error", *inputs, "-filter_complex", joined + filters,
                          "-ar", str(rate), "-f", "s16le", "-"],
                         check=True, capture_output=True).stdout
    pcm = struct.unpack(f"<{len(raw) // 2}h", raw)
    peak = max(1, max(abs(x) for x in pcm))
    gain = 0.89 * 32767 / peak
    return [int(x * gain) for x in pcm]


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, s in SOUNDS.items():
        rate = s.get("rate", RATE)
        pcm = prepare(fetch(name, s["url"]), s, rate)
        if s.get("codec") == "ima":
            data = struct.pack("<4sII", b"IMA1", rate, len(pcm)) + ima(pcm)
        else:
            data = struct.pack("<4sII", b"ULAW", rate, len(pcm)) + bytes(ulaw(x) for x in pcm)
        with open(os.path.join(OUT, name + ".bin"), "wb") as f:
            f.write(data)
        print(f"{name}: {len(pcm) / rate:.1f} s at {rate} Hz, {len(data) // 1024} KB")


if __name__ == "__main__":
    main()
