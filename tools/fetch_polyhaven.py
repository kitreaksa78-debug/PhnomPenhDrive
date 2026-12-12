#!/usr/bin/env python3
"""Download CC0 street models from Poly Haven and pack them as GLB.

This is the second build-time source next to tools/fetch_cc0_glb.py:

  1. tools/fetch_polyhaven.py   downloads .gltf + .bin + textures from
                                dl.polyhaven.org and packs each model into one
                                .glb under assets_src/polyhaven/
  2. tools/build_glb_pack.py    cooks every GLB (both sources) into the
                                engine's own .ppmesh/.pptex files
  3. build-apk.sh               packs the cooked models into the APK

Poly Haven publishes its whole catalogue as CC0 1.0, and the download links
come from the public API (api.polyhaven.com), so no account or key is needed.
The phone never parses glTF: it loads the cooked meshes with plain C++.

The catalogue holds furniture and props, not Phnom Penh buildings. So this
script takes the street furniture a real Phnom Penh street has (lamps,
hydrants, aircon units, planters, utility boxes, fences, trees) and two
modular facades that the C++ code uses as apartment and factory buildings.
Building masses still come from the mint.gg catalogue.

Usage:
  python3 tools/fetch_polyhaven.py             # download the set
  python3 tools/fetch_polyhaven.py --offline   # use files already on disk
  python3 tools/fetch_polyhaven.py --list      # show what would be downloaded
"""

import argparse
import json
import os
import struct
import sys
import time
from urllib.request import Request, urlopen

CATALOG_URL = "https://api.polyhaven.com/assets?t=models"
FILES_URL = "https://api.polyhaven.com/files/%s"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets_src", "polyhaven")
MANIFEST = os.path.join(OUT_DIR, "manifest.json")
UA = "PhnomPenhDrive-Android-AssetBuilder/1.0 (+GitHub Actions)"
LICENSE = "CC0 1.0"
RES = "1k"                 # texture edge; the phone shows these at 256 px
MAX_TRIS = 400_000         # a phone cannot draw a 4 M triangle tree

# slug, kind, target height in metres (0 = use the cooked mesh height).
# kind is the word the C++ engine reads from models/city/manifest.txt:
#   prop  street furniture, placed along every road
#   tree  street tree
#   apartment / industrial  building mesh for that BuildingKind
CURATED = [
    # Street lamps and lighting.
    ("street_lamp_01", "prop", 6.0),
    ("street_lamp_02", "prop", 5.0),
    ("flood_lights", "prop", 1.2),
    # Kerbside services a Phnom Penh street really has.
    ("fire_hydrant", "prop", 0.9),
    ("exterior_aircon_unit", "prop", 0.8),
    ("utility_box_01", "prop", 1.3),
    ("utility_box_02", "prop", 1.3),
    ("power_box_01", "prop", 1.2),
    ("security_camera_01", "prop", 0.4),
    ("portable_generator", "prop", 1.0),
    ("concrete_road_barrier", "prop", 0.9),
    ("modular_chainlink_fence", "prop", 2.0),
    ("large_iron_gate", "prop", 2.4),
    ("modular_electricity_poles", "prop", 9.0),
    # Planters and greenery.
    ("planter_box_01", "prop", 0.7),
    ("planter_box_02", "prop", 0.7),
    ("planter_box_03", "prop", 0.7),
    ("shrub_02", "prop", 1.1),
    # Trees.
    # jacaranda_tree is 3.6 M vertices, too heavy for a phone; skip it.
    ("quiver_tree_01", "tree", 6.0),
    # Buildings: modular facades, used as apartment and factory meshes.
    ("modular_urban_apartments_facade", "apartment", 0.0),
    ("modular_factory_facade", "industrial", 0.0),
]

MIME = {".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".png": "image/png"}


def log(msg):
    print(msg, flush=True)


def http_get(url, attempts=4, timeout=120):
    last = None
    for attempt in range(1, attempts + 1):
        try:
            req = Request(url, headers={"User-Agent": UA, "Accept": "*/*"})
            with urlopen(req, timeout=timeout) as r:
                data = r.read()
            if not data:
                raise RuntimeError("empty response")
            return data
        except Exception as exc:
            last = exc
            log("  attempt %d/%d failed: %s" % (attempt, attempts, exc))
            if attempt < attempts:
                time.sleep(min(2 ** attempt, 15))
    raise RuntimeError("download failed: %s (%s)" % (url, last))


def load_catalog(offline):
    path = os.path.join(OUT_DIR, "catalog.json")
    if os.path.exists(path):
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)
    if offline:
        return {}
    log("catalog: %s" % CATALOG_URL)
    raw = http_get(CATALOG_URL)
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(path, "wb") as f:
        f.write(raw)
    return json.loads(raw.decode("utf-8"))


def files_of(slug):
    """The glTF download entry for one model, at the 1k texture size."""
    data = json.loads(http_get(FILES_URL % slug).decode("utf-8"))
    gltf = data.get("gltf") or {}
    if not gltf:
        return None
    entry = gltf.get(RES) or gltf.get("2k") or gltf.get("4k")
    if not entry or "gltf" not in entry:
        return None
    return entry["gltf"]


def triangles_of(gltf):
    total = 0
    for mesh in gltf.get("meshes") or []:
        for prim in mesh.get("primitives") or []:
            if prim.get("mode", 4) != 4:
                continue
            if "indices" in prim:
                total += gltf["accessors"][prim["indices"]]["count"] // 3
            elif "POSITION" in (prim.get("attributes") or {}):
                total += gltf["accessors"][prim["attributes"]["POSITION"]]["count"] // 3
    return total


def pack_glb(gltf, base_dir, out_path):
    """Merge the .bin and the texture files into one self-contained GLB."""
    buf = bytearray()
    views = gltf.setdefault("bufferViews", [])
    # One buffer for everything: the geometry first, then each image. The
    # bufferViews already hold offsets into buffer 0, so they stay as they are.
    buffers = gltf.get("buffers") or []
    if len(buffers) > 1:
        raise ValueError("more than one buffer is not supported")
    if buffers and buffers[0].get("uri"):
        with open(os.path.join(base_dir, os.path.basename(buffers[0]["uri"])), "rb") as f:
            buf.extend(f.read())
    for img in gltf.get("images") or []:
        uri = img.get("uri") or ""
        if not uri or uri.startswith("data:"):
            continue
        with open(os.path.join(base_dir, os.path.basename(uri)), "rb") as f:
            data = f.read()
        while len(buf) % 4:
            buf.append(0)
        views.append({"buffer": 0, "byteOffset": len(buf), "byteLength": len(data)})
        buf.extend(data)
        img["bufferView"] = len(views) - 1
        img["mimeType"] = MIME.get(os.path.splitext(uri)[1].lower(), "image/jpeg")
        del img["uri"]
    gltf["buffers"] = [{"byteLength": len(buf)}]
    for bv in views:
        bv["buffer"] = 0

    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(js) % 4:
        js += b" "
    while len(buf) % 4:
        buf.append(0)
    total = 12 + 8 + len(js) + 8 + len(buf)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(buf), 0x004E4942))
        f.write(bytes(buf))


def fetch_one(slug, offline):
    """Download one model and pack it. Returns (path, triangles) or None."""
    out = os.path.join(OUT_DIR, slug + ".glb")
    if os.path.exists(out) and os.path.getsize(out) > 1024:
        with open(out, "rb") as f:
            head = f.read(12)
        if len(head) == 12 and struct.unpack("<I", head[:4])[0] == 0x46546C67:
            return out, 0
    if offline:
        return None

    entry = files_of(slug)
    if not entry:
        log("  no glTF for %s" % slug)
        return None
    include = entry.get("include") or {}
    gltf = json.loads(http_get(entry["url"]).decode("utf-8"))

    # Poly Haven keeps the .bin and the textures under their own URLs, so
    # take them from the "include" map keyed by their relative uri.
    tmp = os.path.join(OUT_DIR, slug + ".src")
    os.makedirs(tmp, exist_ok=True)
    for b in gltf.get("buffers") or []:
        uri = b.get("uri") or ""
        if not uri or uri.startswith("data:"):
            continue
        info = include.get(uri)
        if not info or not info.get("url"):
            log("  missing url for %s" % uri)
            return None
        path = os.path.join(tmp, os.path.basename(uri))
        with open(path, "wb") as f:
            f.write(http_get(info["url"]))
    for img in gltf.get("images") or []:
        uri = img.get("uri") or ""
        if not uri or uri.startswith("data:"):
            continue
        info = include.get(uri)
        if not info or not info.get("url"):
            log("  missing url for %s" % uri)
            return None
        path = os.path.join(tmp, os.path.basename(uri))
        with open(path, "wb") as f:
            f.write(http_get(info["url"]))

    tris = triangles_of(gltf)
    pack_glb(gltf, tmp, out)
    for name in os.listdir(tmp):
        os.remove(os.path.join(tmp, name))
    os.rmdir(tmp)
    return out, tris


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--offline", action="store_true", help="skip downloads")
    ap.add_argument("--list", action="store_true", help="only print the picks")
    args = ap.parse_args()

    os.makedirs(OUT_DIR, exist_ok=True)
    catalog = load_catalog(args.offline)

    records = []
    for slug, kind, target_h in CURATED:
        rec = catalog.get(slug) or {}
        tris = rec.get("polycount") or 0
        if tris > MAX_TRIS:
            log("  skip %-34s %d triangles is too heavy for a phone" % (slug, tris))
            continue
        if args.list:
            log("  %-10s %-34s %7d tris  %.1f m" % (kind, slug, tris, target_h))
            continue
        got = fetch_one(slug, args.offline)
        if not got:
            log("  skip (not on disk): %s" % slug)
            continue
        path, cooked_tris = got
        records.append({
            "kind": kind,
            "slug": slug,
            "name": rec.get("name") or slug,
            "file": os.path.basename(path),
            "bytes": os.path.getsize(path),
            "triangles": tris or cooked_tris,
            "targetH": target_h,
            "license": LICENSE,
            "source": "https://polyhaven.com/a/" + slug,
        })
        log("  %-10s %-34s %7d tris  %.1f m" % (kind, slug, tris, target_h))

    if args.list:
        return 0
    if not records:
        log("ERROR: no Poly Haven model on disk; run without --offline")
        return 1

    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump({"license": LICENSE, "models": records}, f, indent=1)
        f.write("\n")
    total = sum(r["bytes"] for r in records)
    log("wrote %s: %d models, %.1f MB" % (MANIFEST, len(records), total / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
