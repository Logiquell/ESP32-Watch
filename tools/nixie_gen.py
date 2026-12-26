"""Draws the Nixie tube images used by main/face_nixie.c.

Writes main/assets/nixie.bin: 11 images (digits 0-9, then an unlit tube), each W x H pixels,
then the colon, COLON_W x H pixels. All are RGB565, little-endian. Run it again after changing anything here:

    python tools/nixie_gen.py [preview.png]

Needs numpy, and Pillow for the optional preview.
"""
import sys
from pathlib import Path

import numpy as np

W, H, COLON_W = 96, 270, 18    # keep in step with face_nixie.c
CX, TOP, DW, DH = W / 2, 74, 50, 136  # digit box inside the tube

# Colours are linear light, 0-1.
CORE = np.array([1.00, 0.62, 0.25])
HALO = np.array([1.00, 0.20, 0.015])
GHOST = np.array([0.026, 0.019, 0.016])
GLASS = np.array([0.20, 0.24, 0.30])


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
        s = s * DW + [CX - DW / 2, TOP]
        for (x0, y0), (x1, y1) in zip(s[:-1], s[1:]):
            dx, dy = x1 - x0, y1 - y0
            t = np.clip(((xx - x0) * dx + (yy - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
            best = np.minimum(best, np.hypot(xx - x0 - t * dx, yy - y0 - t * dy))
    return best


def tube():
    """Unlit tube: glass outline with a rounded top, faint mesh and the metal base."""
    img = np.zeros((H, W, 3))
    half, top, bottom, r = 45.0, 6.0, 246.0, 40.0
    # Signed distance to a box with a round top (radius r) and square bottom.
    qx = np.abs(xx - CX) - (half - r)
    qy = np.maximum(top + r - yy, 0)
    sd = np.where(yy < top + r, np.hypot(np.maximum(qx, 0), qy) - r, np.abs(xx - CX) - half)
    inside = (sd < 0) & (yy < bottom)
    rim = np.exp(-(sd / 1.3) ** 2) * (yy < bottom)
    img += rim[..., None] * GLASS * 0.8
    img += (np.exp(sd / 7.0) * inside)[..., None] * GLASS * 0.10
    # Soft reflection down the left side.
    streak = np.exp(-((xx - 13) / 2.2) ** 2) * np.clip((yy - 40) / 30, 0, 1) * np.clip((190 - yy) / 60, 0, 1)
    img += streak[..., None] * GLASS * 0.35
    # Tip of the glass, and the base.
    img += (np.exp(-(((xx - CX) / 4) ** 2 + ((yy - 4) / 3.5) ** 2)))[..., None] * GLASS * 0.5
    base = (yy >= bottom) & (yy < H - 4) & (np.abs(xx - CX) < half + 1)
    shade = 0.35 + 0.65 * np.exp(-((xx - 30) / 22) ** 2)
    img += (base * shade)[..., None] * np.array([0.085, 0.055, 0.032])
    img += ((np.abs(yy - bottom - 1) < 1.2) & base)[..., None] * np.array([0.22, 0.13, 0.06])
    return img, inside


def to565(lin):
    """Linear light to RGB565, with ordered dithering so the dim glow shows no bands."""
    srgb = np.clip(lin, 0, 1) ** (1 / 2.2)
    h, w = lin.shape[:2]
    b = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])
    dith = (np.tile(b, (h // 4 + 1, w // 4 + 1))[:h, :w] + 0.5) / 16
    q = [np.floor(srgb[..., i] * m + dith * (srgb[..., i] > 0.004)).clip(0, m).astype(np.uint16) for i, m in enumerate((31, 63, 31))]
    return (q[0] << 11) | (q[1] << 5) | q[2]


def colon():
    """Two small neon lamps."""
    img = np.zeros((H, COLON_W, 3))
    for y in (TOP + DH * 0.33, TOP + DH * 0.70):
        x = np.maximum(np.hypot(xx[:, :COLON_W] - COLON_W / 2, yy[:, :COLON_W] - y) - 2.5, 0)
        core = np.clip(1.5 - x, 0, 1)[..., None]
        edge = np.clip(1 - x / 7, 0, 1)    # fade to black before the image ends
        img += core * CORE + (0.6 * np.exp(-x / 2.0) * edge)[..., None] * HALO * (1 - 0.55 * core)
    return to565(img)


def images():
    base, inside = tube()
    dist = [distance(digit(d)) for d in range(10)]
    ghosts = np.zeros((H, W))
    for d in (3, 8):           # a hint of the unlit digits stacked behind
        ghosts = np.maximum(ghosts, np.clip(1.6 - dist[d], 0, 1))
    unlit = base + ghosts[..., None] * GHOST
    out = []
    for d in range(10):
        x = dist[d]
        core = np.clip(3.0 - x, 0, 1)
        glow = 0.60 * np.exp(-x / 3.2) + 0.13 * np.exp(-x / 11.0) + 0.030 * np.exp(-x / 30.0)
        img = unlit * (1 - core[..., None]) + core[..., None] * CORE
        img += glow[..., None] * HALO * (1 - 0.55 * core[..., None]) * np.where(inside, 1.0, 0.0)[..., None]
        out.append(to565(img))
    return out + [to565(unlit), colon()]


if __name__ == "__main__":
    imgs = images()
    path = Path(__file__).resolve().parent.parent / "main" / "assets" / "nixie.bin"
    path.write_bytes(b"".join(i.astype("<u2").tobytes() for i in imgs))
    print(path.name, path.stat().st_size, "bytes")
    if len(sys.argv) > 1:
        from PIL import Image

        def rgb(p):
            return np.stack([(p >> 11) * 255 // 31, ((p >> 5) & 63) * 255 // 63, (p & 31) * 255 // 31], -1).astype(np.uint8)
        sheet = np.zeros((H, 0, 3), np.uint8)
        for i in imgs[:11] + [imgs[1], imgs[4], imgs[11], imgs[2], imgs[0]]:
            sheet = np.concatenate([sheet, rgb(i)], 1)
        Image.fromarray(sheet).save(sys.argv[1])
