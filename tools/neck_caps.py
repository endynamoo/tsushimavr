r"""The gore caps that close a flying head's neck, for src/game/NeckCaps.h (docs/DECAPITATION.md
"The head's neck closed").

A man's own model carries the caps the game shows on his arm once that arm is cut off: the stump list
of the game's own arm rows (218BEF2E38174589 the left, 3D1DB7463D0B575C the right, Dismember.h), and
the Japanese men's "jpm_body_arms_r_cap". This script measures each one in his model's bind space:

  - the rim: the cap mesh's one open edge (its most detailed level): its middle, and its half sizes
    along the two directions across the cap (A: the bind space's up, less the normal's share; B: the
    normal crossed with A);
  - the normal: the area vector of its triangles, the way the gore faces (out of the arm);
  - the joints its vertices are weighted to (the first one and a mask of the next 31).

Only numbers go in the header. The formats are read as the MIT-licensed public Ghost of Tsushima
Blender Toolkit (Dave349234) reads them. Run it on the player's own unpacked copy:

  python -I tools/neck_caps.py <the folder of *.xmesh> <core_common.sprig.xpps>
"""
import os
import struct
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "game", "NeckCaps.h")
MASK = (1 << 64) - 1
POS16, POS32, JOINTS, WEIGHTS = 3252492, 3254029, 11642124, 11640842
ROWS = {0x218BEF2E38174589: 0, 0x3D1DB7463D0B575C: 1}  # the left arm's, the right arm's
JPM_CAP = "jpm_body_arms_r_cap_grp"


def name_hash(s):
    h = 0
    for c in s.lower():
        h = (h * 101 + ord(c)) & MASK
    return h


class Package:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.b = f.read()
        self.start = self.u("I", 40)[0]

    def u(self, fmt, at):
        return struct.unpack_from("<" + fmt, self.b, at)

    def at(self, offset):
        return self.start + offset

    def definitions(self):
        """Each model definition with the arm rows or the Japanese men's cap: (its groups' hashes, its
        groups' mesh ranges, its meshes' offsets, {group index: side})."""
        found = {}
        for key in list(ROWS) + [name_hash(JPM_CAP)]:
            pat, p = struct.pack("<Q", key), -1
            while True:
                p = self.b.find(pat, p + 1)
                if p < 0:
                    break
                if p % 8 == 0:
                    found.setdefault(key, []).append(p)
        cap = name_hash(JPM_CAP)
        for at in found.get(cap, []):
            # In a sorted group index {hash, record}, which follows the records.
            a = at
            while 0 < self.u("Q", a - 8)[0] < (1 << 40) and self.u("q", a - 16)[0] < self.u("q", a)[0]:
                a -= 16
            yield from self._table(a, {cap: 1})
        for at in found.get(0x218BEF2E38174589, []):
            # In a definition's rows {key, data}: find who points at the rows' first.
            for first in (at, at - 16):
                p, pat = -1, struct.pack("<Q", first - self.start)
                while True:
                    p = self.b.find(pat, p + 1)
                    if p < 0:
                        break
                    if 0 < self.u("i", p + 8)[0] <= 8:
                        yield from self._rows(p - 0x398, first, self.u("i", p + 8)[0])

    def _groups(self, d):
        rec, n = self.u("Qi", d + 0x90)
        meshes, count = self.u("QQ", d + 0xC0)
        if not 8 <= n <= 4096 or not 0 < count < 10000:
            return None
        rec = self.at(rec)
        hashes = [0] * n
        for i in range(n):
            h, r = self.u("QQ", rec + n * 0x40 + i * 16)
            hashes[(self.at(r) - rec) // 0x40] = h
        ranges = [self.u("HH", rec + i * 0x40) for i in range(n)]
        return hashes, ranges, self.u("%dQ" % count, self.at(meshes))

    def _rows(self, d, first, count):
        g = self._groups(d)
        if g is None:
            return
        caps = {}
        for i in range(count):
            key, data = self.u("QQ", first + i * 16)
            if key not in ROWS:
                continue
            defs = self.u("Q", self.at(data) + 0x20)[0]
            fragment = self.at(self.u("Q", self.at(self.u("Q", self.at(defs))[0]))[0])
            stumps, n = self.u("Qi", fragment + 0x340)
            for s in self.u("%dH" % n, self.at(stumps)):
                caps[s] = ROWS[key]
        yield g + (caps,)

    def _table(self, sorted_at, want):
        # The count: the index is sorted to its end; the records (0x40 each) end where it begins, and
        # the definition holds their place and count.
        n = 1
        while 0 < self.u("Q", sorted_at + n * 16 + 8)[0] < (1 << 40) and (
                self.u("q", sorted_at + n * 16 - 16)[0] < self.u("q", sorted_at + n * 16)[0]):
            n += 1
        p = self.b.find(struct.pack("<Qi", sorted_at - n * 0x40 - self.start, n))
        g = self._groups(p - 0x90) if p >= 0 else None
        if g:
            yield g + ({i: want[h] for i, h in enumerate(g[0]) if h in want},)


def mesh_files(folder):
    where = {}
    for f in os.listdir(folder):
        if not f.endswith(".xmesh"):
            continue
        with open(os.path.join(folder, f), "rb") as h:
            b = h.read(1 << 16)
        if b[:4] != b"SMBS":
            continue
        data, n, pos = struct.unpack_from("<Q", b, 24)[0], struct.unpack_from("<I", b, 40)[0], 44
        for _ in range(n):
            if pos + 15 > len(b):
                break
            key, faces, lod, streams = struct.unpack_from("<QIHB", b, pos)
            if pos + 15 + 4 * streams > len(b):
                break
            where[key] = (f, data, faces, lod, struct.unpack_from("<%dI" % streams, b, pos + 15))
            pos += 15 + 4 * streams
    return where


def load(pk, folder, where, offset):
    a = pk.at(offset)
    origin, scale = np.array(pk.u("3f", a + 56)), pk.u("f", a + 68)[0]
    key, attrs, n, indices = pk.u("Q", a + 80)[0], pk.u("Q", a + 96)[0], pk.u("Q", a + 112)[0], pk.u("I", a + 152)[0]
    if key not in where or n > 40:
        return None
    f, data, faces, _, streams = where[key]
    with open(os.path.join(folder, f), "rb") as h:
        b = h.read()
    layout = [pk.u("III", pk.at(attrs) + i * 24 + 8) for i in range(n)]

    def stream(i, dtype, columns):
        _, stride, count = layout[i]
        raw = np.frombuffer(b, np.uint8, stride * count, data + streams[i]).reshape(count, stride)
        return raw[:, :np.dtype(dtype).itemsize * columns].copy().view(dtype).reshape(count, columns)

    place = next(i for i in range(n) if layout[i][0] in (POS16, POS32))
    if layout[place][0] == POS16:
        points = stream(place, "<i2", 3) / 32767.0 * scale + origin
    else:
        points = stream(place, "<f4", 3).astype(float)
    ji = [i for i in range(n) if layout[i][0] == JOINTS][-1]
    wi = [i for i in range(n) if layout[i][0] == WEIGHTS][-1]
    joints, raw = stream(ji, "<i2", 4).astype(int), stream(wi, np.uint8, 4).astype(int)
    weights = np.zeros((len(joints), 4))
    for k in (1, 2, 3):
        weights[:, k] = np.where(joints[:, k] != -1, raw[:, k - 1], 0)
    weights[:, 0] = np.maximum(0, 255 - weights[:, 1:].sum(1))
    triangles = np.frombuffer(b, "<u2", indices // 3 * 3, data + faces).reshape(-1, 3).astype(int)
    return points, triangles, joints, weights


def rim(points, triangles):
    """The longest open edge of the mesh (its vertices welded by place)."""
    welded, index = {}, []
    for p in points:
        index.append(welded.setdefault(tuple(np.round(p, 2)), len(welded)))
    places, edges, after = np.array(list(welded)), set(), {}
    for t in np.array(index)[triangles]:
        edges.update((t[a], t[b]) for a, b in ((0, 1), (1, 2), (2, 0)) if t[a] != t[b])
    for a, b in edges:
        if (b, a) not in edges:
            after.setdefault(a, []).append(b)
    best, used = [], set()
    for a in after:
        if a in used:
            continue
        loop = [a]
        used.add(a)
        while True:
            nxt = [x for x in after.get(loop[-1], []) if x not in used]
            if not nxt:
                break
            loop.append(nxt[0])
            used.add(nxt[0])
        if len(loop) > len(best):
            best = loop
    return places[best]


def measure(points, triangles, joints, weights):
    normal = np.cross(points[triangles[:, 1]] - points[triangles[:, 0]],
                      points[triangles[:, 2]] - points[triangles[:, 0]]).sum(0)
    normal /= np.linalg.norm(normal)
    a = np.array([0.0, 0.0, 1.0]) - normal[2] * normal
    a /= np.linalg.norm(a)
    b = np.cross(normal, a)
    edge = rim(points, triangles)
    u, v, w = edge @ a, edge @ b, edge @ normal
    centre = a * (u.max() + u.min()) / 2 + b * (v.max() + v.min()) / 2 + normal * w.mean()
    used = sorted({int(j) for j, x in zip(joints.ravel(), weights.ravel()) if x > 0 and j >= 0})
    return centre, normal, ((u.max() - u.min()) / 2, (v.max() - v.min()) / 2), used


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    folder, packages = sys.argv[1], sys.argv[2:]
    where, caps = mesh_files(folder), {}
    for path in packages:
        pk = Package(path)
        for hashes, ranges, meshes, sides in pk.definitions():
            for group, side in sides.items():
                h = hashes[group]
                if h in caps:
                    continue
                loaded = [m for m in (load(pk, folder, where, meshes[i]) for i in range(*ranges[group])) if m]
                if not loaded:
                    print("%016X: its meshes are not in %s" % (h, folder))
                    continue
                finest = measure(*max(loaded, key=lambda m: len(m[0])))
                joints = sorted({j for m in loaded for j in measure_joints(m)})
                if joints[-1] - joints[0] > 31:
                    print("%016X: its joints %s do not fit the mask: left out" % (h, joints))
                    continue
                caps[h] = (side, finest[0], finest[1], finest[2], joints)
    lines = [
        "#pragma once",
        "",
        "// Generated by tools/neck_caps.py from the player's own unpacked meshes and packages (numbers",
        "// only). Do not edit by hand: run the script again. The arm's gore caps that close a flying",
        "// head's neck (Decap.h \"The head's neck closed\"): the group's hash, the arm (0 left, 1 right),",
        "// and in his model's bind space (cm) the middle of the cap's rim, the way its gore faces, the",
        "// rim's half sizes (along up less the normal's share, and across it), the first joint its",
        "// vertices are weighted to and a mask of it and the next 31. Sorted by hash.",
        "",
        "#include <cstdint>",
        "",
        "namespace tsv::decap {",
        "",
        "struct NeckCap {",
        "    uint64_t hash;",
        "    uint8_t side;",
        "    float at[3];",
        "    float normal[3];",
        "    float half[2];",
        "    int16_t joint;",
        "    uint32_t joints;",
        "};",
        "",
        "inline constexpr NeckCap kNeckCaps[] = {",
    ]
    for h in sorted(caps):
        side, centre, normal, half, joints = caps[h]
        mask = sum(1 << (j - joints[0]) for j in joints)
        lines.append("    {0x%016Xull, %d, {%.1ff, %.1ff, %.1ff}, {%.3ff, %.3ff, %.3ff}, {%.1ff, %.1ff}, %d, 0x%Xu},"
                     % ((h, side) + tuple(centre) + tuple(normal) + tuple(half) + (joints[0], mask)))
    lines += [
        "};",
        "inline constexpr int kNeckCapCount = static_cast<int>(sizeof(kNeckCaps) / sizeof(kNeckCaps[0]));",
        "",
        "}  // namespace tsv::decap",
        "",
    ]
    with open(OUT, "w", newline="\n") as f:
        f.write("\n".join(lines))
    print(len(caps), "caps ->", OUT)


def measure_joints(m):
    return {int(j) for j, x in zip(m[2].ravel(), m[3].ravel()) if x > 0 and j >= 0}


if __name__ == "__main__":
    main()
