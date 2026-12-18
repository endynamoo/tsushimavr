"""The dead samurai's own look (docs/SPIRIT-CREATOR.md stage C): where Jin's model, his meshes and their
colour textures are in the player's own install, written into src/game/HeroBodyIndex.h. Only names,
hashes, sizes and the archives' names are written: no mesh, texture or other game data (the mod reads
them from the player's install at runtime).

    python -I tools/hero_body/hero_body_index.py <game dir>

What it finds (our own reading of the player's files; the layout cross-checked against the public
description in the MIT "Ghost of Tsushima Toolkit for Blender" by Dave349234, importer/core.py,
importer/skeleton.py, tex_db.py, texture_manager.py: facts only, no code of it is used):
  - gapack_misc_h.psarc's /hero.xpps (a "KCAP" package): Jin's skeleton, every mesh's record and its
    material, each material's textures by name hash.
  - gapack_meshes.psarc's /meshes/hero_*.xmesh: the meshes (their entries by the MD5 of the name).
  - gapack_bitmaps_*.psarc's /bitmaps/<name>.sps: the textures. A material's texture hash is the game's
    name hash (h = h * 101 + c, lower case) of the texture's own name, which its file name writes with
    the kind's dot as a bar and nothing after the kind: "/bitmaps/hero_body_torso_mtl.msac.d.0.sps" is
    "hero_body_torso_mtl.msac|d" (the name stored in the .sps header), and one with a content hash after
    the kind keeps it: ".msac.d.<hex>.sps" is ".msac|d.<hex>". The colour texture is the ".d." (diffuse)
    one.
Every entry is checked to be stored raw (the mod reads raw entries only).
"""

import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'item_models'))
import item_models_index as im  # noqa: E402  (the DSAR and PSARC readers)

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'src', 'game', 'HeroBodyIndex.h')
KNOWN = (8120115085854712779, 8121310221017043393)  # the asset entries' type hashes in a package's DIC


def name_hash(s):
    h = 0
    for c in s.lower():
        h = (h * 101 + ord(c)) & 0xFFFFFFFFFFFFFFFF
    return h


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def u64(b, o):
    return struct.unpack_from('<Q', b, o)[0]


def material_textures(b):
    """Every texture hash a material of the package's asset names."""
    pkg_h, data_start = u32(b, 24), u32(b, 40)
    out = set()
    cur = pkg_h + 48
    for _ in range(u32(b, pkg_h + 8)):
        kind, sz, off = struct.unpack_from('<III', b, cur)
        cur += 40
        if kind != 2:
            continue
        p, end = data_start + off, data_start + off + sz
        while p < end:
            magic, csz = b[p:p + 4], u32(b, p + 4)
            if magic == b' DIC':
                n = u32(b, p + 8)
                for k in range(n):
                    eoff, eh = struct.unpack_from('<QQ', b, p + 16 + 16 * k)
                    if eh not in KNOWN:
                        continue
                    a = data_start + eoff - 16 + 64
                    mg = u64(b, a + 32 + 48 + 48 + 16 + 64 + 80 + 8)
                    if not mg:
                        continue
                    m = data_start + mg
                    for i in range(u64(b, m + 48)):
                        addr = u64(b, data_start + u64(b, m + 40) + 8 * i)
                        if not addr:
                            continue
                        tex_off, tex_cnt = u64(b, data_start + addr + 48), u64(b, data_start + addr + 56)
                        for t in range(tex_cnt):
                            out.add(u64(b, data_start + tex_off + 32 * t))
            p += 8 + csz
    return out


def main():
    game = sys.argv[1]
    psarc = os.path.join(game, 'cache_pc', 'psarc')
    misc = im.Psarc(os.path.join(psarc, 'gapack_misc_h.psarc'))
    xi = misc.byname['/hero.xpps']
    if not misc.raw(xi):
        raise SystemExit('/hero.xpps is stored compressed')
    xpps = misc.entry(xi)
    wanted = material_textures(xpps)
    meshes = im.Psarc(os.path.join(psarc, 'gapack_meshes.psarc'))
    files = []
    for name in sorted(meshes.byname):
        if name.startswith('/meshes/hero_') and name.endswith('.xmesh'):
            i = meshes.byname[name]
            if meshes.raw(i):
                files.append((name[len('/meshes/'):-len('.xmesh')], meshes.entries[i][0], meshes.entries[i][2]))
    archives = sorted(f for f in os.listdir(psarc) if f.startswith('gapack_bitmaps_') and f.endswith('.psarc'))
    textures = {}
    for ai, a in enumerate(archives):
        p = im.Psarc(os.path.join(psarc, a))
        for name, i in p.byname.items():
            if not name.startswith('/bitmaps/') or not name.endswith('.sps') or '.d.' not in name:
                continue
            stem = name[len('/bitmaps/'):-len('.sps')]
            at = stem.rfind('.d.')
            tail = stem[at + 3:]
            h = name_hash(stem[:at] + '|d' + ('' if tail == '0' else '.' + tail))
            if h in wanted and h not in textures and p.raw(i):
                textures[h] = (ai, p.entries[i][0], p.entries[i][2], name)
    md5x = hashlib.md5(b'/hero.xpps').digest()
    L = []
    L.append('#pragma once\n')
    L.append('// GENERATED by tools/hero_body/hero_body_index.py from the game\'s own archives: do not edit.')
    L.append('// Where Jin\'s model, his meshes and their colour textures are in the player\'s install')
    L.append('// (docs/SPIRIT-CREATOR.md stage C): names, hashes and sizes only; everything is read from the')
    L.append('// install at runtime.\n')
    L.append('#include <cstdint>\n')
    L.append('namespace tsv::herobody::index {\n')
    L.append('struct File {')
    L.append('    const char* name;  // gapack_meshes.psarc /meshes/<name>.xmesh')
    L.append('    uint8_t md5[16];   // its entry\'s name hash in the PSARC table')
    L.append('    uint32_t size;')
    L.append('};\n')
    L.append('// /hero.xpps in gapack_misc_h.psarc: Jin\'s skeleton, records and materials.')
    L.append('inline constexpr const char* kPackageArchive = "gapack_misc_h.psarc";')
    L.append('inline constexpr uint8_t kPackageMd5[16] = {%s};' % ', '.join('0x%02X' % c for c in md5x))
    L.append('inline constexpr uint32_t kPackageSize = %d;\n' % misc.entries[xi][2])
    L.append('inline constexpr File kMeshes[] = {')
    for n, md5, size in files:
        L.append('    {"%s", {%s}, %d},' % (n, ', '.join('0x%02X' % c for c in md5), size))
    L.append('};')
    L.append('inline constexpr int kMeshCount = static_cast<int>(sizeof(kMeshes) / sizeof(kMeshes[0]));\n')
    L.append('inline constexpr const char* kArchives[] = {%s};' % ', '.join('"%s"' % a for a in archives))
    L.append('inline constexpr int kArchiveCount = static_cast<int>(sizeof(kArchives) / sizeof(kArchives[0]));\n')
    L.append('// A colour texture (".d." in its name) a material of /hero.xpps names, by its name hash (sorted).')
    L.append('struct Texture {')
    L.append('    uint64_t hash;     // the game\'s name hash of its name without ".sps"')
    L.append('    uint8_t archive;   // in kArchives')
    L.append('    uint8_t md5[16];   // its entry\'s name hash in that PSARC\'s table')
    L.append('    uint32_t size;')
    L.append('};')
    L.append('inline constexpr Texture kTextures[] = {')
    for h in sorted(textures):
        ai, md5, size, name = textures[h]
        L.append('    {0x%016XULL, %d, {%s}, %d},  // %s' % (h, ai, ', '.join('0x%02X' % c for c in md5), size,
                                                          name[len('/bitmaps/'):]))
    L.append('};')
    L.append('inline constexpr int kTextureCount = static_cast<int>(sizeof(kTextures) / sizeof(kTextures[0]));\n')
    L.append('}  // namespace tsv::herobody::index')
    open(OUT, 'w', newline='\n').write('\n'.join(L) + '\n')
    print('%d meshes, %d colour textures of %d named by the materials -> %s' % (len(files), len(textures),
                                                                               len(wanted), OUT))


if __name__ == '__main__':
    main()
