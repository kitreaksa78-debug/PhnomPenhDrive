#!/usr/bin/env python3
"""
Turn the white-background tree render into a billboard sprite for the engine.

The background is removed by flood-filling from the image border so light
highlights inside the canopy survive, the tree is cropped to its alpha bounds,
fitted into the target box and written as .pptex (raw RGBA, flipped vertically
so that v=0 is the bottom row, matching the GL convention used by the engine).

Usage:
    python3 tools/build_trees.py --src /tmp/tree_src.png \
        --out app/src/main/assets/tex/tree.pptex
"""

import argparse
import struct

from PIL import Image, ImageDraw, ImageFilter

TARGET_W, TARGET_H = 512, 640


def key_white(img):
    """Flood fill from the border, deleting pixels that are close to white."""
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()
    seen = bytearray(w * h)
    stack = []
    for x in range(w):
        stack.append((x, 0))
        stack.append((x, h - 1))
    for y in range(h):
        stack.append((0, y))
        stack.append((w - 1, y))

    def near_white(c):
        r, g, b, _ = c
        return r > 228 and g > 228 and b > 228

    while stack:
        x, y = stack.pop()
        if x < 0 or y < 0 or x >= w or y >= h:
            continue
        i = y * w + x
        if seen[i]:
            continue
        seen[i] = 1
        c = px[x, y]
        if not near_white(c):
            continue
        px[x, y] = (0, 0, 0, 0)
        stack.append((x + 1, y))
        stack.append((x - 1, y))
        stack.append((x, y + 1))
        stack.append((x, y - 1))

    # The render has a soft white patch of ground under the trunk; drop it.
    for y in range(int(h * 0.86), h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a and max(r, g, b) - min(r, g, b) < 28 and (r + g + b) / 3 > 190:
                px[x, y] = (0, 0, 0, 0)

    # Soften the cut edge so billboards do not look like stickers.
    alpha = img.getchannel("A").filter(ImageFilter.GaussianBlur(0.8))
    img.putalpha(alpha)
    return img


def fit(img):
    bbox = img.getchannel("A").getbbox()
    if bbox:
        img = img.crop(bbox)
    w, h = img.size
    scale = min(TARGET_W / w, TARGET_H / h)
    nw, nh = max(1, round(w * scale)), max(1, round(h * scale))
    img = img.resize((nw, nh), Image.LANCZOS)
    canvas = Image.new("RGBA", (TARGET_W, TARGET_H), (0, 0, 0, 0))
    canvas.paste(img, ((TARGET_W - nw) // 2, TARGET_H - nh))
    return canvas


def write_pptex(img, path):
    w, h = img.size
    flipped = img.transpose(Image.FLIP_TOP_BOTTOM)
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", w, h, 4, 0))
        f.write(flipped.tobytes())
    return w, h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    img = key_white(Image.open(args.src))
    img = fit(img)
    w, h = write_pptex(img, args.out)
    opaque = sum(1 for a in img.getchannel("A").getdata() if a > 128)
    print(f"tree sprite {w}x{h} -> {args.out} ({opaque} opaque px)")


if __name__ == "__main__":
    main()
