#!/usr/bin/env python3
"""
Fetch real Phnom Penh building photographs from Wikimedia Commons, crop them to
facade textures, and write the engine's raw RGBA texture format (.pptex).

Every image is downloaded with its license and author recorded in CREDITS.md.
Only images the Commons API reports as free (CC / public domain) are accepted.

Usage:
    python3 tools/fetch_photos.py --out app/src/main/assets/tex
"""

import argparse
import io
import json
import os
import re
import struct
import sys
import time
import urllib.parse
import urllib.request

UA = "PhnomPenhDrive/1.0 (personal game asset fetch; contact: local)"
API = "https://commons.wikimedia.org/w/api.php"
FREE_OK = re.compile(r"(cc[ -]?by|cc0|public domain|pd-|attribution)", re.I)

# tile index -> (label, commons search terms, crop box in fractions of the image)
SLOTS = [
    (0, "shophouse A", "Phnom Penh street", (0.10, 0.22, 0.70, 0.92)),
    (1, "shophouse B", "Phnom Penh building", (0.20, 0.10, 0.80, 0.90)),
    (2, "mid-rise A", "Phnom Penh apartment building", (0.20, 0.10, 0.80, 0.90)),
    (3, "mid-rise B", "Phnom Penh office building", (0.18, 0.10, 0.82, 0.90)),
    (4, "glass tower A", "Vattanac Capital Phnom Penh", (0.25, 0.05, 0.75, 0.80)),
    (5, "glass tower B", "Phnom Penh skyscraper", (0.25, 0.05, 0.75, 0.85)),
    (6, "temple / palace", "Royal Palace Phnom Penh pavilion", (0.10, 0.10, 0.90, 0.90)),
    (7, "market", "Central Market Phnom Penh", (0.10, 0.10, 0.90, 0.95)),
]


def api(params):
    params.update(format="json")
    url = API + "?" + urllib.parse.urlencode(params)
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    for attempt in range(3):
        try:
            with urllib.request.urlopen(req, timeout=40) as r:
                return json.load(r)
        except Exception as e:
            if attempt == 2:
                raise
            time.sleep(2 + attempt * 2)


# Slots pinned to a specific Commons file after reviewing the search results.
EXACT = {
    0: ("File:2016 Phnom Penh, Centralny Urząd Pocztowy (03).jpg", (0.06, 0.26, 0.72, 0.96)),
    1: ("File:Colonial Villa on Street 108 Phnom Penh.jpg", (0.05, 0.22, 0.70, 0.98)),
    5: ("File:Canadia Tower.jpg", (0.20, 0.05, 0.80, 0.85)),
}


def fileinfo(title):
    d = api({"action": "query", "titles": title, "prop": "imageinfo",
             "iiprop": "url|size|extmetadata", "iiurlwidth": "1400"})
    for pg in (d.get("query", {}).get("pages", {}) or {}).values():
        ii = (pg.get("imageinfo") or [{}])[0]
        em = ii.get("extmetadata") or {}
        if not ii.get("thumburl"):
            return None
        return {
            "title": pg["title"],
            "lic": (em.get("LicenseShortName", {}).get("value") or "").strip(),
            "artist": re.sub(r"<[^>]+>", "", em.get("Artist", {}).get("value") or "").strip() or "unknown",
            "thumb": ii["thumburl"],
            "page": ii.get("descriptionurl") or "",
            "w": ii.get("width") or 0, "h": ii.get("height") or 0,
        }
    return None


def search(term, limit=12):
    d = api({
        "action": "query", "generator": "search", "gsrsearch": term,
        "gsrnamespace": "6", "gsrlimit": str(limit), "prop": "imageinfo",
        "iiprop": "url|size|extmetadata", "iiurlwidth": "1400",
    })
    pages = list((d.get("query", {}).get("pages", {}) or {}).values())
    pages.sort(key=lambda p: p.get("index", 999))
    out = []
    for pg in pages:
        ii = (pg.get("imageinfo") or [{}])[0]
        em = ii.get("extmetadata") or {}
        lic = (em.get("LicenseShortName", {}).get("value") or "").strip()
        artist = re.sub(r"<[^>]+>", "", em.get("Artist", {}).get("value") or "").strip()
        w, h = ii.get("width") or 0, ii.get("height") or 0
        if not ii.get("thumburl"):
            continue
        if not FREE_OK.search(lic):
            continue
        if w < 800 or h < 480 or w < h * 0.75:     # skip portraits / tiny files
            continue
        out.append({
            "title": pg["title"], "lic": lic, "artist": artist or "unknown",
            "thumb": ii["thumburl"], "page": ii.get("descriptionurl") or "",
            "w": w, "h": h,
        })
    return out


def download(url):
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=90) as r:
        return r.read()


def write_pptex(path, img):
    """Raw RGBA8 little-endian: magic, u16 w, u16 h, u8 channels, u8 pad, pixels."""
    img = img.convert("RGBA")
    w, h = img.size
    data = img.tobytes()
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", w, h, 4, 0))
        f.write(data)
    return w, h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="app/src/main/assets/tex")
    ap.add_argument("--size", type=int, default=512)
    ap.add_argument("--credits", default="app/src/main/assets/CREDITS.txt")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    from PIL import Image

    credits = ["Phnom Penh Drive — photo credits", "=" * 40,
               "Building facade photographs from Wikimedia Commons, ",
               "used under the license stated for each file below.",
               "Map data (c) OpenStreetMap contributors, ODbL 1.0.", ""]
    used = set()
    failures = []

    for idx, label, term, crop in SLOTS:
        picked = None
        if idx in EXACT:
            title, crop = EXACT[idx]
            cand = fileinfo(title)
            if cand and FREE_OK.search(cand["lic"]):
                try:
                    img = Image.open(io.BytesIO(download(cand["thumb"])))
                    img.load()
                    picked = (cand, img)
                except Exception as e:
                    print(f"  ! pinned {title}: {e}")
        for cand in ([] if picked else search(term)):
            if cand["title"] in used:
                continue
            try:
                raw = download(cand["thumb"])
                img = Image.open(io.BytesIO(raw))
                img.load()
                picked = (cand, img)
                break
            except Exception as e:
                print(f"  ! {cand['title']}: {e}")
        if not picked:
            failures.append((idx, label, term))
            print(f"[{idx}] {label}: NO CANDIDATE ({term})")
            continue
        cand, img = picked
        used.add(cand["title"])
        W, H = img.size
        box = (int(W * crop[0]), int(H * crop[1]), int(W * crop[2]), int(H * crop[3]))
        facade = img.crop(box).resize((a.size, a.size), Image.LANCZOS)
        path = os.path.join(a.out, f"facade{idx}.pptex")
        w, h = write_pptex(path, facade)
        png = os.path.join("/tmp", f"facade{idx}.png")
        facade.save(png)
        print(f"[{idx}] {label}: {cand['title']} ({cand['lic']}) -> {path} {w}x{h}")
        credits.append(f"[{idx}] {label}")
        credits.append(f"    file:    {cand['title']}")
        credits.append(f"    author:  {cand['artist']}")
        credits.append(f"    license: {cand['lic']}")
        credits.append(f"    source:  {cand['page']}")
        credits.append("")

    with open(a.credits, "w", encoding="utf-8") as f:
        f.write("\n".join(credits))

    if failures:
        print("MISSING SLOTS:", failures)
        return 1
    print("all facade slots written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
