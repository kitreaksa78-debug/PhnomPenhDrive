#!/usr/bin/env python3
"""
Check the real Phnom Penh landmarks against the game map (assets/map.ppmap)
and draw a top-down map with the landmarks marked.

For every landmark the tool reports:
  * world position in the game (metres from the map origin),
  * distance to the nearest mapped road,
  * number of mapped buildings within 150 m,
  * the tallest mapped building within 300 m.

Usage:
    python3 tools/check_landmarks.py --map app/src/main/assets/map.ppmap \
        --out preview/landmark_map.png
"""

import argparse
import math
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

# name, lat, lon, what the player should find there
# The same 22 places as app/src/main/cpp/landmarks.h (driving order).
LANDMARKS = [
    ("Wat Phnom", 11.57633, 104.92306, "hill top temple north of the centre"),
    ("Royal Palace", 11.56370, 104.93100, "palace walls and the Silver Pagoda"),
    ("Silver Pagoda", 11.56290, 104.93170, "pagoda inside the palace grounds"),
    ("National Museum", 11.56550, 104.92928, "terracotta museum by the palace"),
    ("Wat Ounalom", 11.56806, 104.92972, "main pagoda on Sisowath Quay"),
    ("Night Market", 11.57405, 104.92719, "riverside night market"),
    ("Central Market", 11.56960, 104.92190, "large market hall (Phsar Thmei)"),
    ("Vattanac Capital", 11.57360, 104.91890, "tallest tower in the centre"),
    ("Exchange Square", 11.57380, 104.91780, "mall and office tower, Street 106"),
    ("Railway Station", 11.57230, 104.91890, "station north of the centre"),
    ("Independence Monument", 11.55647, 104.92822, "roundabout at Norodom / Sihanouk"),
    ("Wat Botum", 11.55944, 104.93167, "pagoda park south of the palace"),
    ("Olympic Stadium", 11.55870, 104.91350, "stadium west of Monivong"),
    ("Tuol Sleng (S-21)", 11.54934, 104.91766, "museum south of the centre"),
    ("Russian Market", 11.54081, 104.91437, "market in Toul Tom Poung"),
    ("NagaWorld", 11.55330, 104.94170, "hotel towers near the river"),
    ("Koh Pich", 11.54650, 104.94035, "island district in the Mekong"),
    ("AEON Mall Phnom Penh", 11.54800, 104.93340, "mall on Sothearos, Tonle Bassac"),
    ("AEON Mall Sen Sok", 11.59888, 104.88458, "mall in the north west"),
    ("AEON Mall Mean Chey", 11.48409, 104.91818, "mall on Hun Sen Blvd, south"),
    ("Chip Mong 271 Mega Mall", 11.52591, 104.92335, "mall on Norodom, south"),
    ("Phnom Penh Airport", 11.54650, 104.84410, "runway and terminal, west"),
]


class MapFile:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.b = f.read()
        o = 0
        magic = self.b[:8]
        if magic != b"PPMAP001":
            raise SystemExit("not a ppmap file")
        o = 8
        self.version, self.flags, names_bytes = struct.unpack_from("<III", self.b, o)
        o += 12
        self.lat0, self.lon0 = struct.unpack_from("<dd", self.b, o)
        o += 16
        self.minX, self.maxX, self.minZ, self.maxZ = struct.unpack_from("<ffff", self.b, o)
        o += 16
        (n_roads, n_road_pts, n_bld, n_bld_pts, n_water, n_water_pts) = struct.unpack_from(
            "<IIIIII", self.b, o)
        o += 24
        o += names_bytes

        self.roads = []
        for _ in range(n_roads):
            name_off, cls, lanes, flags, pad, first, count = struct.unpack_from(
                "<IBBBBII", self.b, o)
            o += 16   # 4+1+1+1+1+4+4
            self.roads.append((cls, first, count))
        self.road_pts = struct.unpack_from("<%df" % (n_road_pts * 2), self.b, o)
        o += n_road_pts * 8

        self.buildings = []
        for _ in range(n_bld):
            name_off, kind, tile, levels, h, first, count = struct.unpack_from(
                "<IBBHfII", self.b, o)
            o += 20
            self.buildings.append((kind, h, first, count))
        self.bld_pts = struct.unpack_from("<%df" % (n_bld_pts * 2), self.b, o)
        o += n_bld_pts * 8

        self.waters = []
        for _ in range(n_water):
            first, count = struct.unpack_from("<II", self.b, o)
            o += 8
            self.waters.append((first, count))
        self.water_pts = struct.unpack_from("<%df" % (n_water_pts * 2), self.b, o)
        o += n_water_pts * 8

        self.counts = dict(roads=n_roads, road_pts=n_road_pts, buildings=n_bld,
                           build_pts=n_bld_pts, water=n_water, water_pts=n_water_pts)

    def to_world(self, lat, lon):
        m_lat = 110574.0
        m_lon = 111320.0 * math.cos(math.radians(self.lat0))
        return (lon - self.lon0) * m_lon, (self.lat0 - lat) * m_lat

    def nearest_road(self, x, z, max_d=800.0):
        best, best_i = 1e18, -1
        pts = self.road_pts
        n = len(pts) // 2
        step = 1
        for i in range(0, n, step):
            dx = pts[i * 2] - x
            dz = pts[i * 2 + 1] - z
            d = dx * dx + dz * dz
            if d < best:
                best, best_i = d, i
        return math.sqrt(best), best_i

    def near_stats(self, x, z, r=150.0, tall_r=300.0):
        """Buildings whose centre is within r; tallest roof inside tall_r."""
        nb = 0
        tall = 0.0
        pts = self.bld_pts
        r2 = r * r
        t2 = tall_r * tall_r
        for kind, h, first, count in self.buildings:
            # centre of the first ring only (fast, good enough for a count)
            if count < 3:
                continue
            i = first
            cx = cz = 0.0
            m = min(count, 8)
            for k in range(m):
                cx += pts[(i + k) * 2]
                cz += pts[(i + k) * 2 + 1]
            cx /= m
            cz /= m
            dx = cx - x
            dz = cz - z
            d2 = dx * dx + dz * dz
            if d2 < t2 and h > tall:
                tall = h
            if d2 < r2:
                nb += 1
        return nb, tall


def load_font(size):
    for p in ("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def draw_map(m, out, ppm=0.055, box=None):
    if box is None:
        x0, x1, z0, z1 = m.minX, m.maxX, m.minZ, m.maxZ
    else:
        x0, x1, z0, z1 = box
    W = max(64, int((x1 - x0) * ppm))
    H = max(64, int((z1 - z0) * ppm))
    img = Image.new("RGB", (W, H), (14, 16, 20))
    d = ImageDraw.Draw(img)

    def P(x, z):
        return ((x - x0) * ppm, (z - z0) * ppm)

    # water
    wp = m.water_pts
    for first, count in m.waters:
        poly = [P(wp[(first + i) * 2], wp[(first + i) * 2 + 1]) for i in range(count)]
        if len(poly) > 2:
            d.polygon(poly, fill=(18, 42, 66))

    # buildings: shade by height
    bp = m.bld_pts
    for kind, h, first, count in m.buildings:
        poly = [P(bp[(first + i) * 2], bp[(first + i) * 2 + 1]) for i in range(count)]
        v = int(min(150, 46 + h * 2.4))
        d.polygon(poly, fill=(v, v, v - 8))

    # roads: wider and brighter for bigger classes
    cols = {0: (255, 214, 120), 1: (240, 196, 110), 2: (205, 170, 100),
            3: (150, 140, 110), 4: (96, 96, 96), 5: (60, 60, 60), 6: (44, 44, 44)}
    rp = m.road_pts
    for cls, first, count in m.roads:
        if count < 2:
            continue
        line = [P(rp[(first + i) * 2], rp[(first + i) * 2 + 1]) for i in range(count)]
        d.line(line, fill=cols.get(cls, (80, 80, 80)), width=1)

    font = load_font(13 if ppm > 0.04 else 10)
    small = load_font(11 if ppm > 0.04 else 9)
    for idx, (name, lat, lon, _desc) in enumerate(LANDMARKS, start=1):
        x, z = m.to_world(lat, lon)
        px, pz = P(x, z)
        if not (-20 <= px <= W + 20 and -20 <= pz <= H + 20):
            continue
        r = 5
        d.ellipse([px - r, pz - r, px + r, pz + r], outline=(255, 60, 60), width=2)
        d.text((px + 7, pz - 6), "%d %s" % (idx, name), font=small,
               fill=(255, 235, 235), stroke_width=2, stroke_fill=(0, 0, 0))
    d.text((8, 8), "Phnom Penh Drive — map from OpenStreetMap", font=font,
           fill=(255, 255, 255), stroke_width=2, stroke_fill=(0, 0, 0))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    img.save(out)
    print("wrote %s (%dx%d px, %.1f m per pixel)" % (out, W, H, 1.0 / ppm))
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default="app/src/main/assets/map.ppmap")
    ap.add_argument("--out", default="preview/landmark_map.png")
    ap.add_argument("--ppm", type=float, default=0.055)
    a = ap.parse_args()

    m = MapFile(a.map)
    print("map: %(roads)d roads, %(buildings)d buildings, %(water)d water polygons" % m.counts)
    print("origin: %.6f N %.6f E   extent: %.0f x %.0f m"
          % (m.lat0, m.lon0, m.maxX - m.minX, m.maxZ - m.minZ))
    print()
    print("%-22s %10s %10s %8s %8s %7s" %
          ("landmark", "x (m)", "z (m)", "road(m)", "bld 150", "tall(m)"))
    fails = 0
    for name, lat, lon, desc in LANDMARKS:
        x, z = m.to_world(lat, lon)
        rd, _ = m.nearest_road(x, z)
        nb, tall = m.near_stats(x, z)
        flag = ""
        if rd > 120.0:
            flag = "  <-- no road close"
            fails += 1
        print("%-22s %10.1f %10.1f %8.1f %8d %7.1f%s\t%s" %
              (name, x, z, rd, nb, tall, flag, desc))
    print()
    if fails:
        print("WARNING: %d landmark(s) have no road within 120 m" % fails)
    else:
        print("OK: every landmark has a mapped road within 120 m")
    draw_map(m, a.out, a.ppm)
    return 0


if __name__ == "__main__":
    sys.exit(main())
