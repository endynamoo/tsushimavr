r"""The enemies' head groups, for src/game/HeadGroups.h (dismember's own head row).

A person's part groups (the group table, Dismember.h) are named after his meshes: the group's
64-bit hash is the game's name hash (h = h * 101 + lower(c)) of "<mesh>_grp", or of
"<costume>_<part>_grp" for a part inside a costume mesh. Proved on 2026-12-10 from the game's
own rows: the Halberdman's row 0F7FD04893972489 hides "mongols_06_head_grp" and
"mongols_warlord_leader_helmet_grp" with the stump "mongols_neck_stump_grp"; the arm rows hide
"mongols_body_l_hand_grp", "mongols_body_l_fingers_grp", "mongols_body_l_forearm_grp" and the
right ones (docs/DISMEMBER.md "The head's groups, 2026-12-10").

This script:
  1. names every mesh of the player's own unpacked copy (*.xmesh) and hashes "<mesh>_grp";
  2. finds the group tables in the given packages (*.xpps): the sorted {u64 hash, u64 record}
     index that follows the records, seeded by any "<mesh>_grp" hash;
  3. names the rest of each table's hashes as "<prefix>_<part>_grp", <prefix> any leading words
     of a mesh's name and <part> one to four words of any mesh's name;
  4. keeps the head's: the head, its hair, brows and beard, the headgear (helmet, hat, mask,
     hood, ...) and the neck stump ("_neck_stump", "_neck_decapitated"). Jin's own groups
     (hero_*) may be here too: an enemy can wear one (a fox mask), and Jin is never cut.

Only numbers and kinds go in the header: no names, no game data. Run it on the player's own
unpacked copy:

  python -I tools/head_groups.py C:\Apps\_tools\got_meshes\meshes C:\Apps\_tools\got_misc_c\core_common.sprig.xpps

The packages the header was made from (2026-12-17): core_common.sprig.xpps (gapack_misc_c: the Mongols
and most Japanese men), bandit.xpps (gapack_misc_b) and ronin.xpps (gapack_misc_r: their straw hats).
"""
import os
import struct
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "game", "HeadGroups.h")
MINCOUNT = 8
MASK = (1 << 64) - 1

HEAD = {"head"}
HAIR = {"hair", "eyebrows", "brows", "beard", "mustache", "moustache", "facial", "ponytail",
        "pigtails", "topknot", "eyebrow", "hairpin"}
GEAR = {"helmet", "helmets", "hat", "mask", "kabuto", "headband", "hood", "crest", "strawhat",
        "headdress", "headwrap", "jingasa", "veil", "bandana", "turban", "tassel", "tassels",
        "crown", "crwon", "clothhat"}


def name_hash(s, h=0):
    for c in s.lower():
        h = (h * 101 + ord(c)) & MASK
    return h


def kind_of(name):
    """'head', 'hair', 'gear', 'stump' or None, from a group's name (without "_grp")."""
    words = name.split("_")
    if "prop" in words or "corpse" in words or "body" in words:
        return None
    if "neck" in words and ("stump" in words or "decapitated" in words):
        return "stump"
    if any(w in HEAD for w in words):
        return "head"
    if any(w in HAIR for w in words):
        return "hair"
    if any(w in GEAR for w in words) or any(w.startswith("hat") and w[3:].isdigit() for w in words):
        return "gear"
    return None


def tables_in(path, seeds):
    """The sorted group indices in a package: {start: [hash, ...] in record order}."""
    data = np.fromfile(path, dtype=np.uint8)
    found = {}
    for shift in (0, 4):  # core_common's and ronin's are 8-aligned, bandit's 4 off (2026-12-17)
        n = (len(data) - shift) // 8
        words = data[shift:shift + n * 8].view("<u8")
        hits = np.nonzero(np.isin(words, np.array(sorted(seeds), dtype=np.uint64)))[0]
        covered = []
        for at in hits:
            start = int(at)
            if any(lo <= start <= hi for lo, hi in covered):
                continue
            # Back and forth while sorted (as signed 64-bit) with a record word after each hash.
            def ok(i):
                return 0 < i + 1 < n and 0 < int(words[i + 1]) < (1 << 40)
            signed = lambda i: int(words[i].astype(np.int64))
            a = start
            while ok(a - 2) and signed(a - 2) < signed(a):
                a -= 2
            b = start
            while ok(b + 2) and signed(b) < signed(b + 2):
                b += 2
            count = (b - a) // 2 + 1
            covered.append((a, b))
            if count < MINCOUNT:
                continue
            entries = [(int(words[a + 2 * i]), int(words[a + 2 * i + 1])) for i in range(count)]
            found[shift + a * 8] = [h for h, _ in sorted(entries, key=lambda e: e[1])]
    return found


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    mesh_dir, packages = sys.argv[1], sys.argv[2:]
    meshes = sorted(os.path.splitext(f)[0] for f in os.listdir(mesh_dir) if f.endswith(".xmesh"))
    named = {name_hash(m + "_grp"): m for m in meshes}
    tables = {}
    for p in packages:
        for start, hashes in tables_in(p, set(named)).items():
            tables[(p, start)] = hashes
    # Name the rest: "<prefix>_<part>_grp".
    inv = pow(101, -1, 1 << 64)
    prefixes, parts = {}, set()
    for m in meshes:
        w = m.split("_")
        for j in range(1, len(w) + 1):
            prefixes[name_hash("_".join(w[:j]) + "_")] = "_".join(w[:j]) + "_"
        for i in range(len(w)):
            for j in range(i + 1, min(len(w), i + 4) + 1):
                parts.add("_".join(w[i:j]))
    unnamed = {h for hs in tables.values() for h in hs if h not in named}
    for part in sorted(parts):
        tail = part + "_grp"
        x, scale = name_hash(tail), pow(inv, len(tail), 1 << 64)
        for h in list(unnamed):
            p = ((h - x) * scale) & MASK
            if p in prefixes:
                named[h] = prefixes[p] + part
                unnamed.discard(h)
    rows = {}
    for (p, start), hashes in sorted(tables.items()):
        for h in hashes:
            if h in named and kind_of(named[h]):
                rows[h] = kind_of(named[h])
    kinds = ("head", "hair", "gear", "stump")
    lines = [
        "#pragma once",
        "",
        "// Generated by tools/head_groups.py from the player's own unpacked meshes and packages.",
        "// Do not edit by hand: run the script again. The 64-bit hash of each part group of an",
        "// enemy's head (the game's name hash of the group's name, Dismember.h GameHash) and what",
        "// it is: the head, its hair (brows, beard), its gear (helmet, hat, mask) or the neck's",
        "// stump. Sorted by hash.",
        "//",
        f"// {len(tables)} group table(s) in {len(packages)} package(s); "
        f"{sum(len(h) for h in tables.values())} groups, "
        f"{sum(1 for hs in tables.values() for h in hs if h in named)} named.",
    ]
    for k in kinds:
        lines.append(f"// {k}: {sum(1 for v in rows.values() if v == k)} groups")
    lines += [
        "",
        "#include <cstdint>",
        "",
        "namespace tsv::dismember {",
        "",
        "enum class HeadKind : uint8_t { None, Head, Hair, Gear, Stump };",
        "",
        "struct HeadGroup {",
        "    uint64_t hash;",
        "    HeadKind kind;",
        "};",
        "",
        "inline constexpr HeadGroup kHeadGroups[] = {",
    ]
    enum = {"head": "HeadKind::Head", "hair": "HeadKind::Hair", "gear": "HeadKind::Gear",
            "stump": "HeadKind::Stump"}
    for h in sorted(rows):
        lines.append(f"    {{0x{h:016X}ull, {enum[rows[h]]}}},")
    lines += [
        "};",
        "inline constexpr int kHeadGroupCount = static_cast<int>(sizeof(kHeadGroups) / "
        "sizeof(kHeadGroups[0]));",
        "",
        "}  // namespace tsv::dismember",
        "",
    ]
    with open(OUT, "w", newline="\n") as f:
        f.write("\n".join(lines))
    for (p, start), hashes in sorted(tables.items()):
        ks = [rows.get(h) for h in hashes]
        print(f"{os.path.basename(p)} +0x{start:X}: {len(hashes)} groups, "
              f"{sum(1 for h in hashes if h in named)} named, head " +
              " ".join(f"{k}={sum(1 for x in ks if x == k)}" for k in kinds))
    print(len(rows), "head groups ->", OUT)


if __name__ == "__main__":
    main()
