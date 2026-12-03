"""Turns the game's own gadget meshes into assets/gadget_models.bin for render/GadgetMesh.

The owner (2026-12-03): "let's use the models the game comes with". The game has no gourd,
kunai or bomb props for Jin's hand, but two armors carry them:

- hero_wandering_armor_bottle.xmesh: a gourd in a rope net, with a wooden toggle.
- hero_ghost_throwing_dagger.xmesh: two kunai bound with a strap (the ghost armor's).

The bombs have no mesh in the game (their textures fxt_gn_018_stickybomb and
fxt_gn_026_smokebomb are drawn by the effects), so they stay the mod's own balls.

Steps:
1. tools/gadget_models_export.py, in Blender with the Ghost of Tsushima toolkit, exports the
   most detailed level of each mesh to OBJ (see the docstring there).
2. This script, plain Python with numpy:
       python -I tools/gadget_models.py <dir with the two OBJ files> <out .bin>

Each shape is turned so that +Z is the axis a fist closes around and 0 is where the fist is,
as render/GadgetMeshData.h's own shapes: the gourd's waist with its stopper up, a kunai's
handle with its point up, the bound pair at its middle with the points up. Colours are chosen
per part (the textures are in the game's bitmap archives, not read here).

The file (little-endian): b"TGMS", version 1, the number of shapes, then for each shape its id
(render/GadgetMeshData.h Shape), its vertex count, and that many vertices of 9 floats (position
in cm, normal, colour), three a triangle.
"""

import struct
import sys
from pathlib import Path

import numpy as np

GOURD, KUNAI, KUNAI_WORN = 0, 1, 4

GOURD_BODY = (0.50, 0.33, 0.15)   # an old dried gourd
WOOD = (0.30, 0.19, 0.10)          # its stopper and toggle
ROPE = (0.58, 0.47, 0.31)
STEEL = (0.58, 0.60, 0.64)
WRAP = (0.14, 0.12, 0.11)          # the kunai's wrapped handle
STRAP = (0.24, 0.16, 0.11)


def read_obj(path):
    """Objects of an OBJ: name -> (positions, normals, triangles as (vertex, normal) index pairs)."""
    positions, normals = [], []
    objects, current = {}, None
    for line in Path(path).read_text().splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "o":
            current = parts[1]
            objects[current] = []
        elif parts[0] == "v":
            positions.append([float(x) for x in parts[1:4]])
        elif parts[0] == "vn":
            normals.append([float(x) for x in parts[1:4]])
        elif parts[0] == "f":
            corners = []
            for c in parts[1:]:
                idx = c.split("/")
                corners.append((int(idx[0]) - 1, int(idx[2]) - 1 if len(idx) > 2 and idx[2] else -1))
            for k in range(1, len(corners) - 1):
                objects[current].append((corners[0], corners[k], corners[k + 1]))
    return np.array(positions, dtype=np.float64), np.array(normals, dtype=np.float64), objects


def islands(triangles):
    """Groups triangles that share a vertex."""
    parent = {}

    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for tri in triangles:
        a = find(tri[0][0])
        for corner in tri[1:]:
            b = find(corner[0])
            if a != b:
                parent[b] = a
    groups = {}
    for tri in triangles:
        groups.setdefault(find(tri[0][0]), []).append(tri)
    return sorted(groups.values(), key=len, reverse=True)


def used_points(positions, triangles):
    return positions[sorted({c[0] for tri in triangles for c in tri})]


def long_axis(points):
    centred = points - points.mean(axis=0)
    _, _, vt = np.linalg.svd(centred, full_matrices=False)
    return vt[0], vt[1], vt[2]


def frame(origin, z, x_hint):
    """Rows x, y, z of a right-handed frame with z given and x as near x_hint as can be."""
    z = z / np.linalg.norm(z)
    x = x_hint - z * np.dot(x_hint, z)
    x /= np.linalg.norm(x)
    y = np.cross(z, x)
    return origin, np.array([x, y, z])


def radius_profile(points, origin, axis, bins=24):
    """(along, widest distance from the axis) in `bins` slices along `axis`."""
    t = (points - origin) @ axis
    r = np.linalg.norm((points - origin) - np.outer(t, axis), axis=1)
    edges = np.linspace(t.min(), t.max(), bins + 1)
    out = []
    for i in range(bins):
        sel = (t >= edges[i]) & (t <= edges[i + 1])
        if sel.any():  # a slice with no vertex says nothing
            out.append((0.5 * (edges[i] + edges[i + 1]), r[sel].max()))
    return np.array(out), t.min(), t.max()


def emit(positions, normals, triangles, origin, rows, colour_of):
    """Triangles as vertices of 9 floats, in the frame (origin, rows)."""
    out = []
    for tri in triangles:
        for vi, ni in tri:
            p = rows @ (positions[vi] - origin)
            n = rows @ normals[ni] if ni >= 0 else np.array([0.0, 0.0, 1.0])
            n = n / (np.linalg.norm(n) or 1.0)
            c = colour_of(p)
            out.append([*p, *n, *c])
    return np.array(out, dtype=np.float32)


def gourd(path):
    positions, normals, objects = read_obj(path)
    names = sorted(objects, key=lambda k: len(objects[k]))
    body_name, net_name = names[0], names[1]  # the gourd has fewer triangles than its net
    body_islands = islands(objects[body_name])
    body = body_islands[0]
    pts = used_points(positions, body)
    axis, side, _ = long_axis(pts)
    centre = pts.mean(axis=0)
    prof, lo, hi = radius_profile(pts, centre, axis)
    # The stopper end is the narrow one: point +Z there.
    head = prof[: len(prof) // 6, 1].mean()
    tail = prof[-len(prof) // 6:, 1].mean()
    if head < tail:
        axis = -axis
        prof, lo, hi = radius_profile(pts, centre, axis)
    # The waist: the narrowest slice between the two bulbs (the middle 60%).
    middle = prof[int(0.2 * len(prof)): int(0.8 * len(prof))]
    waist_t = middle[np.argmin(middle[:, 1]), 0]
    origin, rows = frame(centre + axis * waist_t, axis, side)
    body_set = {id(t) for t in body}
    parts = [emit(positions, normals, body, origin, rows, lambda p: GOURD_BODY)]
    for other in body_islands[1:]:
        parts.append(emit(positions, normals, other, origin, rows, lambda p: WOOD))
    parts.append(emit(positions, normals, objects[net_name], origin, rows, lambda p: ROPE))
    size = (hi - lo)
    print(f"gourd: {len(body)} body, {sum(len(i) for i in body_islands[1:])} wood and "
          f"{len(objects[net_name])} rope triangles; {size:.1f} cm long, waist "
          f"{middle[:, 1].min():.1f} cm at {waist_t - lo:.1f} cm from the big end")
    return np.concatenate(parts)


def kunai(path):
    positions, normals, objects = read_obj(path)
    names = sorted(objects, key=lambda k: len(objects[k]), reverse=True)
    # The blades object has the long pieces (handles about 10 cm, blade faces about 12); the
    # strap is the other.
    def longest(k):
        return max(np.ptp((used_points(positions, i) - used_points(positions, i).mean(0))
                          @ long_axis(used_points(positions, i))[0]) for i in islands(objects[k]))
    blades_name = max(names, key=longest)
    strap_name = [k for k in names if k != blades_name][0]
    pieces = islands(objects[blades_name])
    every = used_points(positions, objects[blades_name])
    axis, side, _ = long_axis(every)
    centre = every.mean(axis=0)
    # Two kunai side by side: the pieces of each lie on one line along `axis`.
    offsets = []
    for piece in pieces:
        c = used_points(positions, piece).mean(axis=0) - centre
        offsets.append(c - axis * np.dot(c, axis))
    offsets = np.array(offsets)
    a0 = int(np.argmax(np.linalg.norm(offsets, axis=1)))
    a1 = int(np.argmax(np.linalg.norm(offsets - offsets[a0], axis=1)))
    group = [0 if np.linalg.norm(o - offsets[a0]) <= np.linalg.norm(o - offsets[a1]) else 1
             for o in offsets]
    kunais = [[p for p, g in zip(pieces, group) if g == k] for k in (0, 1)]

    def piece_length(piece):
        p = used_points(positions, piece)
        return float(np.ptp((p - p.mean(0)) @ axis))

    def describe(pieces_of_one):
        blades = [p for p in pieces_of_one if piece_length(p) > 11.0]
        handles = [p for p in pieces_of_one if 9.0 < piece_length(p) <= 11.0]
        return blades, handles

    one = kunais[0]
    blades, handles = describe(one)
    blade_pts = np.concatenate([used_points(positions, p) for p in blades])
    handle_pts = np.concatenate([used_points(positions, p) for p in handles])
    # +Z from the handle toward the blade.
    if np.dot(blade_pts.mean(0) - handle_pts.mean(0), axis) < 0:
        axis = -axis
    # The fist on the middle of the handle's length (not its vertices' mean).
    hc = handle_pts.mean(axis=0)
    ht = (handle_pts - hc) @ axis
    origin, rows = frame(hc + axis * 0.5 * (ht.min() + ht.max()), axis, side)
    colours = {}
    for p in one:
        colours[id(p)] = WRAP if any(p is h for h in handles) else STEEL
    held = np.concatenate([emit(positions, normals, p, origin, rows, lambda q, c=colours[id(p)]: c)
                           for p in one])
    every_one = np.concatenate([used_points(positions, p) for p in one])
    length = float(np.ptp((every_one - every_one.mean(0)) @ axis))
    # The pair as worn: both kunai and the strap, at their middle, points up.
    all_pts = np.concatenate([used_points(positions, p) for p in pieces])
    w_origin, w_rows = frame(all_pts.mean(axis=0), axis, side)
    worn_parts = []
    for k in kunais:
        _, k_handles = describe(k)
        for p in k:
            c = WRAP if any(p is h for h in k_handles) else STEEL
            worn_parts.append(emit(positions, normals, p, w_origin, w_rows, lambda q, c=c: c))
    worn_parts.append(emit(positions, normals, objects[strap_name], w_origin, w_rows,
                           lambda q: STRAP))
    print(f"kunai: {len(pieces)} pieces in two kunai ({len(kunais[0])} and {len(kunais[1])}); "
          f"one is {length:.1f} cm long, its handle {piece_length(handles[0]):.1f} cm; "
          f"a strap of {len(objects[strap_name])} triangles")
    return held, np.concatenate(worn_parts)


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    shapes = {GOURD: gourd(src / "hero_wandering_armor_bottle_lod0.obj")}
    shapes[KUNAI], shapes[KUNAI_WORN] = kunai(src / "hero_ghost_throwing_dagger_lod0.obj")
    with open(out, "wb") as f:
        f.write(b"TGMS")
        f.write(struct.pack("<II", 1, len(shapes)))
        for shape_id, verts in shapes.items():
            assert verts.shape[1] == 9 and len(verts) % 3 == 0
            f.write(struct.pack("<II", shape_id, len(verts)))
            f.write(verts.astype("<f4").tobytes())
    for shape_id, verts in shapes.items():
        lo, hi = verts[:, :3].min(axis=0), verts[:, :3].max(axis=0)
        print(f"shape {shape_id}: {len(verts)} vertices, from {np.round(lo, 1)} to {np.round(hi, 1)} cm")
    print(f"wrote {out} ({out.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
