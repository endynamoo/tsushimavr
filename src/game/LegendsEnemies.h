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
// The lines (# starts a comment):
//   chance <0..1>       the share of the game's enemies swapped (0.5); decided once per person
//   only <archetype>    only this one swapped: a name (Brute, OniBrute) or a number, the game's
//                       archetype before or after the swap
//   tough <x>           the mod's Oni flavour: every hit on a swapped enemy does 1/x of its
//                       damage (1.25; 1 is the game's own, at most 4). A blow that kills him
//                       still kills: the real hits' and Mushin's kills stay kills.
//   probe               the research probes' log lines (LegendsEnemiesGame.cpp): P1 every
//                       archetype's data handle at each load, P2 each swap's before and after,
//                       P4 the spawn manager's answer for every roster kind seen
//   kind <hex>          one more kind for P4 to ask about (at most 8)
//   off                 as if there were no file

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "game/AnimalKind.h"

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

inline constexpr float kDefaultChance = 0.5f;
inline constexpr float kDefaultTough = 1.25f, kMostTough = 4.0f;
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
    float tough = kDefaultTough;
    uint64_t kinds[kMostKinds] = {};  // `kind` words, for P4
    int kindCount = 0;
};

inline bool SameSettings(const Settings& a, const Settings& b) {
    if (a.on != b.on || a.chance != b.chance || a.only != b.only || a.probe != b.probe ||
        a.tough != b.tough || a.kindCount != b.kindCount) {
        return false;
    }
    for (int i = 0; i < a.kindCount; ++i) {
        if (a.kinds[i] != b.kinds[i]) return false;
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
inline Settings Parse(const char* text, bool exists, int* bad = nullptr) {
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
        } else if (std::strcmp(key, "tough") == 0 && detail::Number(value, &v)) {
            s.tough = v < 1.0f ? 1.0f : (v > kMostTough ? kMostTough : v);
        } else if (std::strcmp(key, "only") == 0 && InSwaps(ArchetypeOf(value))) {
            s.only = ArchetypeOf(value);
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

// The Oni flavour (`tough`): a hit's new amount on a swapped enemy with `health`. Damage (below
// 0) is divided by `tough`; a blow that kills him, a heal, no damage and nonsense stay as they
// are, so a kill is never undone and a hit never kills that would not have.
inline float Tough(float amount, float health, float tough) {
    if (!std::isfinite(amount) || !(amount < 0.0f) || amount <= kKillAmount ||
        !std::isfinite(tough) || !(tough > 1.0f) || KillingBlow(health, amount)) {
        return amount;
    }
    return amount / tough;
}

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
                r = Record{who, from, to, 0, false};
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

}  // namespace tsv::legends
