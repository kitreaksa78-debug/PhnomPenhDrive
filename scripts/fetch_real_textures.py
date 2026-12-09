#!/usr/bin/env python3
"""Fetch CC0 1K PBR textures from ambientCG and convert to 512x512 PNGs.

Extracts Albedo, NormalGL, Roughness, and Ambient Occlusion maps into
app/src/main/assets/tex/ (including packed pbr_surface.png: R=Rough, G=Metal, B=AO).
Falls back gracefully to bundled PNG textures if offline or rate-limited.
"""
import io
import os
import sys
import urllib.request
import zipfile

try:
    from PIL import Image, ImageEnhance
except ImportError:
    print("Pillow not installed; keeping bundled PNG textures.", file=sys.stderr)
    sys.exit(0)

TEX_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                       "app", "src", "main", "assets", "tex")
os.makedirs(TEX_DIR, exist_ok=True)

HEADERS = {"User-Agent": "PhnomPenhDrive-Build/1.0 (+https://github.com)"}


def download_zip(url: str, timeout: int = 45) -> bytes:
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read()


def find_member(zf: zipfile.ZipFile, suffix: str) -> str | None:
    for name in zf.namelist():
        if name.lower().endswith(suffix.lower()) and not name.startswith("__MACOSX"):
            return name
    return None


def save_png(raw_bytes: bytes, out_name: str, size: int = 512,
             tint: tuple[float, float, float] | None = None) -> None:
    img = Image.open(io.BytesIO(raw_bytes)).convert("RGB")
    if img.size != (size, size):
        img = img.resize((size, size), Image.Resampling.LANCZOS)
    if tint is not None:
        r, g, b = img.split()
        r = r.point(lambda v: min(255, int(v * tint[0])))
        g = g.point(lambda v: min(255, int(v * tint[1])))
        b = b.point(lambda v: min(255, int(v * tint[2])))
        img = Image.merge("RGB", (r, g, b))
        img = ImageEnhance.Contrast(img).enhance(1.08)
    out_path = os.path.join(TEX_DIR, out_name)
    img.save(out_path, format="PNG", optimize=True)
    print(f"Saved {out_name} ({os.path.getsize(out_path)} bytes)")


def save_pbr_surface(rough_bytes: bytes | None, ao_bytes: bytes | None, size: int = 512) -> None:
    if rough_bytes is None and ao_bytes is None:
        return
    if rough_bytes is not None:
        r_img = Image.open(io.BytesIO(rough_bytes)).convert("L").resize((size, size), Image.Resampling.LANCZOS)
    else:
        r_img = Image.new("L", (size, size), 210)
    g_img = Image.new("L", (size, size), 0)  # Metallic=0 for dielectric asphalt/stone
    if ao_bytes is not None:
        b_img = Image.open(io.BytesIO(ao_bytes)).convert("L").resize((size, size), Image.Resampling.LANCZOS)
    else:
        b_img = Image.new("L", (size, size), 235)
    surf = Image.merge("RGB", (r_img, g_img, b_img))
    out_path = os.path.join(TEX_DIR, "pbr_surface.png")
    surf.save(out_path, format="PNG", optimize=True)
    print(f"Saved pbr_surface.png ({os.path.getsize(out_path)} bytes)")


JOBS = [
    {
        "id": "Asphalt012",
        "url": "https://ambientcg.com/get?file=Asphalt012_1K-JPG.zip",
        "maps": [
            ("_Color.jpg", "asphalt_albedo.png", 512, None),
            ("_NormalGL.jpg", "asphalt_normal.png", 512, None),
        ],
        "pack_surface": True,
    },
    {
        "id": "Grass001",
        "url": "https://ambientcg.com/get?file=Grass001_1K-JPG.zip",
        "maps": [
            ("_Color.jpg", "grass_albedo.png", 512, (0.95, 1.02, 0.90)),
        ],
    },
    {
        "id": "Concrete012",
        "url": "https://ambientcg.com/get?file=Concrete012_1K-JPG.zip",
        "maps": [
            ("_Color.jpg", "monument_stone_albedo.png", 512, (1.10, 0.94, 0.84)),
        ],
    },
    {
        "id": "Facade005",
        "url": "https://ambientcg.com/get?file=Facade005_1K-JPG.zip",
        "maps": [
            ("_Color.jpg", "glass_facade_albedo.png", 512, None),
        ],
    },
]


def main() -> int:
    for job in JOBS:
        print(f"Fetching {job['id']} from {job['url']} ...")
        try:
            data = download_zip(job["url"])
            with zipfile.ZipFile(io.BytesIO(data)) as zf:
                for suffix, out_name, size, tint in job["maps"]:
                    member = find_member(zf, suffix)
                    if not member:
                        print(f"  WARN: {suffix} not found in {job['id']}.zip", file=sys.stderr)
                        continue
                    save_png(zf.read(member), out_name, size=size, tint=tint)
                if job.get("pack_surface"):
                    rm = find_member(zf, "_Roughness.jpg")
                    am = find_member(zf, "_AmbientOcclusion.jpg")
                    save_pbr_surface(zf.read(rm) if rm else None,
                                     zf.read(am) if am else None, size=512)
        except Exception as exc:
            print(f"  WARN: failed to fetch {job['id']}: {exc}; keeping bundled fallback.",
                  file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
