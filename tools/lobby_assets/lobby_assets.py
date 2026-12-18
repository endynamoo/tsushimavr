# The VR main menu lobby's modelled props (docs/VR-MAIN-MENU.md 3.2.2), made in Blender from
# numbers only (no game files, no downloads): boulders, standing stones, a stone lantern, a
# torii and a shimenawa rope with its tassels and shide. Each is built with Blender's mesh
# tools, shaded smooth by angle, its ambient occlusion baked into every vertex by rays against
# the mesh itself (and the ground it stands on), then written as the mod's own vertex data to
# src/render/MenuLobbyAssets.h, so the mod's build never needs Blender.
#
#   blender.exe --background --python tools/lobby_assets/lobby_assets.py -- [--out src/render/MenuLobbyAssets.h]
#                                                                    [--preview captures/.../assets.png]
#
# Space: Blender's (x right, y back, z up), in m, each prop standing on z 0 at the origin.
# Written as the lobby's (x right, y up, -z ahead): (x, z, -y).
# Per vertex: x, y, z, nx, ny, nz, ao (0 hidden .. 1 open), id (the prop's own material slot;
# render/MenuLobby.h gives each slot its colour, gloss and glow).

import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Vector, noise
from mathutils.bvhtree import BVHTree

TAU = math.pi * 2.0


class Mesh:
    def __init__(self):
        self.v = []
        self.f = []
        self.ids = []

    def add(self, verts, faces, mid=0):
        base = len(self.v)
        self.v += [Vector(p) for p in verts]
        self.f += [tuple(base + i for i in face) for face in faces]
        self.ids += [mid] * len(faces)

    def move(self, start, fn):
        for i in range(start, len(self.v)):
            self.v[i] = Vector(fn(self.v[i]))


def fbm(p, octaves=4):
    total, amp, freq = 0.0, 1.0, 1.0
    for _ in range(octaves):
        total += amp * noise.noise(p * freq)
        amp *= 0.5
        freq *= 2.03
    return total


def lathe(mesh, profile, sides, mid=0, phase=0.0, outline=None, lift=None, cap_bottom=False, cap_top=False,
          centre=(0.0, 0.0)):
    """Rings of `sides` points at each (radius, z) of the profile (bottom to top), joined by quads."""
    verts = []
    for (r, z) in profile:
        for k in range(sides):
            a = phase + TAU * k / sides
            rr = r * (outline(a) if outline else 1.0)
            zz = z + (lift(a, r) if lift else 0.0)
            verts.append((centre[0] + rr * math.cos(a), centre[1] + rr * math.sin(a), zz))
    faces = []
    for i in range(len(profile) - 1):
        for k in range(sides):
            k1 = (k + 1) % sides
            faces.append((i * sides + k, i * sides + k1, (i + 1) * sides + k1, (i + 1) * sides + k))
    if cap_bottom:
        faces.append(tuple(reversed(range(sides))))
    if cap_top:
        top = (len(profile) - 1) * sides
        faces.append(tuple(top + k for k in range(sides)))
    mesh.add(verts, faces, mid)


def box(mesh, x0, x1, y0, y1, z0, z1, mid=0):
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    mesh.add(v, f, mid)


def hexagon(a):
    """A regular hexagon's outline (its corners at radius 1, at 0, 60, ... degrees)."""
    s = (a % (TAU / 6.0)) - TAU / 12.0
    return math.cos(TAU / 12.0) / math.cos(s)


def corner6(a):
    """1 at a hexagon's corner, 0 at the middle of a side."""
    s = abs((a % (TAU / 6.0)) - TAU / 12.0) / (TAU / 12.0)
    return s


# --- The props -----------------------------------------------------------------------------------


def boulder(seed, subdivisions, size=(1.25, 1.0, 0.78), sink=0.32):
    """A weathered boulder: a ball pushed about by noise, worn flat on a few sides (soft cuts, so
    no edge is sharp), sunk into the ground."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdivisions, radius=1.0)
    rnd = random.Random(seed)
    off = Vector((rnd.uniform(-40, 40), rnd.uniform(-40, 40), rnd.uniform(-40, 40)))
    planes = []
    for _ in range(7):
        n = Vector((rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(0, 1) * 0.8 + 0.25)).normalized()
        planes.append((n, rnd.uniform(0.66, 0.95)))
    soft = 0.09
    for v in bm.verts:
        d = v.co.normalized()
        p = d * (1.0 + 0.24 * fbm(d * 1.05 + off, 3))
        for (n, dist) in planes:
            s = p.dot(n) - dist
            p -= n * (0.5 * (s + math.sqrt(s * s + soft * soft)))
        p += d * 0.02 * fbm(d * 4.0 + off, 2)
        p = Vector((p.x * size[0], p.y * size[1], p.z * size[2]))
        floor = -sink * size[2]
        p.z = max(p.z, floor) - floor
        v.co = p
    mesh = Mesh()
    bm.verts.ensure_lookup_table()
    verts = [v.co.copy() for v in bm.verts]
    faces = [tuple(v.index for v in f.verts) for f in bm.faces if any(v.co.z > 1.0e-5 for v in f.verts)]
    bm.free()
    mesh.add(verts, faces, 0)
    return mesh


def menhir(seed, lean=0.0):
    """A standing stone, 1 high (render/MenuLobby.h sizes it): a rounded slab, tapering, its top cut aslant."""
    rnd = random.Random(seed)
    off = Vector((rnd.uniform(-40, 40), rnd.uniform(-40, 40), rnd.uniform(-40, 40)))
    sides, levels = 18, 13
    wide, deep = 0.21, 0.14
    verts = []
    cut_n = Vector((rnd.uniform(-0.6, 0.6), rnd.uniform(-0.3, 0.3), 1.0)).normalized()
    cut_d = 0.90
    for i in range(levels + 1):
        t = i / levels
        z = t * 1.04
        taper = 1.0 - 0.42 * t ** 1.7
        for k in range(sides):
            a = TAU * k / sides
            c, s = math.cos(a), math.sin(a)
            # a rounded rectangle (a superellipse)
            r = (abs(c) ** 4.0 + abs(s) ** 4.0) ** (-0.25)
            p = Vector((c * r * wide * taper, s * r * deep * taper, z))
            n = Vector((c, s, 0.15))
            p += n * 0.045 * fbm(Vector((c, s, z * 2.2)) * 1.6 + off, 3)
            p.x += lean * z * z
            sdist = p.dot(cut_n) - cut_d
            if sdist > 0.0:
                p -= cut_n * sdist
            verts.append(p)
    faces = []
    for i in range(levels):
        for k in range(sides):
            k1 = (k + 1) % sides
            faces.append((i * sides + k, i * sides + k1, (i + 1) * sides + k1, (i + 1) * sides + k))
    faces.append(tuple(levels * sides + k for k in range(sides)))
    mesh = Mesh()
    mesh.add(verts, faces, 0)
    return mesh


def lantern():
    """A stone lantern (tōrō), 1.64 high: base, shaft, platform, fire box (its windows id 1), roof, jewel."""
    mesh = Mesh()
    ph = TAU / 12.0  # a flat side toward +y and -y
    lathe(mesh, [(0.36, 0.0), (0.36, 0.085), (0.335, 0.105), (0.29, 0.105), (0.29, 0.185), (0.262, 0.205), (0.12, 0.215)],
          6, 0, ph)
    lathe(mesh, [(0.112, 0.205), (0.104, 0.50), (0.118, 0.512), (0.13, 0.53), (0.13, 0.57), (0.118, 0.588), (0.102, 0.60),
                 (0.096, 0.86)], 16, 0)
    lathe(mesh, [(0.10, 0.85), (0.15, 0.875), (0.262, 0.945), (0.275, 0.96), (0.275, 0.995), (0.26, 1.005), (0.16, 1.005)],
          6, 0, ph)
    # The fire box: six faces, each a frame round a window set back.
    R, z0, z1 = 0.178, 1.005, 1.25
    for k in range(6):
        a0, a1 = ph + TAU * k / 6.0, ph + TAU * (k + 1) / 6.0
        A = Vector((R * math.cos(a0), R * math.sin(a0), 0.0))
        B = Vector((R * math.cos(a1), R * math.sin(a1), 0.0))
        inward = -((A + B) * 0.5).normalized()

        def at(u, w, depth=0.0):
            p = A.lerp(B, u) + inward * depth
            return (p.x, p.y, z0 + (z1 - z0) * w)

        u0, u1, w0, w1, d = 0.24, 0.76, 0.17, 0.80, 0.022
        outer = [at(0, 0), at(1, 0), at(1, 1), at(0, 1)]
        inner = [at(u0, w0), at(u1, w0), at(u1, w1), at(u0, w1)]
        back = [at(u0, w0, d), at(u1, w0, d), at(u1, w1, d), at(u0, w1, d)]
        mesh.add(outer + inner, [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], 0)
        mesh.add(inner + back, [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], 0)
        mesh.add(back, [(0, 1, 2, 3)], 1)
        # A mullion across the window.
        mesh.add([at(0.47, w0, d * 0.4), at(0.53, w0, d * 0.4), at(0.53, w1, d * 0.4), at(0.47, w1, d * 0.4)], [(0, 1, 2, 3)], 0)

    # The roof: a six-sided cap, its slopes hollow, its corners turned up.
    def roof_lift(a, r):
        t = min(max((r - 0.20) / 0.24, 0.0), 1.0)
        return 0.075 * corner6(a - ph) ** 3 * t * t

    lathe(mesh, [(0.17, 1.245), (0.40, 1.262), (0.44, 1.275), (0.445, 1.30), (0.33, 1.335), (0.23, 1.385), (0.15, 1.45),
                 (0.085, 1.49)], 36, 0, ph, outline=lambda a: hexagon(a - ph), lift=roof_lift)
    lathe(mesh, [(0.085, 1.485), (0.058, 1.50), (0.052, 1.515), (0.082, 1.55), (0.088, 1.58), (0.066, 1.615), (0.03, 1.64),
                 (0.004, 1.652)], 12, 0, cap_top=True)
    return mesh


def torii():
    """A myōjin torii, 4.9 high, its posts 3.5 apart. Slots: 0 red lacquer, 1 black lacquer, 2 stone, 3 gold."""
    mesh = Mesh()
    half = 1.75
    for side in (-1.0, 1.0):
        x = side * half
        lathe(mesh, [(0.40, 0.0), (0.40, 0.09), (0.36, 0.12), (0.30, 0.25), (0.225, 0.30)], 16, 2, centre=(x, 0.0))
        start = len(mesh.v)
        lathe(mesh, [(0.212, 0.27), (0.216, 0.80), (0.205, 0.80)], 16, 1, centre=(x, 0.0))
        lathe(mesh, [(0.200, 0.78), (0.196, 1.8), (0.184, 3.0), (0.172, 4.02)], 16, 0, centre=(x, 0.0))
        lathe(mesh, [(0.17, 3.95), (0.25, 3.97), (0.25, 4.06), (0.17, 4.07)], 16, 1, centre=(x, 0.0))
        # The posts lean in a little.
        mesh.move(start, lambda p, s=side: (p.x - s * 0.022 * p.z, p.y, p.z))
    lean = 0.022 * 3.2
    # The tie beam through the posts, its wedges, the strut and its tablet.
    box(mesh, -2.28, 2.28, -0.075, 0.075, 3.10, 3.34, 0)
    for side in (-1.0, 1.0):
        x = side * (half - lean)
        for out in (-1.0, 1.0):
            box(mesh, x + out * 0.20 - 0.035, x + out * 0.20 + 0.035, -0.095, 0.095, 3.07, 3.37, 1)
    box(mesh, -0.11, 0.11, -0.06, 0.06, 3.34, 4.07, 0)
    box(mesh, -0.30, 0.30, 0.06, 0.10, 3.40, 4.00, 3)
    box(mesh, -0.265, 0.265, 0.095, 0.108, 3.435, 3.965, 1)
    box(mesh, -0.30, 0.30, -0.10, -0.06, 3.40, 4.00, 3)
    box(mesh, -0.265, 0.265, -0.108, -0.095, 3.435, 3.965, 1)

    # The two lintels: swept along x, rising toward their ends.
    def sweep(x_half, z_base, shape, mid, rise, slant):
        n = 28
        verts, faces = [], []
        for i in range(n + 1):
            t = -1.0 + 2.0 * i / n
            lifted = rise * abs(t) ** 2.6
            for (y, z) in shape:
                # the ends cut aslant: the top reaches further out than the underside
                x = t * (x_half + slant * (z / shape[-2][1]) * (abs(t) ** 8))
                verts.append((x, y, z_base + z + lifted))
        m = len(shape)
        for i in range(n):
            for k in range(m):
                k1 = (k + 1) % m
                faces.append((i * m + k, (i + 1) * m + k, (i + 1) * m + k1, i * m + k1))
        faces.append(tuple(range(m)))
        faces.append(tuple(reversed(range(n * m, n * m + m))))
        mesh.add(verts, faces, mid)

    sweep(2.52, 4.07, [(-0.135, 0.0), (0.135, 0.0), (0.135, 0.20), (-0.135, 0.20)], 0, 0.26, 0.0)
    sweep(2.78, 4.27, [(-0.17, 0.0), (0.17, 0.0), (0.215, 0.20), (0.0, 0.275), (-0.215, 0.20)], 1, 0.34, 0.16)
    return mesh


ROPE_HALF = 0.595  # m: half the rope's span (render/MenuLobby.h kRopeHalf)


def rope():
    """A shimenawa between two posts 1.19 apart, hanging 4 cm: three twisted strands (slot 0, straw),
    three tassels (0) and four shide (1, paper). Its ends at z 0, x -0.595 and 0.595; nothing of it
    hangs lower than 14 cm under its ends (render/MenuLobby.h hangs it 15.5 cm over the panel)."""
    mesh = Mesh()
    along, around = 96, 8

    def centre(t):
        return Vector((t * ROPE_HALF, 0.0, -0.040 * (1.0 - t * t)))

    def radius(t):
        return 0.0125 + 0.0125 * (1.0 - t * t) ** 0.8

    for strand in range(3):
        verts, faces = [], []
        for i in range(along + 1):
            t = -1.0 + 2.0 * i / along
            c = centre(t)
            tangent = (centre(min(t + 0.01, 1.0)) - centre(max(t - 0.01, -1.0))).normalized()
            up = Vector((0.0, 0.0, 1.0))
            side = tangent.cross(up).normalized()
            up = side.cross(tangent).normalized()
            r = radius(t)
            phase = TAU * (t * ROPE_HALF / 0.085) + TAU * strand / 3.0
            sc = c + (side * math.cos(phase) + up * math.sin(phase)) * (r * 0.50)
            for k in range(around):
                b = TAU * k / around
                verts.append(sc + (side * math.cos(b) + up * math.sin(b)) * (r * 0.60))
        for i in range(along):
            for k in range(around):
                k1 = (k + 1) % around
                faces.append((i * around + k, (i + 1) * around + k, (i + 1) * around + k1, i * around + k1))
        mesh.add(verts, faces, 0)
    for t in (-0.5, 0.0, 0.5):
        c = centre(t)
        r = radius(t)
        top = c.z - r * 0.7
        lathe(mesh, [(0.006, top), (0.0105, top - 0.011), (0.0115, top - 0.015), (0.0085, top - 0.020), (0.0095, top - 0.025),
                     (0.016, top - 0.058), (0.0195, top - 0.080), (0.0, top - 0.076)], 9, 0, centre=(c.x, 0.0))
    for n, t in enumerate((-0.76, -0.26, 0.26, 0.76)):
        c = centre(t)
        z = c.z - radius(t) * 0.6
        w, h = 0.032, 0.030
        x = c.x - w * 0.5
        y = -radius(t) * 0.35
        flip = 1.0 if n % 2 == 0 else -1.0
        # A zigzag streamer: three leaves, each half a width aside and a little forward of the last.
        mesh.add([(c.x - 0.003, y, z + 0.012), (c.x + 0.003, y, z + 0.012), (c.x + 0.003, y, z), (c.x - 0.003, y, z)],
                 [(0, 1, 2, 3)], 1)
        for leaf in range(3):
            x0 = x + flip * w * 0.5 * leaf
            y0 = y - 0.004 * (leaf % 2) - 0.001
            mesh.add([(x0, y0, z), (x0 + w, y0, z), (x0 + w, y0 - 0.003, z - h), (x0, y0 - 0.003, z - h)], [(0, 1, 2, 3)], 1)
            z -= h * 0.96
    return mesh


# --- Shading, occlusion, the vertex list ---------------------------------------------------------


def finish(mesh, angle_deg, ground, rays=72, seed=1, reach=None):
    """Triangles, normals split by angle, occlusion by rays: (vertices [(x,y,z,nx,ny,nz,ao,id)], indices)."""
    # Weld by position.
    key_of, welded, remap = {}, [], []
    for p in mesh.v:
        key = (round(p.x, 5), round(p.y, 5), round(p.z, 5))
        if key not in key_of:
            key_of[key] = len(welded)
            welded.append(p)
        remap.append(key_of[key])
    tris, tri_ids = [], []
    for face, mid in zip(mesh.f, mesh.ids):
        f = [remap[i] for i in face]
        for k in range(1, len(f) - 1):
            a, b, c = f[0], f[k], f[k + 1]
            if a != b and b != c and a != c:
                tris.append((a, b, c))
                tri_ids.append(mid)
    normals, areas = [], []
    for (a, b, c) in tris:
        n = (welded[b] - welded[a]).cross(welded[c] - welded[a])
        areas.append(n.length * 0.5)
        normals.append(n.normalized() if n.length > 1.0e-12 else Vector((0, 0, 1)))
    around = [[] for _ in welded]
    for t, tri in enumerate(tris):
        for i in tri:
            around[i].append(t)
    limit = math.cos(math.radians(angle_deg))
    size = max((p.length for p in welded), default=1.0)
    reach = reach or size * 1.2
    bvh_verts = list(welded)
    bvh_tris = list(tris)
    if ground:
        g = len(bvh_verts)
        e = size * 30.0
        bvh_verts += [Vector((-e, -e, 0)), Vector((e, -e, 0)), Vector((e, e, 0)), Vector((-e, e, 0))]
        bvh_tris += [(g, g + 1, g + 2), (g, g + 2, g + 3)]
    bvh = BVHTree.FromPolygons(bvh_verts, bvh_tris)
    rnd = random.Random(seed)
    dirs = []
    for _ in range(rays):
        u, v = rnd.random(), rnd.random()
        r, phi = math.sqrt(u), TAU * v
        dirs.append((r * math.cos(phi), r * math.sin(phi), math.sqrt(max(0.0, 1.0 - u))))
    out, index, indices = [], {}, []
    for t, tri in enumerate(tris):
        for i in tri:
            n = Vector((0.0, 0.0, 0.0))
            for g in around[i]:
                if normals[g].dot(normals[t]) >= limit:
                    n += normals[g] * areas[g]
            n = n.normalized() if n.length > 1.0e-12 else normals[t]
            p = welded[i]
            key = (i, round(n.x, 3), round(n.y, 3), round(n.z, 3), tri_ids[t])
            if key not in index:
                # The occlusion: rays over the normal's hemisphere, the near hits counting most.
                tangent = n.cross(Vector((0.0, 0.0, 1.0)) if abs(n.z) < 0.9 else Vector((1.0, 0.0, 0.0))).normalized()
                bitangent = n.cross(tangent)
                origin = p + n * (size * 0.004)
                blocked = 0.0
                for (dx, dy, dz) in dirs:
                    d = tangent * dx + bitangent * dy + n * dz
                    hit = bvh.ray_cast(origin, d, reach)
                    if hit[0] is not None:
                        blocked += 1.0 - 0.6 * (hit[3] / reach)
                ao = 1.0 - blocked / rays
                index[key] = len(out)
                out.append((p.x, p.z, -p.y, n.x, n.z, -n.y, ao, float(tri_ids[t])))
            indices.append(index[key])
    return out, indices


def write_header(path, props):
    lines = [
        "// Generated by tools/lobby_assets/lobby_assets.py (Blender %s). Do not edit: change the script and run it again." % bpy.app.version_string,
        "//",
        "// The VR main menu lobby's modelled props (render/MenuLobby.h places and colours them): the",
        "// mod's own meshes, made in Blender from numbers only. No game files.",
        "// Per vertex: x, y, z (m; x right, y up, the prop standing on y 0), nx, ny, nz, ao (0 hidden ..",
        "// 1 open), id (the prop's material slot).",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace tsv::menulobby::assets {",
        "",
        "inline constexpr int kFloats = 8;",
        "struct Asset {",
        "    const char* name;",
        "    const float* v;",
        "    uint32_t vertices;",
        "    const uint16_t* i;",
        "    uint32_t indices;",
        "};",
        "",
        "// (The numbers are written short, as doubles: their narrowing to float is meant.)",
        "#pragma warning(push)",
        "#pragma warning(disable : 4305)",
        "namespace data {",
    ]
    for name, (verts, indices) in props:
        assert len(verts) < 65536, name
        lines.append("inline constexpr float k%s_v[] = {" % name)
        row = []
        for v in verts:
            row.append("%.4g,%.4g,%.4g,%.3g,%.3g,%.3g,%.2g,%d" % (round(v[0], 4), round(v[1], 4), round(v[2], 4), round(v[3], 3),
                                                              round(v[4], 3), round(v[5], 3), round(v[6], 2), int(v[7])))
            if len(row) == 4:
                lines.append("    " + ", ".join(row) + ",")
                row = []
        if row:
            lines.append("    " + ", ".join(row) + ",")
        lines.append("};")
        lines.append("inline constexpr uint16_t k%s_i[] = {" % name)
        for at in range(0, len(indices), 30):
            lines.append("    " + ",".join(str(i) for i in indices[at:at + 30]) + ",")
        lines.append("};")
    lines.append("}  // namespace data")
    lines.append("#pragma warning(pop)")
    lines.append("")
    for name, (verts, indices) in props:
        lines.append("inline constexpr Asset k%s{\"%s\", data::k%s_v, %d, data::k%s_i, %d};  // %d triangles" %
                     (name, name, name, len(verts), name, len(indices), len(indices) // 3))
    lines.append("")
    lines.append("}  // namespace tsv::menulobby::assets")
    lines.append("")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))


def preview(path, props):
    """The props in a row, their baked occlusion as their colour (unlit), rendered by Cycles on the CPU."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    material = bpy.data.materials.new("ao")
    material.use_nodes = True
    tree = material.node_tree
    tree.nodes.clear()
    attribute = tree.nodes.new("ShaderNodeVertexColor")
    attribute.layer_name = "ao"
    emission = tree.nodes.new("ShaderNodeEmission")
    output = tree.nodes.new("ShaderNodeOutputMaterial")
    tree.links.new(attribute.outputs["Color"], emission.inputs["Color"])
    tree.links.new(emission.outputs["Emission"], output.inputs["Surface"])
    tint = {0: (0.8, 0.8, 0.8), 1: (1.0, 0.5, 0.2), 2: (0.5, 0.5, 0.55), 3: (0.9, 0.7, 0.2)}
    x = 0.0
    for name, (verts, indices) in props:
        scale = 2.4 if name.startswith("Menhir") else 3.0 if name == "Rope" else 1.0
        half = max(abs(v[0]) for v in verts) * scale + 0.25
        x += half
        lift = 1.2 if name == "Rope" else 0.0
        me = bpy.data.meshes.new(name)
        me.from_pydata([(v[0] * scale + x, -v[2] * scale, v[1] * scale + lift) for v in verts], [],
                       [tuple(indices[i:i + 3]) for i in range(0, len(indices), 3)])
        colours = me.color_attributes.new("ao", "FLOAT_COLOR", "POINT")
        for i, v in enumerate(verts):
            t = tint.get(int(v[7]), (0.8, 0.8, 0.8))
            colours.data[i].color = (t[0] * v[6], t[1] * v[6], t[2] * v[6], 1.0)
        me.materials.append(material)
        scene.collection.objects.link(bpy.data.objects.new(name, me))
        x += half
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = x * 1.04
    cam_ob = bpy.data.objects.new("cam", cam)
    cam_ob.location = (x * 0.5, -40.0, 9.0)
    cam_ob.rotation_euler = (math.radians(80), 0.0, 0.0)
    scene.collection.objects.link(cam_ob)
    scene.camera = cam_ob
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.04, 0.045, 0.05, 1.0)
    scene.world = world
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 8
    scene.render.threads_mode = "FIXED"
    scene.render.threads = 4
    scene.render.resolution_x = 2400
    scene.render.resolution_y = 520
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "..", "src", "render", "MenuLobbyAssets.h")
    shot = None
    for i, a in enumerate(argv):
        if a == "--out":
            out = argv[i + 1]
        if a == "--preview":
            shot = argv[i + 1]
    props = [
        ("BoulderA", finish(boulder(11, 4), 62.0, True, seed=1)),
        ("BoulderALow", finish(boulder(11, 3), 62.0, True, seed=1)),
        ("BoulderB", finish(boulder(23, 4, (1.0, 1.15, 0.62), 0.25), 62.0, True, seed=2)),
        ("BoulderBLow", finish(boulder(23, 3, (1.0, 1.15, 0.62), 0.25), 62.0, True, seed=2)),
        ("BoulderC", finish(boulder(37, 4, (0.9, 0.85, 1.05), 0.40), 62.0, True, seed=3)),
        ("BoulderCLow", finish(boulder(37, 3, (0.9, 0.85, 1.05), 0.40), 62.0, True, seed=3)),
        ("MenhirA", finish(menhir(5, 0.05), 38.0, True, seed=4)),
        ("MenhirB", finish(menhir(9, -0.09), 38.0, True, seed=5)),
        ("Lantern", finish(lantern(), 38.0, True, seed=6, reach=0.9)),
        ("Torii", finish(torii(), 38.0, True, seed=7, reach=2.5)),
        ("Rope", finish(rope(), 62.0, False, seed=8, reach=0.06)),
    ]
    write_header(out, props)
    total = 0
    for name, (verts, indices) in props:
        print("lobby_assets: %-12s %5d vertices, %5d triangles" % (name, len(verts), len(indices) // 3))
        total += len(indices) // 3
    print("lobby_assets: wrote %s (%d props, %d triangles, %d KB)" % (os.path.normpath(out), len(props), total,
                                                                      os.path.getsize(out) // 1024))
    if shot:
        preview(shot, props)
        print("lobby_assets: preview %s" % shot)


main()
