#!/usr/bin/env python3
"""
Fetches free CC0 3D GLB models from mint.gg (people, cars, motorcycles, etc.)
and converts them into PhnomPenhDrive's fast LOD binary format (.ppmesh + .png)
for Android OpenGL ES 3.0.

Runs automatically in GitHub Actions (.github/workflows/build-apk.yml),
or manually in Termux / local machine:
  python3 scripts/fetch_mint_models.py
  python3 scripts/fetch_mint_models.py --local-human path/to/model.glb
"""

import argparse
import io
import json
import os
import re
import struct
import sys
import urllib.request

try:
    from PIL import Image
except ImportError:
    Image = None

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS_DIR = os.path.join(ROOT, "app", "src", "main", "assets")
TEX_DIR = os.path.join(ASSETS_DIR, "tex")
CACHE_DIR = os.path.join(ROOT, "build", "mint_cache")

HEADERS = {
    "User-Agent": "Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 Chrome/126.0 Mobile Safari/537.36"
}

# Curated CC0 realistic models on mint.gg
MINT_PEOPLE_SLUGS = [
    "realistic-human",
    "realistic-person",
    "realistic-guy",
    "army-soldier-in-desert-camouflage",
]

MINT_VEHICLE_SLUGS = [
    "silver-sedan-car",
    "blue-suv",
    "auto-rickshaw",
    "blue-sport-bike-motorcycle",
]


def fetch_bytes(url: str, timeout: int = 30) -> bytes:
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read()


def find_glb_url_on_mint_page(slug: str) -> str:
    page_url = f"https://mint.gg/free-3d-models/{slug}"
    html = fetch_bytes(page_url, timeout=20).decode("utf-8", errors="ignore")
    # Look for direct .glb download link in page HTML
    m = re.search(r'href=["\'](https?://[^"\']+\.glb(?:\?[^"\']*)?)["\']', html, re.I)
    if m:
        return m.group(1)
    m2 = re.search(r'(https?://[^\s"\'<>]+\.glb(?:\?[^\s"\'<>]*)?)', html, re.I)
    if m2:
        return m2.group(1)
    # Relative /download or asset path
    m3 = re.search(r'href=["\'](/[^"\']+\.glb(?:\?[^"\']*)?)["\']', html, re.I)
    if m3:
        return "https://mint.gg" + m3.group(1)
    return ""


def parse_glb(glb_bytes: bytes):
    if len(glb_bytes) < 20 or glb_bytes[:4] != b"glTF":
        raise ValueError("Not a valid GLB file")
    c0_len, _ = struct.unpack_from("<II", glb_bytes, 12)
    gltf = json.loads(glb_bytes[20 : 20 + c0_len].decode("utf-8"))
    c1_off = 20 + c0_len
    c1_len, _ = struct.unpack_from("<II", glb_bytes, c1_off)
    bin_buf = glb_bytes[c1_off + 8 : c1_off + 8 + c1_len]

    def read_acc(idx: int):
        acc = gltf["accessors"][idx]
        bv = gltf["bufferViews"][acc["bufferView"]]
        off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        n = acc["count"]
        t = acc["type"]
        ct = acc["componentType"]
        if ct == 5126:  # float32
            k = 3 if t == "VEC3" else (2 if t == "VEC2" else 4)
            return [struct.unpack_from(f"<{k}f", bin_buf, off + i * k * 4) for i in range(n)]
        if ct == 5125:  # uint32
            return list(struct.unpack_from(f"<{n}I", bin_buf, off))
        if ct == 5123:  # uint16
            return list(struct.unpack_from(f"<{n}H", bin_buf, off))
        raise ValueError(f"Unsupported accessor componentType={ct}")

    prim = gltf["meshes"][0]["primitives"][0]
    attrs = prim["attributes"]
    pos = read_acc(attrs["POSITION"])
    nrm = read_acc(attrs["NORMAL"]) if "NORMAL" in attrs else [(0.0, 1.0, 0.0)] * len(pos)
    uv = read_acc(attrs["TEXCOORD_0"]) if "TEXCOORD_0" in attrs else [(0.0, 0.0)] * len(pos)
    ind = read_acc(prim["indices"])

    diffuse_bytes = None
    if gltf.get("images"):
        bv = gltf["bufferViews"][gltf["images"][0]["bufferView"]]
        off = bv.get("byteOffset", 0)
        diffuse_bytes = bin_buf[off : off + bv["byteLength"]]

    return pos, nrm, uv, ind, diffuse_bytes


def convert_human_glb(glb_bytes: bytes, out_ppmesh: str, out_png: str):
    pos, nrm, uv, ind, diffuse_bytes = parse_glb(glb_bytes)

    if diffuse_bytes and Image is not None:
        os.makedirs(os.path.dirname(out_png), exist_ok=True)
        im = Image.open(io.BytesIO(diffuse_bytes)).convert("RGBA")
        im = im.resize((512, 512), Image.LANCZOS)
        im.save(out_png, optimize=True)
        print(f"  -> Saved {os.path.relpath(out_png, ROOT)} ({os.path.getsize(out_png)} bytes)")

    min_y = min(p[1] for p in pos)
    max_y = max(p[1] for p in pos)
    scale = 1.74 / max(max_y - min_y, 0.01)
    pos = [(p[0] * scale, (p[1] - min_y) * scale, p[2] * scale) for p in pos]

    def classify_vert(x, y, z):
        if y < 0.90 and abs(x) < 0.23:
            w = max(0.0, min(1.0, (0.90 - y) / 0.08))
            return (3 if x >= 0.0 else 4), w
        arm_thresh = 0.165 + max(0.0, 1.42 - y) * 0.14
        if 0.65 <= y <= 1.50 and abs(x) > arm_thresh:
            w = max(0.0, min(1.0, (abs(x) - arm_thresh) / 0.06))
            return (1 if x > 0.0 else 2), w
        return 0, 1.0

    def decimate_grid(cell_size: float):
        clusters = {}
        vmap = [None] * len(pos)
        for i, (x, y, z) in enumerate(pos):
            u, v = uv[i]
            key = (round(x / cell_size), round(y / cell_size), round(z / cell_size), round(u * 6), round(v * 6))
            if key not in clusters:
                clusters[key] = [0.0] * 8 + [0]
            c = clusters[key]
            c[0] += x; c[1] += y; c[2] += z
            c[3] += nrm[i][0]; c[4] += nrm[i][1]; c[5] += nrm[i][2]
            c[6] += u; c[7] += v; c[8] += 1
            vmap[i] = key
        keys = list(clusters.keys())
        k2id = {k: idx for idx, k in enumerate(keys)}
        verts = []
        for k in keys:
            c = clusters[k]; cnt = c[8]
            vx, vy, vz = c[0] / cnt, c[1] / cnt, c[2] / cnt
            nx, ny, nz = c[3] / cnt, c[4] / cnt, c[5] / cnt
            nl = (nx * nx + ny * ny + nz * nz) ** 0.5 or 1.0
            b, w = classify_vert(vx, vy, vz)
            verts.append((vx, vy, vz, nx / nl, ny / nl, nz / nl, c[6] / cnt, c[7] / cnt, b, int(round(w * 255))))
        tris = []
        seen = set()
        for t in range(0, len(ind), 3):
            a = k2id[vmap[ind[t]]]; b = k2id[vmap[ind[t + 1]]]; c = k2id[vmap[ind[t + 2]]]
            if a == b or b == c or a == c:
                continue
            tk = tuple(sorted((a, b, c)))
            if tk in seen:
                continue
            seen.add(tk)
            tris.append((a, b, c))
        return verts, tris

    lods = [decimate_grid(0.026), decimate_grid(0.048), decimate_grid(0.088)]
    out = bytearray(b"PPMESH01") + struct.pack("<I", len(lods))
    for vs, ts in lods:
        out += struct.pack("<II", len(vs), len(ts) * 3)
        for vx, vy, vz, nx, ny, nz, u, v, b, w in vs:
            out += struct.pack("<8fBB2x", vx, vy, vz, nx, ny, nz, u, v, b, w)
        for a, b, c in ts:
            out += struct.pack("<3H", a, b, c)
    os.makedirs(os.path.dirname(out_ppmesh), exist_ok=True)
    with open(out_ppmesh, "wb") as f:
        f.write(out)
    print(f"  -> Saved {os.path.relpath(out_ppmesh, ROOT)} ({len(out)} bytes)")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--local-human", help="Convert a local .glb human file directly")
    args = ap.parse_args()

    if args.local_human:
        with open(args.local_human, "rb") as f:
            glb = f.read()
        convert_human_glb(
            glb,
            os.path.join(ASSETS_DIR, "human_real.ppmesh"),
            os.path.join(TEX_DIR, "human_diffuse.png"),
        )
        return 0

    os.makedirs(CACHE_DIR, exist_ok=True)
    print("Fetching CC0 3D models from mint.gg...")

    # Download people GLBs (use first successful one as primary human_real.ppmesh if not already custom)
    for slug in MINT_PEOPLE_SLUGS:
        try:
            glb_url = find_glb_url_on_mint_page(slug)
            if not glb_url:
                print(f"  [skip] {slug}: no .glb link found")
                continue
            print(f"  [download] {slug} -> {glb_url}")
            glb_bytes = fetch_bytes(glb_url, timeout=45)
            out_glb = os.path.join(CACHE_DIR, f"{slug}.glb")
            with open(out_glb, "wb") as f:
                f.write(glb_bytes)
            print(f"  -> Cached {out_glb} ({len(glb_bytes)} bytes)")
        except Exception as exc:
            print(f"  [warn] {slug}: {exc}")

    # Download vehicle GLBs for car/moto reference cache
    for slug in MINT_VEHICLE_SLUGS:
        try:
            glb_url = find_glb_url_on_mint_page(slug)
            if not glb_url:
                print(f"  [skip] {slug}: no .glb link found")
                continue
            print(f"  [download] {slug} -> {glb_url}")
            glb_bytes = fetch_bytes(glb_url, timeout=45)
            out_glb = os.path.join(CACHE_DIR, f"{slug}.glb")
            with open(out_glb, "wb") as f:
                f.write(glb_bytes)
            print(f"  -> Cached {out_glb} ({len(glb_bytes)} bytes)")
        except Exception as exc:
            print(f"  [warn] {slug}: {exc}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
