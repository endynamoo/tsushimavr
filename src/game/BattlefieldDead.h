#pragma once

// Battlefield dead (battlefield.txt; off with no file, the mod ships it on): the overworld
// littered with the dead, so Tsushima looks already lost (docs/BATTLEFIELD-DEAD.md).
//
// Step A (VR only, on with the file unless `nodead`): the game's own systemic pool of the dead
// (JapaneseDead, pool 0: two roadside dead at most, 120..150 m out, held there by its spacing of
// 150 m) opened up. Each pool whose encounters are all dead (JapaneseDead, MongolDead, BanditDead,
// RoninDead) gets `dead_spacing` between its encounters (pool+0x2C) and `dead_cap` of them alive
// (pool+0x28, never more than the slots its constructor made; the constructor hook in
// MoreEnemies.cpp makes that many slots for the JapaneseDead pool). Written on the game's thread
// every 2 s, put back when the file or the word goes. overrun.txt `pools` leaves the dead pools
// alone (Overrun.h). Every 10 s the log has each dead pool's live count and their distances.
//
// The probe (the word `probe`): what the game's dead are made of, near Jin, on a thread of its
// own, so it runs in the flat run too (flat_mode.txt, as story.txt's probe does) and in VR.
//
// Each pass (when the world first stands, every `every` seconds, and on Ctrl+F9) writes to
// battlefield_probe_N.log in the game folder:
//   - the systemic pools with a dead encounter (JapaneseDead, MongolDead, BanditDead, RoninDead):
//     cap, live, spacing, radius, and each live slot's place and instance;
//   - every object of the game's registry within `radius` of Jin (or 12 m of a dead pool's live
//     slot): its class (id and name), its prefab data and that data's name hash (+0x18), its
//     place from Jin, a person's life state, and whether the prefab or its resource table holds
//     a name of the catalogue below (the corpse props, the blood decals, crows, pikes, pyres);
//   - the same objects grouped by prefab, with a count, so a scene (the prologue beach) reads as
//     "12 x corpse_samurai_a_face_up_b";
//   - every systemic pool (with its address) and the people within `radius`: each person's
//     address, class, archetype, life, health, and its owner: roster, encounter, systemic pool
//     (verified by a pointer, or guessed by a near live slot), the mod's spawn system, the stack
//     at "add to the world", and the pointers it holds to other registry objects (NpcTrace.h,
//     docs/NPC-SPAWN-TRACE.md). One summary line a pass goes to tsushimavr.log.
// Nothing is ever written to the game, and no game code is called but the object's place
// (+0x93C070, a leaf that only reads; the story probe calls it off the game's thread already).
//
// The pure part (this file): the words, the catalogue of names and the lines; tested on its own
// (battlefield_selftest). The game side is BattlefieldDeadGame.cpp.
//
// The words (one or more a line, # starts a comment, case-blind):
//   probe          the probe on
//   off            as if there were no file
//   nodead         the dead pools stay the game's (step A off; the probe still runs)
//   dead_spacing <m>  between two encounters of a dead pool (30; 10..150, the game's is 150)
//   dead_cap <n>   a dead pool's encounters alive at once (16; 1..32, the game's is 2)
//   radius <m>     the "near Jin" distance (40; 5..300)
//   every <s>      a pass this often (15; 0 = only the first and Ctrl+F9; 0 or 2..600)
//   lines <n>      object lines at most per pass, nearest first (150; 10..2000)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/EffectCatalogue.h"  // NameHash: the game's string hash

namespace tsv::battlefield {

inline constexpr const char* kFile = "battlefield.txt";

// --- battlefield.txt --------------------------------------------------------------------------

inline constexpr float kDefaultDeadSpacingM = 30.0f, kMinDeadSpacingM = 10.0f, kMaxDeadSpacingM = 150.0f;
inline constexpr int kDefaultDeadCap = 16, kMinDeadCap = 1, kMaxDeadCap = 32;

struct Settings {
    bool on = false;
    bool probe = false;
    bool dead = true;  // step A, unless `nodead`
    float radiusM = 40.0f;
    int everyS = 15;
    int lines = 150;
    float deadSpacingM = kDefaultDeadSpacingM;
    int deadCap = kDefaultDeadCap;
    bool Probe() const { return on && probe; }
    bool Dead() const { return on && dead; }
};

// What the mod ships (core/ShippedDefaults.h): step A at its defaults, no probe.
inline constexpr const char* kShippedText = "dead_spacing 30\ndead_cap 16\n";

inline constexpr float kMinRadiusM = 5.0f, kMaxRadiusM = 300.0f;
inline constexpr int kMinEveryS = 2, kMaxEveryS = 600;
inline constexpr int kMinLines = 10, kMaxLines = 2000;

namespace detail {
inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
inline bool Number(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
}  // namespace detail

// No file: off. A file: on (the probe only with `probe`), unless `off`. `bad` counts the
// words not understood (a number out of range counts too, and keeps the default).
inline Settings Parse(const std::string& text, bool present, int* bad) {
    Settings s;
    s.on = present;
    int notUnderstood = 0;
    enum class Want { None, Radius, Every, Lines, DeadSpacing, DeadCap } want = Want::None;
    auto take = [&](const std::string& w) {
        if (want != Want::None) {
            const Want was = want;
            want = Want::None;
            double v = 0;
            if (!detail::Number(w, &v)) {
                ++notUnderstood;
                return;
            }
            if (was == Want::Radius) {
                if (v >= kMinRadiusM && v <= kMaxRadiusM) s.radiusM = static_cast<float>(v);
                else ++notUnderstood;
            } else if (was == Want::DeadSpacing) {
                if (v >= kMinDeadSpacingM && v <= kMaxDeadSpacingM) s.deadSpacingM = static_cast<float>(v);
                else ++notUnderstood;
            } else if (was == Want::DeadCap) {
                if (v >= kMinDeadCap && v <= kMaxDeadCap && v == std::floor(v)) s.deadCap = static_cast<int>(v);
                else ++notUnderstood;
            } else if (was == Want::Every) {
                if (v == 0 || (v >= kMinEveryS && v <= kMaxEveryS)) s.everyS = static_cast<int>(v);
                else ++notUnderstood;
            } else {
                if (v >= kMinLines && v <= kMaxLines) s.lines = static_cast<int>(v);
                else ++notUnderstood;
            }
            return;
        }
        if (w == "off") s.on = false;
        else if (w == "probe") s.probe = true;
        else if (w == "nodead") s.dead = false;
        else if (w == "dead_spacing") want = Want::DeadSpacing;
        else if (w == "dead_cap") want = Want::DeadCap;
        else if (w == "radius") want = Want::Radius;
        else if (w == "every") want = Want::Every;
        else if (w == "lines") want = Want::Lines;
        else ++notUnderstood;
    };
    size_t at = 0;
    while (present && at < text.size()) {
        const char c = text[at];
        if (c == '#') {
            while (at < text.size() && text[at] != '\n') ++at;
            continue;
        }
        if (detail::Space(c)) {
            ++at;
            continue;
        }
        size_t end = at;
        while (end < text.size() && !detail::Space(text[end]) && text[end] != '#') ++end;
        take(detail::Lower(text.substr(at, end - at)));
        at = end;
    }
    if (want != Want::None) ++notUnderstood;  // a word that wants a number, with none
    if (bad) *bad = notUnderstood;
    return s;
}

// --- The dead encounters (SystemicDump.h EncounterKindName) -------------------------------------

// 2 JapaneseDead, 6 MongolDead, 10 BanditDead, 14 RoninDead.
inline constexpr uint32_t kDeadEncounters = (1u << 2) | (1u << 6) | (1u << 10) | (1u << 14);
inline bool DeadPool(uint32_t encounterMask) { return (encounterMask & kDeadEncounters) != 0; }
// A pool step A opens up: it has encounters, and all are the dead.
inline bool AllDead(uint32_t encounterMask) {
    return encounterMask != 0 && (encounterMask & ~kDeadEncounters) == 0;
}

// --- Step A: the dead pools opened up -----------------------------------------------------------

// The JapaneseDead pool's name (pool 0 in all 28 systemic dumps of 2026-12-08/09). Its
// constructor runs before the pool's encounter kinds are written (+0x9F2107 zeroes them), so the
// constructor hook knows it by its name (rdx there, kept at pool+0x8).
inline constexpr uint64_t kJapaneseDeadPoolName = 0x357716F7A827ED1Dull;

// The constructor hook (MoreEnemies.cpp OnPoolMade): how many encounters of the pool may live at
// once, the slots it makes. -1: not ours (another pool, step A off, or the game's "no limit" or
// nonsense), the rest of the hook decides. Never fewer than the game's own.
inline int32_t ConstructorCount(uint64_t poolName, int32_t game, int deadCap) {
    if (poolName != kJapaneseDeadPoolName || deadCap <= 0 || game <= 0 || game == INT32_MAX) return -1;
    const int32_t cap = deadCap > kMaxDeadCap ? kMaxDeadCap : deadCap;
    return game > cap ? game : cap;
}

// What step A writes to a pool now (the game's thread, every 2 s).
struct DeadPlan {
    bool spacing = false;    // write spacingCm to pool+0x2C
    float spacingCm = 0.0f;
    bool cap = false;        // write cap to pool+0x28
    int32_t capValue = 0;
};

// `mask` the pool's encounter kinds, `spacingCm` and `cap` its values now, `slots` how many its
// constructor made (pool+0x105C). Only a pool of the dead; the spacing is set to what is asked
// (the word may raise it back, up to the game's 150 m); the cap to what is asked but never past
// its slots. Nonsense reads change nothing.
inline DeadPlan PlanDeadPool(uint32_t mask, float spacingCm, int32_t cap, int32_t slots, float wantSpacingM,
                             int wantCap) {
    DeadPlan p;
    if (!AllDead(mask)) return p;
    const float want = wantSpacingM * 100.0f;
    if (std::isfinite(spacingCm) && spacingCm > 0.0f && spacingCm < 100000.0f && want > 0.0f &&
        std::fabs(spacingCm - want) > 0.5f) {
        p.spacing = true;
        p.spacingCm = want;
    }
    if (cap >= 0 && cap <= 1000 && slots > 0 && slots <= 4096 && wantCap > 0) {
        const int32_t target = wantCap < slots ? wantCap : slots;
        if (target != cap) {
            p.cap = true;
            p.capValue = target;
        }
    }
    return p;
}

// The 10 s line: "dead pool 0: live 3 of 16, spacing 30 m: 128 m, 135 m, 141 m".
inline std::string DeadStatusLine(int index, int live, int32_t cap, float spacingCm, const std::vector<float>& distM) {
    char b[160];
    std::snprintf(b, sizeof(b), "dead pool %d: live %d of %d, spacing %.0f m", index, live, cap, spacingCm / 100.0f);
    std::string out = b;
    std::vector<float> d = distM;
    std::sort(d.begin(), d.end());
    for (size_t i = 0; i < d.size(); ++i) {
        std::snprintf(b, sizeof(b), "%s%.0f m", i ? ", " : ": ", d[i]);
        out += b;
    }
    return out;
}

// --- The catalogue: the game's names of the dead, by the game's string hash ---------------------
//
// Matched against the game's data (2026-12-09, static): each corpse prop is a prefab named
// "corpse_<who>_<pose>" whose mesh is the same name + "_geom" (a baked pose) or "_anim" (a
// hanging body that sways). core_common.sprig (always loaded) names 84 of the 117 (70 by their
// prefab's own name), core_tsu.sprig (Tsushima's) brings it to 92; the rest are only in their
// own places' packages (castles, farmsteads, Iki's tiles). Names only: no asset of
// the game's is in the repo.

inline constexpr const char* kCorpses[] = {
    "bandit_a_face_down_a", "bandit_a_face_down_b", "bandit_a_face_up_a", "bandit_a_face_up_b", 
    "bandit_a_hanging_neck", "bandit_a_long_hanging_neck", "bandit_a_sitting_prone", "bandit_b_face_down_a", 
    "bandit_b_hanging_feet", "bandit_b_hanging_hands", "bandit_b_impaled_b", "bandit_b_long_hanging_feet", 
    "bandit_b_long_hanging_hands", "bandit_b_sitting_prone", "bandit_b_sitting_slouched", "mongol_melee_face_down_a", 
    "mongol_melee_face_down_b", "mongol_melee_face_up_a", "mongol_melee_face_up_b", "mongol_melee_sitting_knees", 
    "mongol_melee_sitting_prone", "mongol_melee_sitting_slouched", "mongol_range_face_down_a", "mongol_range_face_down_b", 
    "mongol_range_face_up_a", "mongol_range_face_up_b", "mongol_range_sitting_knees", "mongol_range_sitting_prone", 
    "mongol_range_sitting_slouched", "ped_female_a_face_down_a", "ped_female_a_hanging_hands", "ped_female_a_hanging_neck", 
    "ped_female_a_sitting_knees", "ped_female_a_sitting_prone", "ped_female_a_standing_bound", "ped_female_b_face_down_b", 
    "ped_female_b_face_up_a", "ped_female_b_face_up_b", "ped_female_b_hanging_hands", "ped_female_b_hanging_neck", 
    "ped_female_b_poisoned_face_up_a", "ped_female_b_poisoned_face_up_b", "ped_female_b_sitting_prone", "ped_female_burned_face_down_a", 
    "ped_female_burned_face_down_b", "ped_female_burned_face_up_a", "ped_female_burned_face_up_b", "ped_female_burned_hanging_feet", 
    "ped_female_burned_hanging_hands", "ped_female_burned_hanging_neck", "ped_female_burned_impaled_c", "ped_female_burned_sitting_bound", 
    "ped_female_burned_sitting_prone", "ped_female_burned_standing_bound", "ped_male_a_face_down_a", "ped_male_a_face_down_b", 
    "ped_male_a_face_up_a", "ped_male_a_hanging_feet", "ped_male_a_hanging_hands", "ped_male_a_hanging_neck", 
    "ped_male_a_poisoned_face_up_a", "ped_male_a_poisoned_face_up_b", "ped_male_a_poisoned_side", "ped_male_a_sitting_bound", 
    "ped_male_a_sitting_knees", "ped_male_b_face_down_a", "ped_male_b_face_up_a", "ped_male_b_face_up_b", 
    "ped_male_b_hanging_hands", "ped_male_b_hanging_neck", "ped_male_b_poisoned_face_up_b", "ped_male_b_poisoned_face_up_throat", 
    "ped_male_b_poisoned_side", "ped_male_b_sitting_bound", "ped_male_b_sitting_knees", "ped_male_b_sitting_prone", 
    "ped_male_b_sitting_slouched", "ped_male_burned_face_down_a", "ped_male_burned_face_down_b", "ped_male_burned_face_up_a", 
    "ped_male_burned_face_up_b", "ped_male_burned_hanging_feet", "ped_male_burned_hanging_hands", "ped_male_burned_hanging_neck", 
    "ped_male_burned_impaled_a", "ped_male_burned_impaled_b", "ped_male_burned_impaled_c", "ped_male_burned_sitting_knees", 
    "ped_male_burned_sitting_prone", "ped_male_burned_sitting_slouched", "ped_male_decapitated_face_down_a", "ped_male_decapitated_face_up_a", 
    "ronin_hanging_neck", "ronin_sitting_knees", "ronin_standing_bound", "samurai_a_face_down_a", 
    "samurai_a_face_up_a", "samurai_a_face_up_b", "samurai_a_hanging_feet", "samurai_a_hanging_neck", 
    "samurai_a_impaled_c", "samurai_a_sitting_bound", "samurai_a_sitting_knees", "samurai_a_sitting_prone", 
    "samurai_a_sitting_slouched", "samurai_b_face_down_a", "samurai_b_face_up_a", "samurai_b_face_up_b", 
    "samurai_b_hanging_feet", "samurai_b_hanging_hands", "samurai_b_hanging_neck", "samurai_b_impaled_b", 
    "samurai_b_impaled_c", "samurai_b_sitting_knees", "samurai_b_sitting_prone", "samurai_b_sitting_slouched", 
    "samurai_b_standing_bound", 
};
inline constexpr int kCorpseCount = static_cast<int>(sizeof(kCorpses) / sizeof(kCorpses[0]));

// Other dressing of a battlefield. In core_common: the pikes, the sitting samurai, crow, the dead
// bonfire, the pyre, the grave mound, the raided banner; in core_tsu: decal_pj_bloodpoollarge_001
// and the grave mound; the other blood decals and the rest only in their places' packages.
inline constexpr const char* kOthers[] = {
    "dead_samurai_pike_05", "dead_samurai_sitting", "crow", "bonfire_dead_c_ja",
    "pyre_funeral_a_jv", "grave_mound_a_ap", "banner_sashimono_legend_a_raided",
    "decal_pj_bloodpoollarge_001", "decal_pj_bloodpoolsmall_001", "decal_blood_pool_large",
    "decal_blood_pool_small", "decal_blood_pool_smear", "decal_ap_dried_blood_pool_large_001",
    "decal_ap_dried_blood_pool_small_001", "decal_blood_pool_fxt_dc_001",
    "decal_blood_pool_fxt_dc_002", "corpse_crucifixion_a_ll", "corpse_hanging_hallucination_a",
    "custom_corpse_skeleton_whole_a_ap", "samurai_male_corpse_r"};
inline constexpr int kOtherCount = static_cast<int>(sizeof(kOthers) / sizeof(kOthers[0]));

// What a name is: the prefab itself, or its mesh.
enum class Form : uint8_t { Prefab, Geom, Anim };

struct Entry {
    uint64_t hash = 0;
    int16_t index = -1;  // into kCorpses (corpse) or kOthers
    bool corpse = false;
    Form form = Form::Prefab;
};

inline std::string FullName(const Entry& e) {
    if (e.index < 0) return "?";
    std::string n = e.corpse ? std::string("corpse_") + kCorpses[e.index] : kOthers[e.index];
    if (e.form == Form::Geom) n += "_geom";
    else if (e.form == Form::Anim) n += "_anim";
    return n;
}

// The catalogue, sorted by hash (built once).
inline const std::vector<Entry>& Catalogue() {
    static const std::vector<Entry> all = [] {
        std::vector<Entry> v;
        v.reserve(kCorpseCount * 3 + kOtherCount);
        for (int i = 0; i < kCorpseCount; ++i) {
            const std::string base = std::string("corpse_") + kCorpses[i];
            v.push_back({fxcat::NameHash(base), static_cast<int16_t>(i), true, Form::Prefab});
            v.push_back({fxcat::NameHash(base + "_geom"), static_cast<int16_t>(i), true, Form::Geom});
            v.push_back({fxcat::NameHash(base + "_anim"), static_cast<int16_t>(i), true, Form::Anim});
        }
        for (int i = 0; i < kOtherCount; ++i) {
            v.push_back({fxcat::NameHash(kOthers[i]), static_cast<int16_t>(i), false, Form::Prefab});
        }
        std::sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) { return a.hash < b.hash; });
        return v;
    }();
    return all;
}

// The catalogue's entry for a hash, or nullptr.
inline const Entry* Find(uint64_t hash) {
    if (!hash) return nullptr;
    const std::vector<Entry>& v = Catalogue();
    auto it = std::lower_bound(v.begin(), v.end(), hash,
                               [](const Entry& e, uint64_t h) { return e.hash < h; });
    return it != v.end() && it->hash == hash ? &*it : nullptr;
}

// Who a corpse prop is, from its name: samurai, villager, mongol, bandit, ronin.
inline const char* Who(const char* corpseName) {
    const std::string n = corpseName ? corpseName : "";
    if (n.rfind("samurai", 0) == 0) return "samurai";
    if (n.rfind("ped_", 0) == 0) return "villager";
    if (n.rfind("mongol", 0) == 0) return "mongol";
    if (n.rfind("bandit", 0) == 0) return "bandit";
    if (n.rfind("ronin", 0) == 0) return "ronin";
    return "other";
}

// How it lies: lying, sitting, hanging, impaled, bound.
inline const char* Pose(const char* corpseName) {
    const std::string n = corpseName ? corpseName : "";
    if (n.find("hanging") != std::string::npos) return "hanging";
    if (n.find("impaled") != std::string::npos) return "impaled";
    if (n.find("standing_bound") != std::string::npos) return "bound";
    if (n.find("sitting") != std::string::npos) return "sitting";
    if (n.find("face_") != std::string::npos || n.find("side") != std::string::npos) return "lying";
    return "other";
}

// The names a pure test can check without the game: how many of each who.
inline int CountWho(const char* who) {
    int n = 0;
    for (int i = 0; i < kCorpseCount; ++i) n += std::string(Who(kCorpses[i])) == who ? 1 : 0;
    return n;
}

// --- The lines -----------------------------------------------------------------------------------

inline std::string Hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "%016llX", static_cast<unsigned long long>(v));
    return b;
}

// Where, from Jin (cm, Z up), as SystemicDump.h's From.
struct Where {
    float distM = 0.0f, bearingDeg = 0.0f, upM = 0.0f;
};

inline Where From(const float jin[3], const float at[3]) {
    const float dx = at[0] - jin[0], dy = at[1] - jin[1], dz = at[2] - jin[2];
    Where w;
    w.distM = std::sqrt(dx * dx + dy * dy) / 100.0f;
    float b = std::atan2(dx, dy) * 57.29578f;
    if (b < 0.0f) b += 360.0f;
    w.bearingDeg = b;
    w.upM = dz / 100.0f;
    return w;
}

// One object near Jin, as a pass read it.
struct Seen {
    uint32_t classId = 0;
    std::string className;   // "" when the game's table did not read
    uint64_t prefabHash = 0; // [data+0x18], 0 not read
    uintptr_t data = 0;      // [object+0x28]
    uintptr_t object = 0;    // the object itself
    std::string match;       // a catalogue name it holds ("" none)
    bool matchIsPrefab = false;  // the prefab's own name (not a row of its table)
    int life = -1;           // a person's life state (0 alive, 2 downed, 3 dead), -1 not a person
    Where where;
    float at[3] = {};
};

inline std::string ClassText(uint32_t id, const std::string& name) {
    char b[96];
    std::snprintf(b, sizeof(b), "class 0x%X%s%s", id, name.empty() ? "" : " ", name.c_str());
    return b;
}

inline std::string SeenLine(const Seen& s) {
    char b[400];
    std::snprintf(b, sizeof(b), "  %.1f m at %.0f deg, %+.1f m up (%.0f %.0f %.0f): %s, prefab %s%s%s%s%s\n",
                  s.where.distM, s.where.bearingDeg, s.where.upM, s.at[0], s.at[1], s.at[2],
                  ClassText(s.classId, s.className).c_str(),
                  s.prefabHash ? Hex(s.prefabHash).c_str() : "-",
                  s.life >= 0 ? (s.life == 3 ? ", DEAD person" : s.life == 2 ? ", downed person" : ", living person") : "",
                  s.match.empty() ? "" : (s.matchIsPrefab ? ", IS " : ", holds "),
                  s.match.c_str(), s.match.empty() ? "" : (s.match.rfind("corpse", 0) == 0 ? " [CORPSE]" : " [DRESSING]"));
    return b;
}

// The same prefab, counted: "12 x class 0x.. (name), prefab H, nearest 3.2 m: holds corpse_...".
struct Group {
    uint32_t classId = 0;
    std::string className;
    uint64_t prefabHash = 0;
    std::string match;
    int count = 0, dead = 0;
    float nearestM = 1e9f;
};

inline std::vector<Group> GroupSeen(const std::vector<Seen>& seen) {
    std::vector<Group> out;
    for (const Seen& s : seen) {
        Group* g = nullptr;
        for (Group& o : out) {
            if (o.classId == s.classId && o.prefabHash == s.prefabHash) {
                g = &o;
                break;
            }
        }
        if (!g) {
            out.push_back({});
            g = &out.back();
            g->classId = s.classId;
            g->className = s.className;
            g->prefabHash = s.prefabHash;
        }
        ++g->count;
        if (s.life == 3) ++g->dead;
        if (g->match.empty()) g->match = s.match;
        g->nearestM = std::min(g->nearestM, s.where.distM);
    }
    // The catalogue's first, then the most numerous.
    std::stable_sort(out.begin(), out.end(), [](const Group& a, const Group& b) {
        if (a.match.empty() != b.match.empty()) return !a.match.empty();
        return a.count > b.count;
    });
    return out;
}

inline std::string GroupLine(const Group& g) {
    char b[320];
    std::snprintf(b, sizeof(b), "  %d x %s, prefab %s, nearest %.1f m%s%s%s\n", g.count,
                  ClassText(g.classId, g.className).c_str(),
                  g.prefabHash ? Hex(g.prefabHash).c_str() : "-", g.nearestM,
                  g.dead ? (", " + std::to_string(g.dead) + " dead").c_str() : "",
                  g.match.empty() ? "" : ": ", g.match.c_str());
    return b;
}

// A printable class name from the game's table (at most 63 characters), or "".
inline std::string ClassName(const char* raw, size_t n) {
    std::string s;
    for (size_t i = 0; i < n && i < 63; ++i) {
        const char c = raw[i];
        if (!c) break;
        if (c < 32 || c > 126) return "";
        s += c;
    }
    return s.size() >= 2 ? s : "";
}

// Seen this pass, nearest first, at most `most` (the rest counted).
inline void Nearest(std::vector<Seen>& seen, size_t most, size_t* cut) {
    std::sort(seen.begin(), seen.end(),
              [](const Seen& a, const Seen& b) { return a.where.distM < b.where.distM; });
    *cut = seen.size() > most ? seen.size() - most : 0;
    if (seen.size() > most) seen.resize(most);
}

}  // namespace tsv::battlefield
