#!/usr/bin/env python3
"""Fetch CC0 1K PBR textures from ambientCG and convert to 512x512 PNGs.

Falls back gracefully to the bundled PNG textures if offline or rate-limited.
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


JOBS = [
    {
        "id": "Asphalt012",
        "url": "https://ambientcg.com/get?file=Asphalt012_1K-JPG.zip",
        "maps": [
            ("_Color.jpg", "asphalt_albedo.png", 512, None),
            ("_NormalGL.jpg", "asphalt_normal.png", 512, None),
        ],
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
        except Exception as exc:
            print(f"  WARN: failed to fetch {job['id']}: {exc}; keeping bundled fallback.",
                  file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
