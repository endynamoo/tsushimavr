#pragma once

// Legends enemies in single player, phase 1 (legends_enemies.txt, off with no file;
// docs/LEGENDS-ENEMIES.md). The owner, 2026-12-07: "start looking at how to wire Legends
// enemies into single player, and just start wiring them into these normal fights that we're
// doing so we can see how it feels."
//
// The pure part: the file, which archetype each of the game's enemies becomes, the chance, and
// the book of swaps to undo. Tested on its own (legends_enemies_selftest). The game side is
// LegendsEnemiesGame.cpp. Research: captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md, way (a).
//
// [static, build v1053.9.1110.1020] SetArchetype +0x69DE50(person, int) is the script's setter
// for `archetype`. It is the only code in the exe that writes a character's archetype (+0x3E84):
// it moves the person between the per-archetype groups ([person+0x16F8], +0xACDC70 out and
// +0xACBB30 in), writes +0x3E84 and the archetype's data handle (+0x3FE8, from +0xB60FD0), and
// only for Shaman (74) touches more. A swap changes the game's rules for that enemy (tribe,
// elite, the Oni counters), not his body, his mask, his moves or his health.
//
// 2026-12-09, the owner: "I still want Mongols, and I want an ADDITIONAL enemy spawn that spawns
// Oni." The Oni are now their own faction, spawned as their own groups (oni.txt, OniGroups.h,
// through the spawn system, SpawnSystem.h); the game's Mongols are no longer swapped by default
// (`chance` 0), and the looks go to the mod's Oni members (and to swapped ones, if `chance` is
// set again for a test).
//
// The lines (# starts a comment):
//   chance <0..1>       the share of the game's enemies swapped (0: none, the default since
//                       2026-12-09; 1 swapped every one before); decided once per person
//   only <archetype>    only this one swapped: a name (Brute, OniBrute) or a number, the game's
//                       archetype before or after the swap
//   hits <x>            how many times the hits of a plain enemy a swapped one takes (2.5;
//                       1 to 8). Each hit on him does 1/x of the mod's own amount for it (a
//                       real hit's), or for the game's own hits 1/x of what it would do to a
//                       plain enemy. A blow that kills him still kills: the real hits', the
//                       killing cut's and Mushin's kills stay kills. `tough <x>` is the old
//                       name, read as hits.
//   probe               the research probes' log lines (LegendsEnemiesGame.cpp): P1 every
//                       archetype's data handle at each load, P2 each swap's before and after,
//                       P4 the spawn manager's answer for every roster kind seen
//   kind <hex>          one more kind for P4 to ask about (at most 8)
//   off                 as if there were no file
//
// Phase 2 (LegendsLooks.h, captures/LEGENDS-ENEMIES-PHASE2-2026-12-08.md):
//   looks [<archetype>] <name|hex>
//                       a flavor (a look) to add when one of the mod's Oni members (oni.txt's
//                       groups, `spawn`) or an enemy who will be swapped is spawned,
//                       if his prefab carries it (at most 4, the first carried that is for his
//                       archetype or his swap's is used; no archetype: anyone). A name is
//                       hashed as the game hashes names. None carried: nothing changes
//   looks_replace       the look instead of the game's flavors, not after them
//   looks_all           the look for any person whose prefab carries it (not only the Oni;
//                       still `chance`: a test word, it turns Mongols' looks too)
//   spawn <name|hex>    a kind (a prefab) to add to a hostile roster in a fight near Jin, if the
//                       spawn manager may spawn it (at most 4). Refused: nothing is made
//   spawns <n>          how many `spawn` makes in one fight, all kinds together (2; 0 to 6)
//   looks_probe         read only (docs/LEGENDS-LOOKS.md): once a prefab, which of the Oni
//                       looks (LegendsLooks.h kOniLookNames) its table carries as flavors and
//                       its model as groups; once a person near Jin, his applied flavors
//   costumes on|off     enemies in different armour (EnemyCostumes.h, docs/ARMOUR.md 3): each
//                       plain Mongol spawned near Jin wears one of the story's tribe costumes
//                       of his body type (melee, ranged, heavy; tribes 01..05), picked at random
//                       among the ones his own prefab carries, and a third of them a helmet.
//                       On by default (with the file there); every spawn's pick is logged

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "game/AnimalKind.h"
#include "game/EnemyCostumes.h"
#include "game/LegendsLooks.h"

namespace tsv::legends {

inline constexpr const char* kName = "legends";

// --- The game's archetypes (AnimalKind.h's table) -------------------------------------------

inline constexpr int32_t kSkirmisher = 0, kShieldman = 1, kSpearman = 2, kArcher = 3;
inline constexpr int32_t kBrute = 10, kHero = 12, kSamurai = 13;
inline constexpr int32_t kDualSword = 25, kHalberdman = 27, kHeavyShieldman = 28,
                         kDualSword2 = 29, kHeavyShieldman2 = 30, kSniper = 32,
                         kEaglemaster = 34, kFireShieldman = 37, kFireLancer = 38,
                         kFireArcher = 39, kPikeman = 42, kPoisonArcher = 43, kHeavyAxeman = 44,
                         kRonin = 46, kBanditSkirmisher = 47, kBanditShieldman = 48,
                         kBanditSpearman = 49, kBanditArcher = 50;
inline constexpr int32_t kOniBrute = 51, kOniShieldman = 52, kUna = 56, kSpikeShieldman = 59,
                         kPikeman2 = 60, kSpikeShieldman2 = 61, kOniArcher = 63,
                         kOniBerserker = 64, kShaman = 74;
inline constexpr int32_t kPirateSkirmisher = 77, kPirateDualSwordman = 78,
                         kPirateShieldman = 79, kPirateSpearman = 80, kPirateArcher = 81;

// The named bits of the flags (the 32 names after the archetypes' at +0x17CA880).
inline constexpr uint32_t kHuman = 0x1, kAnimal = 0x2;
inline constexpr uint32_t kBodyBits = 0x1C;       // BodyTypeMelee, BodyTypeRanged, BodyTypeHeavy
inline constexpr uint32_t kRoleBits = 0x1E0;      // CombatRole Melee, Ranged, Grenadier; Reluctant
inline constexpr uint32_t kTribeOni = 0x8000, kTribeIntro = 0x10000, kTribeJapanese = 0x20000;
inline constexpr uint32_t kOniElite = 0x400000, kHeroFlag = 0x800000, kDuelist = 0x1000000;

// --- Which archetype each becomes -------------------------------------------------------------
//
// The research's pairs (Brute to OniBrute, Shieldman to OniShieldman, Archer to OniArcher, a
// sword to OniBerserker), and their kin of the same body and role: the heavies to OniBrute,
// the shields to OniShieldman, the bows to OniArcher, the other blades and spears to
// OniBerserker. Every pair passes SameRole (the selftest checks it on the real flags). Never
// swapped: grenadiers (no Oni has their role), the elites (41, 58), the duelists and warlords,
// the intro's, the villagers, the animals, Una and Shaman.
struct Swap {
    int32_t from;
    int32_t to;
};
inline constexpr Swap kSwaps[] = {
    {kBrute, kOniBrute},           {kHeavyShieldman, kOniBrute},
    {kHeavyShieldman2, kOniBrute}, {kHeavyAxeman, kOniBrute},
    {kFireLancer, kOniBrute},
    {kShieldman, kOniShieldman},   {kSpikeShieldman, kOniShieldman},
    {kSpikeShieldman2, kOniShieldman}, {kFireShieldman, kOniShieldman},
    {kBanditShieldman, kOniShieldman}, {kPirateShieldman, kOniShieldman},
    {kArcher, kOniArcher},         {kSniper, kOniArcher},
    {kEaglemaster, kOniArcher},    {kFireArcher, kOniArcher},
    {kPoisonArcher, kOniArcher},   {kBanditArcher, kOniArcher},
    {kPirateArcher, kOniArcher},
    {kSkirmisher, kOniBerserker},  {kSpearman, kOniBerserker},
    {kDualSword, kOniBerserker},   {kDualSword2, kOniBerserker},
    {kHalberdman, kOniBerserker},  {kPikeman, kOniBerserker},
    {kPikeman2, kOniBerserker},    {kBanditSkirmisher, kOniBerserker},
    {kBanditSpearman, kOniBerserker}, {kPirateSkirmisher, kOniBerserker},
    {kPirateDualSwordman, kOniBerserker}, {kPirateSpearman, kOniBerserker},
};

// Never on either side of a swap: Hero, Samurai and Ronin (the story's), Una (the damage step's
// special case) and Shaman (SetArchetype's).
inline bool Untouchable(int32_t a) {
    return a == kHero || a == kSamurai || a == kRonin || a == kUna || a == kShaman;
}

// Whether `to` may stand in for `from`: both people of the pinned table, the same human, body
// and role bits (the director's budgets and the crowd read those), no duelist, no animal, and
// `from` is a plain enemy (not already Oni, not the intro's, not a villager, not an elite).
inline bool SameRole(int32_t from, int32_t to) {
    if (!animal::Known(from) || !animal::Known(to) || from == to || Untouchable(from) ||
        Untouchable(to)) {
        return false;
    }
    const uint32_t a = animal::Flags(from), b = animal::Flags(to);
    const uint32_t keep = kHuman | kAnimal | kBodyBits | kRoleBits;
    if (!(a & kHuman) || (a & kAnimal) || (b & kAnimal) || ((a ^ b) & keep) != 0) {
        return false;
    }
    if ((a | b) & (kDuelist | kHeroFlag)) {
        return false;
    }
    if (a & (kTribeOni | kTribeIntro | kTribeJapanese | kOniElite)) {
        return false;
    }
    return (b & kTribeOni) != 0;
}

// What `from` becomes, or -1. `only` (-1: any) is an archetype on either side of the swap.
inline int32_t TargetFor(int32_t from, int32_t only = -1) {
    for (const Swap& s : kSwaps) {
        if (s.from != from) continue;
        if (only >= 0 && only != s.from && only != s.to) return -1;
        return SameRole(s.from, s.to) ? s.to : -1;
    }
    return -1;
}

// Whether `a` is on either side of some swap (for `only`).
inline bool InSwaps(int32_t a) {
    for (const Swap& s : kSwaps) {
        if (s.from == a || s.to == a) return true;
    }
    return false;
}

// An archetype by its name (any case) or its number; -1 if neither.
inline int32_t ArchetypeOf(const char* word) {
    if (!word || !*word) return -1;
    char* end = nullptr;
    const long n = std::strtol(word, &end, 10);
    if (end && *end == 0) return animal::Known(static_cast<int32_t>(n)) ? static_cast<int32_t>(n) : -1;
    for (int32_t i = 0; i < animal::kArchetypes; ++i) {
        const char* name = animal::kTable[i].name;
        size_t k = 0;
        while (name[k] && word[k] &&
               std::tolower(static_cast<unsigned char>(name[k])) ==
                   std::tolower(static_cast<unsigned char>(word[k]))) {
            ++k;
        }
        if (!name[k] && !word[k]) return i;
    }
    return -1;
}

// --- The chance, once per person --------------------------------------------------------------

inline constexpr float kDefaultChance = 0.0f;  // 0.5 until 2026-12-09: the Mongols stay Mongols
inline constexpr float kDefaultHits = 2.5f, kMostHits = 8.0f;
inline constexpr int kMostKinds = 8;

// A number in [0, 1) for this person (his address) and this run (`salt`): the same every time
// it is asked, so a person seen again is decided the same way.
inline double Roll(uint64_t who, uint64_t salt) {
    uint64_t z = who ^ (salt + 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
}
inline bool Chosen(uint64_t who, uint64_t salt, float chance) {
    if (!(chance > 0.0f)) return false;
    if (chance >= 1.0f) return true;
    return Roll(who, salt) < static_cast<double>(chance);
}

// --- The file ---------------------------------------------------------------------------------

struct Settings {
    bool on = false;
    float chance = kDefaultChance;
    int32_t only = -1;
    bool probe = false;
    float hits = kDefaultHits;
    uint64_t kinds[kMostKinds] = {};  // `kind` words, for P4
    int kindCount = 0;
    // Phase 2 (LegendsLooks.h).
    uint64_t looks[kMostSpawnKinds] = {};  // `looks` words, in the file's order
    int32_t lookFor[kMostSpawnKinds] = {-1, -1, -1, -1};  // their archetype, -1 anyone
    int lookCount = 0;
    bool lookReplace = false;
    bool looksAll = false;
    bool looksProbe = false;  // `looks_probe` (docs/LEGENDS-LOOKS.md)
    uint64_t spawn[kMostSpawnKinds] = {};  // `spawn` words
    int spawnCount = 0;
    int spawns = kDefaultSpawns;
    bool costumes = true;  // `costumes on|off` (EnemyCostumes.h)
};

inline bool SameSettings(const Settings& a, const Settings& b) {
    if (a.on != b.on || a.chance != b.chance || a.only != b.only || a.probe != b.probe ||
        a.hits != b.hits || a.kindCount != b.kindCount || a.lookCount != b.lookCount ||
        a.lookReplace != b.lookReplace || a.looksAll != b.looksAll ||
        a.looksProbe != b.looksProbe || a.costumes != b.costumes ||
        a.spawnCount != b.spawnCount || a.spawns != b.spawns) {
        return false;
    }
    for (int i = 0; i < a.kindCount; ++i) {
        if (a.kinds[i] != b.kinds[i]) return false;
    }
    for (int i = 0; i < a.lookCount; ++i) {
        if (a.looks[i] != b.looks[i] || a.lookFor[i] != b.lookFor[i]) return false;
    }
    for (int i = 0; i < a.spawnCount; ++i) {
        if (a.spawn[i] != b.spawn[i]) return false;
    }
    return true;
}

namespace detail {
inline const char* SkipSpace(const char* at, const char* end) {
    while (at < end && (*at == ' ' || *at == '\t' || *at == '\r')) ++at;
    return at;
}
// The next word of the line into `out` (at most `size`-1 characters).
inline const char* Word(const char* at, const char* end, char* out, size_t size) {
    at = SkipSpace(at, end);
    size_t n = 0;
    while (at < end && *at != ' ' && *at != '\t' && *at != '\r') {
        if (n + 1 < size) out[n++] = *at;
        ++at;
    }
    out[n] = 0;
    return at;
}
inline bool Hex(const char* word, uint64_t* out) {
    if (word[0] == '0' && (word[1] == 'x' || word[1] == 'X')) word += 2;
    if (!*word) return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(word, &end, 16);
    if (!end || *end || !v) return false;
    *out = static_cast<uint64_t>(v);
    return true;
}
inline bool Number(const char* word, float* out) {
    if (!*word) return false;
    char* end = nullptr;
    const float v = std::strtof(word, &end);
    if (!end || *end || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
}  // namespace detail

// `exists`: whether the file is there. `bad` (optional) counts the lines not understood.
inline Settings Parse(const char* text, bool exists, int* bad = nullptr);

// The text the mod ships (core/ShippedDefaults.h has the same; spawn_system_selftest checks it):
// the Oni looks for the mod's Oni members, no swaps.
inline constexpr const char* kShippedText =
    "looks_probe\nlooks mongols_heavy_oni_mask\nlooks mongols_melee_oni_mask_01\n"
    "looks mongols_ranged_oni_mask_01\nlooks mongols_melee_oni_mask_02\n";
// The text it shipped on 2026-12-09 (every Mongol swapped and masked, two Oni added to a fight):
// a folder that still has it (the mod never writes a switch twice) is read as kShippedText.
inline constexpr const char* kShippedText20261209 =
    "chance 1\nlooks_all\nlooks_probe\nlooks mongols_heavy_oni_mask\nlooks mongols_melee_oni_mask_01\n"
    "looks mongols_ranged_oni_mask_01\nlooks mongols_melee_oni_mask_02\nspawn brute_oni\nspawn oni_berserker\n";

// Parse, with the 2026-12-09 shipped text (however it is spaced) read as today's; `old` (optional)
// says it was.
inline Settings ParseShipped(const char* text, bool exists, int* bad = nullptr, bool* old = nullptr) {
    const Settings s = Parse(text, exists, bad);
    const bool was = exists && SameSettings(s, Parse(kShippedText20261209, true));
    if (old) *old = was;
    return was ? Parse(kShippedText, true, bad) : s;
}

inline Settings Parse(const char* text, bool exists, int* bad) {
    Settings s;
    int wrong = 0;
    s.on = exists;
    const char* at = text ? text : "";
    const char* all = at + std::strlen(at);
    while (at < all) {
        const char* end = at;
        while (end < all && *end != '\n') ++end;
        const char* hash = at;
        while (hash < end && *hash != '#') ++hash;
        char key[32], value[64], extra[16];
        const char* p = detail::Word(at, hash, key, sizeof(key));
        p = detail::Word(p, hash, value, sizeof(value));
        detail::Word(p, hash, extra, sizeof(extra));
        float v = 0.0f;
        uint64_t kind = 0;
        if (!*key) {
            // an empty line or a comment
        } else if (std::strcmp(key, "looks") == 0 && *extra) {
            // looks <archetype> <name|hex>: the third word read again whole, and a fourth
            char look[64], more[8];
            const char* q = detail::Word(at, hash, look, sizeof(look));  // "looks"
            q = detail::Word(q, hash, look, sizeof(look));               // the archetype
            q = detail::Word(q, hash, look, sizeof(look));               // the look
            detail::Word(q, hash, more, sizeof(more));
            const int32_t who = ArchetypeOf(value);
            const uint64_t id = KindOrName(look);
            if (who >= 0 && id && !*more && s.lookCount < kMostSpawnKinds) {
                s.lookFor[s.lookCount] = who;
                s.looks[s.lookCount++] = id;
            } else {
                ++wrong;
            }
        } else if (*extra) {
            ++wrong;
        } else if (std::strcmp(key, "off") == 0 && !*value) {
            s.on = false;
        } else if (std::strcmp(key, "probe") == 0 && !*value) {
            s.probe = true;
        } else if (std::strcmp(key, "chance") == 0 && detail::Number(value, &v)) {
            s.chance = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        } else if (std::strcmp(key, "kind") == 0 && detail::Hex(value, &kind) &&
                   s.kindCount < kMostKinds) {
            s.kinds[s.kindCount++] = kind;
        } else if ((std::strcmp(key, "hits") == 0 || std::strcmp(key, "tough") == 0) &&
                   detail::Number(value, &v)) {
            s.hits = v < 1.0f ? 1.0f : (v > kMostHits ? kMostHits : v);
        } else if (std::strcmp(key, "only") == 0 && InSwaps(ArchetypeOf(value))) {
            s.only = ArchetypeOf(value);
        } else if (std::strcmp(key, "looks") == 0 && KindOrName(value) &&
                   s.lookCount < kMostSpawnKinds) {
            s.looks[s.lookCount++] = KindOrName(value);
        } else if (std::strcmp(key, "costumes") == 0 &&
                   (std::strcmp(value, "on") == 0 || std::strcmp(value, "off") == 0)) {
            s.costumes = std::strcmp(value, "on") == 0;
        } else if (std::strcmp(key, "looks_replace") == 0 && !*value) {
            s.lookReplace = true;
        } else if (std::strcmp(key, "looks_all") == 0 && !*value) {
            s.looksAll = true;
        } else if (std::strcmp(key, "looks_probe") == 0 && !*value) {
            s.looksProbe = true;
        } else if (std::strcmp(key, "spawn") == 0 && KindOrName(value) &&
                   s.spawnCount < kMostSpawnKinds) {
            s.spawn[s.spawnCount++] = KindOrName(value);
        } else if (std::strcmp(key, "spawns") == 0 && detail::Number(value, &v)) {
            s.spawns = v < 0.0f ? 0 : (v > static_cast<float>(kMostSpawns) ? kMostSpawns
                                                                             : static_cast<int>(v));
        } else {
            ++wrong;
        }
        at = end < all ? end + 1 : end;
    }
    if (bad) *bad = wrong;
    return s;
}

// --- When ------------------------------------------------------------------------------------

inline constexpr uint64_t kScanMs = 250;     // the game thread's look at the enemies
inline constexpr uint64_t kSwapAfterMs = 1000;  // seen this long, then swapped
inline constexpr uint64_t kForgetMs = 5000;  // not seen this long: seen anew
inline constexpr float kRadiusCm = 8000.0f;  // enemies within 80 m of Jin

// The game's killing blow is -3.4e38 (RE-NOTES "Real hits"); any amount this low is one.
inline constexpr float kKillAmount = -1.0e6f;

// Whether a hit of `amount` (below 0 is damage) kills a person with `health`.
inline bool KillingBlow(float health, float amount) {
    if (std::isnan(amount) || !(amount < 0.0f)) return false;
    if (amount <= kKillAmount) return true;
    return std::isfinite(health) && health + amount <= 0.0f;
}

// --- How hard a swapped enemy is to kill (`hits`) ---------------------------------------------
//
// Bout 229 (2026-12-07, 17:22-17:27): no swapped enemy died. The game's damage step lands a
// third of a hit on an Oni archetype: every real hit on the two Oni (OniBerserker and
// OniShieldman, 13 hits) arrived at the damage function (+0x694180) as 0.333 of the mod's amount
// (22.4 -> 7.5; with the tanto's x0.5, 11.8 -> 3.9). A plain enemy mostly takes far more of it
// (bout 227: 31.5 -> 31.5, 22.8 -> 17.6). The old `tough 1.25` divided that again: 0.27 of a hit, about 26 hits for
// 138 health, and with the tanto 50. Very likely the Oni rules the swap turns on (the game's
// DamageVsOniScale); the swap does not change his health (the prefab's), so his hits are set
// here instead, from the amount the hit should have had on the plain enemy he was.

inline constexpr uint32_t kModHitFlag = 0x10000000;  // the hit's +0x90: the mod's own hit
inline constexpr float kOniShare = 1.0f / 3.0f;      // what the game lands of a hit on an Oni
inline constexpr float kLeastShare = 0.05f, kMostShare = 1.05f;  // a share that makes sense
inline constexpr uint64_t kSentMs = 1000;  // a sent hit is looked for this long

// Whether `landed` (the game's amount at its damage function, below 0) of a hit the mod sent
// with `sent` (above 0) is a share that makes sense; the share in `share`.
inline bool ShareOf(float landed, float sent, float* share) {
    if (!std::isfinite(landed) || !std::isfinite(sent) || !(landed < 0.0f) || !(sent > 0.0f)) {
        return false;
    }
    const float s = -landed / sent;
    if (s < kLeastShare || s > kMostShare) return false;
    if (share) *share = s;
    return true;
}

// The share learned so far, with one more seen (a slow average, so one odd hit moves it little).
inline float LearnShare(float was, float seen) {
    if (!(was >= kLeastShare && was <= kMostShare)) was = kOniShare;
    if (!(seen >= kLeastShare && seen <= kMostShare)) return was;
    return was * 0.75f + seen * 0.25f;
}

// A hit's new amount on a swapped enemy with `health`. `amount`: what the game would take now
// (below 0 is damage). `sent`: the mod's own amount for this hit (its real hit, above 0), or
// not a number for the game's own hits; `share`: what the game lands of a hit on him (so the
// game's own hit on a plain enemy is amount / share). `hits`: how many times the hits of a plain
// enemy he takes. A blow the game already makes a kill stays as it is; a mod's hit meant to kill
// him (its amount at least his health: the killing cut, Mushin) still kills; a heal, no damage
// and nonsense stay as they are.
inline float ByHits(float amount, float sent, float share, float health, float hits) {
    if (!std::isfinite(amount) || !(amount < 0.0f) || amount <= kKillAmount ||
        !std::isfinite(hits) || !(hits >= 1.0f) || KillingBlow(health, amount)) {
        return amount;
    }
    const bool known = std::isfinite(sent) && sent > 0.0f;
    if (known && std::isfinite(health) && sent >= health) return -sent;  // meant to kill
    if (!(share >= kLeastShare && share <= kMostShare)) share = kOniShare;
    const float plain = known ? sent : -amount / share;  // what a plain enemy would take
    return -plain / hits;
}

// The story battle's own toughness (MoreEnemies.h kHordeTough, x1/3 of Jin's hits) is not for a
// swapped Oni: his `hits` already make him tougher. Bout 237 (2026-12-08, the intro's big
// battle): both were applied, so a firm katana cut of 33 was sent as 11 and landed 4.4 on an
// OniBrute's 200 health (about 45 cuts), and a tanto stab 1 to 3. What Jin's hit is divided by:
// `horde` on a story battle's plain enemy, else 1.
inline float StoryBattleDivisor(bool bigBattle, bool swapped, float horde) {
    return bigBattle && !swapped && std::isfinite(horde) && horde > 1.0f ? horde : 1.0f;
}

// How many hits of `plain` (the mod's amount, above 0) take `health` with `hits`: each does
// plain / hits, and the one whose plain amount is at least the health left kills (ByHits).
inline int HitsToKill(float health, float plain, float hits) {
    if (!(health > 0.0f) || !(plain > 0.0f) || !std::isfinite(health) || !(hits >= 1.0f)) return 0;
    if (plain >= health) return 1;
    return static_cast<int>(std::ceil((health - plain) * hits / plain - 1e-4f)) + 1;
}

// The mod's own hits lately, to find each again at the game's damage function (the hit goes out
// on the camera update and the game applies it a frame or two later).
class Sent {
public:
    static constexpr int kSize = 16;

    void Note(uintptr_t who, float amount, uint64_t ms) {
        if (!who || !(amount > 0.0f) || !std::isfinite(amount)) return;
        int at = 0;
        for (int i = 0; i < kSize; ++i) {
            if (!who_[i]) { at = i; break; }
            if (ms_[i] < ms_[at]) at = i;  // else the oldest goes
        }
        who_[at] = who;
        amount_[at] = amount;
        ms_[at] = ms;
    }
    // The oldest hit sent to `who` in the last kSentMs, taken out; false if none.
    bool Take(uintptr_t who, uint64_t ms, float* amount) {
        int best = -1;
        for (int i = 0; i < kSize; ++i) {
            if (!who_[i]) continue;
            if (ms - ms_[i] > kSentMs) {
                who_[i] = 0;
                continue;
            }
            if (who_[i] == who && (best < 0 || ms_[i] < ms_[best])) best = i;
        }
        if (best < 0) return false;
        if (amount) *amount = amount_[best];
        who_[best] = 0;
        return true;
    }
    void Clear() { *this = Sent(); }

private:
    uintptr_t who_[kSize] = {};
    float amount_[kSize] = {};
    uint64_t ms_[kSize] = {};
};

// --- The log ---------------------------------------------------------------------------------

// The classes already named in the log ("legends: archetype <n> <name> flags <hex> <rank>"),
// once each a run.
class Classes {
public:
    // True the first time `archetype` (one of the table's) is asked.
    bool First(int32_t archetype) {
        if (!animal::Known(archetype) || said_[archetype]) return false;
        said_[archetype] = true;
        return true;
    }

private:
    bool said_[animal::kArchetypes] = {};
};

// --- The book of swaps -----------------------------------------------------------------------

// The persons first seen in the list, and when (to swap one a second after he appears).
class Seen {
public:
    static constexpr int kSize = 256;

    // When `who` was first seen (now if new; 0 if there is no room).
    uint64_t Note(uintptr_t who, uint64_t now) {
        int empty = -1;
        for (int i = 0; i < kSize; ++i) {
            if (who_[i] == who) {
                last_[i] = now;
                return first_[i];
            }
            if (!who_[i] && empty < 0) empty = i;
        }
        if (empty < 0 || !who) return 0;
        who_[empty] = who;
        first_[empty] = now;
        last_[empty] = now;
        return now;
    }
    // Those not seen for `forgetMs` go.
    void Prune(uint64_t now, uint64_t forgetMs) {
        for (int i = 0; i < kSize; ++i) {
            if (who_[i] && now - last_[i] > forgetMs) who_[i] = 0;
        }
    }
    void Clear() { *this = Seen(); }
    int count() const {
        int n = 0;
        for (const uintptr_t w : who_) n += w ? 1 : 0;
        return n;
    }

private:
    uintptr_t who_[kSize] = {};
    uint64_t first_[kSize] = {};
    uint64_t last_[kSize] = {};
};

struct Record {
    uintptr_t who = 0;
    int32_t from = -1;
    int32_t to = -1;
    uint64_t outSince = 0;  // when he was first seen out of the game's world (0: in it)
    bool hit = false;       // his first hit was logged (the Oni tag)
    int hits = 0;           // hits taken while swapped
};

inline constexpr uint64_t kOutMs = 60000;  // out of the world this long: forgotten

// What to do with a record now, from what is read of its person.
enum class Fate { Keep, Restore, Drop };
// `person`: his vtable is still a person's; `inWorld`: the game still has him in its world;
// `now`: his archetype now; `ms`: the clock. A person no longer ours (freed, or set by the game
// since) is dropped; one out of the world is kept, never written, until he is back, or for
// kOutMs. Notes in `r` since when he is out.
inline Fate FateOf(Record& r, bool person, bool inWorld, int32_t now, uint64_t ms) {
    if (!r.who || !person || now != r.to) return Fate::Drop;
    if (inWorld) {
        r.outSince = 0;
        return Fate::Restore;
    }
    if (!r.outSince) r.outSince = ms ? ms : 1;
    return ms - r.outSince > kOutMs ? Fate::Drop : Fate::Keep;
}

class Book {
public:
    static constexpr int kSize = 128;

    // False if there is no room (the swap is not made then).
    bool Add(uintptr_t who, int32_t from, int32_t to) {
        if (!who || Find(who)) return false;
        for (Record& r : at_) {
            if (!r.who) {
                r = Record{who, from, to, 0, false, 0};
                return true;
            }
        }
        return false;
    }
    const Record* Find(uintptr_t who) const {
        if (!who) return nullptr;
        for (const Record& r : at_) {
            if (r.who == who) return &r;
        }
        return nullptr;
    }
    Record* Find(uintptr_t who) {
        return const_cast<Record*>(static_cast<const Book*>(this)->Find(who));
    }
    bool Remove(uintptr_t who) {
        for (Record& r : at_) {
            if (r.who && r.who == who) {
                r = Record{};
                return true;
            }
        }
        return false;
    }
    bool Full() const { return count() == kSize; }
    int count() const {
        int n = 0;
        for (const Record& r : at_) n += r.who ? 1 : 0;
        return n;
    }
    // Up to `most` records, in no order. Returns how many.
    int Snapshot(Record* out, int most) const {
        int n = 0;
        for (const Record& r : at_) {
            if (n >= most) break;
            if (r.who) out[n++] = r;
        }
        return n;
    }
    void Clear() { *this = Book(); }

private:
    Record at_[kSize] = {};
};

// --- Oni called by name (oni.txt's groups and the fortress, 2026-12-14) ------------------------
//
// The people handed over by OniGroupsGame (MakeOni) get their Oni archetype whatever `chance`
// says: the same swap, book, `hits` and killing-blow restore as phase 1. A call is kept until he
// is swapped, dead, not a fighter with an Oni counterpart, or kCalledMs passed.
inline constexpr uint64_t kCalledMs = 120000;

class Called {
public:
    static constexpr int kSize = 64;
    // False if there is no room (the oldest call is never pushed out: a group asks again).
    bool Add(uintptr_t who, uint64_t ms) {
        if (!who) return false;
        if (Has(who)) return true;
        for (Call& c : at_) {
            if (!c.who) {
                c = Call{who, ms ? ms : 1};
                return true;
            }
        }
        return false;
    }
    bool Has(uintptr_t who) const {
        if (!who) return false;
        for (const Call& c : at_) {
            if (c.who == who) return true;
        }
        return false;
    }
    void Remove(uintptr_t who) {
        for (Call& c : at_) {
            if (c.who && c.who == who) c = Call{};
        }
    }
    // The calls still current at `ms` (the expired dropped), at most `most`.
    int Take(uintptr_t* out, int most, uint64_t ms) {
        int n = 0;
        for (Call& c : at_) {
            if (!c.who) continue;
            if (ms >= c.ms && ms - c.ms > kCalledMs) {
                c = Call{};
                continue;
            }
            if (n < most) out[n++] = c.who;
        }
        return n;
    }
    int count() const {
        int n = 0;
        for (const Call& c : at_) n += c.who ? 1 : 0;
        return n;
    }
    void Clear() { *this = Called(); }

private:
    struct Call {
        uintptr_t who = 0;
        uint64_t ms = 0;
    };
    Call at_[kSize] = {};
};

// What to do with a called person now: swap him, wait (not in the world yet, or seen too
// briefly), or drop the call (dead, already Oni, or no Oni counterpart).
enum class CallFate { Swap, Wait, Done, NoCounterpart };
inline CallFate CallFateOf(bool person, bool inWorld, bool alive, bool booked, int32_t archetype,
                           uint64_t seenMs) {
    if (booked) return CallFate::Done;
    if (!person || !inWorld) return CallFate::Wait;
    if (!alive) return CallFate::Done;
    if (archetype >= 0 && TargetFor(archetype, -1) < 0) {
        const bool oni = archetype == kOniBrute || archetype == kOniShieldman ||
                         archetype == kOniArcher || archetype == kOniBerserker;
        return oni ? CallFate::Done : CallFate::NoCounterpart;
    }
    if (archetype < 0) return CallFate::Wait;
    return seenMs >= kSwapAfterMs ? CallFate::Swap : CallFate::Wait;
}

}  // namespace tsv::legends
