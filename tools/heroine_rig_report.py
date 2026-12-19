"""Compare the hero's and the Legends heroine's rigs and model groups (docs/FEMALE-SAMURAI.md).

Reads the player's own packages, read only: hero.xpps and heroine.xpps (unpacked from
gapack_misc_h.psarc into a scratch folder, never into the repo). Writes nothing; prints
names, joint numbers, rest positions (cm) and counts only, which is all the docs keep.

The skeleton block ('60SE': joint count, parent list, rest pose as 12 floats per joint:
rotation x y z w, translation, scale) is read the way the MIT-licensed GoT Blender Toolkit
(Dave349234) documents in its importer; nothing of it is copied. The joint names are the
game's name hashes (lower case, h = h * 101 + c), one u64 per joint in the rig's name table.

    python -I tools/heroine_rig_report.py <dir with hero.xpps and heroine.xpps> [mesh_names.txt]

mesh_names.txt (optional): one mesh name a line (the names in gapack_meshes.psarc) to name
the model groups.
"""
import math
import os
import struct
import sys


def name_hash(s):
    h = 0
    for c in s.lower():
        h = (h * 101 + ord(c)) & 0xFFFFFFFFFFFFFFFF
    return h


def u32(d, o):
    return struct.unpack_from('<I', d, o)[0]


def u64(d, o):
    return struct.unpack_from('<Q', d, o)[0]


SKELETON_KEYS = (8120115085854712779, 8121310221017043393)


def skeleton(d):
    """The first 60SE skeleton of a model package: count, parents, bones (12 floats each)."""
    pkg = u32(d, 24)
    ds = u32(d, 40)
    cnt = u32(d, pkg + 8)
    cur = pkg + 48
    for _ in range(cnt):
        kind, size, off = struct.unpack_from('<3I', d, cur)
        cur += 40
        if kind != 2:
            continue
        p = ds + off
        end = p + size
        while p < end:
            magic = d[p:p + 4]
            csz = u32(d, p + 4)
            cs = p + 8
            if magic == b' DIC':
                n = u32(d, cs)
                for i in range(n):
                    eo, eh = struct.unpack_from('<QQ', d, cs + 8 + 16 * i)
                    if eh not in SKELETON_KEYS:
                        continue
                    head = ds + eo - 16
                    si = u64(d, head + 64 + 336)
                    if not si:
                        continue
                    o = ds + si
                    skel_off, par_off, par_end = u64(d, o + 16), u64(d, o + 32), u64(d, o + 40)
                    a = ds + skel_off
                    if d[a:a + 4] != b'60SE':
                        continue
                    nb = struct.unpack_from('<H', d, a + 16)[0]
                    bo = a + 24 + struct.unpack_from('<i', d, a + 24)[0]
                    parents = [-1] * nb
                    for k in range((par_end - par_off) // 4):
                        idx, fl = struct.unpack_from('<Hh', d, ds + par_off + 4 * k)
                        pi = fl & 0x7FFF
                        if idx < nb:
                            parents[idx] = -1 if pi == 0x7FFF else pi
                    bones = [struct.unpack_from('<12f', d, bo + 48 * i) for i in range(nb)]
                    return nb, parents, bones
            p = cs + csz
    raise SystemExit('no 60SE skeleton found')


def name_table(d, n):
    """The rig's joint name hashes: n u64 starting with c_root's hash, holding c_head and the hands."""
    root = struct.pack('<Q', name_hash('c_root'))
    must = {name_hash(x) for x in ('c_head', 'l_hand', 'r_hand', 'l_foot', 'r_foot')}
    i = d.find(root)
    while i >= 0:
        if i + 8 * n <= len(d):
            hs = list(struct.unpack_from('<%dQ' % n, d, i))
            if must <= set(hs) and len(set(hs)) > n * 0.95:
                return hs
        i = d.find(root, i + 1)
    raise SystemExit('no joint name table found')


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qrot(q, v):
    x, y, z, w = q
    r = qmul(qmul(q, (v[0], v[1], v[2], 0.0)), (-x, -y, -z, w))
    return r[:3]


def rest_world(parents, bones):
    pos, rot = [None] * len(bones), [None] * len(bones)
    for i, b in enumerate(bones):
        q, t, p = tuple(b[0:4]), tuple(b[4:7]), parents[i]
        if p < 0:
            pos[i], rot[i] = t, q
        else:
            rot[i] = qmul(rot[p], q)
            r = qrot(rot[p], t)
            pos[i] = tuple(pos[p][k] + r[k] for k in range(3))
    return pos


def subtree(parents, r):
    out = []
    for j in range(len(parents)):
        k = j
        while k >= 0 and k != r:
            k = parents[k]
        if k == r:
            out.append(j)
    return out


def ranges(js):
    """[3, 4, 5, 9] -> '3..5 + 9'."""
    js = sorted(js)
    out, start = [], None
    for i, j in enumerate(js):
        if start is None:
            start = j
        if i + 1 == len(js) or js[i + 1] != j + 1:
            out.append('%d' % start if start == j else '%d..%d' % (start, j))
            start = None
    return ' + '.join(out)


def groups(d, names):
    """The model's group index: 16-byte rows {hash of '<name>_grp', offset}, found from a known row."""
    probes = [name_hash(x + '_grp') for x in ('hero_head', 'jpf_01_head')]
    for h in probes:
        i = d.find(struct.pack('<Q', h))
        while i >= 0:
            # Walk back and forward over rows whose offsets look like offsets into the file.
            def ok(o):
                return o >= 0 and o + 16 <= len(d) and 0 < u64(d, o + 8) < len(d)
            a = i
            while ok(a - 16):
                a -= 16
            b = i
            while ok(b + 16):
                b += 16
            rows = [u64(d, o) for o in range(a, b + 16, 16)]
            if len(rows) > 50:
                return a, rows
            i = d.find(struct.pack('<Q', h), i + 1)
    return None, []


# Group names that are no mesh name: from the gear catalogue (reiko_quiver) and a search of the
# heroine's remaining hashes with the mesh names' words (2026-12-18, docs/FEMALE-SAMURAI.md 7.2).
EXTRA_GROUPS = ('reiko_quiver', 'masako_costume', 'masako_l_shoulder_armor', 'masako_r_shoulder_armor',
                'masako_weapons', 'reiko_body_arms', 'reiko_body_hands', 'reiko_costume_lower_body',
                'reiko_costume_upper_body', 'reiko_weapons')


def records(d, at, n):
    """The index's rows with their group records (64 bytes, at the data section + the row's offset):
    the part range, the child-object range, the subtree in the group list, the simulated parts."""
    ds = u32(d, 40)
    out = []
    for i in range(n):
        h, o = struct.unpack_from('<QQ', d, at + 16 * i)
        w = struct.unpack_from('<12H', d, ds + o)
        out.append(dict(hash=h, at=o, parts=w[1] - w[0], objects=w[3] - w[2], subtree=w[7] - w[6], sim=w[11] - w[10]))
    return sorted(out, key=lambda r: r['at'])


def main():
    folder = sys.argv[1]
    mesh_names = []
    if len(sys.argv) > 2:
        mesh_names = [x.strip() for x in open(sys.argv[2], errors='replace') if x.strip()]
    rig = {}
    for who in ('hero', 'heroine'):
        d = open(os.path.join(folder, who + '.xpps'), 'rb').read()
        n, parents, bones = skeleton(d)
        rig[who] = dict(d=d, n=n, parents=parents, pos=rest_world(parents, bones), names=name_table(d, n))
    A, B = rig['hero'], rig['heroine']
    ia = {h: i for i, h in enumerate(A['names'])}
    ib = {h: i for i, h in enumerate(B['names'])}
    print('joints: hero %d, heroine %d; names shared %d' % (A['n'], B['n'], len(set(ia) & set(ib))))

    def P(rg, i):
        return '(%.1f, %.1f, %.1f)' % tuple(rg['pos'][i])

    print('\n# Body measures (cm, model space: +x forward, +y left, +z up)')
    for label, nm in [('hips', 'c_hips'), ('chest', 'c_spine3'), ('neck', 'c_neck'), ('skull', 'c_head'),
                      ('L eye', 'l_eye'), ('R eye', 'r_eye'), ('jaw', 'jaw'), ('L upper arm', 'l_arm'),
                      ('R upper arm', 'r_arm'), ('L forearm', 'l_forearm'), ('L hand', 'l_hand'),
                      ('L hip', 'l_upleg'), ('L knee', 'l_leg'), ('L ankle', 'l_foot'), ('L toe', 'l_ball')]:
        h = name_hash(nm)
        a, b = ia.get(h), ib.get(h)
        print('%-12s hero %4s %-22s heroine %4s %-22s %s' % (
            label, a, P(A, a) if a is not None else '-', b, P(B, b) if b is not None else '-',
            '%.2f cm apart' % math.dist(A['pos'][a], B['pos'][b]) if a is not None and b is not None else ''))
    for who, rg, ix in (('hero', A, ia), ('heroine', B, ib)):
        L, R = rg['pos'][ix[name_hash('l_arm')]], rg['pos'][ix[name_hash('r_arm')]]
        up, fo, ha = (rg['pos'][ix[name_hash(x)]] for x in ('l_arm', 'l_forearm', 'l_hand'))
        hi, kn, an = (rg['pos'][ix[name_hash(x)]] for x in ('l_upleg', 'l_leg', 'l_foot'))
        print('%-8s shoulders %.1f apart; upper arm %.2f, forearm %.2f; thigh %.2f, shin %.2f; top joint %.1f' % (
            who, math.dist(L, R), math.dist(up, fo), math.dist(fo, ha), math.dist(hi, kn), math.dist(kn, an),
            max(p[2] for p in rg['pos'])))

    print('\n# Shared joints that moved (> 1 mm), by the block they hang under on the hero')
    blocks = {}
    for i, h in enumerate(A['names']):
        if h not in ib:
            continue
        k = i
        while k >= 0 and k not in (17, 498, 545, 595, 616):
            k = A['parents'][k]
        key = {17: 'head', 498: 'L arm', 545: 'R arm', 595: 'L leg', 616: 'R leg'}.get(k, 'trunk/sockets')
        moved = math.dist(A['pos'][i], B['pos'][ib[h]])
        row = blocks.setdefault(key, [0, []])
        row[0] += 1
        if moved > 0.1:
            row[1].append('%d>%d %.1f' % (i, ib[h], moved))
    for key, (count, moved) in blocks.items():
        print('%-13s shared %3d, moved %3d %s' % (key, count, len(moved), '' if key == 'head' else moved))

    print('\n# Subtrees (what turns with a joint): hero vs heroine')
    for nm in ('c_hips', 'c_spine', 'c_spine1', 'c_spine2', 'c_spine3', 'c_neck', 'c_head', 'l_shoulder',
               'l_arm', 'l_forearm', 'l_hand', 'r_shoulder', 'r_arm', 'r_forearm', 'r_hand', 'l_upleg', 'l_leg',
               'r_upleg', 'r_leg'):
        h = name_hash(nm)
        a, b = ia[h], ib[h]
        print('%-11s hero %3d: %-16s heroine %3d: %s' % (nm, a, ranges(subtree(A['parents'], a)), b,
                                                         ranges(subtree(B['parents'], b))))

    only_b = [j for j, h in enumerate(B['names']) if h not in ia]
    only_a = [i for i, h in enumerate(A['names']) if h not in ib]
    print('\nonly on the heroine: %d, their parents %s' % (len(only_b), sorted({B['parents'][j] for j in only_b})))
    print('only on the hero: %d: %s' % (len(only_a), ranges(only_a)))
    moved_parent = [(i, ib[h]) for i, h in enumerate(A['names']) if h in ib and A['parents'][i] >= 0 and
                    B['parents'][ib[h]] >= 0 and A['names'][A['parents'][i]] != B['names'][B['parents'][ib[h]]]]
    print('shared joints with another parent: %s' % ['hero %d (parent %d) = heroine %d (parent %d)' % (
        i, A['parents'][i], j, B['parents'][j]) for i, j in moved_parent])

    cand = {}
    for m in EXTRA_GROUPS:
        cand[name_hash(m + '_grp')] = m
    for m in mesh_names:
        for pre in ('heroine_hero_', 'heroine_', 'hero_', ''):
            if m.startswith(pre):
                cand[name_hash(m[len(pre):] + '_grp')] = m[len(pre):]
        cand[name_hash(m + '_grp')] = m
    print('\n# Model groups')
    group_sets = {}
    for who in ('hero', 'heroine'):
        at, rows = groups(rig[who]['d'], mesh_names)
        group_sets[who] = set(rows)
        named = sorted(cand[h] for h in rows if h in cand)
        print('%-8s index at %s: %d groups, %d named' % (who, hex(at) if at is not None else '?', len(rows),
                                                        len(named)))
        if who == 'heroine':
            print('  named: ' + ', '.join(named))
            recs = records(rig[who]['d'], at, len(rows))
            print('  records (index order): %d with parts, %d empty' % (
                sum(1 for r in recs if r['parts']), sum(1 for r in recs if not r['parts'] and not r['objects'])))
            for r in recs:
                if r['hash'] not in cand:
                    print('  unnamed %016X: %d part(s), %d object(s), %d simulated, subtree %d' % (
                        r['hash'], r['parts'], r['objects'], r['sim'], r['subtree']))
    shared = group_sets['hero'] & group_sets['heroine']
    print('groups in both: %d: %s' % (len(shared), ', '.join(sorted(cand.get(h, hex(h)) for h in shared))))


if __name__ == '__main__':
    main()
