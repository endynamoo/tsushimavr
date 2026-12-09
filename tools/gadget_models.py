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
   <texture dir> is the export's textures folder (materials.json and the PNGs). With it the
   file is version 2, with the textures; without, version 1 in flat colours.
3. To look at the result: build\\bin\\gadget_mesh_selftest.exe --render <the .bin> <out .png>
   draws it as the mod does, textures and all (or tools/gadget_models_preview.py, in the
   vertices' colours only).

Each shape is turned so that +Z is the axis a fist closes around and 0 is where the fist is,
as render/GadgetMeshData.h's own shapes: the gourd's waist with its stopper up, a kunai's
handle with its point up, the bound pair at its middle with the points up.

Textures (version 2). The owner, after the colours baked into the vertices (2026-12-03):
"Textures still low, crank them up". The meshes have few vertices (the gourd's body about
400), so the vertices cannot carry a texture's detail; the file has the textures themselves,
and the mod samples them at each pixel. Each part's colour texture (the diffuse of its
material) is stored:

- When its UVs stay within one repeat (an atlas: the gourd's, the kunai's, the strap's), only
  the rectangles its UV islands use are kept, cut from the atlas at its full size with PAD
  texels of their surroundings, and packed into a new atlas (the gourd uses a quarter of its
  2048 x 2048 atlas, the strap a sliver of its 2048 one). The UVs are moved to match. A part
  whose texture has more than MOST_TEXELS_PER_CM texels per cm of its surface is cut from a
  smaller level of the atlas instead (the kunai: about 85 at 1024, so 512): more is never seen.
- When its UVs repeat (the rope's run over about 100 repeats along the net), the whole texture,
  at most TILING_SIZE a side; the mod's sampler wraps.

Each is stored with its full chain of mip levels, made here: 2 x 2 means of linear light (a
mean of sRGB-encoded values is too dark where the texture has contrast), then encoded to sRGB
with 8 bits a channel. The mod draws the encoded values into the game's image as they are, as
it does the vertices' colours (see the colours below).

Layered materials (the gourd's tie-belt one, the strap's leg-cover one) have the object's own
painted colour atlas, masks and tiling fabric layers mixed by a shader only the game has. The
painted atlas is the colour: the gourd, its wood and the strap's stripes are in it, and on these
parts the masks are about 0 (the bake below reports it).

Every vertex still has a colour (the bake below): what the mod draws while the textures are
being copied to the GPU, or if they cannot be made.

Colours baked into the vertices (bake). Each part's colour texture is averaged over the
triangles around each vertex, at the vertices' UVs: a texel under a vertex would be noise. A part
with no texture (no texture folder, or its PNG missing) keeps a flat colour of its own (below).

The file (little-endian; render/GadgetMeshData.h ParseModels reads it):
- Version 1 (no texture folder): b"TGMS", 1, the number of shapes, then for each shape its id
  (render/GadgetMeshData.h Shape), its vertex count, and that many vertices of 9 floats
  (position in cm, normal, colour), three a triangle.
- Version 2: b"TGMS", 2, the number of textures, the number of shapes. Each texture: its width,
  height and number of levels, then each level, largest first, as width x height texels of 4
  bytes (RGBA; the colour sRGB-encoded; rows from the top, where V is 0), each side half the
  last's (at least 1). Each shape: its id and number of parts; each part: its texture's index
  (0xFFFFFFFF for none), its vertex count and that many vertices of 11 floats (position in cm,
  normal, UV, colour), three a triangle. Nothing after the last shape.
"""

import json
import struct
import sys
from pathlib import Path

import numpy as np

GOURD, KUNAI, STICKY, SMOKE, KUNAI_WORN = 0, 1, 2, 3, 4
SCROLL = 5  # the map scroll (map_scroll.txt): none of the game's found yet, the mod's own shape
# A piece of cord or wood more than this past the gourd's widest is not on it (cm).
LOOSE_CM = 1.0
# And past its ends along it (the stopper stands above the neck).
ALONG_LOOSE_CM = 4.0

# The flat colours, for a part with no texture. Colours here and in the file are as a texture
# stores them (sRGB-encoded, as the game's image is): render/GadgetMesh draws them over the
# game's image, in the same target, with no conversion.
GOURD_BODY = (0.50, 0.33, 0.15)   # an old dried gourd
WOOD = (0.30, 0.19, 0.10)          # its stopper and toggle
ROPE = (0.58, 0.47, 0.31)
STEEL = (0.58, 0.60, 0.64)
WRAP = (0.14, 0.12, 0.11)          # the kunai's wrapped handle
STRAP = (0.24, 0.16, 0.11)

# The textures in version 2 (above).
MOST_TEXELS_PER_CM = 64.0  # a headset shows about 70 pixels a cm of a gadget 20 cm away
TILING_SIZE = 512
LARGEST = 2048             # an atlas side
PAD = 8                    # texels around each cut rectangle: its first 3 smaller levels are clean
NO_TEXTURE = 0xFFFFFFFF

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


def pyramid(img):
    """Levels of an image (height, width, channels), each half the last (2 x 2 means; a side
    of 1 stays 1, an odd side loses its last row or column, as Direct3D's level sizes), to
    1 x 1."""
    levels = [img]
    while img.shape[0] > 1 or img.shape[1] > 1:
        h, w, c = img.shape
        fh, fw = (2 if h > 1 else 1), (2 if w > 1 else 1)
        img = img[: h // fh * fh, : w // fw * fw]
        img = img.reshape(h // fh, fh, w // fw, fw, c).mean(axis=(1, 3))
        levels.append(img)
    return levels


class Texture:
    """A PNG as linear RGBA in a pyramid of levels (pyramid)."""

    def __init__(self, path, colour):
        from PIL import Image  # only with textures

        img = np.asarray(Image.open(path).convert("RGBA"), dtype=np.float32) / 255.0
        # A colour texture is sRGB-encoded: averaged as light, in linear. A mask is data. Alpha
        # is data either way.
        if colour:
            img = np.concatenate([srgb_to_linear(img[..., :3]), img[..., 3:]], axis=2)
        self.levels = pyramid(img)

    def mean(self):
        return self.levels[-1][0, 0, :3]

    def sample(self, uv, spacing):
        """Bilinear RGB samples at UVs (N, 2), wrapping (the rope's UVs run over many repeats),
        each from the level whose texels are about `spacing` (N,) apart in UV, so that a sample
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
            img = self.levels[k][..., :3]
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
    colour (it is painted: the gourd, its wood, the strap's stripes are in it), and in the bake,
    where a mask is set the atlas is tinted by the hue of the mask's layer (the layer's mean
    colour divided by its brightness: hue, not pattern, which the vertices could not show
    anyway). Masks pair with layers in the order listed (.ma the first layer, .mb the second).
    On these parts the masks are about 0 (the report prints them), so the atlas alone gives
    their colour, and it alone is the texture in version 2.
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
    """(paint, texture) of an object: its baked corners and its material's colour texture's
    name when that texture is there, else (`flat`, None)."""
    material = materials.get(name)
    if material is None or material.base is None or any(ti < 0 for t in triangles
                                                          for _, _, ti in t):
        print(f"  {label}: no texture, a flat colour")
        return flat, None
    return bake(material, positions, uvs, triangles, label), material.base_name


def load_materials(folder):
    """OBJ object name -> Material, from tools/gadget_models_export.py's textures folder."""
    if folder is None:
        return {}
    manifest = json.loads((Path(folder) / "materials.json").read_text())
    if manifest.get("missing"):
        print("textures not found (those parts keep a flat colour):", manifest["missing"])
    out = {name: Material(folder, textures) for name, textures in manifest["objects"].items()}
    # The bombs' textures, when decoded there too (they belong to no exported object).
    for name, _, _ in BOMBS.values():
        png = Path(folder) / (name + ".png")
        if png.exists():
            out["__bomb__" + name] = Texture(png, True)
    return out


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


def emit(positions, normals, uvs, triangles, origin, rows, paint):
    """Triangles as vertices of 11 floats (position, normal, UV, colour), in the frame (origin,
    rows). `paint`: one colour for all, or each corner's colour by (vertex, UV) (bake)."""
    out = []
    for tri in triangles:
        for vi, ni, ti in tri:
            p = rows @ (positions[vi] - origin)
            n = rows @ normals[ni] if ni >= 0 else np.array([0.0, 0.0, 1.0])
            n = n / (np.linalg.norm(n) or 1.0)
            uv = uvs[ti] if ti >= 0 else (0.0, 0.0)
            c = paint[(vi, ti)] if isinstance(paint, dict) else paint
            out.append([*p, *n, *uv, *c])
    return np.array(out, dtype=np.float32).reshape(-1, 11)


def merged(parts):
    """Parts (texture name or None, vertices), with neighbours of one texture made one."""
    out = []
    for key, verts in parts:
        if out and out[-1][0] == key:
            out[-1] = (key, np.concatenate([out[-1][1], verts]))
        else:
            out.append((key, verts))
    return out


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
    painted, atlas = paint_of(materials, body_name, positions, uvs, objects[body_name], None,
                              "gourd body and wood")
    net, rope = paint_of(materials, net_name, positions, uvs, objects[net_name], ROPE,
                         "gourd net")
    # Only what lies on the gourd: its net and stopper. The long loop of cord and the wooden
    # toggle that hang off to the side (how it ties to the armour's belt) are left out: worn
    # here and held in the hand, they stuck out and looked mangled (the owner, bout 107).
    reach = prof[:, 1].max() + LOOSE_CM

    def on_gourd(tris):
        p = used_points(positions, tris) - (centre + axis * waist_t)
        along = p @ axis
        off = np.linalg.norm(p - np.outer(along, axis), axis=1)
        return float(np.median(off)) <= reach and along.min() >= lo - waist_t - ALONG_LOOSE_CM             and along.max() <= hi - waist_t + ALONG_LOOSE_CM

    def tri_on_gourd(tri):
        p = positions[[c[0] for c in tri]].mean(axis=0) - (centre + axis * waist_t)
        along = float(p @ axis)
        return float(np.linalg.norm(p - along * axis)) <= reach

    kept_wood = [i for i in body_islands[1:] if on_gourd(i)]
    # The cord triangle by triangle: the net's loop to the belt is one piece with its wrap
    # round the waist, so only its part away from the gourd goes.
    rope_tris = [t for t in objects[net_name] if tri_on_gourd(t)]
    kept_rope = [rope_tris] if rope_tris else []
    dropped = (len(body_islands) - 1 - len(kept_wood), len(objects[net_name]) - len(rope_tris))
    parts = [(atlas, emit(positions, normals, uvs, body, origin, rows, painted or GOURD_BODY))]
    for other in kept_wood:
        parts.append((atlas, emit(positions, normals, uvs, other, origin, rows,
                                  painted or WOOD)))
    for strand in kept_rope:
        parts.append((rope, emit(positions, normals, uvs, strand, origin, rows, net)))
    print(f"gourd: left out {dropped[0]} wood pieces and {dropped[1]} cord triangles off the gourd "
          f"(more than {reach:.1f} cm from its axis)")
    size = (hi - lo)
    print(f"gourd: {len(body)} body, {sum(len(i) for i in body_islands[1:])} wood and "
          f"{len(objects[net_name])} rope triangles; {size:.1f} cm long, waist "
          f"{middle[:, 1].min():.1f} cm at {waist_t - lo:.1f} cm from the big end")
    return merged(parts)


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
    painted, atlas = paint_of(materials, blades_name, positions, uvs, objects[blades_name],
                              None, "kunai")
    strap, strap_atlas = paint_of(materials, strap_name, positions, uvs, objects[strap_name],
                                  STRAP, "strap")

    def paint(piece, handles_of_one):
        return painted or (WRAP if any(piece is h for h in handles_of_one) else STEEL)

    held = [(atlas, emit(positions, normals, uvs, p, origin, rows, paint(p, handles)))
            for p in one]
    every_one = np.concatenate([used_points(positions, p) for p in one])
    length = float(np.ptp((every_one - every_one.mean(0)) @ axis))
    # The pair as worn: both kunai and the strap, at their middle, points up.
    all_pts = np.concatenate([used_points(positions, p) for p in pieces])
    w_origin, w_rows = frame(all_pts.mean(axis=0), axis, side)
    worn = []
    for k in kunais:
        _, k_handles = describe(k)
        for p in k:
            worn.append((atlas, emit(positions, normals, uvs, p, w_origin, w_rows,
                                     paint(p, k_handles))))
    worn.append((strap_atlas, emit(positions, normals, uvs, objects[strap_name], w_origin,
                                   w_rows, strap)))
    print(f"kunai: {len(pieces)} pieces in two kunai ({len(kunais[0])} and {len(kunais[1])}); "
          f"one is {length:.1f} cm long, its handle {piece_length(handles[0]):.1f} cm; "
          f"a strap of {len(objects[strap_name])} triangles")
    return merged(held), merged(worn)


# --- version 2's textures ------------------------------------------------------------------

def uv_islands(uv):
    """Groups of triangles (UVs (N, 3, 2)) whose corners meet at a UV: arrays of indices."""
    keys = np.round(uv.reshape(-1, 2) * 1e6).astype(np.int64)
    _, corner = np.unique(keys, axis=0, return_inverse=True)
    corner = corner.reshape(-1, 3)
    parent = np.arange(corner.max() + 1)

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for a, b, c in corner:
        ra = find(a)
        for other in (b, c):
            ro = find(other)
            if ro != ra:
                parent[ro] = ra
    roots = np.array([find(a) for a in corner[:, 0]])
    return [np.nonzero(roots == r)[0] for r in np.unique(roots)]


def boxes_of(uv, width, height):
    """The rectangles of texels (x0, y0, x1, y1) of a texture of width x height that the
    triangles (UVs (N, 3, 2)) use, with PAD texels around each, overlapping ones made one;
    and each triangle's rectangle."""
    boxes, owner = [], np.zeros(len(uv), dtype=np.int64)
    for k, tris in enumerate(uv_islands(uv)):
        u, v = uv[tris, :, 0], uv[tris, :, 1]
        boxes.append([max(0, int(np.floor(u.min() * width)) - PAD),
                      max(0, int(np.floor(v.min() * height)) - PAD),
                      min(width, int(np.ceil(u.max() * width)) + PAD),
                      min(height, int(np.ceil(v.max() * height)) + PAD)])
        owner[tris] = k
    while True:  # one each time, until none overlap
        pair = next(((a, b) for a in range(len(boxes)) for b in range(a + 1, len(boxes))
                     if boxes[a][0] < boxes[b][2] and boxes[b][0] < boxes[a][2]
                     and boxes[a][1] < boxes[b][3] and boxes[b][1] < boxes[a][3]), None)
        if pair is None:
            return boxes, owner
        a, b = pair
        boxes[a] = [min(boxes[a][0], boxes[b][0]), min(boxes[a][1], boxes[b][1]),
                    max(boxes[a][2], boxes[b][2]), max(boxes[a][3], boxes[b][3])]
        del boxes[b]
        owner[owner == b] = a
        owner[owner > b] -= 1


def pack(sizes):
    """Places rectangles (w, h) in rows in the smallest atlas of power-of-two sides (at most
    LARGEST): (width, height, [(x, y)]), or None if they do not fit."""
    order = sorted(range(len(sizes)), key=lambda i: (-sizes[i][1], -sizes[i][0]))
    best = None
    width = 1
    while width <= LARGEST:
        if all(w <= width for w, _ in sizes):
            x = y = row = 0
            spots = [None] * len(sizes)
            for i in order:
                w, h = sizes[i]
                if x + w > width:
                    x, y, row = 0, y + row, 0
                spots[i] = (x, y)
                x, row = x + w, max(row, h)
            height = 1 << int(np.ceil(np.log2(max(1, y + row))))
            key = (width * height, abs(np.log2(width / height)))
            if height <= LARGEST and (best is None or key < best[0]):
                best = (key, (width, height, spots))
        width *= 2
    return best[1] if best else None


def surface(parts):
    """The UVs (N, 3, 2) of the triangles of `parts` (vertex arrays), and their area in cm2
    and in UV."""
    tri = np.concatenate([v for v in parts]).reshape(-1, 3, 11).astype(np.float64)
    p, uv = tri[..., :3], tri[..., 6:8]
    world = 0.5 * np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum()
    e1, e2 = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
    flat = 0.5 * np.abs(e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]).sum()
    return uv, world, flat


def build_texture(texture, name, parts):
    """The texture stored for `parts` (vertex arrays drawn with it), as linear RGBA levels, and
    a function that moves a part's UVs (N, 2) onto it."""
    uv, world, uv_area = surface(parts)
    size = texture.levels[0].shape
    if uv.min() < -1e-3 or uv.max() > 1.0 + 1e-3:
        # Repeats: all of it, wrapping, at most TILING_SIZE.
        level = 0
        while max(texture.levels[level].shape[:2]) > TILING_SIZE:
            level += 1
        levels = texture.levels[level:]
        print(f"  {name[:-4]}: repeats (UVs {uv.min():.1f} to {uv.max():.1f}); "
              f"{size[1]} x {size[0]} kept at {levels[0].shape[1]} x {levels[0].shape[0]}")
        return levels, lambda x: x
    # An atlas: its rectangles, from the level with at most MOST_TEXELS_PER_CM.
    density = np.sqrt(uv_area * size[0] * size[1] / max(world, 1e-9))
    level = 0
    while density / 2 ** level > MOST_TEXELS_PER_CM and level + 1 < len(texture.levels):
        level += 1
    while True:
        src = texture.levels[level]
        h, w = src.shape[:2]
        boxes, owner = boxes_of(uv, w, h)
        placed = pack([(b[2] - b[0], b[3] - b[1]) for b in boxes])
        if placed is not None:
            break
        level += 1
    aw, ah, spots = placed
    # Where no rectangle is, the mean of the rest: a smaller level that reaches there blends
    # toward the texture's own colour, not black.
    used = np.concatenate([src[b[1]:b[3], b[0]:b[2]].reshape(-1, 4) for b in boxes])
    atlas = np.empty((ah, aw, 4), dtype=np.float32)
    atlas[:] = used.mean(axis=0)
    for b, (x, y) in zip(boxes, spots):
        atlas[y:y + b[3] - b[1], x:x + b[2] - b[0]] = src[b[1]:b[3], b[0]:b[2]]
    def move(part_uv):
        """A part's UVs onto the new atlas: each triangle moved as the rectangle its middle is
        in (the rectangles do not overlap, and each holds its islands whole). The texels keep
        their centres: a sample lands between the same texels as in the game's atlas."""
        tri = part_uv.reshape(-1, 3, 2).astype(np.float64)
        middle = tri.mean(axis=1) * [w, h]
        out = np.empty_like(tri)
        done = np.zeros(len(tri), dtype=bool)
        for b, (x, y) in zip(boxes, spots):
            sel = (~done & (middle[:, 0] >= b[0]) & (middle[:, 0] <= b[2])
                   & (middle[:, 1] >= b[1]) & (middle[:, 1] <= b[3]))
            out[sel, :, 0] = (tri[sel, :, 0] * w - b[0] + x) / aw
            out[sel, :, 1] = (tri[sel, :, 1] * h - b[1] + y) / ah
            done |= sel
        assert done.all(), "a triangle outside every rectangle"
        return out.reshape(-1, 2)

    print(f"  {name[:-4]}: an atlas, {density:.0f} texels a cm at {size[1]} x {size[0]}; "
          f"rectangles cut from its {w} x {h} level: {len(boxes)}, "
          f"{used.shape[0] / (w * h):.0%} of it, packed in {aw} x {ah} "
          f"({density / 2 ** level:.0f} texels a cm)")
    return pyramid(atlas), move


def encode(levels):
    """Linear RGBA levels as bytes: the colour sRGB-encoded, alpha as it is, 8 bits each."""
    out = bytearray()
    for img in levels:
        rgb = linear_to_srgb(img[..., :3].astype(np.float64))
        a = np.clip(img[..., 3:].astype(np.float64), 0.0, 1.0)
        out += np.round(np.concatenate([rgb, a], axis=2) * 255.0).astype(np.uint8).tobytes()
    return bytes(out)


# The bombs have no mesh in the game (the effects draw them), but their textures are there:
# fxt_gn_018_stickybomb (a small atlas: dark tar above, a cloth wrap below) and
# fxt_gn_026_smokebomb (blue-grey glaze above, brown clay below). They go on balls made here,
# 3.3 cm across as the mod's own: the top and the bottom of the ball each on a rectangle of its
# texture (u0, v0, u1, v1), round the ball along u.
BOMBS = {
    STICKY: ("fxt_gn_018_stickybomb.msac.d.0", (0.05, 0.05, 0.95, 0.60), (0.05, 0.62, 0.95, 0.90)),
    SMOKE: ("fxt_gn_026_smokebomb.msac.d.0", (0.02, 0.02, 0.98, 0.48), (0.02, 0.52, 0.98, 0.98)),
}
BOMB_RADIUS = 3.3
FUSE = (0.60, 0.48, 0.30)  # the sticky bomb's fuse, untextured


def ball(radius, top, bottom, segments=24, rows=16):
    """A ball's triangles as vertices of 11 floats (position, normal, UV, colour), its upper
    half on `top` and its lower on `bottom` (UV rectangles), +Z up and its middle at 0."""
    def corner(i, j):
        a = 2.0 * np.pi * i / segments
        b = np.pi * (j / rows - 0.5)  # -pi/2 at the bottom
        n = np.array([np.cos(b) * np.cos(a), np.cos(b) * np.sin(a), np.sin(b)])
        rect, t = (top, (j - rows / 2) / (rows / 2)) if j >= rows / 2 else (bottom, j / (rows / 2))
        u = rect[0] + (rect[2] - rect[0]) * i / segments
        v = rect[3] - (rect[3] - rect[1]) * t  # V runs down the texture
        return [*(n * radius), *n, u, v, 1.0, 1.0, 1.0]
    out = []
    for j in range(rows):
        for i in range(segments):
            # Each band within one half, so no triangle spans both rectangles.
            a, b = corner(i, j), corner(i + 1, j)
            c, d = corner(i + 1, j + 1), corner(i, j + 1)
            if j == rows // 2 - 1:  # the band below the middle ends on the bottom's edge
                c = corner(i + 1, j + 1); d = corner(i, j + 1)
                c[7] = d[7] = bottom[1]
            out += [a, b, c, a, c, d]
    return np.array(out, dtype=np.float32)


def fuse():
    """The sticky bomb's fuse: a short cord on top, untextured."""
    out, seg = [], 8
    for i in range(seg):
        a0, a1 = 2 * np.pi * i / seg, 2 * np.pi * (i + 1) / seg
        p = [(0.4 * np.cos(a), 0.4 * np.sin(a)) for a in (a0, a1)]
        n = [(np.cos(a), np.sin(a), 0.0) for a in (a0, a1)]
        lo, hi = 3.0, 4.8
        q = [[p[0][0], p[0][1], lo, *n[0]], [p[1][0], p[1][1], lo, *n[1]],
             [p[1][0], p[1][1], hi, *n[1]], [p[0][0], p[0][1], hi, *n[0]]]
        for k in (0, 1, 2, 0, 2, 3):
            out.append([*q[k], 0.0, 0.0, *FUSE])
    return np.array(out, dtype=np.float32)


def bombs(materials):
    """The two bombs, each a ball on its own texture (when it was decoded), else nothing."""
    out = {}
    for shape_id, (name, top, bottom) in BOMBS.items():
        if materials.get("__bomb__" + name) is None:
            continue
        parts = [(name, ball(BOMB_RADIUS, top, bottom))]
        if shape_id == STICKY:
            parts.append((None, fuse()))
        out[shape_id] = parts
        print(f"bomb {shape_id}: a ball on {name}")
    return out


def textured(shapes, materials):
    """Version 2's textures, and each shape's parts with its texture's index and its UVs moved
    onto it."""
    by_name = {}
    for key, material in materials.items():
        if key.startswith("__bomb__"):
            by_name[key[len("__bomb__"):]] = material  # a Texture of its own
        elif material.base is not None:
            by_name[material.base_name] = material.base
    names = []
    for parts in shapes.values():
        for key, _ in parts:
            if key is not None and key not in names:
                names.append(key)
    textures, moves = [], {}
    for name in names:
        levels, moves[name] = build_texture(by_name[name], name, [v for parts in shapes.values()
                                                                  for k, v in parts if k == name])
        textures.append(levels)
    out = {}
    for shape_id, parts in shapes.items():
        out[shape_id] = []
        for key, verts in parts:
            verts = verts.copy()
            if key is not None:
                verts[:, 6:8] = moves[key](verts[:, 6:8])
            out[shape_id].append((NO_TEXTURE if key is None else names.index(key), verts))
    return textures, out


def write_v1(f, shapes):
    f.write(b"TGMS")
    f.write(struct.pack("<II", 1, len(shapes)))
    for shape_id, parts in shapes.items():
        verts = np.delete(np.concatenate([v for _, v in parts]), [6, 7], axis=1)
        assert verts.shape[1] == 9 and len(verts) % 3 == 0
        f.write(struct.pack("<II", shape_id, len(verts)))
        f.write(verts.astype("<f4").tobytes())


def write_v2(f, textures, shapes):
    f.write(b"TGMS")
    f.write(struct.pack("<III", 2, len(textures), len(shapes)))
    for levels in textures:
        f.write(struct.pack("<III", levels[0].shape[1], levels[0].shape[0], len(levels)))
        f.write(encode(levels))
    for shape_id, parts in shapes.items():
        f.write(struct.pack("<II", shape_id, len(parts)))
        for index, verts in parts:
            assert verts.shape[1] == 11 and len(verts) % 3 == 0
            f.write(struct.pack("<II", index, len(verts)))
            f.write(verts.astype("<f4").tobytes())


def main():
    if len(sys.argv) not in (3, 4):
        print(__doc__)
        return 2
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    materials = load_materials(sys.argv[3] if len(sys.argv) == 4 else None)
    shapes = {GOURD: gourd(src / "hero_wandering_armor_bottle_lod0.obj", materials)}
    shapes[KUNAI], shapes[KUNAI_WORN] = kunai(src / "hero_ghost_throwing_dagger_lod0.obj",
                                              materials)
    shapes.update(bombs(materials))
    if any(key is not None for parts in shapes.values() for key, _ in parts):
        print("textures:")
        textures, parts = textured(shapes, materials)
        with open(out, "wb") as f:
            write_v2(f, textures, parts)
        for i, levels in enumerate(textures):
            print(f"texture {i}: {levels[0].shape[1]} x {levels[0].shape[0]}, "
                  f"{len(levels)} levels, {len(encode(levels))} bytes")
    else:
        with open(out, "wb") as f:
            write_v1(f, shapes)
    for shape_id, parts in shapes.items():
        verts = np.concatenate([v for _, v in parts])
        lo, hi = verts[:, :3].min(axis=0), verts[:, :3].max(axis=0)
        print(f"shape {shape_id}: {len(verts)} vertices in {len(parts)} parts, "
              f"from {np.round(lo, 1)} to {np.round(hi, 1)} cm")
    print(f"wrote {out} ({out.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
