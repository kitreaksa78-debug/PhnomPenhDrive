#!/usr/bin/env python3
"""
Import real Phnom Penh street/building geometry from an OpenStreetMap extract
into the compact binary map the C++ engine reads (assets/map.ppmap), and render
a top-down PNG so the result can be eyeballed against the real city.

Source data: OpenStreetMap contributors, ODbL 1.0.
    https://download.geofabrik.de/asia/cambodia-latest.osm.pbf

Usage:
    python3 tools/import_map.py --pbf /tmp/cambodia.osm.pbf \
        --out app/src/main/assets/map.ppmap --preview preview.png
"""

import argparse
import math
import struct
import sys

import osmium

MAGIC = b"PPMAP001"
VERSION = 1

# World origin: Independence Monument area, central Phnom Penh.
LAT0 = 11.5564
LON0 = 104.9282
M_PER_DEG_LAT = 110574.0
M_PER_DEG_LON = 111320.0 * math.cos(math.radians(LAT0))

# road classes, must match core_map.h
ROAD_CLASSES = {
    "motorway": 0, "trunk": 0, "motorway_link": 1, "trunk_link": 1,
    "primary": 1, "primary_link": 1,
    "secondary": 2, "secondary_link": 2,
    "tertiary": 3, "tertiary_link": 3,
    "residential": 4, "unclassified": 4, "living_street": 4,
    "service": 5, "track": 5,
    "pedestrian": 6, "footway": 6, "path": 6, "steps": 6, "cycleway": 6,
}
ROAD_WIDTHS = {0: 18.0, 1: 15.0, 2: 12.0, 3: 10.0, 4: 7.5, 5: 5.0, 6: 2.2}
DRIVABLE = {0, 1, 2, 3, 4}   # classes traffic/player cars may use

# building kinds, must match core_map.h
KIND_DEFAULT, KIND_RES, KIND_SHOP, KIND_APT, KIND_HOTEL = 0, 1, 2, 3, 4
KIND_SCHOOL, KIND_TEMPLE, KIND_MARKET, KIND_GOV, KIND_IND = 5, 6, 7, 8, 9

BUILDING_KINDS = {
    "residential": KIND_RES, "house": KIND_RES, "detached": KIND_RES,
    "apartments": KIND_APT, "dormitory": KIND_APT,
    "retail": KIND_SHOP, "commercial": KIND_SHOP, "shop": KIND_SHOP,
    "kiosk": KIND_SHOP, "supermarket": KIND_SHOP, "office": KIND_SHOP,
    "hotel": KIND_HOTEL, "hostel": KIND_HOTEL, "guest_house": KIND_HOTEL,
    "school": KIND_SCHOOL, "university": KIND_SCHOOL, "college": KIND_SCHOOL,
    "kindergarten": KIND_SCHOOL,
    "temple": KIND_TEMPLE, "wat": KIND_TEMPLE, "pagoda": KIND_TEMPLE,
    "shrine": KIND_TEMPLE, "monastery": KIND_TEMPLE,
    "marketplace": KIND_MARKET, "market": KIND_MARKET,
    "government": KIND_GOV, "public": KIND_GOV, "civic": KIND_GOV,
    "industrial": KIND_IND, "warehouse": KIND_IND, "factory": KIND_IND,
    "garage": KIND_IND, "garages": KIND_IND, "hangar": KIND_IND,
}

FLOOR_HEIGHT = 3.3


def to_world(lat, lon):
    """Local ENU metres: +X east, +Z south (so north is up on a screen map)."""
    x = (lon - LON0) * M_PER_DEG_LON
    z = (LAT0 - lat) * M_PER_DEG_LAT
    return x, z


def polygon_area(pts):
    a = 0.0
    for i in range(len(pts)):
        x1, z1 = pts[i]
        x2, z2 = pts[(i + 1) % len(pts)]
        a += x1 * z2 - x2 * z1
    return abs(a) * 0.5


def rdp(pts, eps):
    """Douglas-Peucker, iterative, keeps ring endpoints."""
    if len(pts) < 4:
        return pts
    keep = [False] * len(pts)
    keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]
    while stack:
        i, j = stack.pop()
        if j <= i + 1:
            continue
        ax, az = pts[i]
        bx, bz = pts[j]
        dx, dz = bx - ax, bz - az
        ln = math.hypot(dx, dz)
        best, bi = -1.0, -1
        for k in range(i + 1, j):
            px, pz = pts[k]
            if ln < 1e-6:
                d = math.hypot(px - ax, pz - az)
            else:
                d = abs(dx * (az - pz) - (ax - px) * dz) / ln
            if d > best:
                best, bi = d, k
        if best > eps:
            keep[bi] = True
            stack.append((i, bi))
            stack.append((bi, j))
    return [p for p, k in zip(pts, keep) if k]


def parse_height(tags, kind):
    h = tags.get("height")
    if h:
        try:
            v = float(h.split()[0].replace(",", "."))
            if 2.0 <= v <= 300.0:
                return v
        except ValueError:
            pass
    lv = tags.get("building:levels") or tags.get("levels")
    if lv:
        try:
            v = float(lv.split(";")[0].replace(",", "."))
            if 1 <= v <= 90:
                return v * FLOOR_HEIGHT
        except ValueError:
            pass
    return {"temple": 9.0, "market": 11.0, "hotel": 22.0, "apartments": 18.0,
            "school": 9.0, "government": 14.0, "industrial": 8.0}.get(
                {v: k for k, v in BUILDING_KINDS.items()}.get(kind, ""), 10.0)


def pick_tile(kind, height, seed):
    """Facade tile index choice; the engine ships 8 facade textures."""
    if kind == KIND_TEMPLE:
        return 6
    if kind == KIND_MARKET:
        return 7
    if height >= 45.0:
        return 4 if (seed & 1) else 5          # glass tower
    if height >= 22.0:
        return 3 if (seed & 1) else 2          # mid-rise
    return seed % 2                            # shophouse 0/1


class Collector(osmium.SimpleHandler):
    def __init__(self, bbox, min_area):
        super().__init__()
        self.s, self.w, self.n, self.e = bbox
        self.min_area = min_area
        self.names = {}
        self.name_blob = bytearray()
        self.roads = []      # (name_off, cls, lanes, flags, pts)
        self.buildings = []  # (name_off, kind, tile, levels, height, pts, osm_id)
        self.waters = []
        self.seen_ways = set()
        self.stats = {"roads": 0, "buildings": 0, "water": 0, "skipped_small": 0}

    def name_off(self, name):
        if not name:
            return 0xFFFFFFFF
        if name in self.names:
            return self.names[name]
        off = len(self.name_blob)
        self.name_blob += name.encode("utf-8", "replace") + b"\0"
        self.names[name] = off
        return off

    def inside(self, lat, lon):
        return self.s - 0.004 <= lat <= self.n + 0.004 and self.w - 0.004 <= lon <= self.e + 0.004

    def ring_points(self, nodes):
        out = []
        for n in nodes:
            loc = n.location
            if not self.inside(loc.lat, loc.lon):
                continue
            out.append(to_world(loc.lat, loc.lon))
        return out

    def way(self, w):
        t = w.tags
        hw = t.get("highway")
        if hw and hw in ROAD_CLASSES:
            if not w.nodes:
                return
            loc0 = w.nodes[0].location
            if not self.inside(loc0.lat, loc0.lon):
                return
            key = ("r", w.id)
            if key in self.seen_ways:
                return
            self.seen_ways.add(key)
            pts = self.ring_points(w.nodes)
            if len(pts) < 2:
                return
            pts = rdp(pts, 0.5)
            lanes = 2
            try:
                lanes = max(1, min(8, int(float(t.get("lanes", "2").split(";")[0]))))
            except ValueError:
                pass
            flags = 0
            if t.get("bridge") and t.get("bridge") != "no":
                flags |= 1
            if t.get("oneway") in ("yes", "true", "1", "-1"):
                flags |= 2
            self.roads.append((self.name_off(t.get("name")), ROAD_CLASSES[hw], lanes, flags, pts))
            self.stats["roads"] += 1
            return

        if "building" in t:
            key = ("b", w.id)
            if key in self.seen_ways:
                return
            self.seen_ways.add(key)
            pts = self.ring_points(w.nodes)
            if len(pts) < 4:
                return
            if polygon_area(pts) < self.min_area:
                self.stats["skipped_small"] += 1
                return
            pts = rdp(pts, 0.4)
            if len(pts) < 3:
                return
            btype = t.get("building") or "yes"
            kind = BUILDING_KINDS.get(btype, KIND_DEFAULT)
            h = parse_height(t, kind)
            levels = max(1, int(round(h / FLOOR_HEIGHT)))
            self.buildings.append((self.name_off(t.get("name")), kind,
                                   pick_tile(kind, h, w.id), levels, h, pts, w.id))
            self.stats["buildings"] += 1
            return

        if t.get("natural") == "water" or t.get("waterway") == "riverbank" or t.get("water"):
            pts = self.ring_points(w.nodes)
            if len(pts) < 4 or polygon_area(pts) < 400.0:
                return
            self.waters.append(rdp(pts, 1.5))
            self.stats["water"] += 1

    def area(self, a):
        t = a.tags
        if not (t.get("natural") == "water" or t.get("water") or t.get("waterway") == "riverbank"):
            return
        try:
            rings = [r for r in a.outer_rings()]
        except Exception:
            return
        for ring in rings:
            pts = []
            for n in ring:
                loc = n.location
                if not self.inside(loc.lat, loc.lon):
                    continue
                pts.append(to_world(loc.lat, loc.lon))
            if len(pts) < 4 or polygon_area(pts) < 3000.0:
                continue
            self.waters.append(rdp(pts, 1.5))
            self.stats["water"] += 1


def write_map(path, col):
    roads, buildings, waters = col.roads, col.buildings, col.waters
    name_blob = bytes(col.name_blob)

    road_pts = []
    for r in roads:
        road_pts.extend(r[4])
    build_pts = []
    for b in buildings:
        build_pts.extend(b[5])
    water_pts = []
    for w in waters:
        water_pts.extend(w)

    xs = [p[0] for p in road_pts] or [0.0]
    zs = [p[1] for p in road_pts] or [0.0]
    for p in build_pts + water_pts:
        xs.append(p[0])
        zs.append(p[1])

    with open(path, "wb") as f:
        f.write(MAGIC)
        f.write(struct.pack("<III", VERSION, 0, len(name_blob)))
        f.write(struct.pack("<dd", LAT0, LON0))
        f.write(struct.pack("<ffff", min(xs), max(xs), min(zs), max(zs)))
        f.write(struct.pack("<IIIIII", len(roads), len(road_pts),
                            len(buildings), len(build_pts), len(waters), len(water_pts)))
        f.write(name_blob)

        off = 0
        for name_off, cls, lanes, flags, pts in roads:
            f.write(struct.pack("<IBBBBII", name_off, cls, lanes, flags, 0, off, len(pts)))
            off += len(pts)
        f.write(b"".join(struct.pack("<ff", x, z) for x, z in road_pts))

        off = 0
        for name_off, kind, tile, levels, h, pts, _id in buildings:
            f.write(struct.pack("<IBBHfII", name_off, kind, tile, levels, h, off, len(pts)))
            off += len(pts)
        f.write(b"".join(struct.pack("<ff", x, z) for x, z in build_pts))

        off = 0
        for pts in waters:
            f.write(struct.pack("<II", off, len(pts)))
            off += len(pts)
        f.write(b"".join(struct.pack("<ff", x, z) for x, z in water_pts))

    return {
        "bytes": __import__("os").path.getsize(path),
        "roads": len(roads), "road_pts": len(road_pts),
        "buildings": len(buildings), "build_pts": len(build_pts),
        "water": len(waters), "water_pts": len(water_pts),
        "names": len(col.names),
    }


def preview(path, col, bbox, ppm=0.55):
    from PIL import Image, ImageDraw
    s, w, n, e = bbox
    x0, z0 = to_world(n, w)
    x1, z1 = to_world(s, e)
    W = int((x1 - x0) * ppm)
    H = int((z1 - z0) * ppm)
    img = Image.new("RGB", (W, H), (18, 18, 20))
    d = ImageDraw.Draw(img)

    def P(x, z):
        return ((x - x0) * ppm, (z - z0) * ppm)

    for pts in col.waters:
        d.polygon([P(*p) for p in pts], fill=(20, 48, 76))
    widths = {0: 3, 1: 3, 2: 2, 3: 2, 4: 1, 5: 1, 6: 1}
    colours = {0: (250, 200, 90), 1: (245, 180, 80), 2: (225, 165, 80),
               3: (200, 190, 170), 4: (150, 150, 155), 5: (105, 105, 110), 6: (80, 80, 85)}
    for _no, cls, _ln, _fl, pts in col.roads:
        d.line([P(*p) for p in pts], fill=colours[cls], width=widths[cls])
    for b in col.buildings:
        pts = b[5]
        h = b[4]
        shade = int(min(150, 55 + h * 1.6))
        d.polygon([P(*p) for p in pts], fill=(shade, shade - 6, shade - 14))
    img.save(path)
    return W, H


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pbf", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--preview")
    ap.add_argument("--south", type=float, default=11.5350)
    ap.add_argument("--west", type=float, default=104.9050)
    ap.add_argument("--north", type=float, default=11.5800)
    ap.add_argument("--east", type=float, default=104.9450)
    ap.add_argument("--min-area", type=float, default=28.0)
    a = ap.parse_args()

    bbox = (a.south, a.west, a.north, a.east)
    col = Collector(bbox, a.min_area)
    col.apply_file(a.pbf, locations=True)
    print("collected:", {k: v for k, v in col.stats.items()})
    wrot = write_map(a.out, col)
    print("map written:", wrot)
    if a.preview:
        W, H = preview(a.preview, col, bbox)
        print(f"preview {a.preview} {W}x{H}")


if __name__ == "__main__":
    sys.exit(main())
