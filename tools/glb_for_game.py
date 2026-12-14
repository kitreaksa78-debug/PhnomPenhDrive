#!/usr/bin/env python3
"""Make a GLB from TripoSR ready to drop into a game engine.

What it does:
  * turns a Z-up model (TripoSR writes Z-up) so that up is +Y, the way game
    engines expect -- without this the model lies on its back in the game;
  * puts the model on the ground: bottom at y = 0, centre of the footprint at
    x = 0 and z = 0 (so it does not float or sit off to one side);
  * scales it to a real size you pick (default 1 metre on the longest side);
  * keeps the baked texture / vertex colours;
  * writes one clean .glb file.

Usage:
  python3 glb_for_game.py in.glb out.glb --size 1.0 [--up z|y]
"""

import argparse
import os
import sys

import numpy as np
import trimesh


def load_geoms(path):
    """Load every mesh in the file, without trimesh changing the data."""
    scene = trimesh.load(path, force="scene", process=False)
    if hasattr(scene, "geometry"):
        geoms = [g for g in scene.geometry.values() if len(g.faces) > 0]
    else:
        geoms = [scene] if len(getattr(scene, "faces", [])) > 0 else []
    return geoms


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--size", type=float, default=1.0,
                    help="length of the longest side in metres (0 = no scaling)")
    ap.add_argument("--up", choices=["z", "y"], default="z",
                    help="up axis of the input model (TripoSR: z, most GLB: y)")
    args = ap.parse_args()

    if not os.path.isfile(args.src):
        print("no such file: %s" % args.src, file=sys.stderr)
        return 1

    geoms = load_geoms(args.src)
    if not geoms:
        print("no mesh inside %s" % args.src, file=sys.stderr)
        return 1

    if args.up == "z":
        # Z-up -> Y-up: turn -90 degrees around X (and keep the winding right)
        rot = trimesh.transformations.rotation_matrix(-np.pi / 2.0, [1, 0, 0])
        for g in geoms:
            g.apply_transform(rot)

    lo = np.array([np.inf, np.inf, np.inf])
    hi = np.array([-np.inf, -np.inf, -np.inf])
    for g in geoms:
        b = g.bounds
        lo = np.minimum(lo, b[0])
        hi = np.maximum(hi, b[1])
    extent = hi - lo
    longest = float(extent.max())

    mat = np.eye(4)
    if args.size > 0 and longest > 0:
        s = args.size / longest
        mat[:3, :3] *= s
        extent = extent * s
    # centre of the footprint on the origin, bottom on the ground
    shift = np.array([-(lo[0] + hi[0]) / 2.0, -lo[1], -(lo[2] + hi[2]) / 2.0])
    if args.size > 0 and longest > 0:
        shift = shift * s
    mat[:3, 3] = shift

    for g in geoms:
        g.apply_transform(mat)

    scene = trimesh.Scene()
    for i, g in enumerate(geoms):
        scene.add_geometry(g, geom_name="mesh_%d" % i, node_name="mesh_%d" % i)

    os.makedirs(os.path.dirname(os.path.abspath(args.dst)) or ".", exist_ok=True)
    scene.export(args.dst)

    lo = np.array([np.inf, np.inf, np.inf])
    hi = np.array([-np.inf, -np.inf, -np.inf])
    tris = 0
    verts = 0
    for g in geoms:
        lo = np.minimum(lo, g.bounds[0])
        hi = np.maximum(hi, g.bounds[1])
        tris += len(g.faces)
        verts += len(g.vertices)
    size = os.path.getsize(args.dst)
    print("wrote %s (%.1f KB)" % (args.dst, size / 1024.0))
    print("  %d vertices, %d triangles" % (verts, tris))
    print("  size %.3f x %.3f x %.3f m" % tuple(hi - lo))
    print("  bottom at y = %.3f, centre at x = %.3f, z = %.3f"
          % (lo[1], (lo[0] + hi[0]) / 2.0, (lo[2] + hi[2]) / 2.0))
    print("  up axis: y (%s input turned upright)" % args.up)
    return 0


if __name__ == "__main__":
    sys.exit(main())
