r"""Build docs/armour-catalogue.csv and src/game/ArmourKeys.h (docs/ARMOUR.md).

Every armour, dye, helmet, mask, headband, sword kit and charm the game's data names, from:

  1. the exe's gear-kind enum GEARK (336 names at +0x17C07F0): the story's and Legends' gear
     kinds (helmets, masks, charms, chests, swords, scabbards, bows); id = the kind's number;
  2. the exe's Legends skin enum LEGSKINK (481 names, HalfMaskKamakura .. TrailerMask01): the
     Legends cosmetics (helmets, masks, bodies per class, banners, sword kits, emotes, swing
     effects) and the NG+ / crossover looks; id = the skin's number;
  3. Jin's gear meshes (hero_*.xmesh) and the Legends heroine's (heroine_*.xmesh); hash = the
     game's name hash, and whether Jin's prefab package hero.xpps carries the hash;
  4. the dye materials (hero_*_NN_mtl, numbered material sets of one armour piece);
  5. the enemies' armour options (mongols_*_tribe_NN_costume, helmets, Oni masks, samurai and
     pirate armour) that the always-loaded core_common lists as prefab options.

Only names, numbers and hashes are written: no game data is shipped. The names come from the
player's own copy, unpacked (UnPSARC) into a tools folder; the exe is the pinned build.

  python -I tools/armour_catalogue.py <GhostOfTsushima.exe> <tools folder, e.g. C:\Apps\_tools>

Hash: the game's +0x4E0870, lower case, h = h * 101 + c (64 bits), as LegendsLooks.h.
"""
import csv
import os
import re
import struct
import sys

import numpy as np
import pefile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSV_OUT = os.path.join(ROOT, "docs", "armour-catalogue.csv")
H_OUT = os.path.join(ROOT, "src", "game", "ArmourKeys.h")

GEARK_RVA = 0x17C07F0
GEARK_COUNT = 336


def name_hash(s):
    h = 0
    for c in s.lower():
        h = (h * 101 + ord(c)) & 0xFFFFFFFFFFFFFFFF
    return h


def enum_strings(exe):
    """The exe's big run of enum value names (pointers to C strings), from GEARK's start."""
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    img = pe.get_memory_mapped_image()
    out = []
    at = GEARK_RVA
    while True:
        p = struct.unpack_from("<Q", img, at)[0]
        if not base <= p < base + len(img):
            break
        end = img.index(b"\0", p - base)
        s = img[p - base:end].decode("latin1")
        if not s or not s.isprintable():
            break
        out.append(s)
        at += 8
    return out


def legends_skins(names):
    first = names.index("HalfMaskKamakura")
    last = names.index("TrailerMask01")
    return names[first:last + 1]


# --- Public names (cited in docs/ARMOUR.md: fextralife Armor, PowerPyx armor sets, Kotaku NG+,
# PushSquare / GamesRadar Iki shrines). "?" marks a pairing of ours that no source states.
CHEST_PUBLIC = {
    "ChestSamurai": "Samurai Clan Armor (also the Legends Samurai's base)?",
    "ChestBrokenSamurai": "Broken Armor (prologue)",
    "ChestAdachi": "?",
    "ChestArcher": "Tadayori's Armor (also the Legends Hunter's base)?",
    "ChestRonin": "Ronin Attire",
    "ChestGosaku": "Gosaku's Armor",
    "ChestSakai": "Sakai Clan Armor",
    "ChestIntro": "the intro's armour",
    "ChestKensei": "Kensei Armor",
    "ChestNinja": "Ghost Armor (also the Legends Assassin's base)?",
    "ChestMongol": "Mongol Commander's Armor",
    "ChestTraveler": "Traveler's Attire (also the Legends Ronin's base)?",
    "ChestFuneralYoung": "young Jin, funeral (Iki flashback)?",
    "ChestClippingCheck": "a development check",
    "ChestInjured": "Jin injured (story)",
    "ChestUnderwear": "Fundoshi",
    "ChestPrisoner": "prisoner (story)?",
    "ChestRyuzo": "Deadly Rival's Attire (NG+, Baku)",
    "ChestIshikawa": "Archery Master's Attire (NG+, Baku)",
    "ChestMonkey": "Sarugami Armor (Iki)",
    "ChestCangue": "Jin in the cangue (Iki captivity)?",
    "ChestSakaiYoung": "young Jin, Sakai (Iki flashback)?",
}
CLASS_OF = {"Warrior": "Samurai", "Hunter": "Hunter", "Strategist": "Ronin", "Assassin": "Assassin"}
THEMES = ("Raid", "Nature", "Damaged", "Damage", "Volcanic", "Overgrowth", "Kratos", "Aloy", "DD",
          "NGPlus", "Bloodborn", "Colossus", "Horizon", "Iki", "Fancy", "Flowers")


def theme_of(n):
    for t in THEMES:
        if t in n:
            return {"Damage": "Damaged", "DD": "DigitalDeluxe", "Bloodborn": "SonyIp (Bloodborne)",
                    "Kratos": "SonyIp (God of War)", "Aloy": "SonyIp (Horizon)",
                    "Colossus": "SonyIp (Shadow of the Colossus)", "Horizon": "SonyIp (Horizon)",
                    "NGPlus": "NG+"}.get(t, t)
    return ""


def gear_rows(names):
    rows = []
    for k, n in enumerate(names[:GEARK_COUNT]):
        kind, source, cls, rarity, pub = "", "story", "", "", ""
        if n.startswith("HeadHelmet"):
            kind = "helmet"  # slot ArmorHead: helmets, hats and headbands alike
        elif n.startswith("HeadMaskHalf"):
            kind = "mask"
            pub = "half mask (slot ArmorMaskHalf)"
        elif n.startswith("HeadOniMask"):
            kind, source = "mask", "Legends"
            pub = "Oni mask (slot ArmorMaskFull)"
        elif n.startswith("Head") and n.endswith("Mask"):
            kind = "mask"
            pub = "full mask (slot ArmorMaskFull)"
            if n == "HeadLegendsMask":
                source = "Legends"
            elif n in ("HeadTheEagleMask", "HeadEagleTribeMask"):
                source = "DLC Iki"
            elif n == "HeadSOTCMask":
                source = "DLC Iki (shrine crossover)?"
                pub = "Colossus mask?"
        elif n.startswith("AccOmamori") or n.startswith("AccMinorCharm"):
            kind = "charm"
        elif n.startswith("LegendaryCharm"):
            kind, source, rarity = "charm", "Legends", "Legendary"
        elif n.startswith("Chest"):
            kind = "armour"
            pub = CHEST_PUBLIC.get(n, "")
            if n in ("ChestMonkey", "ChestCangue", "ChestSakaiYoung", "ChestFuneralYoung"):
                source = "DLC Iki" + ("" if n == "ChestMonkey" else "?")
            if n in ("ChestRyuzo", "ChestIshikawa"):
                source = "story NG+"
        elif n.startswith("Sword") or n == "AssassinTanto":
            kind = "sword"
            if "Iki" in n:
                source = "DLC Iki"
        elif n.startswith("Saya"):
            kind = "sword-kit"
            pub = "scabbard (slot Saya / SayaTanto)"
            if "Iki" in n:
                source = "DLC Iki"
        elif n in ("Mediumbow", "Longbow", "LongbowYoung", "Spiritbow", "Blowdart", "Throw"):
            kind = "bow"
        elif n.endswith("Mp") or n.endswith("MP"):
            kind, source = "bow", "Legends"
        elif n.startswith("RoleAbility") or n.startswith("Ultimate") or n == "LegendsInvestment":
            kind, source = "ability", "Legends"
            if n == "UltimateFlurrySinglePlayer":
                source = "story"
        else:
            kind = "other"
        rows.append({"name": n, "hash": "", "id": f"GEARK {k}", "kind": kind, "source": source,
                     "class": cls, "theme": "", "rarity": rarity, "package": "exe enum (gear data: core_common)",
                     "resident_in_story": "yes" if source in ("story", "story NG+") else "unknown",
                     "public_name": pub})
    return rows


def skin_rows(skins):
    rows = []
    for k, n in enumerate(skins):
        cls, kind, source = "", "", "Legends"
        m = re.match(r"(Warrior|Hunter|Strategist|Assassin)", n)
        if n.startswith("HalfMask") or n.startswith("Mask"):
            kind = "mask"
        elif n.startswith("Helm") or n.startswith("Straw") or n.startswith("MongolHelm"):
            kind = "helmet"
        elif n.startswith("Headband"):
            kind = "headband"
        elif n.startswith("Banner"):
            kind = "banner"
        elif n.startswith("Saya"):
            kind = "sword-kit"
        elif n.startswith("Emote"):
            kind = "emote"
        elif n.startswith("SwordSwingFx"):
            kind = "sword-fx"
        elif m or n.startswith(("MonkeyBody", "MongolBody", "Underwear", "IshikawaBody", "RyuzoBody",
                                "YoungJin", "TrailerBody", "Kensei", "Gosaku", "Broken", "Ghost",
                                "Archer")):
            kind = "armour"
        elif n.startswith("Trailer"):
            kind = "mask"
        else:
            kind = "other"
        if m:
            cls = CLASS_OF[m.group(1)]
        if "NGPlus" in n:
            source = "Legends skin, sold in story NG+?"
        rows.append({"name": n, "hash": "", "id": f"LEGSKINK {k}", "kind": kind, "source": source,
                     "class": cls, "theme": theme_of(n), "rarity": "",
                     "package": "exe enum (skin data: core_common)", "resident_in_story": "unknown",
                     "public_name": ""})
    return rows


def mesh_kind(n):
    w = n.split("_")
    if "mask" in n:
        return "mask"
    if "headband" in n:
        return "headband"
    if "helmet" in n or "hat" in w or "strawhat" in n or "straw_hat" in n or "crest" in w or n.endswith("_hat") \
            or re.search(r"_hat\d", n) or "hat_" in n:
        return "helmet"
    if "hair" in w:
        return "hair"
    if n.startswith(("hero_body_", "heroine_jpf_body", "heroine_ped_female_body")) or n == "hero_head":
        return "body"
    if "dagger" in n or "throwing" in n:
        return "other"
    return "armour"


def mesh_source(n):
    if "legend" in n or n.startswith("heroine_"):
        return "Legends"
    if any(t in n for t in ("monkey", "cangue", "eagle", "youngjin", "iki_")):
        return "DLC Iki"
    if any(t in n for t in ("god_of_war", "bloodborne", "sotc", "horizon", "aloy", "overgrowth")):
        return "crossover (Iki shrines / Legends)"
    if "digital_deluxe" in n:
        return "Digital Deluxe"
    return "story"


def mesh_class(n):
    for word, cls in (("samurai_armor_legends", "Samurai"), ("samurai_helmet_rank_5_legends", "Samurai"),
                      ("wandering_armor_legends", "Ronin?"), ("strategist", "Ronin"),
                      ("offbattle_legends", "Ronin?"), ("ghost_armor_legend", "Assassin?"),
                      ("hunter", "Hunter"), ("archer_horizon", "Hunter?")):
        if word in n:
            return cls
    return ""


def mesh_theme(n):
    for t in ("ash", "blood", "ink", "volcanic", "raid", "overgrowth", "god_of_war", "bloodborne", "sotc",
              "horizon", "aloy", "guts"):
        if re.search(r"(^|_)" + t + r"(_|$)", n):
            return t
    return ""


def present_in(path, hashes):
    d = np.fromfile(path, dtype=np.uint8)
    found = set()
    keys = np.array(sorted(hashes), dtype=np.uint64)
    for off in (0, 4):
        n = (len(d) - off) // 8
        a = d[off:off + n * 8].view(np.uint64)
        found |= set(int(v) for v in np.unique(a[np.isin(a, keys)]))
    return found


def main():
    exe, tools = sys.argv[1], sys.argv[2]
    names = enum_strings(exe)
    rows = gear_rows(names) + skin_rows(legends_skins(names))

    meshes = sorted(f[:-6] for f in os.listdir(os.path.join(tools, "got_meshes", "meshes"))
                    if f.endswith(".xmesh") and f.startswith(("hero_", "heroine_")))
    hero_pkg = os.path.join(tools, "got_gapack_misc_h", "hero.xpps")
    heroine_pkg = os.path.join(tools, "got_gapack_misc_h", "heroine.xpps")
    in_hero = present_in(hero_pkg, [name_hash(m) for m in meshes])
    in_heroine = present_in(heroine_pkg, [name_hash(m) for m in meshes])
    mesh_rows = []
    for m in meshes:
        k = mesh_kind(m)
        if k in ("body", "hair", "other") and "legend" not in m:
            continue
        h = name_hash(m)
        pkg = "hero.xpps (gapack_misc_h)" if h in in_hero else (
            "heroine.xpps (gapack_misc_h)" if h in in_heroine else "gapack meshes")
        mesh_rows.append({"name": m, "hash": f"0x{h:016X}", "id": "", "kind": k, "source": mesh_source(m),
                          "class": mesh_class(m), "theme": mesh_theme(m), "rarity": "", "package": pkg,
                          "resident_in_story": "yes" if h in in_hero else "unknown", "public_name": ""})
    rows += mesh_rows

    # Dye materials: numbered material sets of one piece (hero_<piece>_NN_mtl), one row per set
    # number per armour family (the first piece seen stands for the family).
    mtl = set()
    for d in (os.path.join(tools, "got_bitmaps", "gapack_bitmaps_h_masks", "bitmaps"),
              os.path.join(tools, "got_bitmaps$a", "bitmaps")):
        if not os.path.isdir(d):
            continue
        for f in os.listdir(d):
            s = f.lstrip("&")
            s = re.split(r"\.msac|_msac", s)[0]
            if s.startswith("hero_") and s.endswith("_mtl"):
                mtl.add(s)
    families = {}
    for s in sorted(mtl):
        m = re.match(r"(hero_[a-z_]+?_armor|hero_[a-z]+_rank\d|hero_[a-z]+)_.*?_(\d\d)_mtl$", s)
        if not m:
            continue
        fam, num = m.group(1), int(m.group(2))
        if fam.startswith(("hero_body", "hero_head", "hero_hand", "hero_arm")):
            continue
        families.setdefault(fam, {}).setdefault(num, s)
    for fam in sorted(families):
        for num in sorted(families[fam]):
            s = families[fam][num]
            rows.append({"name": s, "hash": f"0x{name_hash(s):016X}", "id": f"{fam} set {num:02d}",
                         "kind": "dye", "source": mesh_source(s), "class": mesh_class(s), "theme": mesh_theme(s),
                         "rarity": "", "package": "bitmaps (streamed texture archive)",
                         "resident_in_story": "unknown", "public_name": ""})

    # Enemy armour options (core_common: always loaded).
    enemy = sorted(f[:-6] for f in os.listdir(os.path.join(tools, "got_meshes", "meshes"))
                   if f.endswith(".xmesh") and re.match(r"(mongols?|samurai_male|pirate_|ronin_|bandit_|straw)", f)
                   and re.search(r"costume|helmet|armor|mask|hat", f))
    extra = ["mongols_%s_tribe_%02d_costume" % (t, i) for t in ("melee", "ranged", "heavy") for i in range(1, 7)]
    extra += ["mongols_melee_oni_mask_01", "mongols_melee_oni_mask_02", "mongols_ranged_oni_mask_01",
              "mongols_ranged_oni_mask_02", "mongols_heavy_oni_mask", "mongols_heavy_oni_hair",
              "mongols_grenadier_helmets", "mongols_warlord_leader_helmet"]
    cands = sorted(set(enemy) | set(extra))
    core = os.path.join(tools, "got_misc_c", "core_common.sprig.xpps")
    in_core = present_in(core, [name_hash(c) for c in cands])
    for c in cands:
        h = name_hash(c)
        if h not in in_core:
            continue
        rows.append({"name": c, "hash": f"0x{h:016X}", "id": "", "kind": "enemy-armour",
                     "source": "Legends (Oni)" if "oni" in c else "story enemies", "class": "", "theme": "",
                     "rarity": "", "package": "core_common (prefab option list)", "resident_in_story": "yes",
                     "public_name": ""})

    fields = ["name", "hash", "id", "kind", "source", "class", "theme", "rarity", "package",
              "resident_in_story", "public_name"]
    with open(CSV_OUT, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields, lineterminator="\n")
        w.writeheader()
        for r in rows:
            w.writerow(r)

    # The header: the hashed rows (meshes, dye materials, enemy options) with their row number
    # in the CSV (the header line is row 1), for armour_probe's residency check on Jin's prefab.
    keyed = [(int(r["hash"], 16), i + 2, r["kind"]) for i, r in enumerate(rows) if r["hash"]]
    keyed.sort()
    counts = {}
    for r in rows:
        counts[r["kind"]] = counts.get(r["kind"], 0) + 1
    with open(H_OUT, "w", newline="\n") as f:
        f.write("#pragma once\n\n")
        f.write("// Generated by tools/armour_catalogue.py from the game's names (docs/ARMOUR.md). Do not edit by\n")
        f.write("// hand: run the script again. Each hashed row of docs/armour-catalogue.csv: the game's name hash\n")
        f.write("// and the CSV line it is on (the header is line 1). Numbers only: no game data is shipped.\n//\n")
        for k in sorted(counts):
            f.write(f"// {k}: {counts[k]} rows\n")
        f.write("\n#include <cstdint>\n\nnamespace tsv::armour {\n\n")
        f.write("struct KeyRow {\n    uint64_t hash;\n    uint16_t line;  // in docs/armour-catalogue.csv\n};\n\n")
        f.write(f"inline constexpr int kCatalogueRows = {len(rows)};\n\n")
        f.write("inline constexpr KeyRow kKeys[] = {\n")
        for h, line, _ in keyed:
            f.write(f"    {{0x{h:016X}ull, {line}}},\n")
        f.write("};\n\n}  // namespace tsv::armour\n")
    print(len(rows), "rows;", ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))


if __name__ == "__main__":
    main()
