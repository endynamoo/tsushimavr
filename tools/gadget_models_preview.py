"""Draws assets/gadget_models.bin (tools/gadget_models.py) to a PNG, to see its shapes and
colours without the game.

    python -I tools/gadget_models_preview.py <gadget_models.bin> [<another .bin> ...] <out .png>

Each shape of each file from two sides (a column per side and file, a row per shape), lit as
shaders/gadget_mesh.hlsl lights it: 0.45 ambient and the rest from a light above and toward
the eye, faces turned away from the eye left out. The colours are drawn as they are stored
(sRGB-encoded, as the game's image they are drawn over). Matplotlib fills a triangle with one
colour: the mean of its corners'. Needs numpy and matplotlib.

A version 2 file's parts are drawn in their vertices' colours here (what the mod shows until
its textures are on the GPU). To see the textures as the mod draws them:

    build\\bin\\gadget_mesh_selftest.exe --render <gadget_models.bin> <out .png>
"""

import struct
import sys
from pathlib import Path

import numpy as np

NAMES = {0: "gourd", 1: "kunai", 2: "sticky bomb", 3: "smoke bomb", 4: "kunai pair, worn"}
VIEWS = ((15, -60), (30, 115))  # (elevation, azimuth), degrees
AMBIENT = 0.45
BACKGROUND = (0.62, 0.62, 0.62)


def read(path):
    """Shape id -> vertices of 9 floats (position, normal, colour). Version 2's textures are
    skipped and its UVs dropped: its parts are drawn in their vertices' colours."""
    data = Path(path).read_bytes()
    version, = struct.unpack_from("<I", data, 4)
    if data[:4] != b"TGMS" or version not in (1, 2):
        raise SystemExit(f"{path}: not a TGMS version 1 or 2 file")
    if version == 1:
        count, = struct.unpack_from("<I", data, 8)
        at = 12
    else:
        textures, count = struct.unpack_from("<II", data, 8)
        at = 16
        for _ in range(textures):
            width, height, levels = struct.unpack_from("<III", data, at)
            at += 12 + sum(max(1, width >> k) * max(1, height >> k) * 4 for k in range(levels))
    shapes = {}
    for _ in range(count):
        shape_id, parts = struct.unpack_from("<II", data, at)
        at += 8
        if version == 1:
            parts, at = 1, at - 4  # the count just read was the vertex count
        verts = []
        for _ in range(parts):
            if version == 2:
                at += 4  # the part's texture
            n, = struct.unpack_from("<I", data, at)
            at += 4
            floats = 9 if version == 1 else 11
            v = np.frombuffer(data, "<f4", n * floats, at).reshape(n, floats)
            verts.append(v if version == 1 else np.delete(v, [6, 7], axis=1))
            at += n * floats * 4
        shapes[shape_id] = np.concatenate(verts).astype(np.float64)
    return shapes


def draw(ax, verts, elev, azim):
    from mpl_toolkits.mplot3d.art3d import Poly3DCollection

    tri = verts.reshape(-1, 3, 9)
    p, n, c = tri[..., :3], tri[..., 3:6], tri[..., 6:9]
    e, a = np.radians(elev), np.radians(azim)
    eye = np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)])  # toward the eye
    light = 0.8 * np.array([0.0, 0.0, 1.0]) + 0.5 * eye
    light /= np.linalg.norm(light)
    lit = AMBIENT + (1.0 - AMBIENT) * np.clip(n @ light, 0.0, 1.0)
    colour = np.clip((c * lit[..., None]).mean(axis=1), 0.0, 1.0)
    keep = n.mean(axis=1) @ eye > 0.0
    ax.add_collection3d(Poly3DCollection(p[keep], facecolors=colour[keep],
                                         edgecolors=colour[keep], linewidths=0.2))
    lo, hi = p.reshape(-1, 3).min(axis=0), p.reshape(-1, 3).max(axis=0)
    mid, half = (lo + hi) / 2, (hi - lo).max() / 2
    ax.set_xlim(mid[0] - half, mid[0] + half)
    ax.set_ylim(mid[1] - half, mid[1] + half)
    ax.set_zlim(mid[2] - half, mid[2] + half)
    ax.set_box_aspect((1, 1, 1))
    ax.view_init(elev, azim)
    ax.set_axis_off()
    ax.set_facecolor(BACKGROUND)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    files = [(Path(f), read(f)) for f in sys.argv[1:-1]]
    ids = sorted({i for _, shapes in files for i in shapes})
    cols = len(files) * len(VIEWS)
    fig = plt.figure(figsize=(3.6 * cols, 3.8 * len(ids)), facecolor=BACKGROUND)
    for r, shape_id in enumerate(ids):
        for f, (path, shapes) in enumerate(files):
            for v, (elev, azim) in enumerate(VIEWS):
                ax = fig.add_subplot(len(ids), cols, r * cols + f * len(VIEWS) + v + 1,
                                     projection="3d")
                if shape_id in shapes:
                    draw(ax, shapes[shape_id], elev, azim)
                else:
                    ax.set_axis_off()
                ax.set_title(f"{path.name}: {NAMES.get(shape_id, shape_id)}", fontsize=8)
    fig.tight_layout()
    fig.savefig(sys.argv[-1], dpi=120, facecolor=BACKGROUND)
    print("wrote", sys.argv[-1])
    return 0


if __name__ == "__main__":
    sys.exit(main())
