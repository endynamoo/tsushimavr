#pragma once

#include <cstdint>
#include <string>

// The game's particle systems by name: a catalogue for Chi-Homura's blade and aura
// (build/housekeeping/captures/EFFECT-CATALOGUE-2026-12-08.md, docs/CHI-HOMURA.md). Pure, no game
// code; tested in tests/effect_catalogue_selftest.cpp.
//
// What the research of 2026-12-08 found (static, our exe and the game's own data files):
// - The spawn Chi-Homura used first (+0x5B4600, its "library" [+0x20B6818]) is the game's AUDIO
//   event system: the 328 entries are the sound bank of common_sound.sprig, the IDs it resolves
//   later are the sound registry [+0x20B6810]. Nothing visible ever came from it.
// - The game's particle systems are "psys" resources (resource kind 0x3C8), named by the game's
//   string hash of their names (NameHash below) and found in an object's prefab table. The
//   script native TRIGGER_PSYS (+0xCEFC60) looks the name up (+0x58DA70, kind 0x3C8 checked) and
//   instances it on an entity (+0x747E30): a child object placed where its own data says (no
//   joint is passed: the psys carries its own attach). Stop(psys, mode, fade) is +0x74DC30.
// - The names below were matched against the game's data: each one's hash is in the packages
//   (core_common.sprig, hero, the Legends mission packages), in the scripts' calls. Which of them
//   Jin's or the katana's prefab table holds is only known in the game (Chi-Homura's `list`).
namespace tsv::fxcat {

// The game's string hash (+0x4E0870): h = h * 101 + lower(c), 64 bits. "c_hips" is
// 0xF4965128FA, "c_prop_1" (a weapon's prop joint) 0x26124D93678D8F.
inline constexpr uint64_t NameHash(const char* s) {
    uint64_t h = 0;
    for (; s && *s; ++s) {
        const char c = (*s >= 'A' && *s <= 'Z') ? static_cast<char>(*s - 'A' + 'a') : *s;
        h = h * 101u + static_cast<uint8_t>(c);
    }
    return h;
}
inline uint64_t NameHash(const std::string& s) { return NameHash(s.c_str()); }

// The particle system resource's kind (+0x58DA86: `add edx, -0x3C8`).
inline constexpr int32_t kPsysKind = 0x3C8;
inline constexpr bool IsPsys(int32_t kind) { return kind == kPsysKind; }

// Where an entry belongs.
enum class Place : uint8_t { Blade, Aura, Drain };

inline const char* PlaceName(Place p) {
    switch (p) {
        case Place::Blade: return "blade";
        case Place::Aura: return "aura";
        case Place::Drain: return "drain";
    }
    return "?";
}

// One catalogue entry: the word chi_homura.txt uses, the game's psys names to try in order (the
// first one the prefab tables hold is spawned), where it goes, and what it is.
inline constexpr int kMostNames = 8;
struct Entry {
    const char* word;
    const char* alias;  // another word for it, or nullptr
    Place place;
    const char* names[kMostNames];
    const char* what;
};

// The entries. The first blade and aura entries are Chi-Homura's defaults (the owner,
// 2026-12-08: the fire blade on the sword, a body burn or a glow round Jin).
inline constexpr Entry kCatalogue[] = {
    // Story mode's Way of the Flame (Mythic Tale "The Undying Flame"): the skill `FireBlade`
    // (index 2 of the skill names at +0x17C5020), the gadget kind `FireBlade` (21 at +0x17BC980),
    // the ammo `AmmoFireBlade` (18 at +0x17C0540), the stat `FireBladeDuration`. Its hash is in
    // hero.xpps's and core_common's scripts.
    // 2026-12-08 (the fix): `fire_blade` comes first: it is a ROW of a prefab table in
    // core_common.sprig (file +0x1CBDA858, a 72-row table beside `arrow_fire`), where a psys name
    // belongs. `fireblade` is only in the scripts' generic by-name op (0x1ADC, the op that also
    // carries `vox_alert`): most likely the skill's or the buff's name, not a psys.
    // The last names are the story's fire arrow, a fire that is surely a psys: stand-ins.
    {"fireblade", "flame", Place::Blade,
     {"fire_blade", "fireblade", "flame_sword", "firesword", "firebladelegends", "arrow_fire",
      "fx_fire_arrow_loop", nullptr},
     "Way of the Flame's burning blade (story)"},
    {"firearrow", nullptr, Place::Blade,
     {"arrow_fire", "fx_fire_arrow_loop", nullptr},
     "the story's fire arrow (the row beside fire_blade), its flame loop"},
    // Legends: the Samurai's vampire sword (Spirit Pull / Explosive Blade), the scripts' own names.
    {"vampsword", "legends", Place::Blade,
     {"fx_legends_vampsword_loop", "vampsword", nullptr},
     "the Legends Samurai's vampire sword, its blade loop"},
    {"explode", "explosive", Place::Blade,
     {"fx_legends_vampsword_explode", "vampexplode", nullptr},
     "Explosive Blade's burst (Legends Samurai)"},
    {"glow", "glowsword", Place::Blade,
     {"glowsword", "fire_glow", nullptr},
     "a glowing sword (Legends cosmetic candidates)"},
    {"ashes", "embers", Place::Blade,
     {"ash_sparks", "burnt_ash", "embers_01", "embers_burst", "ignite_embers", nullptr},
     "ashes and embers off the blade (candidates)"},
    {"torch", nullptr, Place::Blade,
     {"fx_torch_ignite", nullptr},
     "a torch catching fire (core scripts)"},
    // Round Jin.
    {"burn", "onfire", Place::Aura,
     {"on_fire", "fire_glow", "flame_loop", "flame_loop_01", nullptr},
     "a body on fire (the `Burning` status, index 4 at +0x17B5CD0)"},
    {"drainaura", "drain_loop", Place::Aura,
     {"fx_legends_hero_drain_loop", nullptr},
     "the Legends hero's drain loop (round the one who drains)"},
    {"charm", "cursed", Place::Aura,
     {"fx_cursed_charm_loop", nullptr},
     "the Legends cursed charm's loop"},
    {"smokeheal", nullptr, Place::Aura,
     {"fx_legends_smoke_heal", nullptr},
     "the Legends smoke heal"},
    // On each drained enemy.
    {"leech", "spiritpull", Place::Drain,
     {"fx_legends_vampsword_leech_loop", "vampswordleech", nullptr},
     "Spirit Pull's leech (Legends Samurai)"},
    {"poison", nullptr, Place::Drain,
     {"fx_legends_poison_impact", nullptr},
     "the Legends poison impact"},
    {"hunter", "ultimate", Place::Drain,
     {"fx_legends_arrow_ultimate_impact", nullptr},
     "the Legends Hunter's ultimate arrow, its impact"},
};
inline constexpr int kCount = static_cast<int>(sizeof(kCatalogue) / sizeof(kCatalogue[0]));

inline bool SameWord(const char* a, const std::string& b) {
    if (!a) return false;
    size_t i = 0;
    for (; a[i] && i < b.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return a[i] == 0 && i == b.size();
}

// The entry a chi_homura.txt word names (its word or alias, any case), or nullptr.
inline const Entry* Find(const std::string& word) {
    for (const Entry& e : kCatalogue) {
        if (SameWord(e.word, word) || SameWord(e.alias, word)) return &e;
    }
    return nullptr;
}

// The index of an entry (for settings that keep it as a number), -1 for none.
inline int IndexOf(const Entry* e) {
    for (int i = 0; i < kCount; ++i) {
        if (&kCatalogue[i] == e) return i;
    }
    return -1;
}
inline const Entry* At(int index) {
    return index >= 0 && index < kCount ? &kCatalogue[index] : nullptr;
}

// An entry's names as hashes, in its order. Returns how many.
inline int Hashes(const Entry& e, uint64_t* out, int most) {
    int n = 0;
    for (int i = 0; i < kMostNames && e.names[i] && n < most; ++i) out[n++] = NameHash(e.names[i]);
    return n;
}

// The catalogue's name for a hash (any entry's), or nullptr: the list logs it beside the hash.
inline const char* NameOf(uint64_t hash) {
    for (const Entry& e : kCatalogue) {
        for (int i = 0; i < kMostNames && e.names[i]; ++i) {
            if (NameHash(e.names[i]) == hash) return e.names[i];
        }
    }
    return nullptr;
}

// A prefab table's rows (16 bytes: the name's hash, then the resource), sorted by the hash
// compared signed (+0x9D4D70). The row of `hash`, or -1.
inline int FindRow(const uint64_t* rows, int count, uint64_t hash) {
    int lo = 0, hi = count - 1;
    const int64_t want = static_cast<int64_t>(hash);
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        const int64_t got = static_cast<int64_t>(rows[mid * 2]);
        if (got == want) return mid;
        if (got < want) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return -1;
}

// The first of `want` (in its order) that `has(hash)` says is there: its index in `want`, or -1.
template <typename Has>
int FirstThere(const uint64_t* want, int count, Has has) {
    for (int i = 0; i < count; ++i) {
        if (has(want[i])) return i;
    }
    return -1;
}

// --- A row's resource (2026-12-08, the fix) ---------------------------------------------------
// A row's second word is NOT the resource: it is a holder whose first word is the resource. The
// game's search ends `mov rax, [rows + i*16 + 8]; test rax, rax; je; mov rbx, [rax]` (+0x9D4DED),
// and the packages agree: core_common's table with `fire_blade` holds 8-byte-apart slots
// (0xE78A20..0xE78C58) as its second words. Before this fix Chi-Homura and grass touch read the
// kind at holder+0x10, so no psys was ever "found", whatever the table held.
// `readWord(address, &out)` reads one 64-bit word; returns the resource, or 0.
template <typename ReadWord>
uint64_t RowResource(uint64_t holder, ReadWord readWord) {
    if (holder < 0x10000) return 0;
    uint64_t res = 0;
    return readWord(holder, &res) && res >= 0x10000 ? res : 0;
}

// --- Where a psys is looked for, in order ------------------------------------------------------
// The game resolves a psys name only in ONE prefab table: TRIGGER_PSYS (+0xCEFC60) takes the
// script owner's ([ctx+0x10]: [[[owner+0x28]+0x30]]), its sibling native (+0xCFD3F0) its first
// argument's; there is no global name-to-psys map (the 47 callers of the search +0x9D4D70 all
// pass an object's table; +0x747E30 has the one caller +0x58DA70). So "global" here is the walk
// the game's objects allow: the katana and its parents, Jin and his parents, Jin's things (his
// children: the scabbard, the bow, his gear), then a live psys under Jin or the katana whose own
// name hash (resource +0x18) it is. The first table that holds the name wins; a table seen once
// is not read again.
// Last (2026-12-09, bout 243: the 27 tables held no psys at all): the global scan of the game's
// memory (PsysIndex.h), a table row anywhere or a psys by its own name.
enum class Source : uint8_t { Katana, KatanaParent, Jin, JinParent, JinThing, Live, Global };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::Katana: return "the katana's table";
        case Source::KatanaParent: return "a parent of the katana's table";
        case Source::Jin: return "Jin's table";
        case Source::JinParent: return "a parent of Jin's table";
        case Source::JinThing: return "the table of one of Jin's things";
        case Source::Live: return "a live psys under Jin or the katana";
        case Source::Global: return "the global scan";
    }
    return "?";
}

struct Owner {
    uint64_t object = 0;  // whose table
    uint64_t table = 0;
    Source source = Source::Jin;
};

// `table` added for `object` unless it is 0 or already there. Returns the new count.
inline int AddOwner(Owner* out, int n, int room, uint64_t object, uint64_t table, Source s) {
    if (!table || n >= room) return n;
    for (int i = 0; i < n; ++i) {
        if (out[i].table == table) return n;
    }
    out[n] = Owner{object, table, s};
    return n + 1;
}

// The order: with `bladeFirst` (the blade's effects) the katana's chain, then Jin's; else (the
// aura, the drain) Jin's chain, then the katana's. Jin's things always last. Each chain is its
// owner's own table first, then its parents' (the sources say which). Returns the count.
inline int SearchOrder(bool bladeFirst, const Owner* katana, int kn, const Owner* jin, int jn,
                       const Owner* things, int tn, Owner* out, int room) {
    int n = 0;
    const Owner* first = bladeFirst ? katana : jin;
    const int fn = bladeFirst ? kn : jn;
    const Owner* second = bladeFirst ? jin : katana;
    const int sn = bladeFirst ? jn : kn;
    for (int i = 0; i < fn; ++i) n = AddOwner(out, n, room, first[i].object, first[i].table, first[i].source);
    for (int i = 0; i < sn; ++i) n = AddOwner(out, n, room, second[i].object, second[i].table, second[i].source);
    for (int i = 0; i < tn; ++i) n = AddOwner(out, n, room, things[i].object, things[i].table, things[i].source);
    return n;
}

// The first owner whose table `has(table, hash)`: its index, or -1.
template <typename Has>
int FirstOwner(const Owner* owners, int n, uint64_t hash, Has has) {
    for (int i = 0; i < n; ++i) {
        if (has(owners[i].table, hash)) return i;
    }
    return -1;
}

}  // namespace tsv::fxcat
