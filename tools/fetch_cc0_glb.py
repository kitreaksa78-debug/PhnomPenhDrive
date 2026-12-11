#!/usr/bin/env python3
"""Download CC0 GLB building models from mint.gg's free catalogue.

This is the build-time half of the asset pipeline (the same idea as the Hh
project: the APK builder downloads the GLBs, then packages them):

  1. tools/fetch_cc0_glb.py   downloads GLB files into assets_src/cc0/
  2. tools/build_glb_pack.py  cooks them into the engine's own .ppmesh/.pptex
  3. build-apk.sh             packs app/src/main/assets/models/city/ into the APK

The phone never parses glTF. It loads the cooked meshes with plain C++ and
draws them with the same PBR program as the cars, which keeps the frame time
low on a mobile GPU.

Every model in the catalogue is CC0 1.0 (public domain), so the APK can ship
them. The catalogue is a public JSON snapshot, no account or key is needed.

Usage:
  python3 tools/fetch_cc0_glb.py             # download the city set
  python3 tools/fetch_cc0_glb.py --offline   # use files already on disk
  python3 tools/fetch_cc0_glb.py --list      # show what would be downloaded
"""

import argparse
import json
import os
import re
import struct
import sys
import time
from urllib.request import Request, urlopen

CATALOG_URL = "https://raw.githubusercontent.com/mintdotgg/free-3d-models/main/catalog.json"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets_src", "cc0")
MANIFEST = os.path.join(OUT_DIR, "manifest.json")
UA = "PhnomPenhDrive-Android-AssetBuilder/1.0 (+GitHub Actions)"
LICENSE = "CC0 1.0"

# One entry per building kind the C++ engine knows (see core_map.h,
# BuildingKind). The first slugs are pinned so a build is reproducible; the
# extra ones are used only when a pinned model is gone from the catalogue.
BUILDING_TOTAL = 500   # buildings and houses the build ships

KINDS = [
    {
        "kind": "house",
        "quota": 170,
        "pins": ["vietnamese-country-house", "two-storey-house"],
        "match": r"house|villa|home|bungalow|cabin|townhouse|residence|dwelling|cottage",
    },
    {
        "kind": "shop",
        "quota": 140,
        "pins": ["asian-shophouse-row", "vietnamese-tube-house"],
        "match": r"shop|store|storefront|tube-house|retail|market|kiosk|cafe|restaurant|bar\b",
    },
    {
        "kind": "tower",
        "quota": 110,
        "pins": ["art-deco-skyscraper"],
        "match": r"tower|skyscraper|high-rise|highrise|office|hotel|condo|apartment|business|corporate|bank",
    },
]

# Street furniture: palm and city trees, then props and boats for the river.
FURNITURE = [
    {"kind": "palm", "category": "trees", "quota": 15, "match": r"palm|coconut"},
    {"kind": "tree", "category": "trees", "quota": 45, "match": r"."},
    {"kind": "prop", "category": "street-props", "quota": 40, "match": r"."},
    {"kind": "prop", "category": "boats", "quota": 8,
     "match": r"boat|canoe|ferry|sampan|dinghy"},
]

# Vehicles, so the streets hold real cars and motorbikes instead of only the
# procedural meshes. slug -> (length in metres, is a motorbike).
VEHICLES = {
    "silver-city-car": (4.50, False),
    "white-city-car": (4.50, False),
    "hybrid-hatchback-car": (4.20, False),
    "black-electric-suv": (4.75, False),
    "white-step-van": (5.00, False),
    "electric-pickup-truck": (5.40, False),
    "orange-sports-car": (4.45, False),
    "1990s-minivan": (4.90, False),
    "thai-tuk-tuk": (2.80, False),
    "modern-commuter-scooter": (1.90, True),
    "electric-motorcycle": (2.05, True),
    "mint-green-retro-scooter": (1.85, True),
}
VEH_MAX_BYTES = 8_000_000

# Names that would look wrong next to Phnom Penh streets.
BAD = re.compile(
    r"abandoned|ruin|destroyed|burned|anime|cartoon|voxel|low-poly|lowpoly|"
    r"chibi|fantasy|wizard|witch|viking|medieval|castle|dungeon|"
    r"ancient|egyptian|greek|roman|aztec|mayan|abu-simbel|pyramid|"
    r"interior|cutaway|floor-plan|diorama|dollhouse|toy|lego|"
    r"haunted|halloween|christmas|eiffel|big-ben|belem|control-room|"
    r"parking-garage|outhouse|treehouse|lighthouse|prison|asylum|"
    r"school-project|architectural|massing|white-model|paper-model|"
    r"house-model|building-model|\bmodel\b|"
    # Styles that would look out of place on a Phnom Penh street.
    r"celsus|ajanta|badrinath|hindu|bahay|filipino|african|arabic|japanese|"
    r"italian|indian|chinese|korean|european|gothic|victorian|tudor|"
    r"cottage|villa\b|castle|windmill|barn\b"
)

MAX_GLB_BYTES = 8_000_000
MIN_GLB_BYTES = 60_000

# Plants that would look wrong at the kerb of a Phnom Penh street.
FURNITURE_BAD = re.compile(
    r"banana|plant|bush|fern|flower|potted|pot\b|succulent|hedge|grass|bonsai|"
    r"seedling|cactus|indoor|office|aquarium|mushroom"
)


def log(msg):
    print(msg, flush=True)


def http_get(url, attempts=4, timeout=90):
    last = None
    for attempt in range(1, attempts + 1):
        try:
            req = Request(url, headers={"User-Agent": UA, "Accept": "*/*"})
            with urlopen(req, timeout=timeout) as r:
                data = r.read()
            if not data:
                raise RuntimeError("empty response")
            return data
        except Exception as exc:   # network hiccup: back off and retry
            last = exc
            log("  attempt %d/%d failed: %s" % (attempt, attempts, exc))
            if attempt < attempts:
                time.sleep(min(2 ** attempt, 15))
    raise RuntimeError("download failed: %s (%s)" % (url, last))


def load_catalog(path=None):
    if path and os.path.exists(path):
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)
    log("catalog: %s" % CATALOG_URL)
    raw = http_get(CATALOG_URL)
    data = json.loads(raw.decode("utf-8"))
    if path:
        with open(path, "wb") as f:
            f.write(raw)
    return data


def candidates(catalog):
    """Building models that are realistic, small enough and named sensibly."""
    out = []
    for rec in catalog:
        if rec.get("category") != "buildings":
            continue
        slug = rec.get("slug") or ""
        name = rec.get("name") or ""
        size = rec.get("glbBytes") or 0
        tris = rec.get("triangles") or 0
        url = rec.get("glbUrl") or ""
        if not slug or not url:
            continue
        if rec.get("style") != "realistic":
            continue
        if not (MIN_GLB_BYTES <= size <= MAX_GLB_BYTES):
            continue
        if tris < 300 or tris > 60000:
            continue
        if BAD.search(slug):
            continue
        out.append(rec)
    out.sort(key=lambda r: r["slug"])
    return out


def furniture_candidates(catalog, category):
    """Trees, plants, street props and boats that fit a city street."""
    out = []
    for rec in catalog:
        if rec.get("category") != category:
            continue
        slug = rec.get("slug") or ""
        if not slug or not rec.get("glbUrl"):
            continue
        if rec.get("style") != "realistic":
            continue
        size = rec.get("glbBytes") or 0
        tris = rec.get("triangles") or 0
        if not (30_000 <= size <= MAX_GLB_BYTES):
            continue
        if tris < 80 or tris > 60000:
            continue
        if BAD.search(slug):
            continue
        if category == "trees" and FURNITURE_BAD.search(slug):
            continue      # houseplants and bushes are not street trees
        out.append(rec)
    out.sort(key=lambda r: r["slug"])
    return out


def select(catalog):
    """Pick 500 buildings, then 60 trees and 48 street props and boats."""
    pool = candidates(catalog)
    by_slug = {r["slug"]: r for r in pool}
    chosen = []
    used = set()
    for kind in KINDS:
        picked = 0
        for slug in kind["pins"]:
            if picked >= kind["quota"]:
                break
            rec = by_slug.get(slug)
            if rec and slug not in used:
                chosen.append((kind["kind"], rec))
                used.add(slug)
                picked += 1
        if picked >= kind["quota"]:
            continue
        pattern = re.compile(kind["match"])
        for rec in pool:
            if picked >= kind["quota"]:
                break
            if rec["slug"] in used or not pattern.search(rec["slug"]):
                continue
            chosen.append((kind["kind"], rec))
            used.add(rec["slug"])
            picked += 1
        if picked == 0:
            log("warning: no model found for kind %s" % kind["kind"])
    log("buildings matched by kind: %d of %d planned" % (len(chosen), BUILDING_TOTAL))

    # The catalogue is smaller than the plan, so top up with the remaining
    # buildings: a mixed block still looks better than one repeated model.
    for rec in pool:
        if len(chosen) >= BUILDING_TOTAL:
            break
        if rec["slug"] in used:
            continue
        chosen.append(("building", rec))
        used.add(rec["slug"])
    if len(chosen) < BUILDING_TOTAL:
        log("warning: only %d buildings available in the catalogue" % len(chosen))

    for spec in FURNITURE:
        picked = 0
        pattern = re.compile(spec["match"])
        for rec in furniture_candidates(catalog, spec["category"]):
            if picked >= spec["quota"]:
                break
            if rec["slug"] in used or not pattern.search(rec["slug"]):
                continue
            chosen.append((spec["kind"], rec))
            used.add(rec["slug"])
            picked += 1
        if picked < spec["quota"]:
            log("warning: only %d %s models in the catalogue" % (picked, spec["kind"]))

    # Vehicles (cars and motorbikes) come from the same CC0 catalogue.
    by_any = {r["slug"]: r for r in catalog if r.get("slug")}
    for slug, (length, bike) in VEHICLES.items():
        rec = by_any.get(slug)
        if not rec or not rec.get("glbUrl"):
            log("warning: vehicle %s is not in the catalogue" % slug)
            continue
        if rec.get("style") != "realistic":
            log("warning: vehicle %s is not realistic" % slug)
            continue
        if (rec.get("glbBytes") or 0) > VEH_MAX_BYTES:
            log("warning: vehicle %s is too large" % slug)
            continue
        chosen.append(("bike" if bike else "car", rec))
    return chosen


def check_glb(path):
    """A GLB starts with 'glTF' and holds a JSON chunk."""
    with open(path, "rb") as f:
        head = f.read(12)
    if len(head) < 12:
        return False
    magic, version, length = struct.unpack("<III", head)
    if magic != 0x46546C67 or version != 2:
        return False
    return os.path.getsize(path) >= 20 and length >= 20


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--catalog", default="", help="use a local catalog.json")
    ap.add_argument("--offline", action="store_true", help="skip downloads")
    ap.add_argument("--list", action="store_true", help="only print the picks")
    ap.add_argument("--jobs", type=int, default=12, help="parallel downloads")
    args = ap.parse_args()

    catalog = load_catalog(args.catalog or None)
    chosen = select(catalog)
    if not chosen:
        log("ERROR: the catalogue gave no usable building model")
        return 1

    log("selected %d models:" % len(chosen))
    for kind, rec in chosen:
        log("  %-10s %-34s %5d KB  %6d tris" %
            (kind, rec["slug"], (rec.get("glbBytes") or 0) // 1024,
             rec.get("triangles") or 0))
    if args.list:
        return 0

    os.makedirs(OUT_DIR, exist_ok=True)
    records = []

    # Download several models at once: 150 files over one connection is slow.
    todo = []
    for kind, rec in chosen:
        path = os.path.join(OUT_DIR, rec["slug"] + ".glb")
        if os.path.exists(path) and check_glb(path):
            continue
        if args.offline:
            log("  skip (offline, not on disk): %s" % rec["slug"])
            continue
        todo.append((rec["slug"], path, rec["glbUrl"]))

    def grab(item):
        slug, path, url = item
        log("  download %s" % slug)
        data = http_get(url)
        tmp = path + ".part"
        with open(tmp, "wb") as f:
            f.write(data)
        os.replace(tmp, path)
        if not check_glb(path):
            raise RuntimeError("ERROR: %s is not a valid GLB" % path)
        return path

    if todo:
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            list(pool.map(grab, todo))

    for kind, rec in chosen:
        slug = rec["slug"]
        path = os.path.join(OUT_DIR, slug + ".glb")
        if not (os.path.exists(path) and check_glb(path)):
            log("  skip (not on disk): %s" % slug)
            continue
        entry = {
            "kind": kind,
            "slug": slug,
            "name": rec.get("name") or slug,
            "file": os.path.basename(path),
            "bytes": os.path.getsize(path),
            "triangles": rec.get("triangles") or 0,
            "license": LICENSE,
            "source": rec.get("url") or "",
            "download": rec.get("glbUrl") or "",
        }
        if kind in ("car", "bike"):
            entry["length"] = VEHICLES[slug][0]
        records.append(entry)

    if not records:
        log("ERROR: nothing downloaded and nothing on disk")
        return 1

    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump({"license": LICENSE, "models": records}, f, indent=1)
        f.write("\n")
    total = sum(r["bytes"] for r in records)
    log("wrote %s: %d models, %.1f MB" % (MANIFEST, len(records), total / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
