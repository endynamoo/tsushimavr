"""Turns the game's own gadget meshes into assets/gadget_models.bin for render/GadgetMesh.

The owner (2026-12-03): "let's use the models the game comes with". The game has no gourd,
kunai or bomb props for Jin's hand, but two armors carry them:

- hero_wandering_armor_bottle.xmesh: a gourd in a rope net, with a wooden toggle.
- hero_ghost_throwing_dagger.xmesh: two kunai bound with a strap (the ghost armor's).

The bombs have no mesh in the game (their textures fxt_gn_018_stickybomb and
fxt_gn_026_smokebomb are drawn by the effects), so they stay the mod's own balls.

Steps:
1. tools/gadget_models_export.py, in Blender with the Ghost of Tsushima toolkit, exports the
   most detailed level of each mesh to OBJ, and the textures of their materials to PNG (see the
   docstring there).
2. This script, plain Python with numpy (and Pillow to read the textures):
       python -I tools/gadget_models.py <dir with the two OBJ files> <out .bin> [<texture dir>]
   <texture dir> is the export's textures folder (materials.json and the PNGs).
3. To look at the result: python -I tools/gadget_models_preview.py <the .bin> <out .png>

Each shape is turned so that +Z is the axis a fist closes around and 0 is where the fist is,
as render/GadgetMeshData.h's own shapes: the gourd's waist with its stopper up, a kunai's
handle with its point up, the bound pair at its middle with the points up.

Colours: the game's own textures baked into the vertices (bake). Each part's colour texture
(the diffuse of its material) is averaged over the triangles around each vertex, at the
vertices' UVs: the meshes have few vertices (the gourd's body about 400) for textures of 1024
or 2048 texels, so a texel under a vertex would be noise. A part with no texture (no texture
folder, or its PNG missing) keeps a flat colour of its own (below).

The file (little-endian): b"TGMS", version 1, the number of shapes, then for each shape its id
(render/GadgetMeshData.h Shape), its vertex count, and that many vertices of 9 floats (position
in cm, normal, colour), three a triangle.
"""

import json
import struct
import sys
from pathlib import Path

import numpy as np

GOURD, KUNAI, KUNAI_WORN = 0, 1, 4

# The flat colours, for a part with no texture. Colours here and in the file are as a texture
# stores them (sRGB-encoded, as the game's image is): render/GadgetMesh draws them over the
# game's image, in the same target, with no conversion.
GOURD_BODY = (0.50, 0.33, 0.15)   # an old dried gourd
WOOD = (0.30, 0.19, 0.10)          # its stopper and toggle
ROPE = (0.58, 0.47, 0.31)
STEEL = (0.58, 0.60, 0.64)
WRAP = (0.14, 0.12, 0.11)          # the kunai's wrapped handle
STRAP = (0.24, 0.16, 0.11)

# bake: a triangle is sampled at the middles of the EDGE_STEPS x EDGE_STEPS equal triangles
# it splits into (a sample per equal share of its area).
EDGE_STEPS = 6
_I, _J = np.meshgrid(np.arange(EDGE_STEPS), np.arange(EDGE_STEPS), indexing="ij")
_UP = (_I + _J <= EDGE_STEPS - 1)
_DOWN = (_I + _J <= EDGE_STEPS - 2)
_A = np.concatenate([(3 * _I[_UP] + 1), (3 * _I[_DOWN] + 2)]) / (3.0 * EDGE_STEPS)
_B = np.concatenate([(3 * _J[_UP] + 1), (3 * _J[_DOWN] + 2)]) / (3.0 * EDGE_STEPS)
BARY = np.stack([1.0 - _A - _B, _A, _B], axis=1)  # (EDGE_STEPS**2, 3), weights of the 3 corners


def read_obj(path):
    """Objects of an OBJ: (positions, normals, UVs, name -> triangles as (vertex, normal, UV)
    index triples, -1 for none)."""
    positions, normals, uvs = [], [], []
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
        elif parts[0] == "vt":
            uvs.append([float(x) for x in parts[1:3]])
        elif parts[0] == "f":
            corners = []
            for c in parts[1:]:
                idx = c.split("/") + ["", ""]
                corners.append((int(idx[0]) - 1, int(idx[2]) - 1 if idx[2] else -1,
                                int(idx[1]) - 1 if idx[1] else -1))
            for k in range(1, len(corners) - 1):
                objects[current].append((corners[0], corners[k], corners[k + 1]))
    return (np.array(positions, dtype=np.float64), np.array(normals, dtype=np.float64),
            np.array(uvs, dtype=np.float64).reshape(-1, 2), objects)


def srgb_to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1.0 / 2.4) - 0.055)


class Texture:
    """A PNG as linear RGB in a pyramid of levels, each half the last (2x2 means), to 1x1."""

    def __init__(self, path, colour):
        from PIL import Image  # only with textures

        img = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32) / 255.0
        # A colour texture is sRGB-encoded: averaged as light, in linear. A mask is data.
        img = srgb_to_linear(img) if colour else img
        self.levels = [img]
        while img.shape[0] > 1 or img.shape[1] > 1:
            h, w = img.shape[:2]
            fh, fw = (2 if h > 1 else 1), (2 if w > 1 else 1)
            img = img[: h // fh * fh, : w // fw * fw]
            img = img.reshape(h // fh, fh, w // fw, fw, 3).mean(axis=(1, 3))
            self.levels.append(img)

    def mean(self):
        return self.levels[-1][0, 0]

    def sample(self, uv, spacing):
        """Bilinear samples at UVs (N, 2), wrapping (the rope's UVs run over many repeats), each
        from the level whose texels are about `spacing` (N,) apart in UV, so that a sample
        stands for the area around it.

        No V flip: the OBJ has the game's own UVs (V from the top, as Direct3D), and the PNG is
        not flipped (row 0 is the texture's top), so row = V x height.
        """
        size = max(self.levels[0].shape[:2])
        level = np.round(np.log2(np.maximum(spacing * size, 1.0))).astype(np.int64)
        level = np.minimum(level, len(self.levels) - 1)
        out = np.empty((len(uv), 3), dtype=np.float64)
        for k in np.unique(level):
            sel = level == k
            img = self.levels[k]
            h, w = img.shape[:2]
            x = uv[sel, 0] * w - 0.5
            y = uv[sel, 1] * h - 0.5
            x0, y0 = np.floor(x), np.floor(y)
            fx, fy = (x - x0)[:, None], (y - y0)[:, None]
            x0, y0 = x0.astype(np.int64) % w, y0.astype(np.int64) % h
            x1, y1 = (x0 + 1) % w, (y0 + 1) % h
            out[sel] = ((img[y0, x0] * (1 - fx) + img[y0, x1] * fx) * (1 - fy)
                        + (img[y1, x0] * (1 - fx) + img[y1, x1] * fx) * fy)
        return out


class Material:
    """One object's colour, from the textures its material lists (materials.json).

    A plain material (the kunai's, the rope's) has one colour texture: that is the colour.

    A layered one (the gourd's tie-belt material, the strap's leg-cover material) has the
    object's own colour atlas (<name>_mtl.msac.d), masks .ma and .mb, and tiling detail layers
    (fabric_*.msac.d, at a scale only the game's shader knows). Approximation: the atlas is the
    colour (it is painted: the gourd, its wood, the strap's stripes are in it), and where a mask
    is set the atlas is tinted by the hue of the mask's layer (the layer's mean colour divided
    by its brightness: hue, not pattern, which the vertices could not show anyway). Masks pair
    with layers in the order listed (.ma the first layer, .mb the second). On these parts the
    masks are about 0 (the report prints them), so the atlas alone gives their colour.
    """

    cache = {}

    @classmethod
    def texture(cls, path, colour):
        if path not in cls.cache:
            cls.cache[path] = Texture(path, colour) if path.exists() else None
        return cls.cache[path]

    def __init__(self, folder, textures):
        def channel(name):  # "x.msac.d.0.sps" -> ("x", "d")
            head, _, rest = name.partition(".msac.")
            return head, (rest.split(".")[0] if rest else "")

        colours = [t for t in textures if channel(t)[1] == "d"]
        masks = [t for t in textures if channel(t)[1] in ("ma", "mb")]
        masks.sort(key=lambda t: channel(t)[1])
        own = {channel(t)[0] for t in masks}
        base = [t for t in colours if channel(t)[0] in own] if masks else colours[:1]
        self.base_name = base[0] if base else None
        layers = [t for t in colours if t != self.base_name]
        png = lambda t: Path(folder) / (t[:-4] + ".png")  # noqa: E731
        self.base = self.texture(png(self.base_name), True) if self.base_name else None
        self.layers = []  # (mask name, mask, tint) of each layer whose mask and colour are there
        for mask_name, layer_name in zip(masks, layers):
            mask = self.texture(png(mask_name), False)
            layer = self.texture(png(layer_name), True)
            if mask is not None and layer is not None:
                mean = layer.mean()
                tint = mean / max(float(mean @ [0.2126, 0.7152, 0.0722]), 1e-4)
                self.layers.append((f"{mask_name} -> {layer_name}", mask, tint))

    def colour(self, uv, spacing):
        """Linear colours (N, 3) at UVs, and each layer's mask weight (N, layers)."""
        c = self.base.sample(uv, spacing)
        weights = []
        for _, mask, tint in self.layers:
            w = np.clip(mask.sample(uv, spacing)[:, :1], 0.0, 1.0)
            c = c * (1.0 - w) + c * tint * w
            weights.append(w[:, 0])
        return c, np.stack(weights, axis=1) if weights else np.zeros((len(uv), 0))


def bake(material, positions, uvs, triangles, label):
    """Each corner's colour, by (vertex, UV): the material's colour over the triangles that
    share that corner, each sample weighted by how near the corner it is (its barycentric weight
    for that corner) and by its triangle's area. So the colour is the texture's mean around the
    vertex, leaning to the vertex, and the drawing's blend from vertex to vertex gives back a
    smooth version of the texture rather than the noise of single texels."""
    tri = np.array([[(vi, ti) for vi, _, ti in t] for t in triangles], dtype=np.int64)
    p = positions[tri[..., 0]]
    uv = uvs[tri[..., 1]]
    area = 0.5 * np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) + 1e-9
    longest = np.linalg.norm(uv - uv[:, [1, 2, 0]], axis=2).max(axis=1)
    points = np.einsum("kc,tcd->tkd", BARY, uv)
    spacing = np.repeat(longest / EDGE_STEPS, len(BARY))
    colour, weights = material.colour(points.reshape(-1, 2), spacing)
    colour = colour.reshape(len(tri), len(BARY), 3)
    w = BARY[None, :, :] * area[:, None, None]  # (triangle, sample, corner)
    sums = np.einsum("tkc,tkd->tcd", w, colour).reshape(-1, 3)
    keys, inverse = np.unique(tri.reshape(-1, 2), axis=0, return_inverse=True)
    inverse = inverse.reshape(-1)
    total = np.zeros((len(keys), 3))
    np.add.at(total, inverse, sums)
    weight = np.zeros(len(keys))
    np.add.at(weight, inverse, w.sum(axis=1).reshape(-1))
    out = linear_to_srgb(total / weight[:, None])
    # The share of the part's area each layer's mask covers (0: the atlas alone).
    covered = (area / area.sum()) @ weights.reshape(len(tri), len(BARY), -1).mean(axis=1)
    masks = "".join(f"; {name}: {c:.3f} of the area" for (name, _, _), c in
                    zip(material.layers, covered))
    print(f"  {label}: {material.base_name[:-4]}, mean colour "
          f"{np.round(linear_to_srgb(total.sum(0) / weight.sum()), 3)}{masks}")
    return {tuple(k): c for k, c in zip(keys.tolist(), out)}


def paint_of(materials, name, positions, uvs, triangles, flat, label):
    """The object's baked corners when its material's colour texture is there, else `flat`."""
    material = materials.get(name)
    if material is None or material.base is None or any(ti < 0 for t in triangles
                                                          for _, _, ti in t):
        print(f"  {label}: no texture, a flat colour")
        return flat
    return bake(material, positions, uvs, triangles, label)


def load_materials(folder):
    """OBJ object name -> Material, from tools/gadget_models_export.py's textures folder."""
    if folder is None:
        return {}
    manifest = json.loads((Path(folder) / "materials.json").read_text())
    if manifest.get("missing"):
        print("textures not found (those parts keep a flat colour):", manifest["missing"])
    return {name: Material(folder, textures) for name, textures in manifest["objects"].items()}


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


def emit(positions, normals, triangles, origin, rows, paint):
    """Triangles as vertices of 9 floats, in the frame (origin, rows). `paint`: one colour for
    all, or each corner's colour by (vertex, UV) (bake)."""
    out = []
    for tri in triangles:
        for vi, ni, ti in tri:
            p = rows @ (positions[vi] - origin)
            n = rows @ normals[ni] if ni >= 0 else np.array([0.0, 0.0, 1.0])
            n = n / (np.linalg.norm(n) or 1.0)
            c = paint[(vi, ti)] if isinstance(paint, dict) else paint
            out.append([*p, *n, *c])
    return np.array(out, dtype=np.float32)


def gourd(path, materials):
    positions, normals, uvs, objects = read_obj(path)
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
    # The body and its wood share a material (one atlas); the net has its own.
    painted = paint_of(materials, body_name, positions, uvs, objects[body_name], None,
                       "gourd body and wood")
    net = paint_of(materials, net_name, positions, uvs, objects[net_name], ROPE, "gourd net")
    parts = [emit(positions, normals, body, origin, rows, painted or GOURD_BODY)]
    for other in body_islands[1:]:
        parts.append(emit(positions, normals, other, origin, rows, painted or WOOD))
    parts.append(emit(positions, normals, objects[net_name], origin, rows, net))
    size = (hi - lo)
    print(f"gourd: {len(body)} body, {sum(len(i) for i in body_islands[1:])} wood and "
          f"{len(objects[net_name])} rope triangles; {size:.1f} cm long, waist "
          f"{middle[:, 1].min():.1f} cm at {waist_t - lo:.1f} cm from the big end")
    return np.concatenate(parts)


def kunai(path, materials):
    positions, normals, uvs, objects = read_obj(path)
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
    # One material (one atlas) for the blades, handles and rings; the strap has its own.
    painted = paint_of(materials, blades_name, positions, uvs, objects[blades_name], None,
                       "kunai")
    strap = paint_of(materials, strap_name, positions, uvs, objects[strap_name], STRAP, "strap")

    def paint(piece, handles_of_one):
        return painted or (WRAP if any(piece is h for h in handles_of_one) else STEEL)

    held = np.concatenate([emit(positions, normals, p, origin, rows, paint(p, handles))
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
            worn_parts.append(emit(positions, normals, p, w_origin, w_rows, paint(p, k_handles)))
    worn_parts.append(emit(positions, normals, objects[strap_name], w_origin, w_rows, strap))
    print(f"kunai: {len(pieces)} pieces in two kunai ({len(kunais[0])} and {len(kunais[1])}); "
          f"one is {length:.1f} cm long, its handle {piece_length(handles[0]):.1f} cm; "
          f"a strap of {len(objects[strap_name])} triangles")
    return held, np.concatenate(worn_parts)


def main():
    if len(sys.argv) not in (3, 4):
        print(__doc__)
        return 2
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    materials = load_materials(sys.argv[3] if len(sys.argv) == 4 else None)
    shapes = {GOURD: gourd(src / "hero_wandering_armor_bottle_lod0.obj", materials)}
    shapes[KUNAI], shapes[KUNAI_WORN] = kunai(src / "hero_ghost_throwing_dagger_lod0.obj",
                                              materials)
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
