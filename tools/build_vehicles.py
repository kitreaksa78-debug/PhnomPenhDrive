#!/usr/bin/env python3
"""
Turn the white-background vehicle renders into engine sprites.

The background is removed by flood-filling from the image border (so white body
panels that are not connected to the border survive), the vehicle is cropped to
its alpha bounds, fitted into the target box and written as .pptex (raw RGBA).

Usage:
    python3 tools/build_vehicles.py --src-dir /tmp/cars --out app/src/main/assets/tex
"""

import argparse
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

# Vehicle dimensions in metres; must match vehicleDims() in core_game.cpp.
DIMS = {0: (4.90, 1.90, 1.72), 1: (4.85, 1.84, 1.46), 2: (3.10, 1.45, 1.85)}
SIDE_W, REAR_W = 512, 256
MAX_H = 384


def target_size(model, view):
    L, W, H = DIMS[model]
    if view == "side":
        return (SIDE_W, min(MAX_H, max(8, round(SIDE_W * H / L))))
    return (REAR_W, min(MAX_H, max(8, round(REAR_W * H / W))))


# name, source file, model, view
VEHICLES = [
    ("car0_side", "car1.jpg", 0, "side"),
    ("car0_rear", "car2.jpg", 0, "rear"),
    ("car1_side", "car3.jpg", 1, "side"),
    ("car1_rear", "car4.jpg", 1, "rear"),
    ("car2_side", "car5.jpg", 2, "side"),
    ("car2_rear", "car6.jpg", 2, "rear"),
]

KEY = (255, 0, 255)
SHADOW = (250, 0, 250)


def key_background(img, thresh=48):
    """Remove the backdrop connected to the border."""
    rgb = img.convert("RGB")
    # Two passes: the light backdrop, then the soft contact shadow it leaves.
    for colour, thr in ((KEY, thresh), (SHADOW, 110)):
        w, h = rgb.size
        for seed in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1),
                     (w // 2, 0), (w // 2, h - 1), (0, h // 2), (w - 1, h // 2)):
            try:
                ImageDraw.floodfill(rgb, seed, colour, thresh=thr)
            except Exception:
                pass
    px = rgb.load()
    out = img.convert("RGBA")
    alpha = Image.new("L", img.size, 255)
    ap = alpha.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            if (r, g, b) in (KEY, SHADOW):
                ap[x, y] = 0
    # Backdrop that is fully enclosed by the vehicle silhouette (between roof
    # rails, inside wheel arches) is left behind by the flood fill. Drop the
    # small near-white islands; keep large ones, which are the body panels.
    alpha = drop_holes(alpha, px, img.size)
    alpha = alpha.filter(ImageFilter.GaussianBlur(0.7))
    out.putalpha(alpha)
    return out


def drop_holes(alpha, px, size, limit=0.03):
    """Clear enclosed near-white islands smaller than `limit` of the frame."""
    w, h = size
    total = w * h
    seen = bytearray(total)
    ap = alpha.load()
    stack = []
    for y in range(h):
        for x in range(w):
            i = y * w + x
            if seen[i] or ap[x, y] == 0:
                continue
            r, g, b = px[x, y]
            if min(r, g, b) < 236:
                continue
            # flood the near-white island
            stack.append((x, y))
            seen[i] = 1
            island = []
            enclosed = True
            while stack:
                cx, cy = stack.pop()
                island.append((cx, cy))
                if cx in (0, w - 1) or cy in (0, h - 1):
                    enclosed = False
                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                    if 0 <= nx < w and 0 <= ny < h:
                        j = ny * w + nx
                        if seen[j] or ap[nx, ny] == 0:
                            continue
                        r2, g2, b2 = px[nx, ny]
                        if min(r2, g2, b2) < 236:
                            continue
                        seen[j] = 1
                        stack.append((nx, ny))
            if enclosed and len(island) < total * limit:
                for cx, cy in island:
                    ap[cx, cy] = 0
    return alpha


def fit(img, size):
    """Crop to the vehicle silhouette and resize to exactly the target size.

    No padding: the sprite is stretched into the real length/height aspect the
    renderer draws, so the car keeps its proportions on screen.
    """
    box = img.getbbox()
    if not box:
        return None
    img = img.crop(box)
    return img.resize(size, Image.LANCZOS)


def write_pptex(path, img):
    img = img.convert("RGBA")
    w, h = img.size
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", w, h, 4, 0))
        f.write(img.tobytes())
    return w, h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src-dir", default="/tmp/cars")
    ap.add_argument("--out", default="app/src/main/assets/tex")
    ap.add_argument("--preview-dir", default="/tmp")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    ok = 0
    for name, src, model, view in VEHICLES:
        size = target_size(model, view)
        path = os.path.join(a.src_dir, src)
        if not os.path.exists(path):
            print(f"[{name}] missing {path}")
            continue
        img = Image.open(path)
        img.load()
        keyed = key_background(img)
        fitted = fit(keyed, size)
        if fitted is None:
            print(f"[{name}] nothing left after keying")
            continue
        w, h = write_pptex(os.path.join(a.out, name + ".pptex"), fitted)
        prev = Image.new("RGB", size, (40, 44, 52))
        prev.paste(fitted, (0, 0), fitted)
        prev.save(os.path.join(a.preview_dir, name + "_preview.png"))
        print(f"[{name}] {src} -> {w}x{h}")
        ok += 1
    print(f"{ok}/{len(VEHICLES)} vehicle sprites written")
    return 0 if ok == len(VEHICLES) else 1


if __name__ == "__main__":
    sys.exit(main())
