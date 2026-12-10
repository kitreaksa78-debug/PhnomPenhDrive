#!/usr/bin/env python3
"""Convert downloaded GLB geometry into the engine's native PPMESH/PPPK format.
The renderer uses these native meshes at runtime; GLB files remain bundled as source assets.
"""
import json, struct, sys
from pathlib import Path
import numpy as np
import trimesh

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'app/src/main/assets'
MANIFEST = ASSETS / 'models/mint/manifest.json'


def load_mesh(path):
    scene = trimesh.load(path, force='scene', process=False)
    meshes = []
    if isinstance(scene, trimesh.Trimesh):
        meshes = [scene]
    else:
        for node in scene.graph.nodes_geometry:
            transform, geom_name = scene.graph[node]
            geom = scene.geometry.get(geom_name)
            if geom is None or len(geom.vertices) == 0 or len(geom.faces) == 0:
                continue
            m = geom.copy()
            m.apply_transform(transform)
            meshes.append(m)
    if not meshes:
        raise ValueError(f'No triangle geometry in {path}')
    merged = trimesh.util.concatenate(meshes)
    merged.remove_unreferenced_vertices()
    if len(merged.vertices) < 3 or len(merged.faces) < 1:
        raise ValueError(f'Empty triangle mesh: {path}')
    return merged


def prepare(path, kind):
    m = load_mesh(path)
    v = np.asarray(m.vertices, dtype=np.float64).copy()
    # glTF is Y-up for these catalog models. Center horizontally and place feet/wheels on y=0.
    v[:, [1, 2]] = v[:, [2, 1]] * np.array([-1.0, 1.0]) if False else v[:, [1, 2]]
    # Keep the glTF Y-up convention used by this game's renderer.
    lo, hi = v.min(axis=0), v.max(axis=0)
    extent = hi - lo
    if kind == 'people':
        target_height = 1.72
        scale = target_height / max(float(extent[1]), 1e-5)
    else:
        target_length = 4.2
        scale = target_length / max(float(max(extent[0], extent[2])), 1e-5)
    v *= scale
    lo, hi = v.min(axis=0), v.max(axis=0)
    v[:, 0] -= (lo[0] + hi[0]) * 0.5
    v[:, 2] -= (lo[2] + hi[2]) * 0.5
    v[:, 1] -= lo[1]
    m.vertices = v
    try:
        m.fix_normals()
    except Exception:
        pass
    normals = np.asarray(m.vertex_normals, dtype=np.float32)
    uv = None
    try:
        uv = np.asarray(m.visual.uv, dtype=np.float32)
    except Exception:
        pass
    if uv is None or uv.shape[0] != len(v):
        uv = np.zeros((len(v), 2), dtype=np.float32)
    # The legacy runtime format stores 16-bit indices and one mesh per LOD.
    # Decimate oversized catalog models during CI so they remain mobile-friendly.
    if len(v) > 60000:
        try:
            m = m.simplify_quadric_decimation(face_count=18000)
            v = np.asarray(m.vertices, dtype=np.float64)
            lo, hi = v.min(axis=0), v.max(axis=0)
            v[:, 0] -= (lo[0] + hi[0]) * 0.5
            v[:, 2] -= (lo[2] + hi[2]) * 0.5
            v[:, 1] -= lo[1]
            normals = np.asarray(m.vertex_normals, dtype=np.float32)
            try: uv = np.asarray(m.visual.uv, dtype=np.float32)
            except Exception: uv = None
            if uv is None or uv.shape[0] != len(v): uv = np.zeros((len(v), 2), dtype=np.float32)
        except Exception as exc:
            raise ValueError(f'Model has {len(v)} vertices and CI decimation failed: {exc}')
    if len(v) > 65535:
        raise ValueError(f'Model still exceeds 16-bit vertex limit after decimation: {len(v)}')
    return [(v, normals, uv, np.asarray(m.faces, dtype=np.uint32).reshape(-1))]


def write_lod(chunks, human=False):
    # Engine vertex stride: position(3), normal(3), UV(2), bone(1 byte), weight(1 byte), pad(2).
    # Static GLB geometry is attached to pelvis; the existing engine animation still drives the actor root.
    out = bytearray()
    for v, n, uv, idx in chunks:
        out += struct.pack('<II', len(v), len(idx))
        for p, normal, tex in zip(v, n, uv):
            out += struct.pack('<8fBBH', float(p[0]), float(p[1]), float(p[2]),
                               float(normal[0]), float(normal[1]), float(normal[2]),
                               float(tex[0]), float(tex[1]), 0, 255, 0)
        out += np.asarray(idx, dtype='<u2').tobytes()
    return out


def write_single(path, chunks):
    path.write_bytes(b'PPMESH01' + struct.pack('<I', 1) + write_lod(chunks, True))


def write_pack(path, models, lod_count=1):
    out = bytearray(b'PPPK0001' + struct.pack('<I', len(models)))
    for chunks in models:
        out += struct.pack('<I', lod_count)
        lod = write_lod(chunks)
        for _ in range(lod_count):
            out += lod
    path.write_bytes(out)


def main():
    manifest = json.loads(MANIFEST.read_text(encoding='utf-8'))
    converted = {'people': [], 'vehicles': []}
    for group in ('people', 'vehicles'):
        for rec in manifest.get(group, []):
            src = ASSETS / rec['file']
            if not src.is_file() or src.read_bytes()[:4] != b'glTF':
                raise SystemExit(f'Missing/invalid GLB: {src}')
            chunks = prepare(src, group)
            converted[group].append(chunks)
            rec['nativeMeshBytes'] = sum(len(write_lod([c])) for c in chunks)
            print(f"Converted {group}: {rec['name']} ({sum(len(c[0]) for c in chunks):,} vertices)")
    if not converted['people'] or not converted['vehicles']:
        raise SystemExit('Need at least one converted person and one vehicle')
    write_single(ASSETS / 'human_real.ppmesh', converted['people'][0])
    write_pack(ASSETS / 'human_pack.pppack', converted['people'])
    write_pack(ASSETS / 'vehicle_pack.pppack', converted['vehicles'], lod_count=3)
    manifest['runtime_conversion'] = {
        'format': 'PPMESH01 / PPPK0001',
        'people_models': len(converted['people']),
        'vehicle_models': len(converted['vehicles']),
        'note': 'Converted from bundled GLB geometry for the custom OpenGL ES renderer; source GLBs retained.'
    }
    MANIFEST.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    for p in ('human_real.ppmesh', 'human_pack.pppack', 'vehicle_pack.pppack'):
        f = ASSETS / p
        if not f.is_file() or f.stat().st_size < 64:
            raise SystemExit(f'Native mesh output invalid: {f}')
        print(f'Wrote {f.relative_to(ROOT)}: {f.stat().st_size:,} bytes')

if __name__ == '__main__':
    main()
