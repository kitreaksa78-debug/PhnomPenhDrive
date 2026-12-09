#!/usr/bin/env python3
"""
Crawls and downloads free CC0 3D GLB models from mint.gg:
  - Up to 100 realistic people / character models
  - Up to 100 vehicle models (cars, SUVs, trucks, buses, motorcycles, rickshaws)
  - Up to 30 trees / buildings / street props
and packs them into fast Android OpenGL ES 3.0 LOD binary packs (.pppack + 2048x2048 PNG atlas):
  - app/src/main/assets/human_pack.pppack + tex/human_pack_atlas.png
  - app/src/main/assets/vehicle_pack.pppack + tex/vehicle_pack_atlas.png
  - app/src/main/assets/prop_pack.pppack + tex/prop_pack_atlas.png
  - app/src/main/assets/mint_manifest.json

Uses curl (HTTP/2 + OpenSSL TLS) with urllib and headless Chrome fallbacks so
GitHub Actions runners can fetch Mint.gg reliably without bot-blocking issues.
"""

import argparse
import concurrent.futures
import io
import json
import math
import os
import re
import shutil
import struct
import subprocess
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

UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36"

PEOPLE_COLLECTIONS = [
    "https://mint.gg/free-3d-models/collection/people/realistic",
    "https://mint.gg/free-3d-models/collection/everyday-people",
]

VEHICLE_COLLECTIONS = [
    "https://mint.gg/free-3d-models/style/realistic/cars",
]

PROP_COLLECTIONS = [
    "https://mint.gg/free-3d-models/category/trees",
    "https://mint.gg/free-3d-models/category/buildings",
]

# Verified direct Mint.gg CDN GLB URLs (guarantee real models even if HTML crawling is rate-limited)
DIRECT_PEOPLE = {
    "realistic-human": "https://cdn.mint.gg/owned-artifacts/66a66d41a30b6a5bd779dc4ee29fdd227531e837ae01ad8a8e3ba9b9f8fb3c6b",
    "realistic-young-black-man": "https://cdn.mint.gg/owned-artifacts/0b6b76619b7d387795458c8d842a054d549526ba7d8f7626550691be3c62f440",
    "realistic-middle-aged-woman": "https://cdn.mint.gg/owned-artifacts/4be9e0f8de6316cccb2ccde36d7a667f6739966338ad0f5b0ccd377b16018f2d",
    "realistic-male-body-model": "https://cdn.mint.gg/owned-artifacts/9cac30e546625e245083cfa106f9b263fbd166582b8c48ba0afaa549f6f3f3cc",
    "low-poly-human-character": "https://cdn.mint.gg/owned-artifacts/1f3903d1fde8cc424dc3909ea71c156c8953c00944e9fe57ae17e9e2d5307294",
}

DIRECT_VEHICLES = {
    "gold-sports-car": "https://cdn.mint.gg/owned-artifacts/aea794d9f72dc46ad1dbde93db24a3e51704af4e9482fdbe6dbda56c66b9b322",
    "yellow-sports-car": "https://cdn.mint.gg/owned-artifacts/cf5985381df444d6869d04e90690da4eef504e944f8b3c659254025101774674",
    "realistic-modern-car": "https://cdn.mint.gg/owned-artifacts/a60a5a2cef62fb81063937cdadca51d8dce06bd6f2336c466f22bbfd9282a922",
    "silver-sedan-car": "https://cdn.mint.gg/owned-artifacts/f25096fa940b1ece067017b70fff6d9dff65aa610aabb08c3015b545d4a9c379",
    "green-crossover-suv": "https://cdn.mint.gg/owned-artifacts/c27462ff81dab839bd081929a7254d01d67a88edfe565ad800e6b299a7328d9d",
    "utility-service-truck": "https://cdn.mint.gg/owned-artifacts/8b75dc4e6ebf3e7ace1ef0e9080c6bdcde95acda4de5c10605bcc14c10809d8c",
}

DIRECT_PROPS = {
    "coconut-palm-tree": "https://cdn.mint.gg/owned-artifacts/8e3682817ae6257ad8068014018cf68763474c16a1012e605f82f0763c232825",
    "low-poly-beach-palm": "https://cdn.mint.gg/owned-artifacts/c02bf4404ec18f36cf26d0784aa59c135700dc053d538d47d003fa6862eec6e6",
    "tropical-coconut-palm": "https://cdn.mint.gg/owned-artifacts/674232dc7087f438ef178c8493169d4ea69ca17039e5a5aa2f5555c3e1d76ddd",
}

SEED_PEOPLE = list(DIRECT_PEOPLE.keys()) + [
    "realistic-person",
    "realistic-guy",
    "army-soldier-in-desert-camouflage",
    "anime-police-officer-character",
    "athletic-female-base-mesh",
]

SEED_VEHICLES = list(DIRECT_VEHICLES.keys()) + [
    "blue-suv",
    "black-sedan-car",
    "black-suv",
    "city-transit-bus",
    "compact-pickup-truck",
]

SKIP_PATH_PREFIXES = (
    "collection/",
    "category/",
    "style/",
    "tag/",
    "search",
    "free-3d-models",
)

BAD_PEOPLE_WORDS = (
    "sitting", "cyclist", "bust", "statue", "skeleton", "robot", "monster",
    "zombie", "dragon", "animal", "horse", "dog", "cat", "chair", "lying",
    "crouch", "kneel", "baby", "mannequin", "anime-fox", "goblin", "orc",
    "elf", "fairy", "head-", "hand-", "earring", "anatomy", "muscle",
    "pharaoh", "egypt", "knight", "medieval", "pirate", "warrior", "samurai",
    "viking", "wizard", "armor", "astronaut", "alien", "clown", "santa",
    "anime", "cartoon", "chibi", "stylized", "low-poly", "camouflage",
)

BAD_VEHICLE_WORDS = (
    "1920s", "1930s", "1940s", "1950s", "1960s", "tractor", "hearse", "forklift",
    "excavator", "tank", "plane", "aircraft", "jet", "helicopter", "drone",
    "boat", "ship", "train", "bicycle", "bike", "motorcycle", "motorbike",
    "scooter", "moped", "rickshaw", "cutaway", "engine", "sled", "carriage",
    "cart", "wheelchair", "skateboard", "military", "army", "vintage",
    "classic", "antique", "retro", "rusty", "wreck", "destroyed", "low-poly",
    "cartoon", "stylized", "toy", "rc-",
)


def fetch_bytes(url: str, timeout: int = 35) -> bytes:
    curl = shutil.which("curl")
    if curl:
        res = subprocess.run(
            [
                curl, "-fsSL", "--max-time", str(timeout),
                "-A", UA,
                "-H", "Accept: */*",
                "-H", "Accept-Language: en-US,en;q=0.9",
                url,
            ],
            capture_output=True,
        )
        if res.returncode == 0 and res.stdout:
            return res.stdout
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read()


def fetch_html_smart(url: str, timeout: int = 25) -> str:
    try:
        html = fetch_bytes(url, timeout=timeout).decode("utf-8", errors="ignore")
        if "/free-3d-models/" in html or "owned-artifacts" in html:
            return html
    except Exception:
        pass
    chrome = shutil.which("google-chrome") or shutil.which("chromium") or shutil.which("chromium-browser")
    if chrome:
        try:
            res = subprocess.run(
                [chrome, "--headless", "--no-sandbox", "--disable-gpu", "--dump-dom", url],
                capture_output=True, timeout=timeout,
            )
            if res.returncode == 0 and res.stdout:
                return res.stdout.decode("utf-8", errors="ignore")
        except Exception:
            pass
    return ""


def discover_slugs_from_collections(urls, target_count: int, seed_slugs=None, bad_words=()) -> list:
    slugs = []
    seen = set()
    for s in (seed_slugs or []):
        if s not in seen:
            seen.add(s)
            slugs.append(s)

    for base_url in urls:
        if len(slugs) >= target_count:
            break
        for page in range(1, 15):
            if len(slugs) >= target_count:
                break
            page_url = base_url if page == 1 else f"{base_url}?page={page}"
            html = fetch_html_smart(page_url, timeout=25)
            if not html:
                print(f"  [crawl-empty] {page_url}")
                break

            found_on_page = 0
            for m in re.finditer(r'(?:https?://mint\.gg)?/free-3d-models/([a-z0-9][a-z0-9\-]{2,80})', html, re.I):
                slug = m.group(1).strip("/").lower()
                if any(slug.startswith(p) for p in SKIP_PATH_PREFIXES) or slug.endswith(".webp"):
                    continue
                if any(bw in slug for bw in bad_words):
                    continue
                if slug not in seen:
                    seen.add(slug)
                    slugs.append(slug)
                    found_on_page += 1
                    if len(slugs) >= target_count:
                        break
            print(f"  [crawl] {page_url} -> +{found_on_page} slugs (total {len(slugs)})")
            if found_on_page == 0:
                break
    return slugs[:target_count]


def find_glb_url_on_mint_page(slug: str) -> str:
    page_url = f"https://mint.gg/free-3d-models/{slug}"
    html = fetch_html_smart(page_url, timeout=25)
    if not html:
        return ""
    for pat in (
        r'(https?://[^\s"\'<>]+/owned-artifacts/[a-f0-9]{16,128}(?:\?[^\s"\'<>]*)?)',
        r'["\'](/owned-artifacts/[a-f0-9]{16,128}(?:\?[^"\'<>]*)?)["\']',
        r'<model-viewer[^>]+src=["\']([^"\']+)["\']',
        r'href=["\'](https?://[^"\']+\.glb(?:\?[^"\']*)?)["\']',
        r'(https?://[^\s"\'<>]+\.glb(?:\?[^\s"\'<>]*)?)',
        r'href=["\'](/[^"\']+\.glb(?:\?[^"\']*)?)["\']',
    ):
        m = re.search(pat, html, re.I)
        if m:
            url = m.group(1).replace("&amp;", "&")
            return ("https://mint.gg" + url) if url.startswith("/") else url
    return ""


def download_slug_glb(slug: str, subdir: str, direct_map=None):
    out_dir = os.path.join(CACHE_DIR, subdir)
    os.makedirs(out_dir, exist_ok=True)
    out_glb = os.path.join(out_dir, f"{slug}.glb")
    if os.path.isfile(out_glb) and os.path.getsize(out_glb) > 1024:
        return slug, out_glb
    try:
        glb_url = (direct_map or {}).get(slug, "") or find_glb_url_on_mint_page(slug)
        if not glb_url:
            return slug, None
        glb_bytes = fetch_bytes(glb_url, timeout=45)
        if len(glb_bytes) < 1024 or glb_bytes[:4] != b"glTF":
            return slug, None
        with open(out_glb, "wb") as f:
            f.write(glb_bytes)
        return slug, out_glb
    except Exception as exc:
        print(f"  [dl-warn] {slug}: {exc}")
        return slug, None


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
        stride = bv.get("byteStride", 0)
        n = acc["count"]
        t = acc["type"]
        ct = acc["componentType"]
        if ct == 5126:
            k = 3 if t == "VEC3" else (2 if t == "VEC2" else 4)
            step = stride if stride else k * 4
            return [struct.unpack_from(f"<{k}f", bin_buf, off + i * step) for i in range(n)]
        if ct == 5125:
            return list(struct.unpack_from(f"<{n}I", bin_buf, off))
        if ct == 5123:
            return list(struct.unpack_from(f"<{n}H", bin_buf, off))
        if ct == 5121:
            return list(struct.unpack_from(f"<{n}B", bin_buf, off))
        raise ValueError(f"Unsupported accessor componentType={ct}")

    pos, nrm, uv, ind = [], [], [], []
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            attrs = prim.get("attributes", {})
            if "POSITION" not in attrs:
                continue
            p = read_acc(attrs["POSITION"])
            n = read_acc(attrs["NORMAL"]) if "NORMAL" in attrs else [(0.0, 1.0, 0.0)] * len(p)
            t = read_acc(attrs["TEXCOORD_0"]) if "TEXCOORD_0" in attrs else [(0.0, 0.0)] * len(p)
            idx_list = read_acc(prim["indices"]) if "indices" in prim else list(range(len(p)))
            base = len(pos)
            pos.extend(p)
            nrm.extend(n)
            uv.extend(t)
            ind.extend(i + base for i in idx_list)

    diffuse_bytes = None
    img_idx = 0
    for mat in gltf.get("materials", []):
        bct = mat.get("pbrMetallicRoughness", {}).get("baseColorTexture", {})
        if "index" in bct:
            tex_idx = bct["index"]
            if tex_idx < len(gltf.get("textures", [])):
                src_idx = gltf["textures"][tex_idx].get("source")
                if src_idx is not None:
                    img_idx = src_idx
                    break
    if gltf.get("images") and img_idx < len(gltf["images"]):
        img0 = gltf["images"][img_idx]
        if "bufferView" in img0:
            bv = gltf["bufferViews"][img0["bufferView"]]
            off = bv.get("byteOffset", 0)
            diffuse_bytes = bin_buf[off : off + bv["byteLength"]]

    if diffuse_bytes is None and Image is not None:
        # Synthesize a clean baseColorFactor texture for untextured multi-material GLBs
        mats = gltf.get("materials", [])
        rgba = (225, 228, 232, 255)
        for mat in mats:
            bcf = mat.get("pbrMetallicRoughness", {}).get("baseColorFactor")
            if bcf and len(bcf) >= 3:
                lum = 0.299 * bcf[0] + 0.587 * bcf[1] + 0.114 * bcf[2]
                if lum > 0.15:
                    rgba = (
                        max(0, min(255, int(bcf[0] * 255))),
                        max(0, min(255, int(bcf[1] * 255))),
                        max(0, min(255, int(bcf[2] * 255))),
                        255,
                    )
                    break
        im = Image.new("RGBA", (64, 64), rgba)
        buf = io.BytesIO()
        im.save(buf, format="PNG")
        diffuse_bytes = buf.getvalue()

    return pos, nrm, uv, ind, diffuse_bytes


def decimate_mesh(pos, nrm, uv, ind, cell_size: float, uv_tile=None, classify_fn=None):
    clusters = {}
    vmap = [None] * len(pos)
    # One shared position per spatial cell, so UV seams cannot split into cracks.
    welded = {}
    for x, y, z in pos:
        w = welded.setdefault((round(x / cell_size), round(y / cell_size), round(z / cell_size)), [0.0, 0.0, 0.0, 0])
        w[0] += x; w[1] += y; w[2] += z; w[3] += 1
    for i, (x, y, z) in enumerate(pos):
        u, v = uv[i]
        u = u % 1.0 if (u < 0.0 or u > 1.0) else u
        v = v % 1.0 if (v < 0.0 or v > 1.0) else v
        key = (
            round(x / cell_size),
            round(y / cell_size),
            round(z / cell_size),
            round(u * 12),
            round(v * 12),
        )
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
        c = clusters[k]
        cnt = c[8]
        wx, wy, wz, wn = welded[k[:3]]
        vx, vy, vz = wx / wn, wy / wn, wz / wn
        nx, ny, nz = c[3] / cnt, c[4] / cnt, c[5] / cnt
        nl = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
        u = c[6] / cnt
        v = c[7] / cnt
        if uv_tile is not None:
            u0, v0, tw, th = uv_tile
            u = u0 + max(0.01, min(0.99, u)) * tw
            v = v0 + max(0.01, min(0.99, v)) * th
        b, w = classify_fn(vx, vy, vz) if classify_fn else (0, 1.0)
        verts.append((vx, vy, vz, nx / nl, ny / nl, nz / nl, u, v, b, int(round(w * 255))))

    tris = []
    seen = set()
    for t in range(0, len(ind) - 2, 3):
        a = k2id[vmap[ind[t]]]
        b = k2id[vmap[ind[t + 1]]]
        c = k2id[vmap[ind[t + 2]]]
        if a == b or b == c or a == c:
            continue
        tk = tuple(sorted((a, b, c)))
        if tk in seen:
            continue
        seen.add(tk)
        tris.append((a, b, c))
    return verts, tris


def decimate_fit(pos, nrm, uv, ind, cell_size, **kw):
    # The pack uses 16-bit indices: coarsen until it fits instead of dropping the model.
    while True:
        verts, tris = decimate_mesh(pos, nrm, uv, ind, cell_size, **kw)
        if len(verts) < 65000:
            return verts, tris
        cell_size *= 1.25


def classify_human_vert(x, y, z):
    if y < 0.90 and abs(x) < 0.23:
        w = max(0.0, min(1.0, (0.90 - y) / 0.08))
        return (3 if x >= 0.0 else 4), w
    arm_thresh = 0.165 + max(0.0, 1.42 - y) * 0.14
    if 0.65 <= y <= 1.50 and abs(x) > arm_thresh:
        w = max(0.0, min(1.0, (abs(x) - arm_thresh) / 0.06))
        return (1 if x > 0.0 else 2), w
    return 0, 1.0


def convert_human_glb(glb_bytes: bytes, out_ppmesh: str, out_png: str):
    pos, nrm, uv, ind, diffuse_bytes = parse_glb(glb_bytes)
    if diffuse_bytes and Image is not None:
        os.makedirs(os.path.dirname(out_png), exist_ok=True)
        im = Image.open(io.BytesIO(diffuse_bytes)).convert("RGBA")
        im = im.resize((512, 512), Image.LANCZOS)
        im.save(out_png, optimize=True)

    min_y = min(p[1] for p in pos)
    max_y = max(p[1] for p in pos)
    scale = 1.74 / max(max_y - min_y, 0.01)
    pos = [(p[0] * scale, (p[1] - min_y) * scale, p[2] * scale) for p in pos]

    lods = [
        decimate_fit(pos, nrm, uv, ind, 0.010, classify_fn=classify_human_vert),
        decimate_fit(pos, nrm, uv, ind, 0.032, classify_fn=classify_human_vert),
        decimate_fit(pos, nrm, uv, ind, 0.070, classify_fn=classify_human_vert),
    ]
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


def build_pack_and_atlas(glb_paths: list, mode: str, out_pack: str, out_atlas: str, cols: int = 4, tile_px: int = 1024):
    if not glb_paths:
        return 0
    rows = max(1, math.ceil(len(glb_paths) / cols))
    atlas_w = 4096 if mode in ("people", "vehicles") else 1024
    atlas_h = 4096 if mode in ("people", "vehicles") else 1024
    tile_px = min(atlas_w // cols, atlas_h // rows)
    atlas = Image.new("RGBA", (atlas_w, atlas_h), (180, 180, 180, 255)) if Image is not None else None

    entries = []
    for idx, (slug, glb_path) in enumerate(glb_paths):
        try:
            with open(glb_path, "rb") as f:
                pos, nrm, uv, ind, diffuse_bytes = parse_glb(f.read())
        except Exception as exc:
            print(f"  [parse-warn] {slug}: {exc}")
            continue

        col = idx % cols
        row = idx // cols
        if atlas is not None and diffuse_bytes:
            try:
                tile = Image.open(io.BytesIO(diffuse_bytes)).convert("RGBA").resize((tile_px, tile_px), Image.LANCZOS)
                atlas.paste(tile, (col * tile_px, row * tile_px))
            except Exception:
                pass

        uv_tile = ((col * tile_px) / atlas_w, (row * tile_px) / atlas_h, tile_px / atlas_w, tile_px / atlas_h)

        min_x = min(p[0] for p in pos); max_x = max(p[0] for p in pos)
        min_y = min(p[1] for p in pos); max_y = max(p[1] for p in pos)
        min_z = min(p[2] for p in pos); max_z = max(p[2] for p in pos)
        cx = 0.5 * (min_x + max_x)
        cz = 0.5 * (min_z + max_z)

        if mode == "people":
            scale = 1.74 / max(max_y - min_y, 0.01)
            norm_pos = [((p[0] - cx) * scale, (p[1] - min_y) * scale, (p[2] - cz) * scale) for p in pos]
            cells = (0.009, 0.032, 0.070)
            cfn = classify_human_vert
        elif mode == "vehicles":
            dx = max_x - min_x
            dz = max_z - min_z
            target_len = 2.15 if ("moto" in slug or "scooter" in slug or "bike" in slug or "rickshaw" in slug) else 4.35
            scale = target_len / max(dx, dz, 0.01)
            if dx > dz * 1.15:
                norm_pos = [((p[2] - cz) * scale, (p[1] - min_y) * scale, -(p[0] - cx) * scale) for p in pos]
                nrm = [(n[2], n[1], -n[0]) for n in nrm]
            else:
                norm_pos = [((p[0] - cx) * scale, (p[1] - min_y) * scale, (p[2] - cz) * scale) for p in pos]
            cells = (0.016, 0.065, 0.150)
            cfn = None
        else:
            scale = 5.2 / max(max_y - min_y, 0.01)
            norm_pos = [((p[0] - cx) * scale, (p[1] - min_y) * scale, (p[2] - cz) * scale) for p in pos]
            cells = (0.14, 0.25, 0.42)
            cfn = None

        lods = [
            decimate_fit(norm_pos, nrm, uv, ind, cells[0], uv_tile=uv_tile, classify_fn=cfn),
            decimate_fit(norm_pos, nrm, uv, ind, cells[1], uv_tile=uv_tile, classify_fn=cfn),
            decimate_fit(norm_pos, nrm, uv, ind, cells[2], uv_tile=uv_tile, classify_fn=cfn),
        ]
        if all(len(vs) > 0 and len(ts) > 0 and len(vs) < 65000 for vs, ts in lods):
            entries.append((slug, lods))

    if not entries:
        return 0

    if atlas is not None:
        os.makedirs(os.path.dirname(out_atlas), exist_ok=True)
        atlas.save(out_atlas, optimize=True)
        print(f"  -> Saved {os.path.relpath(out_atlas, ROOT)} ({os.path.getsize(out_atlas)} bytes)")

    pack = bytearray(b"PPPK0001") + struct.pack("<I", len(entries))
    for _, lods in entries:
        pack += struct.pack("<I", len(lods))
        for vs, ts in lods:
            pack += struct.pack("<II", len(vs), len(ts) * 3)
            for vx, vy, vz, nx, ny, nz, u, v, b, w in vs:
                pack += struct.pack("<8fBB2x", vx, vy, vz, nx, ny, nz, u, v, b, w)
            for a, b, c in ts:
                pack += struct.pack("<3H", a, b, c)

    os.makedirs(os.path.dirname(out_pack), exist_ok=True)
    with open(out_pack, "wb") as f:
        f.write(pack)
    print(f"  -> Saved {os.path.relpath(out_pack, ROOT)} ({len(pack)} bytes, {len(entries)} models)")
    return len(entries)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--local-human", help="Convert a local .glb human file directly")
    ap.add_argument("--people", type=int, default=16, help="Target character models")
    ap.add_argument("--vehicles", type=int, default=16, help="Target vehicle models")
    ap.add_argument("--props", type=int, default=16, help="Target tree/building models")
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
    print(f"Crawling mint.gg for {args.people} people, {args.vehicles} vehicles, {args.props} props...")

    people_slugs = discover_slugs_from_collections(PEOPLE_COLLECTIONS, args.people, SEED_PEOPLE, BAD_PEOPLE_WORDS)
    vehicle_slugs = discover_slugs_from_collections(VEHICLE_COLLECTIONS, args.vehicles, SEED_VEHICLES, BAD_VEHICLE_WORDS)
    prop_slugs = discover_slugs_from_collections(PROP_COLLECTIONS, args.props, list(DIRECT_PROPS.keys()))

    print(f"Discovered slugs: people={len(people_slugs)}, vehicles={len(vehicle_slugs)}, props={len(prop_slugs)}")

    def batch_download(slugs, subdir, direct_map):
        results = []
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
            futs = [ex.submit(download_slug_glb, s, subdir, direct_map) for s in slugs]
            for fut in concurrent.futures.as_completed(futs):
                slug, path = fut.result()
                if path:
                    results.append((slug, path))
        order = {s: i for i, s in enumerate(slugs)}
        results.sort(key=lambda x: order.get(x[0], 9999))
        return results

    people_glbs = batch_download(people_slugs, "people", DIRECT_PEOPLE)
    vehicle_glbs = batch_download(vehicle_slugs, "vehicles", DIRECT_VEHICLES)
    prop_glbs = batch_download(prop_slugs, "props", DIRECT_PROPS)

    print(f"Downloaded GLBs: people={len(people_glbs)}, vehicles={len(vehicle_glbs)}, props={len(prop_glbs)}")

    n_people = build_pack_and_atlas(
        people_glbs, "people",
        os.path.join(ASSETS_DIR, "human_pack.pppack"),
        os.path.join(TEX_DIR, "human_pack_atlas.png"),
    )
    n_veh = build_pack_and_atlas(
        vehicle_glbs, "vehicles",
        os.path.join(ASSETS_DIR, "vehicle_pack.pppack"),
        os.path.join(TEX_DIR, "vehicle_pack_atlas.png"),
    )
    n_props = build_pack_and_atlas(
        prop_glbs, "props",
        os.path.join(ASSETS_DIR, "prop_pack.pppack"),
        os.path.join(TEX_DIR, "prop_pack_atlas.png"),
        cols=6, tile_px=170,
    )

    manifest = {
        "people_count": n_people,
        "vehicle_count": n_veh,
        "prop_count": n_props,
        "people": [s for s, _ in people_glbs],
        "vehicles": [s for s, _ in vehicle_glbs],
        "props": [s for s, _ in prop_glbs],
    }
    with open(os.path.join(ASSETS_DIR, "mint_manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)
    print("Done! Saved mint_manifest.json")
    return 0


if __name__ == "__main__":
    sys.exit(main())
