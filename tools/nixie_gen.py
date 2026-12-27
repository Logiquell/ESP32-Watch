"""Makes the digit data used by the Nixie face (main/face_nixie.c, painted by main/neon.h).

Writes main/assets/nixie.bin: 11 tiles (digits 0-9, then the colon) of W x H bytes. Each byte is
the distance from that pixel to the nearest lit line, in steps of 1/UNITS px (255 = that or more).
The watch turns distance into light, so one set of tiles does for every colour. Run it again
after changing anything here:

    python tools/nixie_gen.py [preview.png]

Needs numpy, and Pillow for the optional preview of the distances.
"""
import sys
from pathlib import Path

import numpy as np

REACH, UNITS = 62, 4                     # keep these and the tile size in step with neon.h
DW, DH = 50, 136                         # digit box
W, H = DW + 2 * REACH, DH + 2 * REACH    # with room for the glow
COLON_Y = (0.33, 0.70)                   # height of the two dots in the digit box


def arc(cx, cy, rx, ry, a0, a1, n=40):
    """Points on an ellipse; degrees, 0 = right, 90 = down."""
    a = np.radians(np.linspace(a0, a1, n))
    return np.stack([cx + rx * np.cos(a), cy + ry * np.sin(a)], 1)


def digit(d):
    """Strokes of a digit in a box of 1 x 2.72 units (x 0-1, y 0-2.72)."""
    h = DH / DW
    P = lambda *p: np.array(p, float)
    r = 0.5
    return {
        0: [np.concatenate([arc(r, r + .12, r, r + .12, 180, 360), arc(r, h - r - .12, r, r + .12, 0, 180), P((0, r + .12))])],
        1: [P((.22, .42), (.55, 0), (.55, h))],
        2: [np.concatenate([arc(r, r + .05, r, r + .05, 190, 385), P((0, h), (1, h))])],
        3: [P((.04, 0), (.96, 0), (.42, 1.02)), arc(.42, h - .85, .58, .85, -90, 140)],
        4: [P((.76, h), (.76, 0), (0, 1.86), (1.04, 1.86))],
        5: [np.concatenate([P((.92, 0), (.14, 0), (.06, 1.16)), arc(.45, h - .84, .55, .84, -128, 140)])],
        6: [np.concatenate([P((.74, 0)), arc(.5, h - .82, .5, .82, 188, 188 + 360)])],
        7: [P((0, 0), (1, 0), (.36, h))],
        8: [arc(.5, .62, .43, .62, 0, 360, 60), arc(.5, h - .74, .5, .74, 0, 360, 60)],
        9: [np.concatenate([P((.26, h)), arc(.5, .82, .5, .82, 8, 8 - 360)])],
    }[d]


yy, xx = np.mgrid[0:H, 0:W] + 0.5


def distance(strokes):
    """Distance in pixels from every pixel to the nearest stroke."""
    best = np.full((H, W), 1e9)
    for s in strokes:
        s = s * DW + REACH
        for (x0, y0), (x1, y1) in zip(s[:-1], s[1:]):
            dx, dy = x1 - x0, y1 - y0
            t = np.clip(((xx - x0) * dx + (yy - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
            best = np.minimum(best, np.hypot(xx - x0 - t * dx, yy - y0 - t * dy))
    return best


def colon():
    """Two dots, slightly thicker than the lines."""
    dots = [np.hypot(xx - W / 2, yy - REACH - DH * y) for y in COLON_Y]
    return np.maximum(np.minimum(*dots) - 1, 0)


if __name__ == "__main__":
    tiles = [distance(digit(d)) for d in range(10)] + [colon()]
    tiles = [np.clip(np.rint(t * UNITS), 0, 255).astype(np.uint8) for t in tiles]
    path = Path(__file__).resolve().parent.parent / "main" / "assets" / "nixie.bin"
    path.write_bytes(b"".join(t.tobytes() for t in tiles))
    print(path.name, path.stat().st_size, "bytes")
    if len(sys.argv) > 1:
        from PIL import Image

        Image.fromarray(255 - np.concatenate(tiles, 1)).save(sys.argv[1])
