#!/usr/bin/env python3
"""Convert a mint.gg car GLB (CC0) into the engine's own mesh + texture files.

The GLB is a single mesh with POSITION / NORMAL / TEXCOORD_0, u16 or u32
indices, and three JPEG maps (diffuse, ORM, normal). We unpack it offline so
the phone never needs a glTF parser or a JPEG decoder.

Output, per model name:
  models/<name>.ppmesh      header + vertices (pos3 nrm3 uv2) + u32 indices
  models/<name>_alb.pptex   base colour
  models/<name>_orm.pptex   AO / roughness / metallic (RGB)
  models/<name>_nrm.pptex   tangent-space normal

Usage:
  python3 tools/import_gltf_car.py --glb /tmp/sport.glb --name sport \
      --out app/src/main/assets/models
"""

import argparse
import io
import json
import os
import struct

from PIL import Image

COMP = {5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2), 5123: ("H", 2),
        5125: ("I", 4), 5126: ("f", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def parse_glb(path):
    data = open(path, "rb").read()
    magic, version, length = struct.unpack("<III", data[:12])
    if magic != 0x46546C67:
        raise ValueError("not a GLB file")
    off = 12
    js = None
    blob = b""
    while off < length:
        clen, ctype = struct.unpack("<II", data[off:off + 8])
        off += 8
        chunk = data[off:off + clen]
        off += clen
        if ctype == 0x4E4F534A:
            js = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            blob = chunk
    return js, blob


def read_accessor(js, blob, index):
    acc = js["accessors"][index]
    bv = js["bufferViews"][acc["bufferView"]]
    fmt, size = COMP[acc["componentType"]]
    n = NCOMP[acc["type"]]
    count = acc["count"]
    stride = bv.get("byteStride", size * n)
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    out = []
    for i in range(count):
        o = base + i * stride
        out.append(struct.unpack_from("<" + fmt * n, blob, o))
    return out


def read_image(js, blob, image_index):
    img = js["images"][image_index]
    bv = js["bufferViews"][img["bufferView"]]
    base = bv.get("byteOffset", 0)
    raw = blob[base:base + bv["byteLength"]]
    return Image.open(io.BytesIO(raw)).convert("RGB")


def write_pptex(img, path, size=512):
    # No vertical flip: glTF texture coordinates start at the top-left, and the
    # engine samples the first row of the file at v = 0.
    img = img.resize((size, size), Image.LANCZOS)
    rgba = img.convert("RGBA")
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", size, size, 4, 0))
        f.write(rgba.tobytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--glb", required=True)
    ap.add_argument("--name", required=True)
    ap.add_argument("--out", default="app/src/main/assets/models")
    ap.add_argument("--scale", type=float, default=1.0)
    args = ap.parse_args()

    js, blob = parse_glb(args.glb)
    prim = js["meshes"][0]["primitives"][0]
    pos = read_accessor(js, blob, prim["attributes"]["POSITION"])
    nrm = read_accessor(js, blob, prim["attributes"]["NORMAL"])
    uv = read_accessor(js, blob, prim["attributes"]["TEXCOORD_0"])
    idx = [i[0] for i in read_accessor(js, blob, prim["indices"])]

    xs = [p[0] for p in pos]
    ys = [p[1] for p in pos]
    zs = [p[2] for p in pos]
    print(f"{args.name}: {len(pos)} verts, {len(idx) // 3} tris, "
          f"bbox x {max(xs)-min(xs):.2f} y {max(ys)-min(ys):.2f} "
          f"z {max(zs)-min(zs):.2f}")

    os.makedirs(args.out, exist_ok=True)
    mesh_path = os.path.join(args.out, args.name + ".ppmesh")
    s = args.scale
    with open(mesh_path, "wb") as f:
        f.write(b"PPME0001")
        f.write(struct.pack("<II", len(pos), len(idx)))
        for i in range(len(pos)):
            p, n, t = pos[i], nrm[i], uv[i]
            f.write(struct.pack("<8f", p[0] * s, p[1] * s, p[2] * s,
                                n[0], n[1], n[2], t[0], t[1]))
        for i in idx:
            f.write(struct.pack("<I", i))

    mat = js["materials"][0]["pbrMetallicRoughness"]
    maps = {
        "_alb": mat["baseColorTexture"]["index"],
        "_orm": mat["metallicRoughnessTexture"]["index"],
        "_nrm": js["materials"][0]["normalTexture"]["index"],
    }
    for suffix, tex_index in maps.items():
        img_index = js["textures"][tex_index]["source"]
        img = read_image(js, blob, img_index)
        path = os.path.join(args.out, args.name + suffix + ".pptex")
        write_pptex(img, path)
        print(f"  {path} ({os.path.getsize(path) // 1024} KB)")
    print(f"  {mesh_path} ({os.path.getsize(mesh_path) // 1024} KB)")


if __name__ == "__main__":
    main()
