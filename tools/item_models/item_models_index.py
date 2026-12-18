"""Inventory v2 (docs/INVENTORY-3D.md): the index of the game's item meshes in the player's own install,
written into src/game/ItemModelIndex.h. Only names, hashes, sizes and offsets are written: no mesh,
texture or other game data (the mod reads the meshes from the player's install at runtime).

    python -I tools/item_models/item_models_index.py --targets <game> > targets.txt
    item_models_scan.exe targets.txt <game>/cache_pc/psarc/gapack_misc_*.psarc > hits.txt
    python -I tools/item_models/item_models_index.py --write <game> hits.txt

--targets: every submesh hash of the meshes below (from gapack_meshes.psarc), one "<hex> <name>" a line.
--write:   checks every place the scan found (the record's scale, attribute count, formats and
           index count), keeps one per submesh, and writes the header.

The formats (our own reading; the facts cross-checked against the MIT "Ghost of Tsushima Toolkit for
Blender" by Dave349234, importer/core.py and utils.py, as a public description of the layout; no code
of it is used):
  - gapack_*.psarc: a DSAR of LZ4 blocks around a PSARC (src/game/ClassBank.h documents both); the
    PSARC's entry 0 is the manifest of names, NUL separated, in entry order from 1.
  - .xmesh ("SMBS"): u64 at 24 the buffers' start; u32 at 40 the submesh count; then per submesh
    {u64 mesh hash, u32 index offset, u16 lod (its high byte the detail class, lower = finer),
    u8 stream count n, u32 stream offset x n}; offsets from the buffers' start; u16 indices.
  - the record (in a package, .xpps "KCAP", wherever the game keeps it: found by its hash):
    at hash-24 {f32 offset xyz, f32 scale}, hash at +0, u64 attribute-table offset at +16, u64
    attribute count at +32, u32 index count at +72, and the attribute table right after the record
    at +96: 24 bytes each {u64, u32 format, u32 stride, u32 count, u32}.
"""

import hashlib
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'src', 'game', 'ItemModelIndex.h')

# The meshes the mod draws (src/game/ItemModelTable.h maps the items to them).
MESHES = [
    'katana_shimura_geom', 'katana_kaede_geom', 'katana_disciple_geom',
    'tanto_kaede_geom', 'tanto_ryuzo_geom', 'bow_medium_hero_rank1_geom', 'hero_ghost_throwing_dagger',
    'hero_sakai_armor_rank1_helmet', 'hero_samurai_elite_helmet', 'hero_monkey_armor_helmet_rank_1',
    'hero_kamakura_armor_helmet', 'hero_mask_half_cloth', 'hero_mask_half_skull', 'hero_mask_half_menpo',
    'hero_mask_half_wolf', 'hero_mask_tengu_crow', 'hero_mask_kibafudo', 'hero_oni_mask_01', 'hero_oni_mask_02',
    'hero_oni_mask_03', 'hero_oni_mask_04', 'hero_oni_mask_05', 'mongol_t3_sword_geom', 'mongol_t5_sword_geom',
    'mongol_t3_spear_geom', 'mongol_shield_rank1_geom', 'mongol_shield_heavy_geom', 'mongol_t5_large_axe_geom',
    'mongol_dagger_grenader_01_geom', 'wakizashi_prop',
    # The dead samurai at the spirit start (docs/SPIRIT-CREATOR.md stage B, game/DeadSamurai.h): the
    # game's own lying samurai bodies, static posed meshes, drawn by the mod in the world.
    'corpse_samurai_a_face_down_a_geom', 'corpse_samurai_a_face_up_a_geom',
    'corpse_samurai_b_face_down_a_geom', 'corpse_samurai_b_face_up_a_geom',
]

POSITION_FORMATS = (3252492, 3254029)


def lz4_block(src, dn):
    dst = bytearray()
    i, n = 0, len(src)
    while i < n:
        t = src[i]; i += 1
        lit = t >> 4
        if lit == 15:
            while True:
                b = src[i]; i += 1; lit += b
                if b != 255:
                    break
        dst += src[i:i + lit]; i += lit
        if i >= n:
            break
        off = src[i] | (src[i + 1] << 8); i += 2
        ml = t & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1; ml += b
                if b != 255:
                    break
        ml += 4
        s = len(dst) - off
        for k in range(ml):
            dst.append(dst[s + k])
    if len(dst) != dn:
        raise ValueError('lz4 size')
    return bytes(dst)


class Dsar:
    def __init__(self, path):
        self.f = open(path, 'rb')
        h = self.f.read(0x20)
        if h[:4] != b'DSAR':
            raise ValueError('not a DSAR: ' + path)
        cnt = struct.unpack_from('<I', h, 8)[0]
        tab = self.f.read(cnt * 0x20)
        self.chunks = [struct.unpack_from('<QQIIB', tab, c * 0x20) for c in range(cnt)]
        self.cache = {}

    def chunk(self, c):
        if c not in self.cache:
            oo, fo, so, si, kind = self.chunks[c]
            self.f.seek(fo)
            raw = self.f.read(si)
            if len(self.cache) > 32:
                self.cache.clear()
            self.cache[c] = lz4_block(raw, so) if kind == 3 else raw if kind == 0 else b'\0' * so
        return self.cache[c]

    def read(self, off, n):
        lo, hi = 0, len(self.chunks) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if self.chunks[mid][0] <= off:
                lo = mid
            else:
                hi = mid - 1
        out = bytearray()
        c = lo
        while n > 0 and c < len(self.chunks):
            oo, fo, so, si, kind = self.chunks[c]
            s = off - oo
            take = min(n, so - s)
            out += self.chunk(c)[s:s + take]
            off += take; n -= take; c += 1
        return bytes(out)


class Psarc:
    def __init__(self, path):
        self.d = Dsar(path)
        h = self.d.read(0, 32)
        if h[:4] != b'PSAR':
            raise ValueError('not a PSARC')
        _, comp, toc, esz, ents, bsz, _ = struct.unpack('>I4sIIIII', h[4:32])
        self.bsz = bsz
        t = self.d.read(0, toc)
        self.entries = []
        p = 32
        for _ in range(ents):
            md5 = t[p:p + 16]
            first = struct.unpack('>I', t[p + 16:p + 20])[0]
            size = int.from_bytes(t[p + 20:p + 25], 'big')
            off = int.from_bytes(t[p + 25:p + 30], 'big')
            self.entries.append((md5, first, size, off))
            p += esz
        nb = (toc - p) // 2
        self.blocks = struct.unpack('>%dH' % nb, t[p:p + nb * 2])
        names = self.entry(0).decode('utf8', 'replace').split('\x00')
        # The table is sorted by the names' MD5 (the manifest is in name order): an entry is found by
        # the MD5 of its name as the manifest writes it.
        md5s = {e[0]: i for i, e in enumerate(self.entries)}
        self.byname = {}
        for nm in names:
            i = md5s.get(hashlib.md5(nm.encode()).digest())
            if i is not None:
                self.byname[nm] = i

    def raw(self, i):
        md5, first, size, off = self.entries[i]
        nblocks = (size + self.bsz - 1) // self.bsz
        for b in range(nblocks):
            z = self.blocks[first + b]
            want = self.bsz if b + 1 < nblocks else size - b * self.bsz
            if z not in (0, want):
                return False
        return True

    def entry(self, i):
        import zlib
        md5, first, size, off = self.entries[i]
        out = bytearray()
        b, pos = first, off
        while len(out) < size:
            z = self.blocks[b]
            remain = size - len(out)
            want = z if z else self.bsz
            data = self.d.read(pos, want)
            pos += want
            if z == 0 or z == min(self.bsz, remain):
                out += data[:remain]
            else:
                out += zlib.decompress(data)
            b += 1
        return bytes(out[:size])


def submeshes(x):
    if x[:4] != b'SMBS':
        raise ValueError('not SMBS')
    n = struct.unpack_from('<I', x, 40)[0]
    p = 44
    out = []
    for _ in range(n):
        mh, idx = struct.unpack_from('<QI', x, p)
        lod = struct.unpack_from('<H', x, p + 12)[0]
        nv = x[p + 14]
        out.append((mh, lod, nv))
        p += 15 + 4 * nv
    return out


def main():
    mode, game = sys.argv[1], sys.argv[2]
    psarc = os.path.join(game, 'cache_pc', 'psarc')
    meshes = Psarc(os.path.join(psarc, 'gapack_meshes.psarc'))
    info = {}
    for name in MESHES:
        i = meshes.byname['/meshes/%s.xmesh' % name]
        if not meshes.raw(i):
            raise SystemExit(name + ' is stored compressed in the PSARC: the mod reads raw entries only')
        info[name] = (i, meshes.entries[i], submeshes(meshes.entry(i)))
    if mode == '--targets':
        for name, (_, _, subs) in info.items():
            for mh, lod, nv in subs:
                print('%016X %s' % (mh, name))
        return
    hits = sys.argv[3]
    want = {}
    for name, (_, _, subs) in info.items():
        for mh, lod, nv in subs:
            want[mh] = (name, nv)
    found = {}
    arcs = {}
    for line in open(hits):
        path, off, name = line.rsplit(' ', 2)
        off = int(off)
        letter = os.path.basename(path).replace('gapack_misc_', '').replace('.psarc', '')
        if len(letter) != 1:
            continue
        if letter not in arcs:
            arcs[letter] = Dsar(path)
        b = arcs[letter].read(off - 24, 24 + 96 + 24 * 24)
        mh = struct.unpack_from('<Q', b, 24)[0]
        if mh not in want or mh in found:
            continue
        sc = struct.unpack_from('<f', b, 12)[0]
        na = struct.unpack_from('<Q', b, 24 + 32)[0]
        fc = struct.unpack_from('<I', b, 24 + 72)[0]
        if not (0 < sc < 1e5) or na != want[mh][1] or not fc or fc % 3:
            continue
        attrs = [struct.unpack_from('<III', b, 24 + 96 + 24 * i + 8) for i in range(na)]
        if attrs[0][0] not in POSITION_FORMATS or any(a[2] != attrs[0][2] or not 0 < a[1] <= 64 for a in attrs):
            continue
        found[mh] = (letter, off)
    lines = []
    lines.append('#pragma once\n')
    lines.append('// GENERATED by tools/item_models/item_models_index.py from the game\'s own archives: do not edit.')
    lines.append('// Where the item meshes the inventory draws are in the player\'s install (docs/INVENTORY-3D.md):')
    lines.append('// names, hashes, sizes and offsets only; the meshes are read from the install at runtime.\n')
    lines.append('#include <cstdint>\n')
    lines.append('namespace tsv::itemmodel::index {\n')
    lines.append('struct Mesh {')
    lines.append('    const char* name;     // gapack_meshes.psarc /meshes/<name>.xmesh')
    lines.append('    uint8_t md5[16];      // its entry\'s name hash in the PSARC table')
    lines.append('    uint32_t size;        // its bytes')
    lines.append('    uint16_t firstRecord; // in kRecords')
    lines.append('    uint16_t records;')
    lines.append('};\n')
    lines.append('struct Record {')
    lines.append('    uint64_t hash;        // the submesh\'s')
    lines.append('    char archive;         // gapack_misc_<archive>.psarc')
    lines.append('    uint64_t at;          // the hash\'s place in that archive\'s decoded output')
    lines.append('};\n')
    recs = []
    mesh_lines = []
    missing = 0
    for name in MESHES:
        _, (md5, first, size, off), subs = info[name]
        start = len(recs)
        for mh, lod, nv in subs:
            if mh in found:
                recs.append((mh, found[mh][0], found[mh][1]))
            else:
                missing += 1
        mesh_lines.append('    {"%s", {%s}, %d, %d, %d},' % (
            name, ', '.join('0x%02X' % c for c in md5), size, start, len(recs) - start))
    lines.append('inline constexpr Mesh kMeshes[] = {')
    lines += mesh_lines
    lines.append('};')
    lines.append('inline constexpr int kMeshCount = static_cast<int>(sizeof(kMeshes) / sizeof(kMeshes[0]));\n')
    lines.append('inline constexpr Record kRecords[] = {')
    for mh, letter, off in recs:
        lines.append("    {0x%016XULL, '%s', %dULL}," % (mh, letter, off))
    lines.append('};')
    lines.append('inline constexpr int kRecordCount = static_cast<int>(sizeof(kRecords) / sizeof(kRecords[0]));\n')
    lines.append('}  // namespace tsv::itemmodel::index')
    open(OUT, 'w', newline='\n').write('\n'.join(lines) + '\n')
    print('%d meshes, %d records, %d submeshes without one -> %s' % (len(MESHES), len(recs), missing, OUT))


if __name__ == '__main__':
    main()
