"""Makes the digit data used by the segment faces (main/face_segment.c, painted by main/segment.h).

Writes main/assets/segment.bin: 11 large tiles (digits 0-9, then the colon), one small tile for
each character in CHARS (for the date and battery), and the battery symbol with 0-5 bars. Each byte is the distance from that pixel to the edge of the nearest lit segment,
in steps of 1/UNITS px, negative inside, plus ZERO. Run it again after changing anything here:

    python tools/segment_gen.py [preview.png]

Needs numpy, and Pillow for the optional preview of the distances.
"""
import sys
from pathlib import Path

import numpy as np

UNITS, ZERO = 3.5, 28                    # keep all of these in step with segment.h
BIG = dict(w=70, h=150, t=17, gap=4.0, reach=62)
SMALL = dict(w=30, h=54, t=7, gap=2.2, reach=24)
BATTERY = dict(w=70, h=36, reach=24)
SLANT = 0.09                             # sideways per pixel up
LIT = ["abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg"]
# Letters have 14 segments: g is split in 1 (left) and 2 (right), and inside are the diagonals
# h (upper left), j (upper right), k (lower left), n (lower right) and the verticals i and l.
LETTERS = dict(A="abcef12", B="abcdil2", C="adef", D="abcdil", E="adef12", F="aef12", G="acdef2", H="bcef12",
               I="adil", J="bcde", L="def", M="bcefhj", N="bcefhn", O="abcdef", P="abef12", R="abef12n",
               S="acdf12", T="ail", U="bcdef", V="efkj", W="bcefkn", Y="hjl")
CHARS = "0123456789" + "".join(LETTERS) + "%^*"    # ^ = lightning bolt, * = all 14 segments


def segments(w, h, t, gap, **_):
    """Outlines of the upright segments a-g in a w x h box; t = thickness."""
    c, m, k = t * 0.34, h / 2, gap / 2   # c: how much of the outer corners is cut off
    a = [(c + k * 1.4, 0), (w - c - k * 1.4, 0), (w - c - k * 0.2, c * 0.55), (w - t - k * 0.6, t),
         (t + k * 0.6, t), (c + k * 0.2, c * 0.55)]
    f = [(c * 0.55, c + k * 0.2), (t, t + k * 1.4), (t, m - t * 0.5 - k * 0.7), (t * 0.45, m - k * 1.1),
         (0, m - t * 0.35 - k), (0, c + k * 1.4)]
    g = [(t * 0.55 + k, m), (t + k * 0.9, m - t / 2), (w - t - k * 0.9, m - t / 2), (w - t * 0.55 - k, m),
         (w - t - k * 0.9, m + t / 2), (t + k * 0.9, m + t / 2)]
    mirror = lambda p: [(w - x, y) for x, y in p]
    flip = lambda p: [(x, h - y) for x, y in p]
    s = dict(a=a, b=mirror(f), c=mirror(flip(f)), d=flip(a), e=flip(f), f=f, g=g)
    # The inside of a 14-segment character.
    mid, half = w / 2, t * 0.38
    s["1"] = [(t * 0.55 + k, m), (t + k * 0.9, m - t / 2), (mid - t * 0.3 - k, m - t / 2), (mid - k * 0.5, m),
              (mid - t * 0.3 - k, m + t / 2), (t + k * 0.9, m + t / 2)]
    s["2"] = mirror(s["1"])
    s["i"] = [(mid - half, t + k), (mid + half, t + k), (mid + half, m - t * 0.7), (mid, m - k), (mid - half, m - t * 0.7)]
    s["l"] = flip(s["i"])
    x0, x1, y0, y1, dx, dy = t + k * 0.9, mid - k * 0.3, t + k, m - t / 2 - k, t * 0.55, t * 1.3
    s["h"] = [(x0, y0), (x0 + dx, y0), (x1, y1 - dy), (x1, y1), (x1 - dx, y1), (x0, y0 + dy)]
    s["j"], s["k"] = mirror(s["h"]), flip(s["h"])
    s["n"] = mirror(s["k"])
    return s


def tile(shapes, size):
    """Signed distance to the nearest of the outlines, given in digit-box coordinates."""
    reach = size["reach"]
    tw = int(np.ceil(size["w"] + size["h"] * SLANT)) + 2 * reach
    th = size["h"] + 2 * reach
    yy, xx = np.mgrid[0:th, 0:tw] + 0.5 - reach
    best = np.full((th, tw), 1e9)
    for p in shapes:
        p = np.array(p, float)
        d, inside = np.full((th, tw), 1e9), np.zeros((th, tw), bool)
        for (x0, y0), (x1, y1) in zip(p, np.roll(p, -1, 0)):
            dx, dy = x1 - x0, y1 - y0
            q = np.clip(((xx - x0) * dx + (yy - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
            d = np.minimum(d, np.hypot(xx - x0 - q * dx, yy - y0 - q * dy))
            if dy:
                inside ^= ((y0 > yy) != (y1 > yy)) & (xx < x0 + (yy - y0) * dx / dy)
        best = np.minimum(best, np.where(inside, -d, d))
    # A small digit has a smaller glow: count distance faster, so it ends within the tile.
    faster = (BIG["reach"] - 1) / (reach - 1)
    best = np.where(best > 1, 1 + (best - 1) * faster, best)
    return np.clip(np.rint(ZERO + best * UNITS), 0, 255).astype(np.uint8)


def slanted(shapes, h):
    return [[(x + (h - y) * SLANT, y) for x, y in p] for p in shapes]


def char(c, size):
    w, h = size["w"], size["h"]
    if c == "%":
        box = lambda x, y: [(x, y + 3), (x + 3, y), (x + 8, y), (x + 11, y + 3), (x + 11, y + 11), (x + 8, y + 14), (x + 3, y + 14), (x, y + 11)]
        shapes = [box(0, 6), box(w - 11, h - 20), [(w - 7, 8), (w - 1, 8), (7, h - 8), (1, h - 8)]]
    elif c == "^":
        shapes = [[(17, 5), (3, 30), (13, 30), (8, h - 5), (25, 22), (14, 22), (22, 5)]]
    else:
        names = "abcdef12hijkln" if c == "*" else LETTERS.get(c) or LIT[int(c)]
        shapes = [segments(**size)[n] for n in names]
    return tile(slanted(shapes, h), size)


def battery(bars, size):
    """Four outline segments, the contact at the right, and up to five bars."""
    w, h, t, k = size["w"], size["h"], 4, 1
    body = w - 7
    shapes = [[(k, 0), (body - k, 0), (body - t - k, t), (t + k, t)],
              [(k, h), (body - k, h), (body - t - k, h - t), (t + k, h - t)],
              [(0, k), (t, t + k), (t, h - t - k), (0, h - k)],
              [(body, k), (body - t, t + k), (body - t, h - t - k), (body, h - k)],
              [(body + 2, h * 0.3), (w, h * 0.3), (w, h * 0.7), (body + 2, h * 0.7)]]
    for i in range(bars):
        x = t + 3 + i * 10
        shapes.append([(x, t + 3), (x + 8, t + 3), (x + 8, h - t - 3), (x, h - t - 3)])
    return tile(slanted(shapes, h), size)


def colon(size):
    w, h = size["w"], size["h"]
    a = np.linspace(0, 2 * np.pi, 32, endpoint=False)
    dots = []
    for cy in (0.32, 0.68):
        cx = w / 2 + (1 - cy) * h * SLANT
        dots.append(np.stack([cx + 8 * np.cos(a), cy * h + 8 * np.sin(a)], 1))
    return tile(dots, size)


if __name__ == "__main__":
    big = [char(str(d), BIG) for d in range(10)] + [colon(BIG)]
    small = [char(c, SMALL) for c in CHARS]
    symbols = [battery(n, BATTERY) for n in range(6)]
    path = Path(__file__).resolve().parent.parent / "main" / "assets" / "segment.bin"
    path.write_bytes(b"".join(t.tobytes() for t in big + small + symbols))
    print(path.name, path.stat().st_size, "bytes; tiles", *(s[0].shape[::-1] for s in (big, small, symbols)), CHARS)
    if len(sys.argv) > 1:
        from PIL import Image

        Image.fromarray(255 - np.concatenate(small, 1)).save(sys.argv[1])
