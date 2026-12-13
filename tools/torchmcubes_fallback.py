"""Slow stand-in for the `torchmcubes` package.

TripoSR needs `torchmcubes` to pull the surface out of the density grid. That
package compiles from source and sometimes fails to build. This file does the
same job with scikit-image, so the job still works, only slower.

The Colab script copies it next to the run as `torchmcubes.py` and adds that
folder to PYTHONPATH, only when the real package is missing.
"""

import numpy as np
import torch
from skimage import measure


def marching_cubes(volume, level=0.0, **kwargs):
    """Return (vertices float32 [N,3], faces int64 [M,3]) like torchmcubes."""
    if isinstance(volume, torch.Tensor):
        grid = volume.detach().to("cpu", torch.float32).numpy()
    else:
        grid = np.asarray(volume, dtype=np.float32)
    if not np.isfinite(grid).all():
        grid = np.nan_to_num(grid, nan=0.0, posinf=0.0, neginf=0.0)
    empty_v = torch.zeros((0, 3), dtype=torch.float32)
    empty_f = torch.zeros((0, 3), dtype=torch.int64)
    if grid.min() >= level or grid.max() <= level:
        return empty_v, empty_f          # nothing crosses the level
    try:
        verts, faces, _normals, _values = measure.marching_cubes(grid, level)
    except (ValueError, RuntimeError):
        return empty_v, empty_f
    # torchmcubes returns (z, y, x) vertex order for an (x, y, z) volume, and
    # TripoSR flips it back. skimage already gives (x, y, z), so reverse it
    # here to keep the same convention. Copy: skimage arrays have negative
    # strides, which torch cannot take.
    verts = np.array(verts[:, ::-1], dtype=np.float32, order="C", copy=True)
    faces = np.array(faces, dtype=np.int64, order="C", copy=True)
    return (torch.as_tensor(verts), torch.as_tensor(faces))
