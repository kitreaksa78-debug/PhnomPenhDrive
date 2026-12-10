#!/usr/bin/env python3
"""Fetch the Ubuntu packages needed for a software OpenGL (Mesa llvmpipe)
stack and unpack them into a private sysroot. No root needed."""
import os
import re
import subprocess
import sys
import urllib.request

LISTS = ["/tmp/aptlists/main", "/tmp/aptlists/universe"]
ROOT = "http://archive.ubuntu.com/ubuntu/"
DEST = "/tmp/debs"
SYSROOT = "/tmp/mesa"

ROOTS = ["libegl1", "libegl-mesa0", "libgles2", "libgl1-mesa-dri",
         "libglapi-mesa", "libgbm1", "libglvnd0"]

# Never take these from the sysroot: they must come from the host.
BASE = {"libc6", "libgcc-s1", "libstdc++6", "zlib1g", "libm6", "libselinux1",
        "libpcre2-8-0", "libattr1", "libacl1", "libcrypt1", "libtinfo6",
        "liblzma5", "libzstd1", "libbz2-1.0", "libcap2", "libuuid1"}


def parse(path, index):
    cur = {}
    with open(path, errors="replace") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                if "Package" in cur:
                    index[cur["Package"]] = cur
                cur = {}
                continue
            if line.startswith(" ") or ":" not in line:
                continue
            k, v = line.split(":", 1)
            cur[k.strip()] = v.strip()
    if "Package" in cur:
        index[cur["Package"]] = cur


def deps(entry):
    out = []
    for key in ("Pre-Depends", "Depends"):
        for clause in (entry.get(key) or "").split(","):
            clause = clause.strip()
            if not clause:
                continue
            alt = clause.split("|")[0].strip()
            name = re.split(r"[\s(]", alt)[0]
            if name:
                out.append(name)
    return out


def main():
    index = {}
    for path in LISTS:
        parse(path, index)
    print(f"{len(index)} packages indexed")

    have = set()
    todo = list(ROOTS)
    while todo:
        name = todo.pop()
        if name in have:
            continue
        entry = index.get(name)
        if entry is None:
            print(f"  (skip virtual/missing: {name})")
            continue
        have.add(name)
        if name in BASE:
            continue
        for d in deps(entry):
            if d not in have:
                todo.append(d)

    os.makedirs(DEST, exist_ok=True)
    os.makedirs(SYSROOT, exist_ok=True)
    total = 0
    for name in sorted(have):
        if name in BASE:
            continue
        entry = index[name]
        filename = entry["Filename"]
        local = os.path.join(DEST, os.path.basename(filename))
        if not os.path.exists(local):
            url = ROOT + filename
            try:
                urllib.request.urlretrieve(url, local)
            except Exception as e:
                print(f"  ! {name}: {e}")
                continue
        size = os.path.getsize(local)
        total += size
        print(f"  {name:28s} {size/1e6:6.2f} MB  {os.path.basename(filename)}")
        subprocess.run(["dpkg-deb", "-x", local, SYSROOT], check=False)
    print(f"downloaded {total/1e6:.1f} MB into {SYSROOT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
