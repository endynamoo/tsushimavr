#pragma once

// unlock_fast_travel.txt (a development switch, nothing without its file): every map location the
// game lets the player fast-travel to is shown discovered, so a walk-past bout can reach every
// activity quickly (owner, 2026-12-15: "Unlock all fast travel so I can do it fast";
// docs/WALKUP-INTERACTIONS.md). The pure rules here; the game side in FastTravelUnlockGame.cpp;
// the research in docs/FAST-TRAVEL-UNLOCK.md.
//
// Runtime only. A location's discovery (CHeroDestination +0x248, bit 0x10 "discovered") is a copy
// of a node in the game's task graph, which is what the save keeps: the constructors zero the
// field, and the graph writes it back through +0x960960 on load and on every change. The mod sets
// the bit in the field only, never in the graph, and its two hooks (+0x966160, the game's ask to
// change a discovery; +0x960960, the graph's write) hand the game the location's REAL value, so the
// graph (and so the save) never sees the mod's bit.
//
// Words: (none) every kind the game allows fast travel to; `kinds <Name|number> ...` only those
// kinds (Fortress.h KindName: Shrine, FoxShrine, Onsen, Haiku, BambooGame, SwordKitShrine,
// Lighthouse ...); `skip <Name|number> ...`; `dry` logs what it would show and changes nothing;
// `off`; `keep_locks` keeps the story's locks below (`exile` asks for them open, the default).
//
// The story's locks (owner, 2026-12-15: "I need to be unexiled in game to be able to fast travel
// everywhere, can you override it" and "Why can't I mount the horse?"). A spirit-start save can be
// in the Iki intro (docs/STORY-STAMP.md, bout 256: t_iki_intro_lock_fast_travel and
// t_iki_intro_disable_summon_hero_horse active). Those tasks work through the player's ABILITIES:
// one byte each in the hero's ability set (hero+0x4260, the byte at +0x28+ability), read only
// through its getter +0xA6A790 (49 calls, and +0x8E87A0's for the hero). The bytes are worked out
// from the layers the story's tasks push (+0xA72530), so the save keeps the tasks, not the bytes.
// While this file is on, the getter answers the hero's locks open (FastTravelUnlockGame.cpp): a
// runtime answer, nothing written, no task asked. The names are the game's own (the ability name
// table at +0x17CB3B8, index + 7):
//   - ExileKamiagata (0xFC) and IkiIntro (0xFD): the island check +0x962740 refuses every place
//     off Kamiagata (5) or off Iki (6) while one is held; the map's island filter (+0x983090)
//     reads them too. Answered NOT held.
//   - FastTravel (0xB): +0x8EF270 refuses all fast travel (1) without it. Answered held.
//   - HorseCall (0x18), RideHorse (0x1B), SummonHeroHorse (0x1C): the horse's call and mount
//     (+0x8F22C5, +0x9CE5BA). Answered held.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "game/Fortress.h"

namespace tsv::fasttravel {

inline constexpr uint32_t kDiscovered = 0x10;  // +0x248: the bit the fast-travel gate reads
inline constexpr int kKinds = 48;              // HERODESTK, data+0x90

// --- The story's locks: the hero's abilities the file answers -----------------------------------
inline constexpr int kAbilityFastTravel = 0x0B;
inline constexpr int kAbilityHorseCall = 0x18;
inline constexpr int kAbilityRideHorse = 0x1B;
inline constexpr int kAbilitySummonHeroHorse = 0x1C;
inline constexpr int kAbilityExileKamiagata = 0xFC;
inline constexpr int kAbilityIkiIntro = 0xFD;
inline constexpr int kAbilities = 0x117;  // the set's size (+0xA679C0)

struct Lock {
    int ability;
    const char* name;   // the game's
    uint8_t open;       // the answer that opens it
    const char* what;   // what the game's answer held shut
};
inline constexpr Lock kLocks[] = {
    {kAbilityExileKamiagata, "ExileKamiagata", 0, "travel off Kamiagata (the exile)"},
    {kAbilityIkiIntro, "IkiIntro", 0, "travel off Iki (the Iki intro)"},
    {kAbilityFastTravel, "FastTravel", 1, "all fast travel"},
    {kAbilityHorseCall, "HorseCall", 1, "the horse's call"},
    {kAbilityRideHorse, "RideHorse", 1, "riding"},
    {kAbilitySummonHeroHorse, "SummonHeroHorse", 1, "the horse coming"},
};
inline constexpr int kLockCount = static_cast<int>(sizeof(kLocks) / sizeof(kLocks[0]));

// The row of `ability` in kLocks, or -1.
inline int LockIndex(int ability) {
    for (int i = 0; i < kLockCount; ++i) {
        if (kLocks[i].ability == ability) return i;
    }
    return -1;
}

// The getter's answer for the hero: the game's own `real`, or the open one while `open` (the file on
// with its locks asked open) and the ability is one of the locks. Anything not 0 reads as held.
inline uint8_t LockAnswer(bool open, int ability, uint8_t real) {
    if (!open) return real;
    const int i = LockIndex(ability);
    return i < 0 ? real : kLocks[i].open;
}

struct Settings {
    bool on = false;
    bool dry = false;
    bool locks = true;       // the story's locks answered open (`keep_locks`: the game's own)
    std::vector<int> kinds;  // only these (empty: every kind)
    std::vector<int> skip;
};

// A kind by its name (Fortress.h KindName, case as written) or its number; -1 for neither.
inline int KindByName(const std::string& w) {
    if (w.empty()) return -1;
    bool digits = true;
    for (char c : w) digits = digits && c >= '0' && c <= '9';
    if (digits) {
        const int k = std::atoi(w.c_str());
        return k >= 0 && k < kKinds ? k : -1;
    }
    for (int k = 0; k < kKinds; ++k) {
        if (w == fortress::KindName(k)) return k;
    }
    return -1;
}

inline Settings Parse(const std::string& text, bool present, int* bad) {
    Settings s;
    *bad = 0;
    s.on = present;
    std::istringstream in(text);
    std::string w;
    std::vector<int>* list = nullptr;
    while (in >> w) {
        if (w == "off") {
            s.on = false;
            list = nullptr;
        } else if (w == "on") {
            list = nullptr;
        } else if (w == "dry") {
            s.dry = true;
            list = nullptr;
        } else if (w == "keep_locks") {
            s.locks = false;
            list = nullptr;
        } else if (w == "exile" || w == "open_locks") {
            s.locks = true;
            list = nullptr;
        } else if (w == "kinds" || w == "only") {
            list = &s.kinds;
        } else if (w == "skip") {
            list = &s.skip;
        } else if (list && KindByName(w) >= 0) {
            list->push_back(KindByName(w));
        } else {
            ++*bad;
        }
    }
    return s;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return "off";
    std::string out = s.dry ? "on, dry (logs only)" : "on";
    auto names = [](const std::vector<int>& v) {
        std::string t;
        for (int k : v) t += std::string(" ") + fortress::KindName(k);
        return t;
    };
    out += s.kinds.empty() ? ", every kind the game allows fast travel to" : ", only" + names(s.kinds);
    if (!s.skip.empty()) out += ", skip" + names(s.skip);
    out += s.locks ? (s.dry ? "; the story's locks (exile, Iki intro, fast travel, the horse) logged only"
                            : "; the story's locks (exile, Iki intro, fast travel, the horse) answered open")
                   : "; the story's locks kept (keep_locks)";
    return out;
}

// What the walk does with one location.
enum class Pick : uint8_t {
    Show,         // shown discovered by the mod
    Known,        // the game already has it discovered
    NotTravel,    // its kind is not a fast-travel kind (the game's table +0x121CAD0)
    NoGate,       // its kind needs no discovery to travel (the per-kind byte +0x34EA21D is 0)
    NotAsked,     // left out by `kinds` / `skip`
    OtherIsland,  // the game's island check (+0x962740) says no from here (Iki stays shut)
    BadKind,
    Count,
};

inline const char* PickName(Pick p) {
    switch (p) {
        case Pick::Show: return "shown";
        case Pick::Known: return "already discovered";
        case Pick::NotTravel: return "not a fast-travel kind";
        case Pick::NoGate: return "needs no discovery";
        case Pick::NotAsked: return "left out (kinds/skip)";
        case Pick::OtherIsland: return "other island";
        case Pick::BadKind: return "kind out of range";
        default: return "?";
    }
}

inline bool Has(const std::vector<int>& v, int k) {
    for (int x : v) {
        if (x == k) return true;
    }
    return false;
}

// One location: its kind, the game's two per-kind bytes, its discovery now, and the island
// check's answer (-1: travel allowed from here).
inline Pick Choose(const Settings& s, int kind, bool travelKind, bool needsDiscovery, uint32_t discovery,
                   int32_t island) {
    if (kind < 0 || kind >= kKinds) return Pick::BadKind;
    if (!travelKind) return Pick::NotTravel;
    if (!needsDiscovery) return Pick::NoGate;
    if (discovery & kDiscovered) return Pick::Known;
    if ((!s.kinds.empty() && !Has(s.kinds, kind)) || Has(s.skip, kind)) return Pick::NotAsked;
    if (island != -1) return Pick::OtherIsland;
    return Pick::Show;
}

// The field's value while the mod shows a location: its real value with the discovered bit.
inline uint32_t Shown(uint32_t real) { return real | kDiscovered; }
// The bits the mod added to the real value.
inline uint32_t Added(uint32_t real) { return kDiscovered & ~real; }

// The field still holds what the mod left there (else something else wrote it: a new object at
// the same address after a load, or the game).
inline bool StillOurs(uint32_t real, uint32_t now) { return now == Shown(real); }

// The game asks for a discovery change (+0x966160) computed from the field it read, `now`
// (= Shown(real)), as `asked`; `intent` holds the bits the caller set on purpose (the discovery
// callers' 0x10, the script native's own bits). The real value to hand the game: the caller's
// other changes applied to the real value, the mod's bit only when the caller meant it.
inline uint32_t RealAsk(uint32_t real, uint32_t now, uint32_t asked, uint32_t intent) {
    const uint32_t ours = Added(real);
    const uint32_t added = asked & ~now;
    const uint32_t removed = now & ~asked & ~ours;
    return ((real | added) & ~removed) | (intent & asked);
}

// The counts of one walk, by pick and (for Show) by kind.
struct Tally {
    int pick[static_cast<int>(Pick::Count)] = {};
    int shownByKind[kKinds] = {};

    void Add(Pick p, int kind) {
        ++pick[static_cast<int>(p)];
        if (p == Pick::Show && kind >= 0 && kind < kKinds) ++shownByKind[kind];
    }
    int Total() const {
        int t = 0;
        for (int n : pick) t += n;
        return t;
    }
};

inline std::string TallyLine(const Tally& t) {
    std::string out;
    char b[96];
    for (int p = 0; p < static_cast<int>(Pick::Count); ++p) {
        if (!t.pick[p]) continue;
        std::snprintf(b, sizeof(b), "%s%d %s", out.empty() ? "" : ", ", t.pick[p], PickName(static_cast<Pick>(p)));
        out += b;
    }
    std::string kinds;
    for (int k = 0; k < kKinds; ++k) {
        if (!t.shownByKind[k]) continue;
        std::snprintf(b, sizeof(b), "%s%s %d", kinds.empty() ? "" : ", ", fortress::KindName(k), t.shownByKind[k]);
        kinds += b;
    }
    if (out.empty()) out = "no locations";
    return kinds.empty() ? out : out + " (shown: " + kinds + ")";
}

}  // namespace tsv::fasttravel
