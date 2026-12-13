#!/usr/bin/env python3
"""
Find green areas in Phnom Penh from Sentinel-2 imagery and write a small
vegetation grid for the engine (assets/veg.bin).

The game already draws trees along the roads.  This tool tells the engine
where trees really stand: parks, temple yards, gardens, tree rows and the
green strips between buildings.  The engine then scatters trees on those
cells, so the city gets trees in the same places as the real city.

Data: Copernicus Sentinel-2 L2A (ESA), free and unlimited.
Tiles: AWS Open Data "sentinel-cogs", found through the Earth Search STAC API
(no account and no API key needed).

Usage:
    python3 -m pip install --break-system-packages rasterio numpy pillow
    python3 tools/fetch_sentinel.py --out app/src/main/assets/veg.bin \
        --preview preview/veg.png

Output format (veg.bin), little endian:
    8  bytes  magic "PPVEG001"
    uint32    version (1)
    uint32    grid width  (nx)
    uint32    grid height (nz)
    double    lat0, lon0         (same origin as map.ppmap)
    float     minX, maxX, minZ, maxZ   (metres, same axes as map.ppmap)
    float     cell size (metres)
    uint8[nz*nx]  0 = no plants, 255 = dense plants
"""

import argparse
import datetime as dt
import json
import math
import struct
import sys
import urllib.request

MAGIC = b"PPVEG001"
VERSION = 1

# Same origin as tools/import_map.py, so the two files share one frame.
LAT0 = 11.5564
LON0 = 104.9282
M_PER_DEG_LAT = 110574.0
M_PER_DEG_LON = 111320.0 * math.cos(math.radians(LAT0))

STAC = "https://earth-search.aws.element84.com/v1/search"
S3_HOST = "https://sentinel-cogs.s3.us-west-2.amazonaws.com/"


def to_world(lat, lon):
    return (lon - LON0) * M_PER_DEG_LON, (LAT0 - lat) * M_PER_DEG_LAT


def from_world(x, z):
    return LAT0 - z / M_PER_DEG_LAT, LON0 + x / M_PER_DEG_LON


def search(bbox, cloud, days):
    today = dt.date.today()
    start = (today - dt.timedelta(days=days)).isoformat()
    body = {
        "collections": ["sentinel-2-l2a"],
        "bbox": list(bbox),           # west, south, east, north
        "datetime": "%sT00:00:00Z/%sT00:00:00Z" % (start, today.isoformat()),
        "query": {"eo:cloud_cover": {"lt": cloud}},
        "sortby": [{"field": "properties.datetime", "direction": "desc"}],
        "limit": 5,
    }
    request = urllib.request.Request(
        STAC,
        data=json.dumps(body).encode(),
        headers={"Content-Type": "application/json", "Accept": "application/json"},
    )
    with urllib.request.urlopen(request, timeout=120) as response:
        data = json.load(response)
    items = data.get("features", [])
    if not items:
        raise RuntimeError("no Sentinel-2 scene with cloud cover < %s%%" % cloud)
    return items


def asset_href(item, name):
    href = item["assets"][name]["href"]
    if href.startswith("s3://"):
        bucket, key = href[5:].split("/", 1)
        href = S3_HOST + key
    return href


def read_band(href, bounds, nx, nz):
    """Read one band over lon/lat bounds into an nx by nz array."""
    import numpy as np
    import rasterio
    from rasterio.enums import Resampling
    from rasterio.warp import transform_bounds
    from rasterio.windows import from_bounds

    with rasterio.open(href) as src:
        # The GeoTIFF is in UTM, so convert the lon/lat box first.
        left, bottom, right, top = transform_bounds(
            "EPSG:4326", src.crs, bounds[0], bounds[1], bounds[2], bounds[3]
        )
        window = from_bounds(left, bottom, right, top, src.transform)
        band = src.read(
            1,
            window=window,
            out_shape=(nz, nx),
            boundless=True,
            fill_value=0,
            resampling=Resampling.average,
        )
        scale = float(src.scales[0]) if src.scales and src.scales[0] else 1.0
    return band.astype("float32") * scale


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="app/src/main/assets/veg.bin")
    ap.add_argument("--preview")
    ap.add_argument("--south", type=float, default=11.416)
    ap.add_argument("--west", type=float, default=104.776)
    ap.add_argument("--north", type=float, default=11.664)
    ap.add_argument("--east", type=float, default=105.044)
    ap.add_argument("--cell", type=float, default=20.0, help="grid cell in metres")
    ap.add_argument("--cloud", type=float, default=10.0)
    ap.add_argument("--days", type=int, default=400)
    a = ap.parse_args()

    try:
        import numpy as np
        import rasterio  # noqa: F401
    except ImportError:
        print("missing rasterio: python3 -m pip install --break-system-packages rasterio",
              file=sys.stderr)
        return 2

    bbox = (a.west, a.south, a.east, a.north)
    items = search(bbox, a.cloud, a.days)
    print("scenes:", len(items), "newest:", items[0]["properties"]["datetime"])

    x0, z0 = to_world(a.north, a.west)   # top-left
    x1, z1 = to_world(a.south, a.east)   # bottom-right
    nx = max(1, int(round((x1 - x0) / a.cell)))
    nz = max(1, int(round((z1 - z0) / a.cell)))
    print("grid %d x %d cells at %.0f m" % (nx, nz, a.cell))

    best = None
    for item in items:
        try:
            red = read_band(asset_href(item, "red"), bbox, nx, nz)
            nir = read_band(asset_href(item, "nir"), bbox, nx, nz)
        except Exception as error:
            print("  skip", item["properties"]["datetime"], error)
            continue
        valid = (red > 0) & (nir > 0)
        if valid.mean() < 0.9:
            print("  skip: %.0f%% of the area is empty" % (100 * (1 - valid.mean())))
            continue
        ndvi = (nir - red) / np.maximum(nir + red, 1e-6)
        green = np.clip(ndvi, 0.0, 1.0)
        cover = float((ndvi > 0.35).mean())
        print("  %.2f%% green" % (100 * cover))
        if best is None or cover < best[0]:   # prefer the least cloudy scene
            best = (cover, green, valid)
        if cover > 0.0:
            break

    if best is None:
        print("no usable scene", file=sys.stderr)
        return 1

    _, green, valid = best
    # NDVI 0.20 -> 0, 0.65 -> 255.  Below 0.20 is bare soil, road or roof.
    grid = np.clip((green - 0.20) / 0.45, 0.0, 1.0)
    grid = np.where(valid, grid, 0.0)
    data = (grid * 255.0).astype("uint8")

    with open(a.out, "wb") as f:
        f.write(MAGIC)
        f.write(struct.pack("<III", VERSION, nx, nz))
        f.write(struct.pack("<dd", LAT0, LON0))
        f.write(struct.pack("<fffff", x0, x1, z0, z1, a.cell))
        f.write(data.tobytes())
    print("wrote", a.out, "%.1f MB" % (len(data) / 1e6),
          "green cells: %d" % int((data > 64).sum()))

    if a.preview:
        from PIL import Image
        rgb = np.zeros((nz, nx, 3), dtype="uint8")
        rgb[..., 1] = data
        rgb[..., 0] = data // 3
        rgb[..., 2] = data // 4
        Image.fromarray(rgb).save(a.preview)
        print("preview", a.preview)
    return 0


if __name__ == "__main__":
    sys.exit(main())
