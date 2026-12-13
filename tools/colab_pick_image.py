#!/usr/bin/env python3
"""Find the photo for the 3D job and write its path to a file.

Order:
  1. PP_IMAGE, if it is set.
  2. A photo already in /content (for example one you dragged into Colab).
  3. A Colab upload box, which opens in the browser.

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


def ask_colab():
    try:
        from google.colab import files
    except Exception:
        return []
    print("Upload your photo now (Choose Files).", file=sys.stderr, flush=True)
    uploaded = files.upload()
    return [os.path.abspath(name) for name in uploaded]


def main():
    target = sys.argv[1]
    only = os.environ.get("PP_IMAGE")
    picks = [os.path.abspath(only)] if only else (existing() or ask_colab())
    picks = [p for p in picks if os.path.isfile(p) and os.path.getsize(p) > 2000]
    if not picks:
        print("no photo found. Upload one, or set PP_IMAGE=/content/photo.jpg",
              file=sys.stderr)
        return 1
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
