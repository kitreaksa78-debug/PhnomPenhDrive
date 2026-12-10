#!/usr/bin/env python3
"""
Generate the procedural facade atlas used for every building wall.

Each tile is one 3 m x 3 m building module (a window bay) drawn from code:
wall, frame, glass, sill shadow, balcony, awning, ... The alpha channel is an
emissive mask, so the shader can light the windows at night.

    python3 tools/build_facades.py --out app/src/main/assets/tex/facade_atlas.pptex
"""

import argparse
import math
import random
import struct

from PIL import Image, ImageDraw, ImageFilter

TILE = 256
COLS, ROWS = 8, 2
ATLAS_W, ATLAS_H = COLS * TILE, ROWS * TILE


def wall_base(d, color, noise_seed=0):
    d.rectangle([0, 0, TILE, TILE], fill=color)
    # subtle vertical shading + grime towards the bottom
    for y in range(TILE):
        t = y / TILE
        shade = 1.02 - 0.10 * t
        d.line([(0, y), (TILE, y)], fill=tuple(min(255, int(c * shade)) for c in color))
    rnd = noise_seed * 7919
    for i in range(220):
        rnd = (rnd * 1103515245 + 12345) & 0x7FFFFFFF
        x = rnd % TILE
        rnd = (rnd * 1103515245 + 12345) & 0x7FFFFFFF
        y = rnd % TILE
        a = 10 + (rnd % 16)
        d.point((x, y), fill=(0, 0, 0, a))


def glass(d, m, box, frame, lit=True):
    x0, y0, x1, y1 = box
    d.rectangle([x0, y0, x1, y1], fill=frame)
    inner = (x0 + 5, y0 + 5, x1 - 5, y1 - 5)
    # glass gradient: sky reflection at the top, dark at the bottom
    for y in range(inner[1], inner[3] + 1):
        t = (y - inner[1]) / max(1, inner[3] - inner[1])
        c = (int(120 - 70 * t), int(150 - 80 * t), int(170 - 80 * t))
        d.line([(inner[0], y), (inner[2], y)], fill=c)
    # diagonal reflection
    for i in range(-inner[3] + inner[1], inner[2] - inner[0]):
        d.line([(inner[0] + i, inner[3]), (inner[0] + i + 24, inner[3] - 24)],
               fill=(210, 226, 236, 40), width=3)
    if lit:
        m.rectangle(inner, fill=255)


def tile_colonial():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (214, 190, 138), 1)
    d.rectangle([0, 0, TILE, 18], fill=(196, 168, 118))
    d.rectangle([0, TILE - 26, TILE, TILE], fill=(186, 158, 112))
    # arched shuttered window
    d.rectangle([54, 40, 202, 216], fill=(238, 226, 198))
    d.rectangle([62, 48, 194, 208], fill=(150, 120, 84))
    d.pieslice([62, 8, 194, 130], 180, 360, fill=(150, 120, 84))
    glass(d, dm, (72, 58, 184, 200), (86, 66, 52), lit=True)
    # shutters
    for i in range(6):
        x = 74 + i * 18
        d.line([(x, 60), (x, 198)], fill=(96, 72, 44), width=2)
    d.rectangle([48, 214, 208, 224], fill=(246, 238, 216))
    d.rectangle([48, 224, 208, 232], fill=(150, 126, 92))
    return img, m


def tile_apartment():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (226, 224, 214), 2)
    d.rectangle([0, TILE - 30, TILE, TILE], fill=(206, 204, 196))
    d.rectangle([40, 44, 216, 168], fill=(238, 238, 232))
    glass(d, dm, (50, 54, 206, 158), (108, 112, 118), lit=True)
    d.line([(128, 54), (128, 158)], fill=(150, 154, 158), width=4)
    # balcony rail
    d.rectangle([34, 168, 222, 178], fill=(198, 198, 194))
    for i in range(11):
        d.rectangle([40 + i * 17, 178, 46 + i * 17, 214], fill=(178, 178, 174))
    d.rectangle([34, 210, 222, 218], fill=(206, 206, 202))
    # air conditioner
    d.rectangle([188, 96, 222, 130], fill=(228, 228, 224))
    d.rectangle([192, 100, 218, 126], fill=(190, 190, 186))
    return img, m


def tile_office():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    d.rectangle([0, 0, TILE, TILE], fill=(86, 110, 128))
    # spandrel band at the bottom of the floor
    d.rectangle([0, 186, TILE, TILE], fill=(70, 88, 104))
    for i in range(4):
        x0 = 6 + i * 62
        d.rectangle([x0, 16, x0 + 56, 178], fill=(54, 72, 88))
        for y in range(22, 176):
            t = (y - 22) / 154
            c = (int(150 - 60 * t), int(186 - 70 * t), int(204 - 66 * t))
            d.line([(x0 + 4, y), (x0 + 52, y)], fill=c)
        dm.rectangle([x0 + 4, 22, x0 + 52, 176], fill=255)
        d.line([(x0 + 8, 170), (x0 + 44, 34)], fill=(224, 238, 246), width=4)
    # mullions
    for i in range(5):
        d.rectangle([i * 62, 10, i * 62 + 6, 182], fill=(58, 74, 90))
    return img, m


def tile_shopfront():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (208, 200, 186), 3)
    # sign band
    d.rectangle([0, 10, TILE, 74], fill=(176, 42, 38))
    d.rectangle([8, 20, TILE - 8, 64], fill=(214, 178, 52))
    for i in range(5):
        d.rectangle([28 + i * 40, 30, 54 + i * 40, 54], fill=(140, 28, 26))
    # awning
    d.rectangle([0, 74, TILE, 96], fill=(228, 96, 42))
    for i in range(8):
        d.rectangle([i * 32, 74, i * 32 + 16, 96], fill=(244, 238, 230))
    # glass front with warm interior
    d.rectangle([16, 96, TILE - 16, 236], fill=(58, 54, 50))
    for i in range(2):
        x0 = 26 + i * 108
        d.rectangle([x0, 106, x0 + 96, 226], fill=(255, 206, 140))
        d.rectangle([x0 + 6, 112, x0 + 90, 220], fill=(255, 224, 168))
        dm.rectangle([x0 + 6, 112, x0 + 90, 220], fill=255)
        for k in range(4):
            d.line([(x0 + 10, 130 + k * 24), (x0 + 86, 130 + k * 24)], fill=(198, 150, 96), width=3)
    d.rectangle([0, 236, TILE, TILE], fill=(150, 144, 134))
    return img, m


def tile_brick():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (150, 104, 82), 4)
    for row in range(16):
        y = row * 16
        for col in range(9):
            x = col * 30 + (15 if row % 2 else 0)
            d.rectangle([x, y, x + 27, y + 13], fill=(160, 112, 88))
            d.rectangle([x, y, x + 27, y + 1], fill=(176, 128, 100))
    d.rectangle([58, 46, 198, 158], fill=(232, 226, 214))
    glass(d, dm, (66, 54, 190, 150), (92, 88, 82), lit=True)
    for i in range(5):
        d.line([(74 + i * 24, 54), (74 + i * 24, 150)], fill=(120, 118, 112), width=3)
    d.rectangle([54, 156, 202, 164], fill=(214, 208, 196))
    return img, m


def tile_temple():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (232, 190, 84), 5)
    for i in range(4):
        x0 = 12 + i * 62
        d.rectangle([x0, 8, x0 + 44, TILE - 8], fill=(246, 214, 120))
        d.rectangle([x0 + 6, 8, x0 + 38, TILE - 8], fill=(214, 160, 54))
        for k in range(6):
            d.ellipse([x0 + 10, 20 + k * 38, x0 + 34, 44 + k * 38], fill=(252, 226, 140))
    d.rectangle([0, 0, TILE, 14], fill=(196, 62, 40))
    d.rectangle([0, TILE - 16, TILE, TILE], fill=(150, 46, 30))
    return img, m


def tile_darktower():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (96, 100, 108), 6)
    for i in range(3):
        y0 = 20 + i * 78
        d.rectangle([10, y0, TILE - 10, y0 + 56], fill=(52, 56, 62))
        d.rectangle([14, y0 + 4, TILE - 14, y0 + 52], fill=(126, 150, 168))
        dm.rectangle([14, y0 + 4, TILE - 14, y0 + 52], fill=255)
        d.line([(20, y0 + 48), (TILE - 30, y0 + 8)], fill=(190, 210, 224, 120), width=8)
        for k in range(6):
            d.line([(20 + k * 40, y0 + 4), (20 + k * 40, y0 + 52)], fill=(64, 68, 74), width=4)
    return img, m


def tile_warehouse():
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    wall_base(d, (150, 154, 158), 7)
    for i in range(16):
        x = i * 16
        d.line([(x, 0), (x, TILE)], fill=(164, 168, 172), width=6)
        d.line([(x + 3, 0), (x + 3, TILE)], fill=(124, 128, 132), width=2)
    d.rectangle([26, 96, 230, 240], fill=(96, 100, 104))
    for i in range(12):
        d.line([(26, 104 + i * 11), (230, 104 + i * 11)], fill=(120, 124, 128), width=4)
    d.rectangle([26, 96, 230, 104], fill=(72, 76, 80))
    return img, m


def tile_concrete():
    """Plain painted concrete: what floor slabs, parapets and walls between
    window bays are made of."""
    img = Image.new("RGB", (TILE, TILE), (198, 194, 188))
    d = ImageDraw.Draw(img)
    m = Image.new("L", (TILE, TILE), 0)
    return img, m


def tile_trim():
    """Dark cornice / floor slab band with a lit top edge."""
    img = Image.new("RGB", (TILE, TILE), (74, 74, 78))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, TILE, 26], fill=(120, 120, 126))
    d.rectangle([0, TILE - 26, TILE, TILE], fill=(48, 48, 52))
    m = Image.new("L", (TILE, TILE), 0)
    return img, m


def tile_gold():
    """Temple roof tiles: gold with darker ridges."""
    img = Image.new("RGB", (TILE, TILE), (214, 150, 30))
    d = ImageDraw.Draw(img)
    for y in range(0, TILE, 32):
        d.rectangle([0, y, TILE, y + 26], fill=(232, 176, 44))
        d.rectangle([0, y + 26, TILE, y + 32], fill=(150, 98, 18))
    for x in range(0, TILE, 32):
        d.line([(x, 0), (x, TILE)], fill=(178, 120, 22), width=3)
    m = Image.new("L", (TILE, TILE), 0)
    return img, m


def tile_roof():
    """Flat gravel / concrete roof deck."""
    img = Image.new("RGB", (TILE, TILE), (110, 108, 104))
    d = ImageDraw.Draw(img)
    rnd = random.Random(7)
    for i in range(1400):
        x = rnd.randrange(TILE)
        y = rnd.randrange(TILE)
        v = rnd.randrange(70, 140)
        d.point((x, y), fill=(v, v - 2, v - 4))
    m = Image.new("L", (TILE, TILE), 0)
    return img, m


def tile_shopglass():
    """Shop front: dark reflective glass with a warm, lit interior band."""
    img = Image.new("RGB", (TILE, TILE), (26, 34, 38))
    d = ImageDraw.Draw(img)
    m = Image.new("L", (TILE, TILE), 0)
    dm = ImageDraw.Draw(m)
    d.rectangle([0, 0, TILE, TILE], fill=(26, 34, 38))
    for i in range(4):
        x0 = 6 + i * 62
        # glass gradient: sky up top, darker towards the pavement
        for y in range(14, 210):
            t = (y - 14) / 196.0
            c = (int(96 - 48 * t), int(118 - 56 * t), int(134 - 58 * t))
            d.line([(x0 + 3, y), (x0 + 55, y)], fill=c)
        d.polygon([(x0 + 8, 210), (x0 + 26, 14), (x0 + 38, 14), (x0 + 20, 210)],
                  fill=(150, 172, 186))
        # warm lit interior behind the glass (shelves, lamps)
        if i % 3 != 1:
            d.rectangle([x0 + 6, 132, x0 + 52, 206], fill=(214, 158, 78))
            d.rectangle([x0 + 9, 140, x0 + 49, 200], fill=(238, 190, 108))
            for k in range(2):
                d.line([(x0 + 10, 158 + k * 24), (x0 + 48, 158 + k * 24)],
                       fill=(176, 124, 60), width=3)
            dm.rectangle([x0 + 9, 140, x0 + 49, 200], fill=205)
    # mullions and a stone sill
    for i in range(5):
        d.rectangle([i * 62, 0, i * 62 + 6, 214], fill=(44, 48, 52))
    d.rectangle([0, 210, TILE, TILE], fill=(96, 94, 90))
    d.rectangle([0, 210, TILE, 218], fill=(126, 124, 118))
    return img, m


def tile_metal():
    """Air-con boxes and water tanks."""
    img = Image.new("RGB", (TILE, TILE), (150, 152, 156))
    d = ImageDraw.Draw(img)
    for y in range(6, TILE, 24):
        d.line([(4, y), (TILE - 4, y)], fill=(120, 122, 126), width=3)
    m = Image.new("L", (TILE, TILE), 0)
    return img, m


def tile_signs():
    """Shop sign band: backlit coloured panels with dark lettering blocks."""
    img = Image.new("RGB", (TILE, TILE), (46, 42, 40))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    d.rectangle([0, 0, TILE, 20], fill=(30, 28, 28))
    d.rectangle([0, TILE - 20, TILE, TILE], fill=(30, 28, 28))
    palette = [(198, 54, 50), (40, 132, 186), (222, 168, 44)]
    x = 4
    i = 0
    while x < TILE - 24:
        w = 74 + (i * 23) % 54
        col = palette[i % len(palette)]
        d.rectangle([x, 26, x + w, TILE - 26], fill=col)
        dm.rectangle([x + 5, 34, x + w - 5, TILE - 34], fill=235)
        for k in range(3):
            lx = x + 10 + k * 14
            if lx + 8 < x + w - 6:
                d.rectangle([lx, 64, lx + 7, 120], fill=(28, 24, 24))
                d.rectangle([lx - 2, 150, lx + 9, 196], fill=(28, 24, 24))
        x += w + 6
        i += 1
    return img, m


def tile_glasswall():
    """Curtain wall: full-height reflective glass panes with metal mullions."""
    img = Image.new("RGB", (TILE, TILE), (0, 0, 0))
    m = Image.new("L", (TILE, TILE), 0)
    d = ImageDraw.Draw(img)
    dm = ImageDraw.Draw(m)
    d.rectangle([0, 0, TILE, 22], fill=(64, 74, 82))
    d.rectangle([0, TILE - 18, TILE, TILE], fill=(64, 74, 82))
    panes = 4
    for i in range(panes):
        x0 = 4 + i * 62
        d.rectangle([x0, 24, x0 + 56, TILE - 22], fill=(58, 72, 86))
        for y in range(26, TILE - 21):
            t = (y - 26) / float(TILE - 48)
            c = (int(150 - 40 * t), int(184 - 46 * t), int(204 - 36 * t))
            d.line([(x0 + 3, y), (x0 + 53, y)], fill=c)
        d.polygon([(x0 + 6, TILE - 24), (x0 + 32, 26), (x0 + 44, 26),
                   (x0 + 18, TILE - 24)], fill=(202, 218, 230))
        if (i * 7) % 3 != 0:
            dm.rectangle([x0 + 3, 26, x0 + 53, TILE - 24], fill=205)
    for i in range(panes + 1):
        d.rectangle([i * 62, 0, i * 62 + 6, TILE], fill=(52, 60, 68))
    return img, m


# Row 0: the eight facade modules. Row 1: plain building materials.
TILES = [tile_colonial, tile_apartment, tile_office, tile_shopfront,
         tile_brick, tile_temple, tile_darktower, tile_warehouse,
         tile_concrete, tile_trim, tile_gold, tile_roof,
         tile_shopglass, tile_metal, tile_signs, tile_glasswall]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="app/src/main/assets/tex/facade_atlas.pptex")
    a = ap.parse_args()

    # Colour and emissive mask are packed separately: compositing an RGBA tile
    # with alpha 0 would wipe the wall colour.
    atlas_rgb = Image.new("RGB", (ATLAS_W, ATLAS_H), (0, 0, 0))
    atlas_mask = Image.new("L", (ATLAS_W, ATLAS_H), 0)
    for i, fn in enumerate(TILES):
        rgb, mask = fn()
        # Slight blur so mipmaps do not shimmer on the phone.
        rgb = rgb.filter(ImageFilter.GaussianBlur(0.4))
        mask = mask.filter(ImageFilter.GaussianBlur(0.6))
        pos = ((i % COLS) * TILE, (i // COLS) * TILE)
        atlas_rgb.paste(rgb, pos)
        atlas_mask.paste(mask, pos)
    atlas = atlas_rgb.convert("RGBA")
    atlas.putalpha(atlas_mask)

    flipped = atlas.transpose(Image.FLIP_TOP_BOTTOM)
    with open(a.out, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", ATLAS_W, ATLAS_H, 4, 0))
        f.write(flipped.tobytes())
    atlas.save("/tmp/facade_atlas_preview.png")
    print(f"facade atlas {ATLAS_W}x{ATLAS_H} -> {a.out}")


if __name__ == "__main__":
    main()
