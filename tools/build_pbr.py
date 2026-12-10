#!/usr/bin/env python3
"""
Generate the PBR texture set for the 3D actor models.

Three tileable maps, each a 768x128 atlas of six 128x128 material tiles:

    tile 0  car paint / polished body
    tile 1  woven cloth (shirts)
    tile 2  skin
    tile 3  hair
    tile 4  rubber / leather
    tile 5  brushed metal

Maps:
    pbr_albedo.pptex   base colour detail (near white, multiplied by the
                       instance colour in the shader)
    pbr_normal.pptex   tangent-space normal map
    pbr_orm.pptex      R = ambient occlusion, G = roughness, B = metal

Usage:
    python3 tools/build_pbr.py --out app/src/main/assets/tex
"""

import argparse
import math
import os
import struct
import sys

from PIL import Image

TILE = 128
TILES = 6


def hash2(ix, iy):
    n = (ix * 374761393 + iy * 668265263) & 0xFFFFFFFF
    n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def smooth_noise(x, y, cells):
    """Value noise that repeats every `cells` units, so tiles are seamless."""
    fx, fy = x * cells, y * cells
    ix, iy = int(math.floor(fx)), int(math.floor(fy))
    tx, ty = fx - ix, fy - iy
    tx = tx * tx * (3 - 2 * tx)
    ty = ty * ty * (3 - 2 * ty)
    ix0, iy0 = ix % cells, iy % cells
    ix1, iy1 = (ix + 1) % cells, (iy + 1) % cells
    a = hash2(ix0, iy0)
    b = hash2(ix1, iy0)
    c = hash2(ix0, iy1)
    d = hash2(ix1, iy1)
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty


def height(tile, x, y):
    """Height field per material; x, y in 0..1, periodic."""
    if tile == 0:      # paint: gentle orange peel
        return 0.5 + 0.22 * math.sin(x * math.tau * 3) * math.sin(y * math.tau * 3) \
                   + 0.10 * smooth_noise(x, y, 16)
    if tile == 1:      # cloth: warp and weft threads
        u = 20.0
        return 0.5 + 0.32 * math.sin(x * math.tau * u) * math.cos(y * math.tau * u) \
                   + 0.08 * smooth_noise(x, y, 8)
    if tile == 2:      # skin: fine pores
        return 0.5 + 0.18 * smooth_noise(x, y, 48) + 0.10 * smooth_noise(x, y, 12)
    if tile == 3:      # hair: strands along Y
        return 0.5 + 0.30 * math.sin(x * math.tau * 40 + math.sin(y * math.tau * 4) * 1.4) \
                   + 0.10 * smooth_noise(x, y, 20)
    if tile == 4:      # rubber: grain
        return 0.5 + 0.30 * smooth_noise(x, y, 32) + 0.12 * smooth_noise(x, y, 64)
    # metal: brushed streaks along X
    return 0.5 + 0.22 * math.sin(y * math.tau * 46 + smooth_noise(x, y, 6) * 3.0) \
               + 0.10 * smooth_noise(x, y, 6)


def ao(tile, x, y):
    if tile == 4:
        return 0.80 + 0.20 * smooth_noise(x, y, 8)
    if tile == 1:
        return 0.86 + 0.14 * smooth_noise(x, y, 6)
    return 0.92 + 0.08 * smooth_noise(x, y, 4)


def write_pptex(path, img):
    img = img.convert("RGBA")
    w, h = img.size
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", w, h, 4, 0))
        f.write(img.tobytes())
    print(f"{path} {w}x{h}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="app/src/main/assets/tex")
    ap.add_argument("--preview", default="/tmp/pbr_preview.png")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    W, H = TILE * TILES, TILE
    albedo = Image.new("RGB", (W, H))
    normal = Image.new("RGB", (W, H))
    orm = Image.new("RGB", (W, H))
    ap_, np_, op_ = albedo.load(), normal.load(), orm.load()

    for tile in range(TILES):
        # Pre-compute the height field so the normal map can use neighbours.
        hs = [[height(tile, x / TILE, y / TILE) for x in range(TILE)] for y in range(TILE)]
        strength = {0: 1.4, 1: 2.6, 2: 1.0, 3: 2.0, 4: 2.4, 5: 1.8}[tile]
        for y in range(TILE):
            for x in range(TILE):
                h = hs[y][x]
                hx = hs[y][(x + 1) % TILE] - hs[y][(x - 1) % TILE]
                hy = hs[(y + 1) % TILE][x] - hs[(y - 1) % TILE][x]
                nx = -hx * strength
                ny = -hy * strength
                nz = 1.0
                ln = math.sqrt(nx * nx + ny * ny + nz * nz)
                nx, ny, nz = nx / ln, ny / ln, nz / ln
                v = 236 + int(20 * (h - 0.5) * 2)
                v = max(186, min(255, v))
                ap_[tile * TILE + x, y] = (v, v, v)
                np_[tile * TILE + x, y] = (
                    int((nx * 0.5 + 0.5) * 255),
                    int((ny * 0.5 + 0.5) * 255),
                    int((nz * 0.5 + 0.5) * 255),
                )
                ao_v = int(ao(tile, x / TILE, y / TILE) * 255)
                rough = 200 + int(30 * smooth_noise(x / TILE, y / TILE, 8))
                metal = 205 + int(25 * smooth_noise(x / TILE, y / TILE, 5))
                op_[tile * TILE + x, y] = (ao_v, rough, metal)

    write_pptex(os.path.join(a.out, "pbr_albedo.pptex"), albedo)
    write_pptex(os.path.join(a.out, "pbr_normal.pptex"), normal)
    write_pptex(os.path.join(a.out, "pbr_orm.pptex"), orm)
    albedo.resize((W * 2, H * 2), Image.NEAREST).save(a.preview)
    print(f"preview {a.preview}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
