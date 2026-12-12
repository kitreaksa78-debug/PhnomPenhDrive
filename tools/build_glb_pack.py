#!/usr/bin/env python3
"""Cook the downloaded CC0 GLBs into the engine's own mesh and texture files.

Input:  assets_src/cc0/manifest.json + the .glb files next to it
        (written by tools/fetch_cc0_glb.py)
Output: app/src/main/assets/models/city/
          <name>.ppmesh      header + vertices (pos3 nrm3 uv2) + u32 indices
          <name>_alb.pptex   base colour
          <name>_orm.pptex   AO / roughness / metallic (RGB)
          <name>_nrm.pptex   tangent-space normal
          manifest.txt       "<name> <kind>" per line, read by the C++ engine

Why cook instead of shipping the GLB: the APK has no glTF or JPEG decoder.
Cooking on the build machine gives the phone a flat buffer it can upload with
one glBufferData call, which is how large mobile games ship their art.

Usage:
  python3 tools/build_glb_pack.py
  python3 tools/build_glb_pack.py --tex 128 --out /tmp/city
"""

import argparse
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = os.path.join(ROOT, "assets_src", "cc0")
# Second build-time source: Poly Haven street models (tools/fetch_polyhaven.py).
PH_DIR = os.path.join(ROOT, "assets_src", "polyhaven")
OUT_DIR = os.path.join(ROOT, "app", "src", "main", "assets", "models", "city")

COMP = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def parse_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, version, length = struct.unpack("<III", data[:12])
    if magic != 0x46546C67:
        raise ValueError("%s is not a GLB file" % path)
    off = 12
    js, blob = None, b""
    while off + 8 <= length:
        clen, ctype = struct.unpack("<II", data[off:off + 8])
        off += 8
        chunk = data[off:off + clen]
        off += clen
        if ctype == 0x4E4F534A:
            js = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            blob = chunk
    if js is None:
        raise ValueError("%s has no JSON chunk" % path)
    return js, blob


def read_accessor(js, blob, index):
    acc = js["accessors"][index]
    n = NCOMP[acc["type"]]
    fmt = COMP[acc["componentType"]]
    count = acc["count"]
    dtype = np.dtype("<" + fmt)
    if "bufferView" in acc:
        bv = js["bufferViews"][acc["bufferView"]]
        base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        stride = bv.get("byteStride") or (dtype.itemsize * n)
        if stride == dtype.itemsize * n:
            arr = np.frombuffer(blob, dtype=dtype, count=count * n, offset=base)
            arr = arr.reshape(count, n)
        else:
            arr = np.empty((count, n), dtype=dtype)
            for i in range(count):
                arr[i] = np.frombuffer(blob, dtype=dtype, count=n,
                                       offset=base + i * stride)
    else:
        arr = np.zeros((count, n), dtype=dtype)
    return np.array(arr, dtype=np.float64 if fmt == "f" else np.int64)


def node_matrix(node):
    m = np.eye(4)
    if "matrix" in node:
        m = np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
        return m
    tr = np.eye(4)
    if "translation" in node:
        tr[:3, 3] = node["translation"]
    rot = np.eye(4)
    if "rotation" in node:
        x, y, z, w = node["rotation"]
        rot[:3, :3] = [
            [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
        ]
    sc = np.eye(4)
    if "scale" in node:
        sc[0, 0], sc[1, 1], sc[2, 2] = node["scale"]
    return tr @ rot @ sc


def collect(js, blob):
    """Flatten the whole scene into one vertex/index pair, first material."""
    nodes = js.get("nodes") or []
    scene_index = js.get("scene", 0)
    scenes = js.get("scenes") or [{"nodes": list(range(len(nodes)))}]
    roots = scenes[scene_index].get("nodes") or list(range(len(nodes)))

    pos_all, nrm_all, uv_all, idx_all = [], [], [], []
    offset = 0
    material = 0
    visited = set()

    def add_mesh(mesh_index, world):
        nonlocal offset, material
        mesh = js["meshes"][mesh_index]
        for prim in mesh.get("primitives", []):
            if prim.get("mode", 4) != 4:
                continue      # triangles only; strips are rare in this catalogue
            attrs = prim.get("attributes") or {}
            if "POSITION" not in attrs:
                continue
            pos = read_accessor(js, blob, attrs["POSITION"])
            if "indices" in prim:
                idx = read_accessor(js, blob, prim["indices"]).reshape(-1)
            else:
                idx = np.arange(len(pos), dtype=np.int64)
            nrm = (read_accessor(js, blob, attrs["NORMAL"])
                   if "NORMAL" in attrs else None)
            uv = (read_accessor(js, blob, attrs["TEXCOORD_0"])
                  if "TEXCOORD_0" in attrs else None)

            # World transform of this node, then a normal matrix for lighting.
            m3 = world[:3, :3]
            pos = pos @ m3.T + world[:3, 3]
            if nrm is not None:
                inv = np.linalg.pinv(m3)
                nrm = nrm @ inv.T
                ln = np.linalg.norm(nrm, axis=1)
                ln[ln < 1e-8] = 1.0
                nrm = nrm / ln[:, None]
            else:
                nrm = vertex_normals(pos, idx)
            if uv is None:
                uv = np.zeros((len(pos), 2))
            if "material" in prim:
                material = prim["material"]

            pos_all.append(pos.astype(np.float32))
            nrm_all.append(nrm.astype(np.float32))
            uv_all.append(uv[:, :2].astype(np.float32))
            idx_all.append(idx.astype(np.int64) + offset)
            offset += len(pos)

    def walk(node_index, parent):
        if node_index in visited:
            return
        visited.add(node_index)
        node = nodes[node_index]
        world = parent @ node_matrix(node)
        if "mesh" in node:
            add_mesh(node["mesh"], world)
        for child in node.get("children") or []:
            walk(child, world)

    for root in roots:
        walk(root, np.eye(4))
    if not pos_all:
        return None
    pos = np.concatenate(pos_all)
    nrm = np.concatenate(nrm_all)
    uv = np.concatenate(uv_all)
    idx = np.concatenate(idx_all)
    if idx.max() >= len(pos):
        raise ValueError("index out of range")
    return pos, nrm, uv, idx, material


def vertex_normals(pos, idx):
    n = np.zeros_like(pos)
    tri = idx.reshape(-1, 3)
    a, b, c = pos[tri[:, 0]], pos[tri[:, 1]], pos[tri[:, 2]]
    fn = np.cross(b - a, c - a)
    for k in range(3):
        np.add.at(n, tri[:, k], fn)
    ln = np.linalg.norm(n, axis=1)
    ln[ln < 1e-8] = 1.0
    return n / ln[:, None]


def image_of(js, blob, tex_index):
    tex = js["textures"][tex_index]
    if "source" not in tex:
        return None
    img = js["images"][tex["source"]]
    if "bufferView" in img:
        bv = js["bufferViews"][img["bufferView"]]
        base = bv.get("byteOffset", 0)
        raw = blob[base:base + bv["byteLength"]]
    elif img.get("uri", "").startswith("data:"):
        import base64
        raw = base64.b64decode(img["uri"].split(",", 1)[1])
    else:
        return None
    try:
        return Image.open(io.BytesIO(raw)).convert("RGB")
    except Exception:
        return None


def solid(size, rgb):
    # A flat colour needs no more than a few texels; the engine mipmaps it.
    return Image.new("RGB", (8, 8), rgb)


def write_pptex(img, path, size):
    img = img.resize((size, size), Image.LANCZOS).convert("RGBA")
    with open(path, "wb") as f:
        f.write(b"PPTX0001")
        f.write(struct.pack("<HHBB", size, size, 4, 0))
        f.write(img.tobytes())


def mesh_colour(alb, uv):
    """Mean and spread of the albedo colour the mesh actually samples."""
    img = alb.convert("RGB")
    w, h = img.size
    px = img.load()
    n = len(uv)
    step = max(1, n // 3000)
    cols = []
    for i in range(0, n, step):
        u = int(uv[i, 0] * w) % w
        v = int(uv[i, 1] * h) % h
        cols.append(px[u, v])
    arr = np.asarray(cols, dtype=np.float32)
    return float(arr.mean()), float(arr.std())


def material_maps(js, blob, material_index, tex_size):
    """Return (albedo, orm, normal) images for the model's first material."""
    mats = js.get("materials") or [{}]
    mat = mats[material_index] if material_index < len(mats) else {}
    pbr = mat.get("pbrMetallicRoughness") or {}

    alb = None
    if "baseColorTexture" in pbr:
        alb = image_of(js, blob, pbr["baseColorTexture"]["index"])
    if alb is None:
        f = pbr.get("baseColorFactor") or [1, 1, 1, 1]
        # glTF factors are linear; the engine treats albedo as sRGB-ish, close
        # enough for the light greys of a building.
        rgb = tuple(int(max(0.0, min(1.0, v)) * 255 + 0.5) for v in f[:3])
        alb = solid(tex_size, rgb)

    orm = None
    if "metallicRoughnessTexture" in pbr:
        orm = image_of(js, blob, pbr["metallicRoughnessTexture"]["index"])
    if orm is None:
        rough = pbr.get("roughnessFactor", 1.0)
        metal = pbr.get("metallicFactor", 0.0)
        orm = solid(tex_size, (255, int(max(0, min(1, rough)) * 255),
                               int(max(0, min(1, metal)) * 255)))

    nrm = None
    if "normalTexture" in mat:
        nrm = image_of(js, blob, mat["normalTexture"]["index"])
    if nrm is None:
        nrm = solid(tex_size, (128, 128, 255))
    return alb, orm, nrm


def cook(record, out_dir, tex_size):
    src = os.path.join(record.get("dir") or SRC_DIR, record["file"])
    js, blob = parse_glb(src)
    got = collect(js, blob)
    if got is None:
        raise ValueError("%s has no triangle mesh" % src)
    pos, nrm, uv, idx, material = got
    if len(pos) > 65535 * 4:
        raise ValueError("%s has too many vertices (%d)" % (src, len(pos)))

    kind = record["kind"]
    is_vehicle = kind in ("car", "bike")
    if is_vehicle:
        name = "veh_%s" % record["slug"]
    elif kind in ("tree", "palm"):
        name = "tree_%s" % record["slug"]
    elif kind == "prop":
        name = "prop_%s" % record["slug"]
    else:
        name = "city_%s_%s" % (kind, record["slug"])

    lo, hi = pos.min(axis=0), pos.max(axis=0)
    if is_vehicle and (hi[0] - lo[0]) > (hi[2] - lo[2]):
        # Vehicles must face +Z, which is how the engine turns them along the
        # road. Rotate the model when its longest side runs east-west.
        x = pos[:, 0].copy()
        pos[:, 0] = pos[:, 2]
        pos[:, 2] = -x
        nx = nrm[:, 0].copy()
        nrm[:, 0] = nrm[:, 2]
        nrm[:, 2] = -nx
        lo, hi = pos.min(axis=0), pos.max(axis=0)

    # Put the model on the ground and centre its footprint on the origin, so
    # the game can drop it straight onto a building polygon.
    pos = pos.copy()
    pos[:, 0] -= (lo[0] + hi[0]) * 0.5
    pos[:, 2] -= (lo[2] + hi[2]) * 0.5
    pos[:, 1] -= lo[1]
    hi = pos.max(axis=0)
    mesh_path = os.path.join(out_dir, name + ".ppmesh")
    with open(mesh_path, "wb") as f:
        f.write(b"PPME0001")
        f.write(struct.pack("<II", len(pos), len(idx)))
        v = np.concatenate([pos, nrm, uv], axis=1).astype("<f4")
        f.write(v.tobytes())
        f.write(idx.astype("<u4").tobytes())

    alb, orm, nrm_img = material_maps(js, blob, material, tex_size)
    if not is_vehicle:
        mean, spread = mesh_colour(alb, uv)
        if mean > 214.0 and spread < 22.0:
            # White cardboard massing models ("house model for school project")
            # read as blank boxes in the game, so leave them out.
            print("  skip %-46s untextured white mesh" % name)
            for suffix in ('.ppmesh', '_alb.pptex', '_orm.pptex', '_nrm.pptex'):
                p = os.path.join(out_dir, name + suffix)
                if os.path.exists(p):
                    os.remove(p)
            raise ValueError("untextured white mesh")
    write_pptex(alb, os.path.join(out_dir, name + "_alb.pptex"), tex_size)
    write_pptex(orm, os.path.join(out_dir, name + "_orm.pptex"), tex_size)
    write_pptex(nrm_img, os.path.join(out_dir, name + "_nrm.pptex"), tex_size)

    span = hi - lo
    print("  %-46s %6d tris  %.1f x %.1f x %.1f m (mesh units)" %
          (name, len(idx) // 3, span[0], span[1], span[2]))
    return name, kind, float(span[0]), float(hi[1]), float(span[2])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tex", type=int, default=256, help="texture edge in pixels")
    ap.add_argument("--out", default=OUT_DIR)
    args = ap.parse_args()

    # Both build-time sources: mint.gg buildings and Poly Haven street models.
    records = []
    for src_dir, tool in ((SRC_DIR, "tools/fetch_cc0_glb.py"),
                          (PH_DIR, "tools/fetch_polyhaven.py")):
        manifest_path = os.path.join(src_dir, "manifest.json")
        if not os.path.exists(manifest_path):
            if src_dir == SRC_DIR:
                print("ERROR: %s missing; run %s first" % (manifest_path, tool),
                      file=sys.stderr)
                return 1
            print("note: no Poly Haven models (%s); run %s to add them" %
                  (manifest_path, tool))
            continue
        with open(manifest_path, "r", encoding="utf-8") as f:
            src = json.load(f)
        for rec in src.get("models") or []:
            rec["dir"] = src_dir
            records.append(rec)
    if not records:
        print("ERROR: the download manifest lists no model", file=sys.stderr)
        return 1

    os.makedirs(args.out, exist_ok=True)
    print("cooking %d CC0 GLB models into %s" % (len(records), args.out))
    lines = []
    cars = []
    for rec in records:
        try:
            name, kind, sx, sy, sz = cook(rec, args.out, args.tex)
        except Exception as exc:
            print("  FAILED %s: %s" % (rec.get("slug"), exc), file=sys.stderr)
            continue
        if kind in ("car", "bike"):
            cars.append("%s %.2f\n" % (name, rec.get("length") or 4.5))
        else:
            # The size on the manifest lets the engine place a model without
            # loading its mesh: buildings and trees stream in near the camera.
            # The optional 6th field is the real height in metres, so a 6 m
            # street lamp is not shrunk to the 1 m of a bin.
            line = "%s %s %.3f %.3f %.3f" % (name, kind, sx, sy, sz)
            if rec.get("targetH"):
                line += " %.2f" % float(rec["targetH"])
            lines.append(line)
    if not lines and not cars:
        print("ERROR: no model was cooked", file=sys.stderr)
        return 1

    with open(os.path.join(args.out, "manifest.txt"), "w", encoding="utf-8") as f:
        f.write("# name kind   (cooked from CC0 GLB by tools/build_glb_pack.py)\n")
        for line in lines:
            f.write(line + "\n")
    with open(os.path.join(args.out, "cars.txt"), "w", encoding="utf-8") as f:
        f.write("# name length_m   (real cars and motorbikes from the CC0 catalogue)\n")
        f.writelines(cars)

    total = sum(os.path.getsize(os.path.join(args.out, n))
                for n in os.listdir(args.out))
    print("wrote %d buildings, %d vehicles, %.1f MB total" %
          (len(lines), len(cars), total / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
