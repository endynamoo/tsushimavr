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
// How a group is started. The mod knows no safe way to start a roster or an encounter of its own
// (docs/RE-NOTES.md "Group members": a roster's start makes one member per entry of its data, and
// only the game starts rosters). So an Oni group is hosted: a live hostile roster of the game's
// near Jin (one with a living Mongol of its own between `near` and `far`, not already hosting an
// Oni group, out of the head's view where possible) gets `size` new members, each a copy of one
// of its entries with the kind set to an Oni kind (as legends `spawn` does), made through the
// spawn system (caller oni, faction Oni, the group's number). They appear where the game spawns
// that entry, and fight as members of that roster: hostile to Jin, never to the Mongols (one
// side). The registry keeps them apart (their faction and group): the red (LegendsWorld.h), the
// loot drops and the log tell them from the Mongols. A group ends when its members are all dead
// or gone, or its roster ends; then, after `every`, the next may start.
//
// No game or Windows code here (spawn_system_selftest); the game side is OniGroupsGame.cpp.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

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
//   near <m>       no group starts nearer Jin than this (40; 0..500)
//   far <m>        nor farther (150; near+10..1000)
//   kind <name|hex>  an Oni kind (a prefab) to make, in turn; the first `kind` replaces the
//                  defaults (at most 6). A kind the spawn manager may not spawn is skipped.

inline constexpr int kMostGroups = 6;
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
};

inline Settings Defaults() {
    Settings s;
    for (int i = 0; i < kDefaultKindCount; ++i) s.kinds[s.kindCount++] = legends::NameHash(kDefaultKinds[i]);
    return s;
}

inline bool Same(const Settings& a, const Settings& b) {
    if (a.on != b.on || a.groups != b.groups || a.size != b.size || a.everyMs != b.everyMs ||
        a.nearM != b.nearM || a.farM != b.farM || a.kindCount != b.kindCount) {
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
            ++i;
        } else if (std::strcmp(w, "near") == 0 && num) {
            s.nearM = static_cast<float>(detail::Clamp(v, 0, 500));
            ++i;
        } else if (std::strcmp(w, "far") == 0 && num) {
            s.farM = static_cast<float>(detail::Clamp(v, 10, 1000));
            farGiven = true;
            ++i;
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
    if (bad) *bad = wrong;
    return s;
}

// The shipped text (ShippedDefaults.h): 2 groups of 3, the same as no words. The war scale's 4
// groups of 6 (2026-12-09 evening) was rolled back with MoreEnemies.h's for 0.2 (fix/crash-2025:
// both sessions that ran it crashed with the game's heap corrupted); its text, which the mod
// wrote into folders this evening (kShippedWar), is read as the shipped one. A player's own stays.
inline constexpr const char* kShippedText = "groups 2\nsize 3\nevery 45\nnear 40\nfar 150\n";
inline constexpr const char* kShippedWar = "groups 4\nsize 6\nevery 45\nnear 40\nfar 150\n";
inline Settings ParseFile(bool exists, const char* text, int* bad = nullptr) {
    int wrong = 0;
    const Settings s = Parse(exists, text, &wrong);
    if (bad) *bad = wrong;
    if (wrong == 0 && s.on && Same(s, Parse(true, kShippedWar))) return Parse(true, kShippedText);
    return s;
}

// --- Where a group starts ---------------------------------------------------------------------

// A live hostile roster near Jin that could host a group: its nearest living Mongol of its own
// (`donor`, his roster member) at `distM`, `hostile` of them living, `hosting` an Oni group
// already, `view` the place's score for the head (IntroHorde.h SpotScore: 2 out of view, 1 far
// in view, less nearer; -1000 too near the eyes).
struct Host {
    uintptr_t roster = 0;
    uintptr_t donor = 0;
    float distM = -1.0f;
    int hostile = 0;
    bool hosting = false;
    float view = 0.0f;
    float at[3] = {};
};

// The host for a new group, or -1: one not hosting, with a donor, between near and far; the one
// most out of view, then the nearest.
inline int ChooseHost(const Host* h, int n, float nearM, float farM) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        const Host& c = h[i];
        if (!c.roster || !c.donor || c.hosting || c.hostile <= 0 || !(c.distM >= nearM) ||
            !(c.distM <= farM) || c.view <= -1000.0f) {
            continue;
        }
        if (best < 0) {
            best = i;
            continue;
        }
        const Host& b = h[best];
        const int cv = c.view >= 2.0f ? 2 : (c.view >= 1.0f ? 1 : 0);
        const int bv = b.view >= 2.0f ? 2 : (b.view >= 1.0f ? 1 : 0);
        if (cv > bv || (cv == bv && c.distM < b.distM)) best = i;
    }
    return best;
}

// --- The groups -------------------------------------------------------------------------------

inline constexpr uint64_t kFillGapMs = 750;      // from one batch of a group's Oni to the next
inline constexpr int kFillBatch = 2;             // the most made in one look, all groups
inline constexpr int kMostFailures = 2;          // never appeared this often: no more for it
inline constexpr uint64_t kFillGiveUpMs = 30000; // still not full after this: no more for it

struct Group {
    uint32_t id = 0;          // 0: a free slot
    uintptr_t roster = 0;
    uintptr_t donor = 0;      // the host's member whose entry the Oni are copied from
    int wanted = 0;
    int made = 0;
    int appeared = 0;
    int died = 0;
    int failures = 0;
    int nextKind = 0;
    bool stopped = false;     // no more will be made for it
    uint64_t startMs = 0;
    uint64_t lastMakeMs = 0;
    float at[3] = {};         // the host's donor when it started
    float distM = 0.0f;
};

// Whether a group still wants members now.
inline bool Filling(const Group& g, uint64_t nowMs) {
    return g.id && !g.stopped && g.made < g.wanted && g.failures < kMostFailures &&
           nowMs - g.startMs < kFillGiveUpMs;
}

// Whether a batch for it is due.
inline bool FillDue(const Group& g, uint64_t nowMs) {
    return Filling(g, nowMs) && (g.lastMakeMs == 0 || nowMs >= g.lastMakeMs + kFillGapMs);
}

// Whether a group has ended: its roster went, or it makes no more and has none alive or waiting
// (`ours`: its members in the registry).
inline bool Ended(const Group& g, bool rosterLive, int ours, uint64_t nowMs) {
    if (!g.id) return false;
    if (!rosterLive) return true;
    return !Filling(g, nowMs) && ours <= 0;
}

class Groups {
public:
    // How many groups are live (started and not ended).
    int Live() const {
        int n = 0;
        for (const Group& g : at_) n += g.id ? 1 : 0;
        return n;
    }
    // A new group may start: fewer than `groups` live, and `every` passed since the last start.
    bool StartDue(const Settings& s, uint64_t nowMs) const {
        if (!s.on || s.groups <= 0 || s.kindCount <= 0 || Live() >= s.groups) return false;
        return lastStartMs_ == 0 || nowMs - lastStartMs_ >= s.everyMs;
    }
    Group* Start(const Host& h, int wanted, uint64_t nowMs) {
        for (Group& g : at_) {
            if (g.id) continue;
            g = Group{};
            g.id = nextId_++;
            if (nextId_ == 0) nextId_ = 1;
            g.roster = h.roster;
            g.donor = h.donor;
            g.wanted = wanted;
            g.startMs = nowMs;
            std::memcpy(g.at, h.at, sizeof(g.at));
            g.distM = h.distM;
            lastStartMs_ = nowMs;
            return &g;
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
    bool Hosting(uintptr_t roster) const {
        for (const Group& g : at_) {
            if (g.id && g.roster == roster) return true;
        }
        return false;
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
    // A load (or the switch off): every group forgotten, the next may start at once.
    void Clear() {
        for (Group& g : at_) g = Group{};
        lastStartMs_ = 0;
    }
    uint64_t lastStartMs() const { return lastStartMs_; }

private:
    Group at_[kMostGroups] = {};
    uint32_t nextId_ = 1;
    uint64_t lastStartMs_ = 0;
};

// The next kind of a group to make, skipping those refused (bit i of `refused`: kind i is not
// spawnable now); -1 if every kind is refused. Moves `next` past the one returned.
inline int NextKind(int* next, int kindCount, uint32_t refused) {
    if (!next || kindCount <= 0) return -1;
    for (int k = 0; k < kindCount; ++k) {
        const int i = (*next + k) % kindCount;
        if (!(refused & (1u << i))) {
            *next = i + 1;
            return i;
        }
    }
    return -1;
}

}  // namespace tsv::onigroups
