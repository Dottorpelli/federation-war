"""Normalize authored portrait mattes without touching the committed sources.

All portrait source margins are dark navy. Sample the neutral matte separately
for every scanline, so slight texture differences and the two independently
resized ribbon/pendant backgrounds cannot survive as an unrelated blue tile.
The actual insignia colours remain unchanged outside the near-matte range.
"""
from pathlib import Path
from statistics import median
from PIL import Image

SIZE = (128, 256)
# One exact opaque background for all 32 expansion medals, including both P7 aliases.
MATTE = (3, 7, 17, 255)
SUFFIX = "_v3_hd"
P7_HEADER = b"P7\n128 256\n255\n"

def normalize(image):
    if image.size != SIZE or image.mode != "RGBA" or image.getchannel("A").getextrema() != (255, 255):
        raise ValueError("Expected complete opaque authored RGBA medal")
    source = image.load()
    result = Image.new("RGBA", SIZE, MATTE)
    dest = result.load()
    kept = 0
    background = 0
    w, h = SIZE
    for y in range(h):
        # The approved ribbons and pendants leave an outer margin. Sampling
        # only the outer two columns also works after ribbon resampling.
        edges = [source[x, y] for x in (0, 1, w-2, w-1)]
        bg = tuple(int(median([p[k] for p in edges])) for k in range(3))
        for x in range(w):
            pixel = source[x, y]
            delta = max(abs(pixel[k] - bg[k]) for k in range(3))
            if x < 2 or x >= w-2:
                # Do not silently crop an unexpected future edge-touching
                # decoration; the approved artwork leaves this margin free.
                if delta > 32:
                    raise ValueError("Unexpected artwork at medal edge")
                out = MATTE
            elif delta <= 8:
                out = MATTE
            elif delta >= 24:
                out = pixel
                kept += 1
            else:
                # Blend only the low-contrast matte/antialiasing band.
                alpha = (delta - 8) / 16
                out = tuple(round(MATTE[k] + alpha * (pixel[k] - MATTE[k]))
                            for k in range(3)) + (255,)
            dest[x, y] = out
            if out == MATTE:
                background += 1
    if kept < 2048 or background < 2048:
        raise ValueError("Insignia or matte unexpectedly lost")
    if result.getchannel("A").getextrema() != (255, 255):
        raise ValueError("Unexpected medal transparency")
    if len(set(result.getdata())) < 1024:
        raise ValueError("Normalized artwork lost its colour detail")
    for x in (0, 1, w-2, w-1):
        if any(dest[x, y] != MATTE for y in range(h)):
            raise ValueError("Inconsistent edge matte")
    return result

def publish(stage: Path, output: Path, stems):
    output.mkdir(parents=True, exist_ok=True)
    names = set(stems)
    if len(names) != 32 or {name[:3] for name in names} != {f"{i:02}_" for i in range(32)}:
        raise ValueError("Expected 32 unique expansion medal IDs from 00 to 31")
    for name in sorted(names):
        with Image.open(stage / (name + "_hd.png")) as source:
            result = normalize(source)
        stem = name + SUFFIX
        result.save(output / (stem + ".png"), optimize=True)
        data = P7_HEADER + result.tobytes()
        if len(data) != 131087:
            raise ValueError("Invalid native P7 texture")
        for suffix in ("", "_l"):
            path = output / (stem + suffix + ".ppm")
            path.write_bytes(data)
            if path.read_bytes() != data:
                raise ValueError("Medal texture alias mismatch")
        with Image.open(output / (stem + ".png")) as check:
            if check.mode != "RGBA" or check.size != SIZE or check.tobytes() != result.tobytes():
                raise ValueError("Lossless portrait/P7 mismatch")
    if {p.name for p in output.glob("*.png")} != {n + SUFFIX + ".png" for n in names}:
        raise ValueError("Missing or stale normalized portraits")
    if {p.name for p in output.glob("*.ppm")} != {n + SUFFIX + s + ".ppm" for n in names for s in ("", "_l")}:
        raise ValueError("Missing or stale normalized textures")
