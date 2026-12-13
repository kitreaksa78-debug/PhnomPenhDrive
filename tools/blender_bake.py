#!/usr/bin/env python3
"""Bake ambient occlusion (AO) and sunlight into the model base-colour texture.

Run this inside Blender, not with plain Python:

    blender --background --python tools/blender_bake.py -- \
        --src assets_src/polyhaven --out app/src/main/assets/models/baked \
        --limit 24

For every .glb in --src it:

  1. imports the model and joins its meshes,
  2. makes sure every mesh has a UV map,
  3. adds a sky world light and one sun, so the bake sees real daylight,
  4. bakes ambient occlusion into a new image (Cycles, CPU),
  5. multiplies that AO into the base-colour image and saves a new PNG,
  6. writes a new .glb with the darker, baked base colour.

The phone then draws the model with this baked colour and an ordinary texture,
so it does not recompute that AO every frame. The colour is baked, not a
lightmap; the engine still adds real-time sun, IBL and shadows on top.

If one model fails, the script logs it and keeps the original model. It never
stops the whole batch for one bad file.
"""

import argparse
import math
import os
import sys

import bpy


def log(msg):
    print("[bake] %s" % msg, flush=True)


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def add_daylight():
    """Sky colour plus one sun: the light the bake sees."""
    world = bpy.data.worlds.new("BakeSky")
    world.use_nodes = True
    bpy.context.scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.55, 0.68, 0.92, 1.0)
        bg.inputs[1].default_value = 1.0

    data = bpy.data.lights.new("BakeSun", "SUN")
    data.energy = 3.0
    data.angle = math.radians(3.0)
    sun = bpy.data.objects.new("BakeSun", data)
    bpy.context.scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(52), 0.0, math.radians(35))


def prepare_render(samples):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.render.bake.margin = 6
    scene.render.bake.use_clear = True


def join_meshes():
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        return None
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def ensure_uv(obj):
    if not obj.data.uv_layers:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project()
        bpy.ops.object.mode_set(mode="OBJECT")


def base_color_image(mat):
    """The image feeding Base Color, if the material has one."""
    if not mat or not mat.use_nodes:
        return None
    for node in mat.node_tree.nodes:
        if node.type == "TEX_IMAGE" and node.image:
            return node
    return None


def bake_ao_texture(obj, size, samples):
    """Bake AO into a new image and multiply it into each base colour."""
    for slot in obj.material_slots:
        mat = slot.material
        if not mat:
            continue
        mat.use_nodes = True
        nt = mat.node_tree
        tex = base_color_image(mat)
        if tex is None:
            # No photo texture: give the material a plain base colour image.
            img = bpy.data.images.new("base_%s" % mat.name, size, size)
            node = nt.nodes.new("ShaderNodeTexImage")
            node.image = img
            bsdf = nt.nodes.get("Principled BSDF")
            if bsdf:
                nt.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
            tex = node
        src = tex.image

        ao = bpy.data.images.new("ao_%s" % mat.name, size, size)
        ao_node = nt.nodes.new("ShaderNodeTexImage")
        ao_node.image = ao
        nt.nodes.active = ao_node
        for n in nt.nodes:
            n.select = n is ao_node

        bpy.ops.object.bake(type="AO")

        # Multiply AO into the base colour and save the result.
        px = list(src.pixels)
        ao_px = list(ao.pixels)
        out = bpy.data.images.new("baked_%s" % mat.name, src.size[0], src.size[1])
        w, h = src.size
        buf = [0.0] * (w * h * 4)
        for i in range(w * h):
            o = i * 4
            a = ao_px[o] if o < len(ao_px) else 1.0
            for c in range(3):
                buf[o + c] = px[o + c] * a
            buf[o + 3] = px[o + 3] if o + 3 < len(px) else 1.0
        out.pixels = buf
        out.filepath_raw = bpy.path.abspath("//baked_%s.png" % mat.name.replace(" ", "_"))
        out.file_format = "PNG"
        out.save()
        tex.image = out


def bake_one(path, out_dir, size, samples):
    reset_scene()
    bpy.ops.import_scene.gltf(filepath=path)
    obj = join_meshes()
    if obj is None:
        return False
    add_daylight()
    prepare_render(samples)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    ensure_uv(obj)
    bake_ao_texture(obj, size, samples)

    name = os.path.splitext(os.path.basename(path))[0]
    out = os.path.join(out_dir, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB")
    log("wrote %s" % out)
    return True


def main():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1:]
    else:
        argv = []

    ap = argparse.ArgumentParser()
    ap.add_argument("--src", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--size", type=int, default=512)
    ap.add_argument("--samples", type=int, default=16)
    a = ap.parse_args(argv)

    os.makedirs(a.out, exist_ok=True)
    files = sorted(
        os.path.join(a.src, f) for f in os.listdir(a.src) if f.endswith(".glb")
    )
    if a.limit:
        files = files[: a.limit]
    if not files:
        log("no .glb in %s" % a.src)
        return 0

    ok = 0
    for path in files:
        try:
            if bake_one(path, a.out, a.size, a.samples):
                ok += 1
        except Exception as exc:  # keep going: one bad model must not stop the batch
            log("skip %s: %s" % (os.path.basename(path), exc))
    log("baked %d of %d models" % (ok, len(files)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
