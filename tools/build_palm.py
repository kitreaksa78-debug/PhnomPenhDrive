#!/usr/bin/env python3
"""Draw a sugar-palm billboard sprite (transparent background) as .pptex.

The sprite is generated with code, so it carries no third-party licence. It
uses the same layout as tree.pptex: v=0 at the base, 512x640 pixels.
"""

import argparse
import math
import struct

from PIL import Image, ImageDraw, ImageFilter

W, H = 512, 640


def frond(draw, x0, y0, ang, length, droop, shade):
    """One palm frond: a curved spine with leaflets on both sides."""
    n = 26
    pts = []
    for i in range(n + 1):
        t = i / n
        x = x0 + math.cos(ang) * length * t
        y = y0 - math.sin(ang) * length * t * 0.62 + droop * t * t
        pts.append((x, y))
    for i in range(2, n):
        t = i / n
        x, y = pts[i]
        dx = pts[i + 1][0] - pts[i - 1][0]
        dy = pts[i + 1][1] - pts[i - 1][1]
        ln = math.hypot(dx, dy) or 1.0
        nx, ny = -dy / ln, dx / ln
        blade = (1.0 - 0.55 * t) * length * 0.34
        for s in (-1, 1):
            tipx = x + nx * blade * s + dx / ln * blade * 0.45
            tipy = y + ny * blade * s + dy / ln * blade * 0.45
            draw.polygon(
                [(x, y - 3), (tipx, tipy), (x, y + 3)],
                fill=(int(28 * shade), int(76 * shade), int(34 * shade), 255),
            )
    draw.line(pts, fill=(int(58 * shade), int(92 * shade), int(44 * shade), 255), width=4)


def make_palm():
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # Trunk: slightly S-curved, thicker at the base.
    base_x, base_y = W * 0.50, H * 0.99
    top_x, top_y = W * 0.47, H * 0.21
    n = 60
    left, right = [], []
    for i in range(n + 1):
        t = i / n
        x = base_x + (top_x - base_x) * t + math.sin(t * 2.6) * 14.0
        y = base_y + (top_y - base_y) * t
        r = 15.0 * (1.0 - t) + 5.0
        left.append((x - r, y))
        right.append((x + r, y))
    d.polygon(left + right[::-1], fill=(96, 78, 60, 255))
    for i in range(4, n, 3):
        t = i / n
        x = base_x + (top_x - base_x) * t + math.sin(t * 2.6) * 14.0
        y = base_y + (top_y - base_y) * t
        r = 15.0 * (1.0 - t) + 5.0
        d.line([(x - r, y), (x + r, y)], fill=(74, 58, 44, 255), width=2)

    cx, cy = top_x, top_y
    for a in (150, 128, 104, 80, 56, 32, 8, 196):
        frond(d, cx, cy, math.radians(a), 250, 120, 1.0)
    for a in (96, 74, 52):
        frond(d, cx, cy, math.radians(a), 170, 60, 1.25)
    for ox, oy in ((-10, 12), (9, 16), (0, 24)):
        d.ellipse([cx + ox - 8, cy + oy - 8, cx + ox + 8, cy + oy + 8],
                  fill=(70, 58, 38, 255))

    return img.filter(ImageFilter.GaussianBlur(0.6))


def write_pptex(img, path):
    w, h = img.size
    flipped = img.transpose(Image.FLIP_TOP_BOTTOM)
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", w, h, 4, 0))
        f.write(flipped.tobytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="app/src/main/assets/tex/palm.pptex")
    ap.add_argument("--png", default="")
    args = ap.parse_args()
    img = make_palm()
    write_pptex(img, args.out)
    if args.png:
        img.save(args.png)
    print(f"palm sprite {W}x{H} -> {args.out}")


if __name__ == "__main__":
    main()
