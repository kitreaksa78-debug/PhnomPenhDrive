#!/usr/bin/env python3
"""
Download the current OpenStreetMap data for an area, live, without a pbf file.

The public OSM map endpoint serves the same data the OSM editor shows. It
returns the state of the map right now, so anything drawn in the editor (id,
JOSM, StreetComplete, ...) is in the next import.

The area is fetched in tiles because one request must stay small. A dense tile
is split into four smaller tiles and fetched again, so every request stays
inside the node limit of the public server.

Usage:
    python3 tools/fetch_live_area.py --out /tmp/live.osm
    python3 tools/fetch_live_area.py --south 11.5400 --west 104.9100 \
        --north 11.5650 --east 104.9400 --out /tmp/live.osm

Then import it like a normal extract (use the same bbox):
    python3 tools/import_map.py --pbf /tmp/live.osm \
        --south ... --west ... --north ... --east ... \
        --out app/src/main/assets/map.ppmap --preview preview/live.png

OSM data is ODbL 1.0, (c) OpenStreetMap contributors. Keep the credit line.
"""

import argparse
import os
import re
import sys
import time
import urllib.error
import urllib.request

ENDPOINT = "https://api.openstreetmap.org/api/0.6/map"

# One tile must stay well under the 0.25 square degree / 50k node limits.
MAX_TILE_DEG = 0.05
MIN_TILE_DEG = 0.008

# A node is self-closing, or wraps <tag> children (a shop, a tree, ...).
NODE_RE = re.compile(rb"<node\b[^>]*/>|<node\b[^>]*>.*?</node>", re.S)
WAY_RE = re.compile(rb"<way\b.*?</way>", re.S)


def log(*args):
    """Print at once, so a redirected log shows progress."""
    print(*args, flush=True)


def node_id(tag):
    m = re.search(rb'\bid="(-?\d+)"', tag)
    return int(m.group(1)) if m else None


def way_id(block):
    m = re.search(rb'<way\b[^>]*?\bid="(-?\d+)"', block)
    return int(m.group(1)) if m else None


def fetch_tile(s, w, n, e, retries=3, pause=5.0):
    """Return the XML body, None on failure, or "SPLIT" if the tile is too big."""
    url = f"{ENDPOINT}?bbox={w:.7f},{s:.7f},{e:.7f},{n:.7f}"
    for attempt in range(retries):
        try:
            req = urllib.request.Request(
                url, headers={"User-Agent": "PhnomPenhDrive live map import"})
            with urllib.request.urlopen(req, timeout=240) as r:
                return r.read()
        except urllib.error.HTTPError as err:
            if (err.code == 400 and (e - w) > MIN_TILE_DEG
                    and (n - s) > MIN_TILE_DEG):
                return "SPLIT"        # too many nodes: ask for a smaller box
            log(f"  HTTP {err.code} for {s:.4f},{w:.4f} "
                f"(try {attempt + 1}/{retries})")
        except Exception as err:      # noqa: BLE001 - the network can fail any way
            log(f"  {err} (try {attempt + 1}/{retries})")
        time.sleep(pause * (attempt + 1))
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--south", type=float, default=11.5350)
    ap.add_argument("--west", type=float, default=104.9050)
    ap.add_argument("--north", type=float, default=11.5800)
    ap.add_argument("--east", type=float, default=104.9450)
    ap.add_argument("--out", required=True)
    ap.add_argument("--tile", type=float, default=MAX_TILE_DEG,
                    help="start tile size in degrees (default %.3f)" % MAX_TILE_DEG)
    a = ap.parse_args()

    step = min(a.tile, MAX_TILE_DEG)
    stack = []
    lat = a.south
    while lat < a.north - 1e-9:
        lat2 = min(lat + step, a.north)
        lon = a.west
        while lon < a.east - 1e-9:
            lon2 = min(lon + step, a.east)
            stack.append((lat, lon, lat2, lon2))
            lon = lon2
        lat = lat2
    stack.reverse()

    log(f"live OSM: {len(stack)} tiles over "
        f"{a.south:.4f},{a.west:.4f} .. {a.north:.4f},{a.east:.4f}")

    nodes, ways = {}, {}
    failed = 0
    got = 0
    splits = 0
    while stack:
        s, w, n, e = stack.pop()
        body = fetch_tile(s, w, n, e)
        if body == "SPLIT":
            ms, mw = (s + n) * 0.5, (w + e) * 0.5
            stack.extend([(s, w, ms, mw), (s, mw, ms, e),
                          (ms, w, n, mw), (ms, mw, n, e)])
            splits += 1
            log(f"  split {s:.4f},{w:.4f} (too dense)")
            continue
        if body is None:
            failed += 1
            log(f"  FAILED {s:.4f},{w:.4f},{n:.4f},{e:.4f}")
            continue
        got += 1
        got_n = 0
        for tag in NODE_RE.findall(body):
            nid = node_id(tag)
            if nid is not None and nid not in nodes:
                nodes[nid] = tag
                got_n += 1
        got_w = 0
        for block in WAY_RE.findall(body):
            wid = way_id(block)
            if wid is not None and wid not in ways:
                ways[wid] = block
                got_w += 1
        log(f"[{got}] {s:.4f},{w:.4f} {got_n} nodes, {got_w} ways, "
            f"{len(body) / 1e6:.1f} MB ({len(stack)} left)")
        time.sleep(1.0)   # be polite: about one request per second

    if not ways:
        log("no data downloaded")
        return 2

    tmp = a.out + ".part"
    with open(tmp, "wb") as f:
        f.write(b'<?xml version="1.0" encoding="UTF-8"?>\n')
        f.write(b'<osm version="0.6" generator="pp-fetch-live-area">\n')
        for nid in sorted(nodes):
            f.write(nodes[nid])
            f.write(b"\n")
        for wid in sorted(ways):
            f.write(ways[wid])
            f.write(b"\n")
        f.write(b"</osm>\n")
    os.replace(tmp, a.out)
    log(f"wrote {a.out}: {len(nodes)} nodes, {len(ways)} ways, "
        f"{os.path.getsize(a.out) / 1e6:.1f} MB, {failed} tiles failed, "
        f"{splits} splits")
    log("now run: python3 tools/import_map.py --pbf %s "
        "--south %.4f --west %.4f --north %.4f --east %.4f "
        "--out app/src/main/assets/map.ppmap" %
        (a.out, a.south, a.west, a.north, a.east))
    return 0


if __name__ == "__main__":
    sys.exit(main())
