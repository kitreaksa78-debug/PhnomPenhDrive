#!/usr/bin/env python3
"""Turn OpenStreetMap buildings into one 3D GLB file.

Each building footprint is extruded to its real height (tag `height`, or
`building:levels` x 3.3 m), with walls and a flat roof. Groups of buildings are
split by kind, so the GLB has a few materials (house, apartment, shop, ...)
and stays light enough to open in Blender or any web viewer.

Usage:
    python3 tools/osm_to_glb.py --pbf /content/malaysia-latest.osm.pbf \
        --out /content/out/malaysia_3d.glb \
        --south 3.05 --west 101.60 --north 3.24 --east 101.78 \
        --preview /content/out/malaysia_3d.png

OSM data is (c) OpenStreetMap contributors, ODbL 1.0. Keep this credit with
the model when you publish it.
"""

import argparse
import json
import math
import os
import struct
import sys

import numpy as np
import osmium

FLOOR_HEIGHT = 3.3

# kind -> (wall RGB, roof RGB), 0..1 sRGB
KINDS = {
    "house":      ((0.86, 0.80, 0.70), (0.55, 0.30, 0.22)),
    "apartment":  ((0.80, 0.80, 0.82), (0.42, 0.44, 0.48)),
    "shop":       ((0.90, 0.78, 0.62), (0.50, 0.48, 0.45)),
    "hotel":      ((0.78, 0.80, 0.85), (0.35, 0.38, 0.44)),
    "school":     ((0.88, 0.86, 0.72), (0.46, 0.42, 0.35)),
    "temple":     ((0.92, 0.78, 0.52), (0.62, 0.26, 0.18)),
    "market":     ((0.85, 0.75, 0.60), (0.48, 0.40, 0.30)),
    "government": ((0.84, 0.82, 0.78), (0.44, 0.46, 0.50)),
    "industrial": ((0.76, 0.78, 0.78), (0.38, 0.40, 0.42)),
    "other":      ((0.82, 0.82, 0.82), (0.45, 0.45, 0.46)),
}

BUILDING_KINDS = {
    "residential": "house", "house": "house", "detached": "house",
    "semidetached_house": "house", "terrace": "house", "bungalow": "house",
    "apartments": "apartment", "dormitory": "apartment", "flat": "apartment",
    "retail": "shop", "commercial": "shop", "shop": "shop",
    "kiosk": "shop", "supermarket": "shop", "office": "shop",
    "hotel": "hotel", "hostel": "hotel", "guest_house": "hotel",
    "school": "school", "university": "school", "college": "school",
    "kindergarten": "school",
    "temple": "temple", "wat": "temple", "pagoda": "temple",
    "shrine": "temple", "monastery": "temple", "mosque": "temple",
    "church": "temple",
    "marketplace": "market", "market": "market",
    "government": "government", "public": "government", "civic": "government",
    "industrial": "industrial", "warehouse": "industrial",
    "factory": "industrial", "hangar": "industrial",
}


def log(*args):
    print(*args, flush=True)


def parse_height(tags, kind):
    h = tags.get("height")
    if h:
        try:
            v = float(h.split()[0].replace(",", "."))
            if 2.0 <= v <= 400.0:
                return v
        except ValueError:
            pass
    lv = tags.get("building:levels") or tags.get("levels")
    if lv:
        try:
            v = float(lv.split(";")[0].replace(",", "."))
            if 1 <= v <= 120:
                return v * FLOOR_HEIGHT
        except ValueError:
            pass
    return {"temple": 9.0, "market": 11.0, "hotel": 24.0, "apartment": 18.0,
            "school": 9.0, "government": 14.0,
            "industrial": 8.0}.get(kind, 7.0)


def polygon_area(pts):
    a = 0.0
    for i in range(len(pts)):
        x1, z1 = pts[i]
        x2, z2 = pts[(i + 1) % len(pts)]
        a += x1 * z2 - x2 * z1
    return a * 0.5


def dedupe(pts, eps=0.15):
    out = []
    for p in pts:
        if not out or math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) > eps:
            out.append(p)
    if len(out) > 1 and math.hypot(out[0][0] - out[-1][0],
                                    out[0][1] - out[-1][1]) < eps:
        out.pop()
    return out


def triangulate(pts):
    """Ear clipping on a simple polygon.

    Returns (ring, triangles): the ring is re-ordered counter-clockwise, and
    the index triples point into that ring, so the caller must use it too.
    """
    if len(pts) < 3:
        return list(pts), []
    # Work counter-clockwise in (x, z) so the ear test is one sign check.
    ring = list(pts) if polygon_area(pts) > 0 else list(reversed(pts))
    idx = list(range(len(ring)))
    tris = []

    def cross(o, a, b):
        return ((a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]))

    def inside(p, a, b, c):
        return (cross(a, b, p) >= 0 and cross(b, c, p) >= 0
                and cross(c, a, p) >= 0)

    guard = 0
    while len(idx) > 3 and guard < 4000:
        guard += 1
        clipped = False
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = ring[i0], ring[i1], ring[i2]
            if cross(a, b, c) <= 1e-9:
                continue                       # reflex corner, not an ear
            if any(inside(ring[j], a, b, c) for j in idx
                   if j not in (i0, i1, i2)):
                continue
            tris.append((i0, i1, i2))
            idx.pop(k)
            clipped = True
            break
        if not clipped:
            break                              # self-intersecting footprint
    if len(idx) == 3:
        tris.append((idx[0], idx[1], idx[2]))
    return ring, tris


class Collector(osmium.SimpleHandler):
    def __init__(self, bbox, min_area):
        super().__init__()
        self.s, self.w, self.n, self.e = bbox
        self.min_area = min_area
        self.buildings = []    # (kind, height, local xz ring, osm id)
        self.stats = {"buildings": 0, "skipped_small": 0, "no_outline": 0}

    def inside(self, lat, lon):
        pad = 0.004
        return (self.s - pad <= lat <= self.n + pad
                and self.w - pad <= lon <= self.e + pad)

    def to_local(self, lat, lon):
        """Metres from the west/north corner of the area: +X east, +Z south."""
        x = (lon - self.w) * 111320.0 * math.cos(math.radians(self.s))
        z = (self.n - lat) * 110574.0
        return x, z

    def add_building(self, tags, nodes, osm_id):
        pts = []
        for node in nodes:         # NodeRef (way) or Location (area ring)
            loc = node.location if hasattr(node, "location") else node
            if not self.inside(loc.lat, loc.lon):
                continue
            pts.append(self.to_local(loc.lat, loc.lon))
        pts = dedupe(pts)
        if len(pts) < 3:
            self.stats["no_outline"] += 1
            return
        if abs(polygon_area(pts)) < self.min_area:
            self.stats["skipped_small"] += 1
            return
        kind = BUILDING_KINDS.get(tags.get("building") or "yes", "other")
        self.buildings.append((kind, parse_height(tags, kind), pts, osm_id))
        self.stats["buildings"] += 1

    def way(self, w):
        t = w.tags
        if "building" not in t and "building:part" not in t:
            return
        if not w.nodes:
            return
        self.add_building(t, w.nodes, w.id)

    def area(self, a):
        t = a.tags
        if "building" not in t:
            return
        try:
            rings = list(a.outer_rings())
        except Exception:
            return
        for ring in rings:
            nodes = list(ring)
            self.add_building(t, nodes, a.id)


def build_geometry(buildings):
    """Make triangles per kind: walls and roof, with glTF Y-up coordinates."""
    buckets = {}
    for kind, height, ring, _osm_id in buildings:
        xz = np.asarray(ring, dtype=np.float64)
        # Centre of the footprint, used to keep wall normals pointing out.
        cx, cz = xz[:, 0].mean(), xz[:, 1].mean()
        n = len(xz)
        for i in range(n):
            x1, z1 = xz[i]
            x2, z2 = xz[(i + 1) % n]
            if abs(x1 - x2) < 1e-6 and abs(z1 - z2) < 1e-6:
                continue
            dx, dz = x2 - x1, z2 - z1
            ln = math.hypot(dx, dz)
            if ln < 1e-6:
                continue
            # Normal candidate, then flip it if it points into the building.
            nx, nz = dz / ln, -dx / ln
            mx, mz = (x1 + x2) * 0.5, (z1 + z2) * 0.5
            if nx * (mx - cx) + nz * (mz - cz) < 0.0:
                nx, nz = -nx, -nz
                x1, x2, z1, z2 = x2, x1, z2, z1
            b = buckets.setdefault(kind, {"wall_p": [], "wall_n": [],
                                          "wall_i": [], "roof_p": [],
                                          "roof_n": [], "roof_i": []})
            base = len(b["wall_p"])
            # Y-up: glTF x = east, y = up, z = -south.
            b["wall_p"] += [(x1, 0.0, -z1), (x2, 0.0, -z2),
                            (x2, height, -z2), (x1, height, -z1)]
            b["wall_n"] += [(nx, 0.0, -nz)] * 4
            b["wall_i"] += [base, base + 1, base + 2, base, base + 2, base + 3]

        roof_ring, tris = triangulate(ring)
        if tris:
            base = len(b["roof_p"])
            b["roof_p"] += [(x, height, -z) for x, z in roof_ring]
            b["roof_n"] += [(0.0, 1.0, 0.0)] * len(roof_ring)
            for i0, i1, i2 in tris:
                b["roof_i"] += [base + i0, base + i1, base + i2]  # face up
    return buckets


def write_glb(path, buckets, name):
    bin_parts = []
    views = []       # (byteOffset, byteLength, target)
    accessors = []
    materials = []
    primitives = []

    def add_view(data, target):
        off = sum(len(p) for p in bin_parts)
        bin_parts.append(data)
        views.append((off, len(data), target))
        return len(views) - 1

    def add_accessor(view, component, count, kind, minmax=None):
        acc = {"bufferView": view, "componentType": component,
               "count": count, "type": kind}
        if minmax:
            acc["min"], acc["max"] = minmax
        accessors.append(acc)
        return len(accessors) - 1

    for kind in sorted(buckets):
        b = buckets[kind]
        if not b["wall_i"] and not b["roof_i"]:
            continue
        wall_rgb, roof_rgb = KINDS.get(kind, KINDS["other"])
        for part, rgbs in (("wall", wall_rgb), ("roof", roof_rgb)):
            if not b[part + "_i"]:
                continue
            pos = np.asarray(b[part + "_p"], dtype=np.float32)
            nrm = np.asarray(b[part + "_n"], dtype=np.float32)
            idx = np.asarray(b[part + "_i"], dtype=np.uint32)
            pview = add_view(pos.tobytes(), 34962)
            nview = add_view(nrm.tobytes(), 34962)
            iview = add_view(idx.tobytes(), 34963)
            pacc = add_accessor(pview, 5126, len(pos), "VEC3",
                                [pos.min(axis=0).tolist(),
                                 pos.max(axis=0).tolist()])
            nacc = add_accessor(nview, 5126, len(nrm), "VEC3")
            iacc = add_accessor(iview, 5125, len(idx), "SCALAR")
            materials.append({
                "name": "%s_%s" % (kind, part),
                "pbrMetallicRoughness": {
                    "baseColorFactor": [rgbs[0], rgbs[1], rgbs[2], 1.0],
                    "metallicFactor": 0.0,
                    "roughnessFactor": 0.85,
                },
                "doubleSided": False,
            })
            primitives.append({
                "attributes": {"POSITION": pacc, "NORMAL": nacc},
                "indices": iacc,
                "material": len(materials) - 1,
                "mode": 4,
            })

    if not primitives:
        raise SystemExit("no triangles: the area has no building in OSM")

    blob = b"".join(bin_parts)
    blob += b"\0" * ((4 - len(blob) % 4) % 4)
    gltf = {
        "asset": {
            "version": "2.0",
            "generator": "PhnomPenhDrive tools/osm_to_glb.py",
            "copyright": "Map data (c) OpenStreetMap contributors, ODbL 1.0",
        },
        "scene": 0,
        "scenes": [{"name": name, "nodes": [0]}],
        "nodes": [{"name": name, "mesh": 0}],
        "meshes": [{"name": name, "primitives": primitives}],
        "materials": materials,
        "accessors": accessors,
        "bufferViews": [{"buffer": 0, "byteOffset": o, "byteLength": l,
                         "target": t} for o, l, t in views],
        "buffers": [{"byteLength": len(blob)}],
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(blob)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    return {"bytes": total, "tris": sum(len(buckets[k][p + "_i"])
                                        for k in buckets
                                        for p in ("wall", "roof")) // 3}


def preview(path, buildings, bbox, ppm=0.5):
    from PIL import Image, ImageDraw
    s, w, n, e = bbox
    wm = (e - w) * 111320.0 * math.cos(math.radians(s))
    hm = (n - s) * 110574.0
    W, H = max(1, int(wm * ppm)), max(1, int(hm * ppm))
    img = Image.new("RGB", (W, H), (18, 22, 28))
    d = ImageDraw.Draw(img)
    for kind, height, ring, _id in buildings:
        shade = KINDS.get(kind, KINDS["other"])[0]
        c = tuple(int(v * min(1.0, 0.55 + height / 60.0) * 255) for v in shade)
        d.polygon([(x * ppm, z * ppm) for x, z in ring], fill=c)
    img.save(path)
    return W, H


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pbf", required=True, help=".osm.pbf or .osm file")
    ap.add_argument("--out", required=True, help="output .glb")
    ap.add_argument("--south", type=float, default=3.0500)
    ap.add_argument("--west", type=float, default=101.6000)
    ap.add_argument("--north", type=float, default=3.2400)
    ap.add_argument("--east", type=float, default=101.7800)
    ap.add_argument("--min-area", type=float, default=16.0,
                    help="drop footprints smaller than this, m2")
    ap.add_argument("--max-buildings", type=int, default=0,
                    help="0 = keep all")
    ap.add_argument("--preview")
    ap.add_argument("--name", default="malaysia_3d")
    a = ap.parse_args()

    bbox = (a.south, a.west, a.north, a.east)
    col = Collector(bbox, a.min_area)
    log("reading %s ..." % a.pbf)
    col.apply_file(a.pbf, locations=True)
    log("collected: %s" % col.stats)
    if a.max_buildings and len(col.buildings) > a.max_buildings:
        col.buildings = col.buildings[:a.max_buildings]
        log("kept first %d buildings" % a.max_buildings)

    buckets = build_geometry(col.buildings)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    got = write_glb(a.out, buckets, a.name)
    log("wrote %s: %d buildings, %d triangles, %.1f MB"
        % (a.out, len(col.buildings), got["tris"], got["bytes"] / 1e6))
    if a.preview:
        W, H = preview(a.preview, col.buildings, bbox)
        log("preview %s %dx%d" % (a.preview, W, H))
    return 0


if __name__ == "__main__":
    sys.exit(main())
