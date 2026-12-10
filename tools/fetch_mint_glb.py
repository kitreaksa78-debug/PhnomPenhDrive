#!/usr/bin/env python3
"""Fetch selected CC0 GLBs from Mint's public catalog into Android assets.

This stage bundles GLB files in the APK. It does NOT convert GLB to Hh's
custom PPPK mesh format or make the current OpenGL renderer draw them.
"""
import json, re, sys, time
from pathlib import Path
from urllib.request import Request, urlopen
from urllib.error import URLError, HTTPError

CATALOG_URLS = [
    "https://raw.githubusercontent.com/mintdotgg/free-3d-models/main/catalog.json",
    "https://raw.githubusercontent.com/mintdotgg/free-3d-models/main/data/catalog.json",
]
ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "app/src/main/assets/models/mint"
OUT.mkdir(parents=True, exist_ok=True)
UA = "Hh-Android-AssetBuilder/1.0 (+GitHub Actions)"

def get(url, timeout=60, attempts=5):
    last = None
    for attempt in range(1, attempts + 1):
        try:
            req = Request(url, headers={"User-Agent": UA, "Accept": "*/*"})
            with urlopen(req, timeout=timeout) as r:
                data = r.read()
                if not data:
                    raise RuntimeError("empty HTTP response")
                return data
        except Exception as exc:
            last = exc
            print(f"Attempt {attempt}/{attempts} failed: {url}: {exc}", file=sys.stderr)
            if attempt < attempts:
                time.sleep(min(2 ** attempt, 20))
    raise RuntimeError(f"Download failed after {attempts} attempts: {url}: {last}")

def walk(obj):
    if isinstance(obj, dict):
        if any(k in obj for k in ("glbUrl", "glb_url", "downloadUrl", "download_url")):
            yield obj
        for v in obj.values():
            yield from walk(v)
    elif isinstance(obj, list):
        for v in obj:
            yield from walk(v)

def field(d, *keys):
    for k in keys:
        v = d.get(k)
        if isinstance(v, str) and v.strip():
            return v.strip()
    return ""

def normalized(s):
    return re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()

def main():
    catalog = None
    errors = []
    for url in CATALOG_URLS:
        try:
            catalog = json.loads(get(url).decode("utf-8"))
            print("Catalog source:", url)
            break
        except Exception as e:
            errors.append(f"{url}: {e}")
    if catalog is None:
        raise SystemExit("Could not read Mint catalog:\n" + "\n".join(errors))

    people, vehicles = [], []
    seen = set()
    for d in walk(catalog):
        name = field(d, "name", "title", "label")
        url = field(d, "glbUrl", "glb_url", "downloadUrl", "download_url")
        cat = field(d, "category", "categoryName", "collection", "type")
        page = field(d, "url", "pageUrl", "modelUrl")
        if not name or not url or url in seen:
            continue
        seen.add(url)
        n, c = normalized(name), normalized(cat + " " + page)
        # Avoid obvious non-game and couple/group entries.
        if any(x in n for x in ("couple", "group", "crowd", "kitbash", "bundle")):
            continue
        rec = (name, url, d)
        if any(x in c for x in ("people", "person", "character", "human")):
            people.append(rec)
        elif any(x in c for x in ("vehicle", "car", "transport", "motorcycle", "truck", "bus")):
            vehicles.append(rec)

    # If category labels are absent, infer from names as a conservative fallback.
    if not people or not vehicles:
        for d in walk(catalog):
            name = field(d, "name", "title", "label")
            url = field(d, "glbUrl", "glb_url", "downloadUrl", "download_url")
            if not name or not url:
                continue
            n = normalized(name)
            rec = (name, url, d)
            if not people and any(x in n for x in ("man", "woman", "person", "character", "rider", "worker", "driver")):
                people.append(rec)
            if not vehicles and any(x in n for x in ("car", "sedan", "suv", "pickup", "tuk tuk", "tuk-tuk", "motorcycle", "scooter", "bus", "truck")):
                vehicles.append(rec)

    def choose(items, keywords, limit):
        ranked = []
        for rec in items:
            n = normalized(rec[0])
            score = sum(2 for k in keywords if k in n)
            ranked.append((score, rec))
        ranked.sort(key=lambda x: (-x[0], x[1][0].lower()))
        return [r for _, r in ranked[:limit]]

    # Prefer broadly useful city traffic and pedestrian models.
    chosen_people = choose(people, ["asian", "delivery", "driver", "worker", "street", "casual"], 8)
    chosen_vehicles = choose(vehicles, ["sedan", "suv", "pickup", "tuk tuk", "tuk-tuk", "motorcycle", "scooter", "bus"], 8)
    if not chosen_people or not chosen_vehicles:
        raise SystemExit(
            f"Catalog parsed but category selection failed: people={len(people)}, vehicles={len(vehicles)}. "
            "Check Mint catalog schema before building."
        )

    manifest = {"source": "Mint public CC0 catalog", "license": "Check each model page/license before redistribution",
                "people": [], "vehicles": []}
    for group, records in (("people", chosen_people), ("vehicles", chosen_vehicles)):
        for i, (name, url, raw) in enumerate(records, 1):
            filename = f"{group[:-1]}_{i:02d}.glb"
            target = OUT / filename
            data = get(url, timeout=90, attempts=5)
            if len(data) < 20 or data[:4] != b"glTF":
                raise SystemExit(f"Invalid GLB response for {name}: {len(data)} bytes, header={data[:4]!r}")
            target.write_bytes(data)
            manifest[group].append({
                "file": f"models/mint/{filename}",
                "name": name,
                "url": url,
                "bytes": len(data),
                "triangles": raw.get("triangles") or raw.get("triangleCount")
            })
            print(f"Downloaded {group}: {name} -> {filename} ({len(data):,} bytes)")
    (OUT / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    for group in ("people", "vehicles"):
        if not manifest[group]:
            raise SystemExit(f"ERROR: no {group} GLB models downloaded")
        for item in manifest[group]:
            local = ROOT / "app/src/main/assets" / item["file"]
            if not local.is_file() or local.stat().st_size != item["bytes"]:
                raise SystemExit(f"ERROR: downloaded asset missing or size mismatch: {local}")
    print(f"SUCCESS: {len(manifest['people'])} people GLBs + {len(manifest['vehicles'])} vehicle GLBs")
    print("NOTE: GLBs are bundled as assets; current custom renderer still needs a GLB importer/converter to display them.")

if __name__ == "__main__":
    main()
