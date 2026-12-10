#pragma once

// Big Crunch 0.2d: upgrades from freed villages and the Legends-style loadouts (docs/WAR-TABLE.md,
// docs/BIG-CRUNCH-0.2.md). The pure rules, tested by war_table_selftest; the game side is
// WarTableGame.cpp, which reads the territory book (Territory.h) and hands the result to Jin's
// buffs (JinBuffs.h Combine, through jinbuffs::SetExtra).
//
// - Upgrades come from what is held now: each village held (freed, or raided but not lost yet) is
//   a point, each fortress two, at most kMostPoints. A point is 3% less damage taken and 4% more
//   maximum health (the stat getter's MaximumHealth: a guess that the game reads it there).
//   Losing a village loses its point, with nothing to undo: the upgrades are worked out again
//   from the book. Each raid held (Raided -> Freed) is 5% more Resolve gain, at most 10 of them:
//   the one count kept in the war table's own save (the book does not keep it).
// - Loadouts: four classes, unlocked by the villages and fortresses ever freed (a place freed
//   once keeps the unlock). None is worn until the player picks one (so nothing is hooked for a
//   player who never opens the war table). Each gives a small buff profile through the same
//   levers; Legends' looks for Jin are not reachable yet (docs/LEGENDS-LOOKS.md covers enemies),
//   so the look is skipped and logged.
//
// No game or Windows code.

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/JinBuffs.h"
#include "game/Territory.h"

namespace tsv::war {

namespace tt = tsv::territory;

// --- What the book says ---------------------------------------------------------------------

struct Tally {
    int occupied = 0, clearing = 0, freed = 0, raided = 0, lost = 0;  // every place
    int villagesHeld = 0;    // villages freed or raided (not lost yet)
    int fortressesHeld = 0;
    int everFreed = 0;       // villages and fortresses freed at least once (the loadouts' unlock)
    int known = 0;
};

inline bool Settlement(tt::Kind k) { return k == tt::Kind::Village || k == tt::Kind::Fortress; }
inline bool Held(tt::State s) { return s == tt::State::Freed || s == tt::State::Raided; }

inline Tally Count(const std::vector<tt::Place>& places) {
    Tally t;
    for (const tt::Place& p : places) {
        ++t.known;
        switch (p.state) {
            case tt::State::Occupied: ++t.occupied; break;
            case tt::State::Clearing: ++t.clearing; break;
            case tt::State::Freed: ++t.freed; break;
            case tt::State::Raided: ++t.raided; break;
            case tt::State::Lost: ++t.lost; break;
        }
        if (Held(p.state) && p.kind == tt::Kind::Village) ++t.villagesHeld;
        if (Held(p.state) && p.kind == tt::Kind::Fortress) ++t.fortressesHeld;
        if (Settlement(p.kind) && (p.timesFreed > 0 || Held(p.state))) ++t.everFreed;
    }
    return t;
}

// --- Upgrades -------------------------------------------------------------------------------

inline constexpr int kMostPoints = 12;
inline constexpr int kMostRaidsCounted = 10;
inline constexpr float kDamagePerPoint = 0.03f;
inline constexpr float kHealthPerPoint = 0.04f;
inline constexpr float kResolvePerRaid = 0.05f;
inline constexpr int kMaximumHealthStat = 0x76;  // JinBuffs.h kStatNames

struct Upgrades {
    int points = 0;
    int villages = 0, fortresses = 0, raidsHeld = 0;
    float damageTaken = 1.0f;
    float maxHealth = 1.0f;
    float resolveGain = 1.0f;
    bool Any() const { return points > 0 || raidsHeld > 0; }
};

inline Upgrades UpgradesFor(const Tally& t, int raidsHeld) {
    Upgrades u;
    u.villages = t.villagesHeld;
    u.fortresses = t.fortressesHeld;
    u.raidsHeld = raidsHeld < 0 ? 0 : raidsHeld;
    int points = t.villagesHeld + 2 * t.fortressesHeld;
    if (points > kMostPoints) points = kMostPoints;
    u.points = points;
    u.damageTaken = 1.0f - kDamagePerPoint * static_cast<float>(points);
    u.maxHealth = 1.0f + kHealthPerPoint * static_cast<float>(points);
    const int raids = u.raidsHeld > kMostRaidsCounted ? kMostRaidsCounted : u.raidsHeld;
    u.resolveGain = 1.0f + kResolvePerRaid * static_cast<float>(raids);
    return u;
}

// "+3 from 2 villages (1 fortress, 0 raids held)": the log's and the panel's line.
inline std::string UpgradesText(const Upgrades& u) {
    char b[200];
    std::snprintf(b, sizeof(b), "+%d from %d villages (%d fortresses, %d raids held): damage taken x%.2f, "
                  "max health x%.2f, Resolve x%.2f",
                  u.points, u.villages, u.fortresses, u.raidsHeld, u.damageTaken, u.maxHealth, u.resolveGain);
    return b;
}

// --- Loadouts -------------------------------------------------------------------------------

enum class Class : int { None = -1, Samurai = 0, Hunter, Ronin, Assassin };
inline constexpr int kClasses = 4;

inline const char* ClassName(Class c) {
    switch (c) {
        case Class::Samurai: return "samurai";
        case Class::Hunter: return "hunter";
        case Class::Ronin: return "ronin";
        case Class::Assassin: return "assassin";
        default: return "none";
    }
}
inline const char* ClassTitle(Class c) {
    switch (c) {
        case Class::Samurai: return "Samurai";
        case Class::Hunter: return "Hunter";
        case Class::Ronin: return "Ronin";
        case Class::Assassin: return "Assassin";
        default: return "None";
    }
}
inline bool ClassFromName(const std::string& n, Class* out) {
    for (int i = -1; i < kClasses; ++i) {
        const Class c = static_cast<Class>(i);
        if (n == ClassName(c)) {
            *out = c;
            return true;
        }
    }
    return false;
}

// Villages and fortresses ever freed to unlock it (the first one is free).
inline int UnlockAt(Class c) {
    switch (c) {
        case Class::Samurai: return 0;
        case Class::Hunter: return 1;
        case Class::Ronin: return 3;
        case Class::Assassin: return 5;
        default: return 0;
    }
}
inline bool Unlocked(Class c, int everFreed, bool all) {
    return c == Class::None || all || everFreed >= UnlockAt(c);
}

// What each gives (the levers JinBuffs has: damage and guard taken, Resolve gain, stats through
// the getter). The class ideas want more (Hunter's bow, Assassin's backstab): no lever for those yet.
struct Profile {
    float damageTaken = 1.0f, guardTaken = 1.0f, resolveGain = 1.0f;
    jinbuffs::StatRule stats[2];
    int statCount = 0;
    const char* text = "";   // the log's
    const char* brief = "";  // the panel's row (short)
};

inline Profile ProfileOf(Class c) {
    Profile p;
    switch (c) {
        case Class::Samurai:
            p.brief = "less damage taken";
            p.damageTaken = 0.85f;
            p.guardTaken = 0.75f;
            p.text = "heavy armour: 15% less damage, 25% less to the guard";
            break;
        case Class::Hunter:
            p.brief = "quick dodges";
            p.resolveGain = 1.1f;
            p.stats[p.statCount++] = {0x8D, 'x', 1.3f};  // PerfectDodgeWindowMod
            p.text = "light feet: perfect dodge window x1.3, Resolve x1.1";
            break;
        case Class::Ronin:
            p.brief = "Resolve, healing";
            p.resolveGain = 1.35f;
            p.stats[p.statCount++] = {0x55, '+', 0.25f};  // HealingBonusScale
            p.text = "spirit: Resolve x1.35, healing +25%";
            break;
        case Class::Assassin:
            p.brief = "quick parries";
            p.damageTaken = 1.1f;
            p.stats[p.statCount++] = {0x87, 'x', 1.3f};  // PerfectParryWindowMod
            p.stats[p.statCount++] = {0x85, 'x', 1.15f};  // ParryWindowMod
            p.text = "quick blade: parry windows x1.3 / x1.15, 10% more damage taken";
            break;
        default:
            p.text = "no class worn";
            break;
    }
    return p;
}

// The buffs for Jin: the upgrades and the class together (`on` false when nothing changes).
inline jinbuffs::Settings BuffsFor(const Upgrades& u, Class c, bool upgrades) {
    jinbuffs::Settings s;
    const Profile p = ProfileOf(c);
    s.damageTaken = p.damageTaken;
    s.guardTaken = p.guardTaken;
    s.resolveGain = p.resolveGain;
    for (int i = 0; i < p.statCount; ++i) s.stats[s.statCount++] = p.stats[i];
    if (upgrades && u.Any()) {
        s.damageTaken *= u.damageTaken;
        s.resolveGain *= u.resolveGain;
        if (u.maxHealth != 1.0f) s.stats[s.statCount++] = {kMaximumHealthStat, 'x', u.maxHealth};
    }
    s.on = s.damageTaken != 1.0f || s.guardTaken != 1.0f || s.resolveGain != 1.0f || s.statCount > 0;
    return s;
}

// --- The switch: wartable.txt -----------------------------------------------------------------
// `on` (or an empty file): the War table page, upgrades and loadouts. `off`: nothing. Words:
// `no_buffs` (the page only: nothing reaches Jin), `no_upgrades`, `unlock_all` (every class
// open, for testing), `loadout <class>` (worn whatever the save says, for testing flat).

struct Switch {
    bool on = false;
    bool buffs = true;
    bool upgrades = true;
    bool unlockAll = false;
    Class forced = Class::None;
    bool forcedSet = false;
};

inline Switch ParseSwitch(const std::string& text, bool present) {
    Switch s;
    s.on = present;
    size_t from = 0;
    while (present && from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::vector<std::string> w;
        size_t at = 0;
        while (at < line.size()) {
            while (at < line.size() && (line[at] == ' ' || line[at] == '\t' || line[at] == '\r')) ++at;
            size_t end = at;
            while (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != '\r') ++end;
            if (end > at) w.push_back(jinbuffs::detail::Lower(line.substr(at, end - at)));
            at = end;
        }
        if (w.empty()) continue;
        if (w[0] == "off") s.on = false;
        if (w[0] == "on") s.on = true;
        if (w[0] == "no_buffs") s.buffs = false;
        if (w[0] == "no_upgrades") s.upgrades = false;
        if (w[0] == "unlock_all") s.unlockAll = true;
        if (w[0] == "loadout" && w.size() == 2) s.forcedSet = ClassFromName(w[1], &s.forced);
    }
    return s;
}

// --- The war table's own save (one small file per save folder, next to the book's) -----------

inline constexpr const wchar_t* kSaveFile = L"tsushimavr_war_table.ini";

struct Saved {
    Class loadout = Class::None;
    int raidsHeld = 0;
};

inline std::string SaveText(const Saved& s) {
    std::string out = "wartable 1\nloadout ";
    out += ClassName(s.loadout);
    out += "\nraids_held " + std::to_string(s.raidsHeld) + "\n";
    return out;
}

// Lines not understood are skipped (and counted in `bad`).
inline Saved LoadText(const std::string& text, int* bad) {
    Saved s;
    int skipped = 0;
    size_t from = 0;
    while (from < text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.rfind("wartable ", 0) == 0) continue;
        if (line.rfind("loadout ", 0) == 0) {
            if (!ClassFromName(line.substr(8), &s.loadout)) ++skipped;
            continue;
        }
        if (line.rfind("raids_held ", 0) == 0) {
            char* end = nullptr;
            const long v = std::strtol(line.c_str() + 11, &end, 10);
            if (end && *end == '\0' && v >= 0 && v < 100000) s.raidsHeld = static_cast<int>(v);
            else ++skipped;
            continue;
        }
        ++skipped;
    }
    if (bad) *bad = skipped;
    return s;
}

// A move the war table counts: a raid held (Raided -> Freed).
inline bool RaidHeld(const tt::Change& c) { return c.from == tt::State::Raided && c.to == tt::State::Freed; }

}  // namespace tsv::war
