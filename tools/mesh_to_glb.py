#!/usr/bin/env python3
"""Wrap a textured OBJ (mesh + UV + texture.png) into one GLB file.

TripoSR with --bake-texture writes `mesh.obj` and `texture.png`. Obj/glb
files made by its exporter are not a real GLB, so we build the GLB here.

Usage:
  python3 mesh_to_glb.py mesh.obj texture.png out.glb
"""

import os
import sys

import trimesh
from PIL import Image


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    obj, tex, dst = sys.argv[1:4]

    mesh = trimesh.load(obj, force="mesh", process=False)
    if len(mesh.faces) == 0:
        print("no faces in %s" % obj, file=sys.stderr)
        return 1

    uv = getattr(mesh.visual, "uv", None)
    if uv is None or len(uv) != len(mesh.vertices):
        print("no UV in %s, keep vertex colours instead" % obj, file=sys.stderr)
        return 1

    image = Image.open(tex).convert("RGB")
    material = trimesh.visual.material.PBRMaterial(
        baseColorTexture=image,
        metallicFactor=0.0,
        roughnessFactor=0.9,
    )
    mesh.visual = trimesh.visual.TextureVisuals(uv=uv, material=material)

    scene = trimesh.Scene()
    scene.add_geometry(mesh, geom_name="mesh", node_name="mesh")
    os.makedirs(os.path.dirname(os.path.abspath(dst)) or ".", exist_ok=True)
    scene.export(dst)
    print("wrote %s (%.1f KB, texture %dx%d)"
          % (dst, os.path.getsize(dst) / 1024.0, image.size[0], image.size[1]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
