#pragma once

// Oni groups: an additional enemy spawn of the Oni faction, beside the game's Mongols (oni.txt;
// the spawn system, SpawnSystem.h). The owner, 2026-12-09: "I still want Mongols, and I want an
// ADDITIONAL enemy spawn that spawns Oni ... two different enemy groups spawned concurrently."
//
// The Mongols spawn as the game spawns them (its systemic pools, camps and story rosters; the
// more_enemies.txt multipliers copy them); nothing of theirs is turned into Oni any more
// (legends_enemies.txt `chance` is 0 by default). The Oni groups are the mod's own: every
// `every` seconds, while fewer than `groups` live, a new group of `size` Oni is started near Jin
// (between `near` and `far`), made of the Legends kinds the game's spawn manager may spawn
// (brute_oni, oni_berserker, shieldman_oni, oni_archer by default; `kind` words choose).
//
// How a group is started (2026-12-10, feat/oni-own-groups; docs/SPAWN-NEVER-APPEARS.md "Oni
// groups of their own"). Until then an Oni group was hosted: Oni members added to a Mongol roster
// of the game's. The game never puts another kind's character in a roster, and all five crashes
// of 2026-12-10 came right after such an Oni member; so now each Oni group has its OWN roster:
// while a group is due, the next roster the systemic pools spawn (a wandering group, within `near`
// to `far` of Jin, of plain Mongols only) is made Oni at its start: each entry's kind becomes an
// Oni kind (its Oni counterpart where one is loaded) in the copy the start gives MakeMember, so
// the game's own start makes Oni members, its own spawn request makes their people, and their
// encounter asks for the Oni characters' assets from its members' kinds. Hostile to Jin; apart
// from the Mongols (their own roster and encounter). If the group has fewer entries than `size`,
// the mod adds the rest through the spawn system once the game made a person of its own (the
// same kinds only). Only kinds whose character the spawn manager has loaded are used, and a kind
// whose members got no person is not used again. A group ends when its roster ends or its Oni
// are all down.
//
// The Oni rules on the game's own fighters (2026-12-14, feat/legends-oni; the default). The
// converted rosters above never got a person in any run of 2026-12-12 to 12-14 (every group:
// "members of brute_oni ... still have no person after 20 s", then "the game made no person in
// it"): the pools make people only of the kinds they spawned. So a group is now a systemic roster
// the mod CLAIMS at its start and leaves as the game made it: the game makes its fighters, and each
// one gets its Oni archetype (legends::CallOni: OniBrute, OniShieldman, OniArcher, OniBerserker, the
// Legends class rules the swap brings: the archer's rolls, the berserker's guard, the Oni share
// of a hit and `hits`). Members the mod adds up to `size` are copies of the roster's own entries
// (the proven path of the bigger groups) and become Oni the same way. `genuine` keeps the old
// conversion to the Legends kinds (experimental). `adopt <m>` also claims a hostile roster already
// standing within m of Jin (a camp, a patrol) when a group is due: the quick test, and the
// fortress's call (AdoptRoster, OniGroupsGame.h).
//
// No game or Windows code here (spawn_system_selftest); the game side is OniGroupsGame.cpp.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "game/AnimalKind.h"
#include "game/LegendsEnemies.h"
#include "game/LegendsLooks.h"

namespace tsv::onigroups {

inline constexpr const char* kName = "oni";

// --- oni.txt ----------------------------------------------------------------------------------
//
// Words in any order, # starts a comment, case-blind:
//   off            as if there were no file
//   groups <n>     how many Oni groups live at once (2; 0..6)
//   size <n>       Oni in a group (3; 1..8)
//   every <s>      seconds from one group's start to the next (45; 5..1800)
//   near <m>       no group is made of a spawn nearer Jin than this (40; 0..500)
//   far <m>        nor farther (150; near+10..1000; the pools spawn 120 to 150 m out)
//   kind <name|hex>  an Oni kind (a prefab) to make, in turn; the first `kind` replaces the
//                  defaults (at most 6). A kind the spawn manager may not spawn is skipped.
//                  Used only with `genuine`.
//   genuine        the old way: each entry's kind made a Legends kind at the roster's start
//                  (no person came of it in any run so far; experimental)
//   adopt <m>      also claim a hostile roster already standing within m of Jin (0..300; 0, the
//                  default: none): Oni found quickly in a test. Only where the change is not seen
//                  (out of view, or 100 m away; never nearer than 30 m), and with `masks` only
//                  rosters whose fighters' models carry an Oni mask (JudgeAdopt)
//   masks [1|0]    each fighter given the Oni rules wears his model's Legends Oni mask, the helmet
//                  and hair under it hidden (OniMasks.h; the default, `masks` alone asks for it);
//                  `masks 0`: the game's look
//   test [m]       DEVELOPMENT ONLY, for a quick headset test: Oni are met soon after a load. The
//                  nearest standing hostile roster within m of Jin (150; 10..300) is claimed as an
//                  Oni group (as `adopt`), one every 10 s unless `every` says otherwise, and the far
//                  systemic rosters are not claimed (they would take the `groups` slots first).
//                  Every adopt and every refusal is logged ("oni: test: ...")
//   bridge_probe   DEVELOPMENT: the Legends bridge's find-only log every 10 s (LegendsBridge.h)
//   bridge_load <package>  DEVELOPMENT, a THROWAWAY save only (quit without saving): one Legends
//                  mission package (m_lm_soul_link) asked for through the game's own pack request,
//                  category 29, after the save folder is backed up; everything that loads is
//                  logged. Removing the word (or `bridge_unload`) drops the request
//   bridge_unload  DEVELOPMENT: drops bridge_load's request (as removing its word)
//   bridge_hub     DEVELOPMENT: find-only, also at the title: the world the game holds, its kinds,
//                  and whether a runtime pack request is allowed there (docs/LEGENDS-HUB-MENU.md)
//   oni_moves      DEVELOPMENT: OniCharge / OniTeleportDash for our Oni if a loaded package brings
//                  their move data (found: used; not found: only reported)

inline constexpr int kMostGroups = 6;
inline constexpr int kMostSlots = 12;   // the roaming groups and the adopted (the fortress's) together
inline constexpr float kMostAdoptM = 300.0f;
inline constexpr float kTestAdoptM = 150.0f;      // `test` alone: standing rosters within 150 m
                                                  // (claimed out of view, or kUnseenM away)
inline constexpr uint32_t kTestEveryMs = 10000;   // `test`: the next group 10 s after the last
inline constexpr int kMostSize = 8;
inline constexpr int kMostKinds = 6;
inline constexpr const char* kDefaultKinds[] = {"brute_oni", "oni_berserker", "shieldman_oni",
                                                "oni_archer"};
inline constexpr int kDefaultKindCount =
    static_cast<int>(sizeof(kDefaultKinds) / sizeof(kDefaultKinds[0]));

struct Settings {
    bool on = false;
    int groups = 2;
    int size = 3;
    uint32_t everyMs = 45000;
    float nearM = 40.0f;
    float farM = 150.0f;
    uint64_t kinds[kMostKinds] = {};
    int kindCount = 0;
    bool genuine = false;   // the Legends kinds at the start (the old way); else the Oni rules
    float adoptM = 0.0f;    // claim a standing hostile roster within this of Jin (0: none)
    bool masks = true;      // the Legends Oni masks on the fighters given the Oni rules (OniMasks.h)
    bool test = false;      // `test`: adopt only (standing rosters near Jin), no far systemic claims
    bool abilities = true;  // the Legends Oni's abilities (OniAbilities.h): the archers' mortar, the shieldmen's molotov
    bool bridgeProbe = false;  // `bridge_probe` (development): the Legends bridge's find-only log (LegendsBridge.h)
    char bridgeLoad[48] = {};  // `bridge_load <package>` (development): one Legends mission package asked for
    bool bridgeUnload = false;  // `bridge_unload` (development): the package's request dropped
    bool bridgeHub = false;     // `bridge_hub` (development): the hub probe (docs/LEGENDS-HUB-MENU.md)
    bool oniMoves = false;      // `oni_moves` (development): OniCharge / OniTeleportDash on our Oni, if their data is found
};

inline Settings Defaults() {
    Settings s;
    for (int i = 0; i < kDefaultKindCount; ++i) s.kinds[s.kindCount++] = legends::NameHash(kDefaultKinds[i]);
    return s;
}

inline bool Same(const Settings& a, const Settings& b) {
    if (a.on != b.on || a.groups != b.groups || a.size != b.size || a.everyMs != b.everyMs ||
        a.nearM != b.nearM || a.farM != b.farM || a.kindCount != b.kindCount ||
        a.genuine != b.genuine || a.adoptM != b.adoptM || a.masks != b.masks || a.test != b.test ||
        a.abilities != b.abilities || a.bridgeProbe != b.bridgeProbe ||
        std::strcmp(a.bridgeLoad, b.bridgeLoad) != 0 || a.bridgeUnload != b.bridgeUnload || a.bridgeHub != b.bridgeHub ||
        a.oniMoves != b.oniMoves) {
        return false;
    }
    for (int i = 0; i < a.kindCount; ++i) {
        if (a.kinds[i] != b.kinds[i]) return false;
    }
    return true;
}

namespace detail {
inline bool Number(const char* w, double* out) {
    if (!w || !*w) return false;
    char* end = nullptr;
    const double v = std::strtod(w, &end);
    if (!end || *end || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
inline double Clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline void Lower(char* w) {
    for (; *w; ++w) {
        if (*w >= 'A' && *w <= 'Z') *w = static_cast<char>(*w - 'A' + 'a');
    }
}
}  // namespace detail

// `exists`: whether the file is there; `bad` (optional) counts the words not understood.
inline Settings Parse(bool exists, const char* text, int* bad = nullptr) {
    Settings s = Defaults();
    s.on = exists;
    int wrong = 0;
    bool kindsGiven = false;
    bool farGiven = false;
    bool everyGiven = false;
    float testM = 0.0f;
    const char* at = text ? text : "";
    char words[64][64];
    int n = 0;
    while (*at && n < 64) {
        if (*at == '#') {
            while (*at && *at != '\n') ++at;
            continue;
        }
        if (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n') {
            ++at;
            continue;
        }
        size_t k = 0;
        while (*at && *at != ' ' && *at != '\t' && *at != '\r' && *at != '\n' && *at != '#') {
            if (k + 1 < sizeof(words[0])) words[n][k++] = *at;
            ++at;
        }
        words[n][k] = 0;
        ++n;
    }
    for (int i = 0; i < n; ++i) {
        char w[64];
        std::memcpy(w, words[i], sizeof(w));
        detail::Lower(w);
        double v = 0.0;
        const bool num = i + 1 < n && detail::Number(words[i + 1], &v);
        if (std::strcmp(w, "off") == 0) {
            s.on = false;
        } else if (std::strcmp(w, "groups") == 0 && num) {
            s.groups = static_cast<int>(detail::Clamp(v, 0, kMostGroups));
            ++i;
        } else if (std::strcmp(w, "size") == 0 && num) {
            s.size = static_cast<int>(detail::Clamp(v, 1, kMostSize));
            ++i;
        } else if (std::strcmp(w, "every") == 0 && num) {
            s.everyMs = static_cast<uint32_t>(detail::Clamp(v, 5, 1800) * 1000.0);
            everyGiven = true;
            ++i;
        } else if (std::strcmp(w, "near") == 0 && num) {
            s.nearM = static_cast<float>(detail::Clamp(v, 0, 500));
            ++i;
        } else if (std::strcmp(w, "far") == 0 && num) {
            s.farM = static_cast<float>(detail::Clamp(v, 10, 1000));
            farGiven = true;
            ++i;
        } else if (std::strcmp(w, "genuine") == 0) {
            s.genuine = true;
        } else if (std::strcmp(w, "masks") == 0) {
            s.masks = true;
            if (num) {
                s.masks = v != 0.0;
                ++i;
            }
        } else if (std::strcmp(w, "abilities") == 0) {
            s.abilities = true;
            if (num) {
                s.abilities = v != 0.0;
                ++i;
            }
        } else if (std::strcmp(w, "bridge_probe") == 0) {
            s.bridgeProbe = true;
        } else if (std::strcmp(w, "bridge_load") == 0 && i + 1 < n) {
            std::memset(s.bridgeLoad, 0, sizeof(s.bridgeLoad));
            for (size_t k = 0; words[i + 1][k] && k + 1 < sizeof(s.bridgeLoad); ++k) s.bridgeLoad[k] = words[i + 1][k];
            detail::Lower(s.bridgeLoad);
            ++i;
        } else if (std::strcmp(w, "bridge_unload") == 0) {
            s.bridgeUnload = true;
        } else if (std::strcmp(w, "bridge_hub") == 0) {
            s.bridgeHub = true;
        } else if (std::strcmp(w, "oni_moves") == 0) {
            s.oniMoves = true;
        } else if (std::strcmp(w, "adopt") == 0 && num) {
            s.adoptM = static_cast<float>(detail::Clamp(v, 0, kMostAdoptM));
            ++i;
        } else if (std::strcmp(w, "test") == 0) {
            s.test = true;
            testM = kTestAdoptM;
            if (num) {
                testM = static_cast<float>(detail::Clamp(v, 10, kMostAdoptM));
                ++i;
            }
        } else if (std::strcmp(w, "kind") == 0 && i + 1 < n && legends::KindOrName(words[i + 1])) {
            if (!kindsGiven) {
                kindsGiven = true;
                s.kindCount = 0;
                std::memset(s.kinds, 0, sizeof(s.kinds));
            }
            if (s.kindCount < kMostKinds) s.kinds[s.kindCount++] = legends::KindOrName(words[i + 1]);
            ++i;
        } else {
            ++wrong;
        }
    }
    if (s.farM < s.nearM + 10.0f) s.farM = farGiven ? s.nearM + 10.0f : s.nearM + 110.0f;
    if (s.test) {
        if (s.adoptM < testM) s.adoptM = testM;
        if (!everyGiven) s.everyMs = kTestEveryMs;
        s.genuine = false;  // adopt is the Oni rules' only
    }
    if (bad) *bad = wrong;
    return s;
}

// The shipped text (ShippedDefaults.h): 2 groups of 3, the same as no words. The war scale's 4
// groups of 6 (2026-12-09 evening) was rolled back with MoreEnemies.h's for 0.2 (fix/crash-2025:
// both sessions that ran it crashed with the game's heap corrupted); its text, which the mod
// wrote into folders this evening (kShippedWar), is read as the shipped one. A player's own stays.
inline constexpr const char* kShippedText = "groups 1\nsize 3\nevery 900\nnear 40\nfar 150\nmasks\n";  // v0.3.4: Oni are rare (owner)
inline constexpr const char* kShippedWar = "groups 4\nsize 6\nevery 45\nnear 40\nfar 150\n";
inline Settings ParseFile(bool exists, const char* text, int* bad = nullptr) {
    int wrong = 0;
    const Settings s = Parse(exists, text, &wrong);
    if (bad) *bad = wrong;
    if (wrong == 0 && s.on && Same(s, Parse(true, kShippedWar))) return Parse(true, kShippedText);
    return s;
}

// --- Where a group starts: its own roster (2026-12-10, docs/SPAWN-NEVER-APPEARS.md "Oni groups
// of their own") ---------------------------------------------------------------------------------
//
// An Oni group is a roster of the game's systemic pools (a wandering group the pools spawn 120 to
// 150 m from Jin) whose start the mod catches: while a group is due, the first such roster that
// starts with only plain Mongol entries has each entry's kind replaced by an Oni kind in the
// start's own loop (the copy MakeMember takes), so the game makes Oni members, its own request
// makes their people, and the encounter asks for the Oni characters' assets from its members'
// kinds (+0x8AD420). The roster then holds only Oni of its own: the state the game itself makes.

inline constexpr int kMostEntries = 8;               // a roster converted has at most this many
inline constexpr uint64_t kSpawnKeepMs = 300000;     // a systemic spawn's instance kept this long
inline constexpr uint64_t kPersonWaitMs = 20000;     // a member with no person by then: kind banned
inline constexpr uint64_t kNoneGiveUpMs = 60000;     // no person at all by then: the group ends
inline constexpr int kMostBook = 256;

// The Oni archetype the shipped kinds make (live 2026-12-10: brute_oni an OniBrute, shieldman_oni
// an OniShieldman, oni_archer an OniArcher; oni_berserker by its name). -1 for another kind.
inline int32_t DefaultOniArchetype(uint64_t kind) {
    if (kind == legends::NameHash("brute_oni")) return legends::kOniBrute;
    if (kind == legends::NameHash("shieldman_oni")) return legends::kOniShieldman;
    if (kind == legends::NameHash("oni_archer")) return legends::kOniArcher;
    if (kind == legends::NameHash("oni_berserker")) return legends::kOniBerserker;
    return -1;
}

// What each kind spawns (its person's archetype), learned from the rosters' members.
class KindBook {
public:
    void Learn(uint64_t kind, int32_t archetype) {
        if (!kind || archetype < 0) return;
        for (Row& r : at_) {
            if (r.kind == kind) {
                r.archetype = archetype;
                return;
            }
        }
        at_[next_] = Row{kind, archetype};
        next_ = (next_ + 1) % kMostBook;
    }
    int32_t Archetype(uint64_t kind) const {
        if (!kind) return -1;
        for (const Row& r : at_) {
            if (r.kind == kind) return r.archetype;
        }
        return -1;
    }
    int count() const {
        int n = 0;
        for (const Row& r : at_) n += r.kind ? 1 : 0;
        return n;
    }
    void Clear() { *this = KindBook(); }

private:
    struct Row {
        uint64_t kind = 0;
        int32_t archetype = -1;
    };
    Row at_[kMostBook] = {};
    int next_ = 0;
};

// The systemic pools' recent spawns: the instance record (`[root+0x38]`, an object's package
// instance; every object made with it, its rosters too, has the same) and where it was put.
class SystemicSpawns {
public:
    static constexpr int kSize = 64;
    void Add(uintptr_t instance, uint64_t nowMs, const float at[3]) {
        if (!instance) return;
        Spawn& s = at_[next_];
        s = Spawn{instance, nowMs ? nowMs : 1, {}};
        if (at) std::memcpy(s.at, at, sizeof(s.at));
        next_ = (next_ + 1) % kSize;
    }
    // Whether `instance` was spawned by the pools within kSpawnKeepMs; its place in `at`.
    bool Find(uintptr_t instance, uint64_t nowMs, float at[3]) const {
        if (!instance) return false;
        for (const Spawn& s : at_) {
            if (s.instance != instance || nowMs < s.ms || nowMs - s.ms > kSpawnKeepMs) continue;
            if (at) std::memcpy(at, s.at, sizeof(s.at));
            return true;
        }
        return false;
    }
    void Clear() { *this = SystemicSpawns(); }

private:
    struct Spawn {
        uintptr_t instance = 0;
        uint64_t ms = 0;
        float at[3] = {};
    };
    Spawn at_[kSize] = {};
    int next_ = 0;
};

// Why a roster that starts is (or is not) made an Oni group.
enum class ClaimWhy : uint8_t {
    Claimed, Off, NotDue, NotSystemic, NoEntries, TooMany, UnknownKind, NotPlain, NoKind, Near, Far,
    NoMask, Count
};

inline const char* ClaimWhyName(ClaimWhy w) {
    switch (w) {
        case ClaimWhy::Claimed: return "made an Oni group";
        case ClaimWhy::Off: return "oni.txt off";
        case ClaimWhy::NotDue: return "no group due";
        case ClaimWhy::NotSystemic: return "not a roster of the systemic pools";
        case ClaimWhy::NoEntries: return "no entries";
        case ClaimWhy::TooMany: return "too many entries";
        case ClaimWhy::UnknownKind: return "an entry of a kind not seen yet (what it spawns unknown)";
        case ClaimWhy::NotPlain: return "an entry that is no plain Mongol (an elite, a villager, an animal...)";
        case ClaimWhy::NoKind: return "no Oni kind is loaded and allowed now";
        case ClaimWhy::Near: return "the spawn is nearer Jin than `near`";
        case ClaimWhy::Far: return "the spawn is farther from Jin than `far`";
        case ClaimWhy::NoMask: return "an entry whose model carries no Oni mask (bandits, ronin, pirates)";
        default: return "?";
    }
}

struct ClaimInput {
    bool on = false;
    bool due = false;           // Groups::StartDue
    bool systemic = false;      // started in a pool's spawn, or of a pool's recent instance
    bool placeKnown = false;    // the spawn's place and Jin's are known
    float distM = 0.0f;         // flat, the spawn from Jin
    float nearM = 0.0f, farM = 0.0f;
    int entries = 0;
    int unknown = 0;            // entries whose kind's archetype is not known yet
    int notPlain = 0;           // entries whose archetype has no Oni swap (legends::TargetFor)
    uint32_t usable = 0;        // bit i: kind i loaded, allowed and not banned now
    bool genuine = false;       // the Legends kinds at the start; else the Oni rules (no kind needed)
    bool masks = false;         // oni.txt `masks`: a roster with an entry of no mask is not claimed
    int noMask = 0;             // entries whose model carries no mask (MaskBook::Likely false)
};

inline ClaimWhy Judge(const ClaimInput& c) {
    if (!c.on) return ClaimWhy::Off;
    if (!c.due) return ClaimWhy::NotDue;
    if (!c.systemic) return ClaimWhy::NotSystemic;
    if (c.entries <= 0) return ClaimWhy::NoEntries;
    if (c.entries > kMostEntries) return ClaimWhy::TooMany;
    // The Oni rules: an entry not seen yet is fine (a person with no Oni counterpart keeps the
    // game's rules); one known to be no plain Mongol (a villager, an animal) is not.
    if (c.genuine && c.unknown > 0) return ClaimWhy::UnknownKind;
    if (c.notPlain > 0) return ClaimWhy::NotPlain;
    if (c.masks && !c.genuine && c.noMask > 0) return ClaimWhy::NoMask;
    if (c.genuine && !c.usable) return ClaimWhy::NoKind;
    if (c.placeKnown && c.distM < c.nearM) return ClaimWhy::Near;
    if (c.placeKnown && c.distM > c.farM) return ClaimWhy::Far;
    return ClaimWhy::Claimed;
}

// Whether a systemic roster that starts now may be claimed as a group: an oni zone's always;
// else when a group is due, except under `test` (adopt only: the far rosters would take the
// slots before a standing roster near Jin can be adopted).
inline bool ClaimDue(const Settings& s, bool zone, bool startDue) {
    return zone || (!s.test && startDue);
}

// The Oni kind (an index into the settings' kinds) for an entry that spawns `entryArchetype`: the
// usable kind that makes its Oni counterpart (legends::TargetFor: a brute an OniBrute, an archer
// an OniArcher ...), else the next usable kind in turn. `kindArchetype[i]` is what kind i makes
// (-1 unknown). -1 if no kind is usable.
inline int PlanKind(int32_t entryArchetype, const int32_t* kindArchetype, int kindCount,
                    uint32_t usable, int* next) {
    if (kindCount <= 0 || !usable) return -1;
    const int32_t want = entryArchetype >= 0 ? legends::TargetFor(entryArchetype) : -1;
    for (int i = 0; want >= 0 && kindArchetype && i < kindCount; ++i) {
        if ((usable & (1u << i)) && kindArchetype[i] == want) return i;
    }
    int start = next ? *next : 0;
    for (int k = 0; k < kindCount; ++k) {
        const int i = (start + k) % kindCount;
        if (usable & (1u << i)) {
            if (next) *next = i + 1;
            return i;
        }
    }
    return -1;
}

// --- The groups -------------------------------------------------------------------------------

inline constexpr uint64_t kFillGapMs = 750;      // from one batch of a group's Oni to the next
inline constexpr int kFillBatch = 2;             // the most made in one look, all groups
inline constexpr int kMostFailures = 2;          // never appeared this often: no more for it
inline constexpr uint64_t kFillGiveUpMs = 30000; // still not full after this: no more for it

struct Group {
    uint32_t id = 0;          // 0: a free slot
    uintptr_t roster = 0;     // its own roster (a systemic roster converted at its start)
    int wanted = 0;           // members the mod adds once the game's are there (`size` - entries)
    int made = 0;             // of those, made
    int appeared = 0;         // the mod's members that appeared
    int died = 0;             // the mod's members down
    int failures = 0;         // the mod's members that never appeared
    int nextKind = 0;
    bool stopped = false;     // the mod adds no more
    uint64_t startMs = 0;     // the roster's start
    uint64_t fillFromMs = 0;  // the first person of its own (the mod adds only after it)
    uint64_t lastMakeMs = 0;
    float at[3] = {};         // the pools' spawn place (0 0 0 not known)
    float distM = -1.0f;      // from Jin then
    float nearestM = -1.0f;   // the nearest Jin came to `at` while it had no person (why none: far?)
    // The roster's entries and the Oni kind each was given (an index into the settings' kinds).
    int entries = 0;
    int8_t kindOf[kMostEntries] = {};
    // What the game made of them (each look): members, persons, persons alive.
    int members = 0;
    int persons = 0;
    int alive = 0;
    uint32_t proven = 0;      // bit i: the game made a person of kind i in it (the mod may add those)
    bool rosterGone = false;  // its roster ended (the roster end hook)
    bool announced = false;   // the "own roster" line written
    bool bannedSaid = false;  // the members with no person told (and their kinds banned)
    bool noPersonSaid = false;  // the Oni rules: "members but no person yet" told (what they hold)
    bool transformedSaid = false;  // the "transformed" line written (masks on N of M, in view)
    char evidence = 0;        // 's' started in a pool's spawn, 'i' of a pool's recent instance,
                              // 'a' adopted standing (`adopt`), 'f' adopted by a caller (the fortress)
    bool genuine = false;     // its entries made Legends kinds at the start (the old way)
    bool adopted = false;     // claimed standing (`adopt`, AdoptRoster): not one of the `groups`
    int oni = 0;              // its people with an Oni archetype now
    int oniMost = 0;          // the most seen at once (for the log)
};

// A standing hostile roster `adopt` (or the fortress) may claim: within `adoptM` of Jin, some
// living fighters, and every living fighter one with an Oni counterpart (no villager or animal).
inline bool AdoptOk(int living, int notPlain, float distM, float adoptM) {
    return living > 0 && notPlain == 0 && distM >= 0.0f && distM <= adoptM;
}

// --- Which standing roster `adopt` / `test` claims (2026-12-15, fix/oni-transform) --------------
//
// The owner, 2026-12-15 (headset): "Onis get mask but take too long to transform". The log: `test`
// adopted rosters at 60 m and then at 5 to 48 m, fighters already in the fight, so the change was
// seen; and its first group was four bandits, whose model carries no Oni mask (only the Mongols'
// models hold the mask groups, OniMasks.h), so they fought as unmasked "Oni". Now a standing roster
// is claimed only when every living fighter's model carries a mask (with `masks`), and only where
// the change is not seen: out of the head's view, or at least kUnseenM away; never nearer than
// kAdoptNearestM (a fighter that close is in the fight already).
inline constexpr float kAdoptNearestM = 30.0f;
inline constexpr float kUnseenM = 100.0f;

// The factions whose models carry no Oni mask (the game's archetype flags, AnimalKind.h): bandits
// 0x00100000, pirates 0x00200000, ronin (and Una) 0x00080000. The Mongols have none of these bits.
inline constexpr uint32_t kNoMaskFactions = 0x00100000u | 0x00200000u | 0x00080000u;

// Whether a kind's model may carry an Oni mask, by its archetype alone (before its person is made:
// the systemic roster starts). Unknown: true (its person's model is read later).
inline bool MaskLikely(int32_t archetype) {
    if (!animal::Known(archetype)) return true;
    return (animal::kTable[archetype].flags & kNoMaskFactions) == 0;
}

// What the models read so far said: each archetype's model carries a mask (1), none (0), unknown (-1).
class MaskBook {
public:
    void Learn(int32_t archetype, bool carries) {
        if (animal::Known(archetype)) at_[archetype] = carries ? 1 : 0;
    }
    int Carries(int32_t archetype) const { return animal::Known(archetype) ? at_[archetype] : -1; }
    // The book's word if it has one, else MaskLikely.
    bool Likely(int32_t archetype) const {
        const int c = Carries(archetype);
        return c >= 0 ? c == 1 : MaskLikely(archetype);
    }
    void Clear() {
        for (int8_t& v : at_) v = -1;
    }
    MaskBook() { Clear(); }

private:
    int8_t at_[animal::kArchetypes];
};

enum class AdoptWhy : uint8_t { Ok, Ours, NoneLiving, NotPlain, NoMask, TooFar, TooNear, InView, Count };

inline const char* AdoptWhyName(AdoptWhy w) {
    switch (w) {
        case AdoptWhy::Ok: return "ok";
        case AdoptWhy::Ours: return "an Oni group's already";
        case AdoptWhy::NoneLiving: return "no living fighter";
        case AdoptWhy::NotPlain: return "a fighter with no Oni counterpart (an elite, a villager, an animal)";
        case AdoptWhy::NoMask: return "a fighter whose model carries no Oni mask (bandits, ronin, pirates)";
        case AdoptWhy::TooFar: return "too far";
        case AdoptWhy::TooNear: return "too near (in the fight already)";
        case AdoptWhy::InView: return "in view and near enough to see the change";
        default: return "?";
    }
}

struct AdoptCand {
    bool ours = false;       // an Oni group's already
    int living = 0;          // living fighters
    int notPlain = 0;        // of those, with no Oni counterpart
    int noMask = 0;          // of those, whose model carries no Oni mask (or could not be read)
    float distM = -1.0f;     // the nearest living fighter from Jin (-1 not known)
    bool viewKnown = false;  // the head's view known
    bool inView = false;     // any living fighter in it
};

// `masks`: oni.txt asks for the masks (a roster with an unmasked fighter is not claimed).
inline AdoptWhy JudgeAdopt(const AdoptCand& c, float adoptM, bool masks) {
    if (c.ours) return AdoptWhy::Ours;
    if (c.living <= 0) return AdoptWhy::NoneLiving;
    if (c.notPlain > 0) return AdoptWhy::NotPlain;
    if (masks && c.noMask > 0) return AdoptWhy::NoMask;
    if (c.distM < 0.0f || c.distM > adoptM) return AdoptWhy::TooFar;
    if (c.distM < kAdoptNearestM) return AdoptWhy::TooNear;
    if ((!c.viewKnown || c.inView) && c.distM < kUnseenM) return AdoptWhy::InView;
    return AdoptWhy::Ok;
}

// The roster to claim: the nearest one judged Ok, or -1. `counts` (optional, AdoptWhy::Count long)
// gets how many of each answer.
inline int PickAdopt(const AdoptCand* cands, int n, float adoptM, bool masks, int* counts = nullptr) {
    if (counts) {
        for (int i = 0; i < static_cast<int>(AdoptWhy::Count); ++i) counts[i] = 0;
    }
    int best = -1;
    for (int i = 0; cands && i < n; ++i) {
        const AdoptWhy w = JudgeAdopt(cands[i], adoptM, masks);
        if (counts) ++counts[static_cast<int>(w)];
        if (w != AdoptWhy::Ok) continue;
        if (best < 0 || cands[i].distM < cands[best].distM) best = i;
    }
    return best;
}

// How many members the mod adds to a group: up to `size`, never past it (the bigger groups'
// nine times crashed: a group is never made bigger than kMostSize by the Oni).
inline int Wanted(int size, int members) {
    if (size > kMostSize) size = kMostSize;
    return size > members ? size - members : 0;
}

// Whether a group still wants members of the mod now: only once the game made a person of its
// own (its kinds are loaded and the encounter asked for them).
inline bool Filling(const Group& g, uint64_t nowMs) {
    return g.id && !g.stopped && g.fillFromMs && g.made < g.wanted &&
           g.failures < kMostFailures && nowMs - g.fillFromMs < kFillGiveUpMs;
}

// Whether a batch for it is due.
inline bool FillDue(const Group& g, uint64_t nowMs) {
    return Filling(g, nowMs) && (g.lastMakeMs == 0 || nowMs >= g.lastMakeMs + kFillGapMs);
}

// Whether a group has ended: its roster went; or no person of its own came in kNoneGiveUpMs; or
// it makes no more and has none alive or waiting (`ours`: the mod's members of it, alive or
// waiting; g.alive the game's own Oni alive).
inline bool Ended(const Group& g, bool rosterLive, int ours, uint64_t nowMs) {
    if (!g.id) return false;
    if (!rosterLive) return true;
    if (g.persons <= 0) return nowMs >= g.startMs && nowMs - g.startMs >= kNoneGiveUpMs;
    // An Oni-rules group whose people the game made and the mod has none left to add ends when
    // none is alive (the same as below; g.alive counts the game's own).
    return !Filling(g, nowMs) && ours <= 0 && g.alive <= 0;
}

class Groups {
public:
    // How many groups are live (started and not ended).
    int Live() const {
        int n = 0;
        for (const Group& g : at_) n += g.id ? 1 : 0;
        return n;
    }
    // The roaming ones (`groups` counts only these; the adopted do not).
    int Roaming() const {
        int n = 0;
        for (const Group& g : at_) n += g.id && !g.adopted ? 1 : 0;
        return n;
    }
    // A new group may start: fewer than `groups` live, and `every` passed since the last start.
    bool StartDue(const Settings& s, uint64_t nowMs) const {
        if (!s.on || s.groups <= 0 || (s.genuine && s.kindCount <= 0) || Roaming() >= s.groups) return false;
        return lastStartMs_ == 0 || nowMs - lastStartMs_ >= s.everyMs;
    }
    // A group of `roster` (its own, converted at its start) with `entries` entries.
    // `adopted` (a caller's, the fortress's): not counted in `groups`, and the roaming timer is
    // left as it is.
    Group* Start(uintptr_t roster, int entries, int size, uint64_t nowMs, bool adopted = false) {
        if (!roster || Of(roster)) return nullptr;
        for (Group& g : at_) {
            if (g.id) continue;
            g = Group{};
            g.id = nextId_++;
            if (nextId_ == 0) nextId_ = 1;
            g.roster = roster;
            g.entries = entries;
            g.wanted = Wanted(size, entries);
            g.startMs = nowMs;
            for (int8_t& k : g.kindOf) k = -1;
            g.adopted = adopted;
            if (!adopted) lastStartMs_ = nowMs;
            return &g;
        }
        return nullptr;
    }
    Group* Of(uintptr_t roster) {
        if (!roster) return nullptr;
        for (Group& g : at_) {
            if (g.id && g.roster == roster) return &g;
        }
        return nullptr;
    }
    Group* Find(uint32_t id) {
        if (!id) return nullptr;
        for (Group& g : at_) {
            if (g.id == id) return &g;
        }
        return nullptr;
    }
    void End(uint32_t id) {
        if (Group* g = Find(id)) *g = Group{};
    }
    template <typename F>
    void ForEach(F f) {
        for (Group& g : at_) {
            if (g.id) f(g);
        }
    }
    // The switch off: the roaming groups forgotten (the adopted stay with their caller).
    void ClearRoaming() {
        for (Group& g : at_) {
            if (!g.adopted) g = Group{};
        }
        lastStartMs_ = 0;
    }
    // A load: every group forgotten, the next may start at once.
    void Clear() {
        for (Group& g : at_) g = Group{};
        lastStartMs_ = 0;
    }
    uint64_t lastStartMs() const { return lastStartMs_; }

private:
    Group at_[kMostSlots] = {};
    uint32_t nextId_ = 1;
    uint64_t lastStartMs_ = 0;
};

}  // namespace tsv::onigroups
