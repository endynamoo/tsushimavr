#pragma once

// Legends enemies, phase 2 (legends_enemies.txt words `looks`, `looks_all`, `spawn`,
// `spawns`; docs/LEGENDS-ENEMIES.md "Phase 2"). The pure part: the game's name hash, the
// names the probes try on the hashes they meet, the search of a prefab's flavor table, and
// the flavor ids handed to the game. Tested on its own (legends_enemies_selftest). Research:
// captures/LEGENDS-ENEMIES-PHASE2-2026-12-08.md.
//
// [static, build v1053.9.1110.1020]
// - Names are hashed with +0x4E0870's hash (lower case, h = h * 101 + c): world, mission and
//   task names (MainMenu.h), and also the spawn manager's kinds ("hero" is 0x672E5CE, one of
//   MaySpawn's built-in kinds at +0xB93170) and the flavor ids ("random" 0x11957D97A1D and
//   "default" 0x6185175CFF8D, at +0x591695).
// - A look is a flavor. ApplyFlavors +0x590A40(object, count, ids, out) applies flavor
//   families by id, once per object (it returns at once if the applied list [object+0x480] is
//   not empty). Each id is looked up in the object's prefab data: data = [object+0x28],
//   p = [data+0x30], table = [p], 16-byte rows {id, pointer} sorted by id at [table+0x30],
//   count [table+0x38] (+0x9D4D70, a binary search). An id the prefab does not have is skipped.
//   So a look the prefab does not carry changes nothing: the fail-safe is the game's own.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tsv::legends {

// --- The game's name hash ---------------------------------------------------------------------

inline constexpr uint64_t NameHash(std::string_view name) {
    uint64_t h = 0;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        h = h * 101 + static_cast<unsigned char>(u >= 'A' && u <= 'Z' ? u - 'A' + 'a' : u);
    }
    return h;
}

inline constexpr uint64_t kHeroKind = 0x672E5CEull;          // "hero"
inline constexpr uint64_t kRandomFlavor = 0x11957D97A1Dull;  // "random"
inline constexpr uint64_t kDefaultFlavor = 0x6185175CFF8Dull;  // "default"

// --- Names to try on a hash (the probes) --------------------------------------------------------
//
// The packages hold names only as hashes. The probes log every kind and flavor id they meet,
// with a name when one of these hashes to it: the Legends words (the archetypes, the mesh
// names' parts mongols_melee_oni_mask_01, mongols_heavy_oni_hair), joined by '_' in ones, twos
// and threes with "oni", with a few prefixes. A hash with no name is logged as hex, ready for
// a `looks` or `spawn` line by hand.

// Found offline in the always-loaded core_common package (hash matches of 10 or more letters;
// the research file lists where): the spawn manager's spawnables (the Legends kinds among the
// story's), and the Oni entries every Mongol prefab lists.
inline constexpr const char* kKnownNames[] = {
    "brute_oni", "shieldman_oni", "dog_oni", "oni_archer", "oni_archer_elite", "oni_berserker",
    "oni_brute_elite", "oni_lord", "oni_lord_elite", "oni_melee_elite", "crowmaster", "una",
    "uchitsune", "onibaba", "archer_tribe1", "archer_tribe1_legends", "shaman_tribe6",
    "shaman_tribe6_legends", "heavy_shield_tribe2", "heavy_shield_tribe2_legends",
    "heavy_axe_tribe3", "heavy_axe_tribe3_legends", "shield_tribe1", "shield_tribe1_legends",
    "skirmisher_tribe1", "skirmisher_tribe1_legends", "spear_tribe1", "spear_tribe1_legends",
    "oni_mask", "oni_shieldman_mask", "oni_archer_mask", "oni_dog_mask",
    "mongols_heavy_oni_mask", "mongols_heavy_oni_hair", "mongols_melee_oni_mask_01",
    "mongols_melee_oni_mask_02", "mongols_ranged_oni_mask_01", "mongols_ranged_oni_mask_02",
    "legends_male", "legends_female", "melee_legends", "ronin_male", "samurai", "ronin",
    "disciple", "ishikawa", "guard_dog", "crow", "ped_male", "hero", "heroine", "horse",
    // The Mongol models' own flavor ids (docs/LEGENDS-LOOKS.md 1.3): the option lists in
    // core_common next to the Oni masks, named by their textures' names.
    "mongols_facial_hair_v1", "mongols_facial_hair_v2", "mongols_facial_hair_v3",
    "mongols_facial_hair_v4", "mongols_facial_hair_v5", "mongols_head_hair_long",
    "mongols_heavy_facial_hair_v6", "mongols_heavy_hair_02", "mongols_heavy_hair_03",
    "mongols_heavy_tribe_02_costume"};

// --- The Oni looks of the story's Mongol models (`looks_probe`, docs/LEGENDS-LOOKS.md) ----------
//
// [data] The flavor ids of the Oni masks are the Mongol models' own option ids, found in
// core_common's option lists beside the facial hair and hair options (13 copies of the melee and
// ranged list, 8 of the heavy one): mongols_melee_oni_mask_01/02, mongols_ranged_oni_mask_01/02,
// mongols_heavy_oni_mask and mongols_heavy_oni_hair. `oni_mask`, `oni_shieldman_mask` and
// `oni_archer_mask` are not flavor ids: they are names in 0x20-byte records typed like script
// properties (the Legends scripts' names for which mask to apply), so no prefab table carries
// them (the owner's test of 2026-12-08: "carries none of the `looks` (1332 flavors)").
// The rest are the names of the Oni mask textures (gapack_bitmaps_m), tried as flavor ids and
// as model group names.
inline constexpr const char* kOniLookNames[] = {
    "mongols_melee_oni_mask_01", "mongols_melee_oni_mask_02", "mongols_ranged_oni_mask_01",
    "mongols_ranged_oni_mask_02", "mongols_heavy_oni_mask", "mongols_heavy_oni_hair",
    "mongols_heavy_oni_mask_01", "mongols_heavy_oni_mask_hair", "mongols_melee_oni_mask_01_hair",
    "mongols_melee_oni_mask_02_hair", "mongols_melee_oni_mask_02_mask",
    "mongols_melee_oni_mask_02_01_mask", "mongols_ranged_oni_mask_01_hair",
    "mongols_ranged_oni_mask_02_hair", "mongols_ranged_oni_mask_02_mask_hat",
    "mongols_oni_mask_melee_01", "mongols_oni_mask_melee_01_01", "mongols_mask_01",
    "oni_mask", "oni_shieldman_mask", "oni_archer_mask"};
inline constexpr int kOniLookCount = static_cast<int>(sizeof(kOniLookNames) / sizeof(kOniLookNames[0]));

inline const std::vector<std::pair<uint64_t, std::string>>& Dictionary() {
    static const std::vector<std::pair<uint64_t, std::string>> table = [] {
        static const char* const kWords[] = {
            "oni", "legends", "legend", "lm", "mongol", "mongols", "brute", "heavy", "melee",
            "ranged", "archer", "shield", "shieldman", "berserker", "berserk", "lord", "dog",
            "hound", "dogs", "assassin", "elite", "mask", "hair", "tribe", "aura", "glow",
            "spirit", "ghost", "crowmaster", "crow", "una", "thrall", "uchitsune", "shaman",
            "boss", "minion", "sword", "swordsman", "spear", "spearman", "skirmisher", "bow",
            "random", "default", "male", "female", "variant", "look", "costume", "helmet",
            "cursed", "corrupt", "corrupted", "possessed", "red", "black", "fire", "raid",
            "survival", "story", "tribe1", "tribe2", "tribe3", "tribe4", "tribe5", "tribe6",
            "tribe_01", "tribe_02", "tribe_03", "tribe_04", "tribe_05", "tribe_06", "01", "02",
            "03", "a", "b", "c"};
        static const char* const kPrefixes[] = {"", "lm_", "legends_", "mongol_", "mongols_",
                                                "npc_", "enemy_"};
        std::vector<std::pair<uint64_t, std::string>> out;
        std::vector<std::string> cores;
        for (const char* a : kWords) cores.emplace_back(a);
        for (const char* a : kWords) {
            for (const char* b : kWords) {
                if (std::strcmp(a, b) != 0) cores.push_back(std::string(a) + "_" + b);
            }
        }
        for (const char* a : kWords) {
            for (const char* b : kWords) {
                if (std::strcmp(a, "oni") == 0 || std::strcmp(b, "oni") == 0 ||
                    std::strcmp(a, b) == 0) {
                    continue;
                }
                cores.push_back(std::string("oni_") + a + "_" + b);
                cores.push_back(std::string(a) + "_oni_" + b);
                cores.push_back(std::string(a) + "_" + b + "_oni");
            }
        }
        out.reserve(cores.size() * (sizeof(kPrefixes) / sizeof(kPrefixes[0])));
        for (const char* p : kPrefixes) {
            for (const std::string& c : cores) {
                std::string name = std::string(p) + c;
                out.emplace_back(NameHash(name), std::move(name));
            }
        }
        // Names found in the packages offline (captures/LEGENDS-ENEMIES-PHASE2-2026-12-08.md):
        // core_common's spawnables and the Mongol prefabs' Oni entries.
        for (const char* known : kKnownNames) out.emplace_back(NameHash(known), known);
        for (const char* oni : kOniLookNames) out.emplace_back(NameHash(oni), oni);
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end(),
                              [](const auto& x, const auto& y) { return x.first == y.first; }),
                  out.end());
        return out;
    }();
    return table;
}

// A name for `hash`, or nullptr.
inline const char* GuessName(uint64_t hash) {
    const auto& t = Dictionary();
    const auto it = std::lower_bound(t.begin(), t.end(), std::make_pair(hash, std::string()));
    return it != t.end() && it->first == hash ? it->second.c_str() : nullptr;
}

// --- A prefab's flavor table -------------------------------------------------------------------

inline constexpr uintptr_t kFlavorData = 0x28;     // object -> its prefab data
inline constexpr uintptr_t kFlavorHolder = 0x30;   // data -> p, table = [p]
inline constexpr uintptr_t kFlavorRows = 0x30;     // table -> rows {id, pointer}
inline constexpr uintptr_t kFlavorCount = 0x38;    // table -> int
inline constexpr uintptr_t kApplied = 0x480;       // object -> the applied list (count +8)
inline constexpr int kMostFlavorRows = 4096;       // more is not a table

// Whether `id` is among the `n` ids of `rows` (sorted, as the game keeps them; a binary search
// like +0x9D4D70's).
inline bool HasFlavor(const uint64_t* ids, int n, uint64_t id) {
    if (!ids || n <= 0) return false;
    int lo = 0, hi = n;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (ids[mid] == id) return true;
        if (static_cast<int64_t>(ids[mid]) < static_cast<int64_t>(id)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    // Not sorted the way assumed (signed, as the game compares): look at every one.
    for (int i = 0; i < n; ++i) {
        if (ids[i] == id) return true;
    }
    return false;
}

// The first of `wanted` (in the file's order) the prefab has, or 0.
inline uint64_t FirstLook(const uint64_t* ids, int n, const uint64_t* wanted, int wantedCount) {
    for (int i = 0; i < wantedCount; ++i) {
        if (wanted[i] && HasFlavor(ids, n, wanted[i])) return wanted[i];
    }
    return 0;
}

// Which of the Oni looks (kOniLookNames, by index) the `n` ids of a prefab's table carry: a bit
// each. Pure, for the probe's line.
inline uint32_t OniLooksCarried(const uint64_t* ids, int n) {
    uint32_t bits = 0;
    for (int i = 0; i < kOniLookCount && i < 32; ++i) {
        if (HasFlavor(ids, n, NameHash(kOniLookNames[i]))) bits |= 1u << i;
    }
    return bits;
}

// Whether a `looks` line for `forArchetype` (-1: anyone) applies to a person of `archetype`
// who becomes `target` (-1: no swap): either side of his swap names it.
inline bool LookFor(int32_t forArchetype, int32_t archetype, int32_t target) {
    return forArchetype < 0 || forArchetype == archetype || forArchetype == target;
}

// The ids handed to ApplyFlavors instead of the game's `given` (`count` of them): the game's
// and the look after them, or the look alone (`replace`). The game's "random" stays (it means
// "default" to +0x591680). At most `room` ids; returns how many (0: leave the call as it is).
inline constexpr int kMostIds = 8;
inline int LookIds(const uint64_t* given, int count, uint64_t look, bool replace, uint64_t* out,
                   int room) {
    if (!look || !out || room <= 0 || count < 0 || count > kMostIds) return 0;
    int n = 0;
    if (!replace) {
        for (int i = 0; i < count && given; ++i) {
            if (given[i] == look) return 0;  // already asked for
            if (n >= room - 1) return 0;
            out[n++] = given[i];
        }
    }
    out[n++] = look;
    return n;
}

// --- Spawning a kind (`spawn`) -------------------------------------------------------------------

inline constexpr int kMostSpawnKinds = 4;
inline constexpr int kDefaultSpawns = 2;    // per fight, of all the `spawn` kinds together
inline constexpr int kMostSpawns = 6;
inline constexpr uint64_t kSpawnGapMs = 5000;   // one try at most this often
inline constexpr uint64_t kFightOverMs = 20000; // no enemy near this long: the next is a new fight

// Whether one more may be made now: `made` in this fight, `alive` of them still up.
inline bool SpawnDue(int made, int alive, int most, uint64_t sinceLast) {
    return most > 0 && made < most && alive < most && sinceLast >= kSpawnGapMs;
}

// `hex` (0x optional) or a name hashed as the game does. 0 if neither.
inline uint64_t KindOrName(const char* word) {
    if (!word || !*word) return 0;
    const char* w = word;
    if (w[0] == '0' && (w[1] == 'x' || w[1] == 'X')) {
        w += 2;
        bool hex = *w != 0;
        for (const char* p = w; *p; ++p) hex = hex && std::isxdigit(static_cast<unsigned char>(*p));
        if (!hex) return 0;
        uint64_t v = 0;
        for (const char* p = w; *p; ++p) {
            const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
            v = v * 16 + static_cast<uint64_t>(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        return v;
    }
    for (const char* p = w; *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (!(std::isalnum(c) || c == '_' || c == '.' || c == '/' || c == '#')) return 0;
    }
    return NameHash(w);
}

}  // namespace tsv::legends
