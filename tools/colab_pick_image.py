#!/usr/bin/env python3
"""Find the photo for the 3D job and write its path to a file.

Order:
  1. PP_IMAGE, if it is set (a path, or an http(s) link to a photo).
  2. A photo already in /content (for example one you dragged into Colab).
  3. A Colab upload box, which opens in the browser.

The upload box does not work in the mobile Colab app. There we stop with a
short message that says what to do instead of a Python error.

Usage: python3 tools/colab_pick_image.py /content/out/input.path
"""

import glob
import os
import sys

EXTS = ("*.jpg", "*.jpeg", "*.png", "*.webp")
COUNT = int(os.environ.get("PP_IMAGES", "1"))


def existing():
    found = []
    for pat in EXTS:
        for path in sorted(glob.glob(os.path.join("/content", pat))):
            if path.startswith(("/content/out", "/content/TripoSR")):
                continue
            if os.path.getsize(path) > 2000:
                found.append(os.path.abspath(path))
    return found


def download(url, folder="/content"):
    """Fetch a photo from a link and return its local path."""
    import urllib.request
    name = os.path.basename(url.split("?")[0]) or "photo.jpg"
    if not os.path.splitext(name)[1]:
        name += ".jpg"
    dst = os.path.join(folder, "pp_" + name)
    os.makedirs(folder, exist_ok=True)
    with urllib.request.urlopen(url, timeout=60) as res, open(dst, "wb") as fh:
        fh.write(res.read())
    return os.path.abspath(dst)


def ask_colab():
    try:
        from google.colab import files
    except Exception:
        return []
    print("Upload your photo now (Choose Files).", file=sys.stderr, flush=True)
    try:
        uploaded = files.upload()
    except Exception as exc:
        print("the upload box did not open: %s" % exc, file=sys.stderr)
        print("On a phone, open Colab in desktop mode, or put the photo in the "
              "Files panel on the left, then run the cell again.", file=sys.stderr)
        return []
    return [os.path.abspath(name) for name in uploaded
            if os.path.isfile(name) and os.path.getsize(name) > 2000]


def main():
    target = sys.argv[1]
    only = os.environ.get("PP_IMAGE")
    if only and only.startswith(("http://", "https://")):
        only = download(only)
    picks = [os.path.abspath(only)] if only else (existing() or ask_colab())
    picks = [p for p in picks if os.path.isfile(p) and os.path.getsize(p) > 2000]
    if not picks:
        print("no photo found. Upload one, or set PP_IMAGE=/content/photo.jpg",
              file=sys.stderr)
        return 2
    picks = picks[:COUNT]
    os.makedirs(os.path.dirname(os.path.abspath(target)), exist_ok=True)
    with open(target, "w") as fh:
        fh.write("\n".join(picks) + "\n")
    for path in picks:
        print("photo: %s (%.1f KB)" % (path, os.path.getsize(path) / 1024.0),
              file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
