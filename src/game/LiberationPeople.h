#pragma once

// Who may stand where, now that the onryō takes places back (docs/LIBERATION.md "Its people"):
// the pure rules behind overrun.txt's `peds` (a villager refused at a roster's start) and `pools`
// (the friendly travellers capped). The game side is TerritoryGame.cpp (the ground, published for
// every thread) and OverrunGame.cpp (the asks and the log).
//
// Why it is judged by whose people they are, not by where the player stands. The game brings a
// freed place its people itself: the place's own "life" mission (its NotOccupied, Ambient mission;
// a town's `_cleared` and `_shops`) turns on and starts its rosters. Until 2026-12-28 overrun
// refused all of them unless the player was within 250 m of a freed VILLAGE, and no village had
// ever been freed: what falls first are farmsteads and roadblocks, "camps" to the book. In bout 409
// the player stood in a freed, restored farmstead: its life mission had 13 rosters up, all 13
// empty (occupation dump 334). The rosters also start while the place streams in, before the
// player is near, and at a load before the book is even read.
//
// So: a roster's owner word names its mission; if that is the life of a place the onryō holds, its
// people come. Rosters of no known place (travellers, the villages whose life mission is not known)
// go by the ground they stand on: whoever holds the nearest place.
//
// No game or Windows code here (liberation_people_selftest).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "game/Liberation.h"
#include "game/Territory.h"

namespace tsv::liberation::people {

using territory::Phase;

inline constexpr float kFollowM = 150.0f;    // a marker read this near the player may be following them
inline constexpr float kSameM = 30.0f;       // two readings this near are the same place
inline constexpr int kAgainst = 2;           // sure readings against the kept one before it is replaced
inline constexpr float kHeldClearM = 300.0f; // no traveller's group while an enemy place is this near
inline constexpr float kSlackM = 50.0f;      // the roads close this much later than they open

inline bool Yours(Phase p) { return p == Phase::Freed || p == Phase::Restored || p == Phase::Thriving; }

// --- The places as known on this PC --------------------------------------------------------------
//
// Where each place really is and which mission is its life, kept in a file beside the books: the
// rosters of the first load start before the game's locations can be read. A marker can follow the
// player after a load (CAMPS-AND-FORTRESSES.md bug 4; bout 409: the freed farmstead read 45 m from
// the player, 99 m from its place), always near them, so only a reading from farther off is sure.

struct Known {
    uint64_t id = 0;
    Kind kind = Kind::Other;
    float x = 0, y = 0, z = 0;
    bool sure = false;    // read with the player far from it
    int against = 0;      // sure readings elsewhere since
    uint64_t life = 0;    // its Ambient mission (a town's `_cleared`), 0 none known
    uint64_t shops = 0;   // a town's `_shops`, 0 none known
    int slot = -1;        // its liberation mission's state slot
};

class KnownPlaces {
public:
    // One reading of a place; `away`: the player stood more than kFollowM from it.
    void Note(const Known& r, bool away) {
        const bool real = territory::Book::RealSpot(r.x, r.y);
        auto it = by_.find(r.id);
        if (it == by_.end()) {
            Known k = r;
            k.sure = away && real;
            k.against = 0;
            by_[r.id] = k;
            ++revision_;
            return;
        }
        Known& k = it->second;
        const Known was = k;
        k.kind = r.kind;
        if (r.life) k.life = r.life;
        if (r.shops) k.shops = r.shops;
        if (r.slot >= 0) k.slot = r.slot;
        if (real) {
            const bool same = FlatMeters(k.x, k.y, r.x, r.y) <= kSameM;
            if (same) {
                if (away) k.sure = true, k.against = 0;
            } else if (away) {
                if (!k.sure || ++k.against >= kAgainst) {
                    k.x = r.x, k.y = r.y, k.z = r.z;
                    k.sure = true;
                    k.against = 0;
                }
            }
        }
        if (k.kind != was.kind || k.life != was.life || k.shops != was.shops || k.slot != was.slot || k.x != was.x ||
            k.y != was.y || k.sure != was.sure || k.against != was.against) {
            ++revision_;
        }
    }

    const Known* Find(uint64_t id) const {
        const auto it = by_.find(id);
        return it == by_.end() ? nullptr : &it->second;
    }
    size_t Count() const { return by_.size(); }
    int Sure() const {
        int n = 0;
        for (const auto& [id, k] : by_) n += k.sure;
        return n;
    }
    uint64_t Revision() const { return revision_; }

    std::string Text() const {
        std::string out =
            "places 1\n"
            "# Where the game's places are and which mission is each one's life, as read on this PC\n"
            "# (docs/LIBERATION.md). Delete it to have them read again.\n";
        for (const auto& [id, k] : by_) {
            char b[200];
            std::snprintf(b, sizeof(b), "%016llX %d %.0f %.0f %.0f %d %d %016llX %016llX %d\n",
                          static_cast<unsigned long long>(id), static_cast<int>(k.kind), k.x, k.y, k.z, k.sure ? 1 : 0,
                          k.against, static_cast<unsigned long long>(k.life), static_cast<unsigned long long>(k.shops),
                          k.slot);
            out += b;
        }
        return out;
    }

    // Adds a file's places (a place already read this launch is kept). The lines not understood.
    int Load(const std::string& text) {
        std::istringstream in(text);
        std::string line;
        int bad = 0;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#' || line.rfind("places ", 0) == 0) continue;
            std::istringstream w(line);
            std::string id, life, shops;
            Known k;
            int kind = -1, sure = 0;
            if (!(w >> id >> kind >> k.x >> k.y >> k.z >> sure >> k.against >> life >> shops >> k.slot) || kind < 0 ||
                kind > static_cast<int>(Kind::Other) || !Hex(id, &k.id) || !k.id || !Hex(life, &k.life) ||
                !Hex(shops, &k.shops) || !std::isfinite(k.x) || !std::isfinite(k.y) || !std::isfinite(k.z)) {
                ++bad;
                continue;
            }
            k.kind = static_cast<Kind>(kind);
            k.sure = sure == 1 && territory::Book::RealSpot(k.x, k.y);
            k.against = std::clamp(k.against, 0, kAgainst);
            if (by_.emplace(k.id, k).second) ++revision_;
        }
        return bad;
    }

private:
    static bool Hex(const std::string& s, uint64_t* out) {
        char* end = nullptr;
        *out = std::strtoull(s.c_str(), &end, 16);
        return !s.empty() && end && *end == '\0';
    }
    std::map<uint64_t, Known> by_;
    uint64_t revision_ = 0;
};

// --- The ground: who holds what, as one snapshot ----------------------------------------------------

struct Spot {
    uint64_t id = 0;
    std::string name;
    Kind kind = Kind::Other;
    Phase phase = Phase::Held;
    int region = -1;
    float x = 0, y = 0;
    bool placed = false, sure = false;
    int slot = -1;
};

struct Life {
    int spot = -1;
    bool shops = false;
};

struct Ground {
    bool ready = false;
    const char* why = "the book is not read yet";  // not ready: why
    const char* from = "";                         // ready: which book it is
    std::vector<Spot> spots;
    std::map<uint64_t, Life> life;  // a life mission -> its place
    std::set<int> freeRegions;      // regions with every place in them the onryō's
};

inline Ground NotReady(const char* why) {
    Ground g;
    g.why = why;
    return g;
}

// `fromSlot`: the book as a slot's file has it, before the load: a raid under way in it is over
// once the load is (Raids.h Reset puts it back to freed), so its people are not kept out for it.
inline Ground Build(std::vector<Place> book, const KnownPlaces& known, const Settings& s, bool fromSlot,
                    const char* from) {
    if (!s.on) return NotReady("liberation.txt is off");
    if (!s.repopulate) return NotReady("no_repopulate");
    Ground g;
    g.ready = true;
    g.why = "";
    g.from = from;
    std::vector<Place> placed;
    for (Place& p : book) {
        if (fromSlot && p.state == State::Raided) p.state = State::Freed;
        const Known* k = known.Find(p.id);
        if (k && (k->sure || !p.placed)) p.x = k->x, p.y = k->y, p.z = k->z;
        if (k && p.kind == Kind::Other) p.kind = k->kind;
        p.placed = territory::Book::RealSpot(p.x, p.y);
        Spot t;
        t.id = p.id;
        t.name = p.name;
        if (t.name.empty()) {
            char b[64];
            std::snprintf(b, sizeof(b), "%s 0x%llX", KindText(p.kind), static_cast<unsigned long long>(p.id));
            t.name = b;
        }
        t.kind = p.kind;
        t.phase = territory::PhaseOf(p);
        t.x = p.x, t.y = p.y;
        t.placed = p.placed;
        t.sure = k && k->sure && p.placed;
        t.slot = k ? k->slot : -1;
        const int at = static_cast<int>(g.spots.size());
        g.spots.push_back(t);
        const auto link = [&](uint64_t mission, bool shops) {
            if (!mission) return;
            const auto [it, added] = g.life.emplace(mission, Life{at, shops});
            // One mission, two places: the one the enemy holds decides.
            if (!added && !Yours(t.phase)) it->second = Life{at, shops};
        };
        if (k) link(k->life, false), link(k->shops, true);
        if (p.placed) placed.push_back(p);
    }
    AssignRegions(&placed, s.regionM);
    std::map<int, bool> yours;
    for (const Place& p : placed) {
        for (Spot& t : g.spots) {
            if (t.id == p.id) t.region = p.region;
        }
        if (p.region < 0) continue;
        const bool y = Yours(territory::PhaseOf(p));
        const auto [it, added] = yours.emplace(p.region, y);
        if (!added) it->second = it->second && y;
    }
    for (const auto& [region, y] : yours) {
        if (y) g.freeRegions.insert(region);
    }
    return g;
}

struct Look {
    int nearest = -1;      // the nearest place, whoever holds it
    float distM = 1.0e9f;
    float heldM = 1.0e9f;  // the nearest place that is not the onryō's
};

inline Look LookAt(const Ground& g, float x, float y) {
    Look l;
    for (size_t i = 0; i < g.spots.size(); ++i) {
        const Spot& t = g.spots[i];
        if (!t.placed) continue;
        const float m = FlatMeters(x, y, t.x, t.y);
        if (m < l.distM) l.distM = m, l.nearest = static_cast<int>(i);
        if (!Yours(t.phase)) l.heldM = std::min(l.heldM, m);
    }
    return l;
}

// --- The roads: friendly travellers -------------------------------------------------------------------
//
// The game's friendly pools make a group within 150 m of the player, wherever that is, so they are
// opened and closed by where the player is: on ground the onryō holds, with no enemy place near.

enum class RoadWhy : uint8_t { Open, NotReady, Story, Off, NoPlace, HeldNearest, Unsure, HeldNear, TooFar };

inline const char* RoadWhyText(RoadWhy w) {
    switch (w) {
        case RoadWhy::Open: return "open";
        case RoadWhy::NotReady: return "the book is not in";
        case RoadWhy::Story: return "the story runs (the spirit start or a big battle)";
        case RoadWhy::Off: return "no_roads";
        case RoadWhy::NoPlace: return "no place is known";
        case RoadWhy::HeldNearest: return "the nearest place is the enemy's";
        case RoadWhy::Unsure: return "the nearest place was only ever read beside the player: not sure where it is";
        case RoadWhy::HeldNear: return "an enemy place is near";
        case RoadWhy::TooFar: return "too far from the freed place, its region not liberated";
    }
    return "?";
}

// `wasOpen`: open at the last look (it closes a little later than it opens).
inline RoadWhy RoadAt(const Ground& g, const Look& l, const Settings& s, bool story, bool wasOpen) {
    if (!g.ready) return RoadWhy::NotReady;
    if (story) return RoadWhy::Story;
    if (s.roadsM <= 0.0f || s.roadGroups <= 0) return RoadWhy::Off;
    if (l.nearest < 0) return RoadWhy::NoPlace;
    const Spot& t = g.spots[static_cast<size_t>(l.nearest)];
    if (!Yours(t.phase)) return RoadWhy::HeldNearest;
    if (!t.sure) return RoadWhy::Unsure;
    const float slack = wasOpen ? kSlackM : 0.0f;
    if (l.heldM < kHeldClearM - slack) return RoadWhy::HeldNear;
    if (l.distM > s.roadsM + slack && !g.freeRegions.count(t.region)) return RoadWhy::TooFar;
    return RoadWhy::Open;
}

// The cap a friendly pool of the game's is to have: 0 while the roads are closed; else at most
// `road_groups`, and never more than it had (more_enemies.txt multiplies the caps, these too).
inline int RoadCap(int original, bool open, const Settings& s) {
    return open ? std::max(0, std::min(original, s.roadGroups)) : 0;
}

// --- The people: one villager asked for ---------------------------------------------------------------

enum class Why : uint8_t {
    // let come
    Life,         // of the life of a place the onryō holds
    Shops,        // its merchants
    Ground,       // of no known place, standing on the onryō's ground
    Road,         // of no known place, on an open road
    InVillage,    // of no known place, standing nobody knows where, the player in a freed village
    Dead,         // a body of the roadside dead (battlefield.txt's), not one of the living
    Probe,        // the follower probe asked for the friendly people
    // kept out
    HeldBack,     // of a place of the onryō's: more come in its next phase
    Held,         // of a place the enemy holds
    Raid,         // of a place under raid
    HeldGround,   // of no known place, the nearest place the enemy's (or under raid)
    Nowhere,      // of no known place, no place of the onryō's near
    Unsure,       // of no known place, the nearest place not sure
    NoPlace,      // of no known place, and where it stands did not read
    Story,        // the spirit start runs
    NotReady,     // the book is not in
    kCount,
};
inline constexpr int kWhys = static_cast<int>(Why::kCount);

inline bool Lets(Why w) { return w <= Why::Probe; }

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Life: return "of a freed place";
        case Why::Shops: return "merchants of a freed town";
        case Why::Ground: return "on freed ground";
        case Why::Road: return "travellers on a free road";
        case Why::InVillage: return "near you in a freed village";
        case Why::Dead: return "bodies of the roadside dead";
        case Why::Probe: return "let through for the follower probe";
        case Why::HeldBack: return "held back till the place is further restored";
        case Why::Held: return "the enemy holds their place";
        case Why::Raid: return "their place is under raid";
        case Why::HeldGround: return "on the enemy's ground";
        case Why::Nowhere: return "far from every freed place";
        case Why::Unsure: return "by a place not surely placed";
        case Why::NoPlace: return "of no known place, where they stand not read";
        case Why::Story: return "the story runs";
        case Why::NotReady: return "the book was not in";
        default: return "?";
    }
}

// How many in a hundred of a place's people come back in a phase. A camp has no shops to open, so
// Restored is the last it gets: everyone.
inline int SharePct(Phase p, Kind k, const Settings& s) {
    switch (p) {
        case Phase::Freed: return s.peopleFreed;
        case Phase::Restored: return k == Kind::Village ? s.peopleRestored : 100;
        case Phase::Thriving: return 100;
        default: return 0;
    }
}

// Whether the n-th group (0 first) of a place's comes at `pct` in a hundred: spread evenly, the
// first always (unless none do), and at a larger share everyone the shipped smaller one had.
inline bool InShare(int n, int pct) { return pct > 0 && (n * pct) % 100 < pct; }

struct PedAsk {
    uint64_t roster = 0;     // which group, the same each time it starts
    int index = 0;           // which of its people
    uint64_t mission = 0;    // the mission that owns the roster, 0 not known
    bool placed = false;     // where the roster stands, if it read
    float x = 0, y = 0;
    bool liberated = false;  // the place of `mission` has its liberation Complete in the game now
                             // (a camp's: it was just freed)
    bool inFreedVillage = false;  // the player is in a freed village
    bool story = false;      // the spirit start is armed or runs
    int encounter = -1;      // the kind of the game's roaming encounter it belongs to, -1 none
    bool probe = false;      // the follower probe lets the friendly people through
};

// The game's roaming encounters (SystemicDump.h EncounterKindName): the dead (Japanese 2, Mongol 6,
// Bandit 10, Ronin 14) are bodies, though many are villagers; the friendly ones (Japanese 0,
// JapaneseTertiary 1, HutBuilder 19) and the ronin (11..13) are followed for the log (Groups).
inline bool DeadEncounter(int kind) { return kind == 2 || kind == 6 || kind == 10 || kind == 14; }
inline bool FollowedEncounter(int kind) { return kind == 0 || kind == 1 || kind == 19 || (kind >= 11 && kind <= 13); }

struct Verdict {
    Why why = Why::NotReady;
    int spot = -1;  // the place it was judged by
};

// The rules, before a place's share is counted (People::Ask).
inline Verdict Judge(const Ground& g, const PedAsk& a, const Settings& s) {
    if (a.probe) return {Why::Probe, -1};
    if (a.story) return {Why::Story, -1};
    // The roadside dead: overrun never meant to take them out (its pools leave them), but their
    // bodies are villagers' kinds, so `peds` had emptied them since the day it came (2026-12-09 15:00,
    // occupation dump 58: 3 of 3 rosters empty; before it none ever was).
    if (DeadEncounter(a.encounter)) return {Why::Dead, -1};
    if (!g.ready) return {Why::NotReady, -1};
    if (a.mission) {
        const auto it = g.life.find(a.mission);
        if (it != g.life.end()) {
            const int at = it->second.spot;
            const Phase p = g.spots[static_cast<size_t>(at)].phase;
            // The game frees a camp in the instant its liberation completes and starts its people
            // with it; the book hears of it a moment later. Never a town: its liberation is the
            // story's, and may have been Complete since long before this fight (Komatsu's is).
            const bool now = p == Phase::Contested && a.liberated && g.spots[static_cast<size_t>(at)].kind == Kind::Camp;
            if (Yours(p) || now) return {it->second.shops ? Why::Shops : Why::Life, at};
            return {p == Phase::UnderThreat ? Why::Raid : Why::Held, at};
        }
    }
    if (!a.placed) return {a.inFreedVillage ? Why::InVillage : Why::NoPlace, -1};
    const Look l = LookAt(g, a.x, a.y);
    if (l.nearest < 0) return {Why::Nowhere, -1};
    const Spot& t = g.spots[static_cast<size_t>(l.nearest)];
    if (!Yours(t.phase)) return {Why::HeldGround, l.nearest};
    if (!t.sure) return {Why::Unsure, l.nearest};
    if (l.distM <= s.townM) return {Why::Ground, l.nearest};
    return {RoadAt(g, l, s, false, true) == RoadWhy::Open ? Why::Road : Why::Nowhere, l.nearest};
}

struct Count {
    int let = 0, heldBack = 0, refused = 0;  // people, each counted once a load
    int rosters = 0;                         // of them, groups let come
    int All() const { return let + heldBack + refused; }
    bool operator==(const Count& o) const {
        return let == o.let && heldBack == o.heldBack && refused == o.refused && rosters == o.rosters;
    }
};

// Everyone asked for since the last load: the shares, and the counts for the log. A group is asked
// for once per person; it comes whole or not at all.
class People {
public:
    void Clear() {
        groups_.clear();
        order_.clear();
    }

    Verdict Ask(const Ground& g, const PedAsk& a, const Settings& s) {
        Verdict v = Judge(g, a, s);
        const uint64_t place = v.spot >= 0 ? g.spots[static_cast<size_t>(v.spot)].id : 0;
        if (groups_.size() >= kMostGroups && !groups_.count(a.roster)) return v;  // judged, not counted
        Group& r = groups_[a.roster];
        if (v.why == Why::Life || v.why == Why::Ground) {
            const Spot& t = g.spots[static_cast<size_t>(v.spot)];
            const Phase p = Yours(t.phase) ? t.phase : Phase::Freed;  // freed this instant
            if (r.nth < 0 || r.nthOf != place) {
                r.nth = order_[place]++;
                r.nthOf = place;
            }
            if (!InShare(r.nth, SharePct(p, t.kind, s))) v.why = Why::HeldBack;
        }
        if (r.place != place || r.why != v.why) r.people = 0;  // judged anew: counted anew
        r.place = place;
        r.why = v.why;
        r.mission = a.mission;
        r.placed = a.placed;
        r.x = a.x, r.y = a.y;
        r.people |= 1ull << (a.index & 63);
        return v;
    }

    Count Of(uint64_t place) const {
        Count c;
        for (const auto& [key, r] : groups_) {
            if (r.place == place) Add(r, &c);
        }
        return c;
    }
    Count All() const {
        Count c;
        for (const auto& [key, r] : groups_) Add(r, &c);
        return c;
    }
    // The people refused or let for a reason (`place` 0: everywhere).
    int For(Why w, uint64_t place = 0) const {
        int n = 0;
        for (const auto& [key, r] : groups_) {
            if (r.why == w && (!place || r.place == place)) n += Bits(r.people);
        }
        return n;
    }

    // "12 the enemy holds their place, 3 on the enemy's ground"
    std::string Reasons(bool let, uint64_t place = 0) const {
        std::string out;
        for (int i = 0; i < kWhys; ++i) {
            const Why w = static_cast<Why>(i);
            if (Lets(w) != let || w == Why::HeldBack) continue;
            const int n = For(w, place);
            if (n) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + WhyText(w);
        }
        return out;
    }

    // A mission of no known place whose people stand by a village: what a later build needs to know
    // that village's life by its mission (11 of the 14 have none on the map's own data).
    struct Stray {
        uint64_t mission = 0;
        int people = 0;
        int spot = -1;
        float distM = 0;
    };
    std::vector<Stray> Strays(const Ground& g, float nearM, size_t most) const {
        std::map<uint64_t, Stray> by;
        for (const auto& [key, r] : groups_) {
            if (!r.mission || !r.placed || g.life.count(r.mission)) continue;
            const Look l = LookAt(g, r.x, r.y);
            if (l.nearest < 0 || l.distM > nearM || g.spots[static_cast<size_t>(l.nearest)].kind != Kind::Village) continue;
            Stray& t = by[r.mission];
            if (!t.mission || l.distM < t.distM) t.spot = l.nearest, t.distM = l.distM;
            t.mission = r.mission;
            t.people += Bits(r.people);
        }
        std::vector<Stray> out;
        for (const auto& [m, t] : by) out.push_back(t);
        std::sort(out.begin(), out.end(), [](const Stray& a, const Stray& b) { return a.people > b.people; });
        if (out.size() > most) out.resize(most);
        return out;
    }

    static constexpr size_t kMostGroups = 4096;

private:
    struct Group {
        uint64_t place = 0;
        Why why = Why::NotReady;
        int nth = -1;          // its turn among its place's groups
        uint64_t nthOf = 0;
        uint64_t mission = 0;
        bool placed = false;
        float x = 0, y = 0;
        uint64_t people = 0;   // a bit for each
    };
    static int Bits(uint64_t v) {
        int n = 0;
        for (; v; v &= v - 1) ++n;
        return n;
    }
    static void Add(const Group& r, Count* c) {
        const int n = Bits(r.people);
        if (r.why == Why::HeldBack) {
            c->heldBack += n;
        } else if (Lets(r.why)) {
            c->let += n;
            c->rosters += 1;
        } else {
            c->refused += n;
        }
    }
    std::map<uint64_t, Group> groups_;
    std::map<uint64_t, int> order_;  // a place -> its groups so far
};

// --- The friendly groups the game puts on the road, followed for the log --------------------------------
//
// Placed is not standing: in bout 411 the game put travellers and a camp where the follower probe asked,
// the player walked to both points, and nothing in the log could say whether their people had been
// refused, never made, taken away again, or taken for enemies. So each group is followed: its rosters,
// its members, its persons, and its end.

struct GroupSeen {
    int rosters = 0;   // of it, still up
    int members = 0;   // people the game made places for
    int persons = 0;   // of them, in the world
    int alive = 0;
    float nearestM = -1.0f;  // the nearest one alive
};

class Groups {
public:
    static constexpr size_t kMost = 8;
    static constexpr uint64_t kSameMs = 5000;    // rosters of one mission this close together: one group
    static constexpr uint64_t kFirstMs = 8000;
    static constexpr uint64_t kLastMs = 60000;

    struct Group {
        uint64_t mission = 0;
        int kind = -1;
        bool placed = false;
        float x = 0, y = 0;
        uint64_t since = 0, lastStart = 0;
        std::set<uintptr_t> rosters;
        bool first = false, people = false;
    };

    void Clear() { all_.clear(); }
    void Started(uint64_t mission, int kind, uintptr_t roster, bool placed, float x, float y, uint64_t now) {
        for (Group& g : all_) {
            if (g.mission != mission || now - g.lastStart > kSameMs) continue;
            g.rosters.insert(roster);
            g.lastStart = now;
            if (!g.placed && placed) g.placed = true, g.x = x, g.y = y;
            return;
        }
        if (all_.size() >= kMost) all_.erase(all_.begin());
        Group g;
        g.mission = mission, g.kind = kind, g.placed = placed, g.x = x, g.y = y;
        g.since = g.lastStart = now;
        g.rosters.insert(roster);
        all_.push_back(g);
    }

    // Once a second for each; the line worth saying, "" for none. A group that ended, or has been
    // followed for a minute, is followed no more (`done`).
    std::string Step(Group& g, const GroupSeen& s, const char* kindName, float jinX, float jinY, uint64_t now, bool* done) {
        *done = false;
        const uint64_t age = now - g.since;
        const char* what = nullptr;
        if (!s.rosters) {
            what = "GONE: the game took it away";
            *done = true;
        } else if (s.alive && !g.people) {
            what = "its people are in the world";
            g.people = g.first = true;
        } else if (!g.first && age >= kFirstMs) {
            what = "so far";
            g.first = true;
        } else if (age >= kLastMs) {
            what = "the last look";
            *done = true;
        }
        if (!what) return {};
        char at[96] = "at a place that did not read";
        if (g.placed) {
            std::snprintf(at, sizeof(at), "at (%.0f, %.0f), %.0f m from you", g.x, g.y, FlatMeters(g.x, g.y, jinX, jinY));
        }
        char closest[48] = "";
        if (s.nearestM >= 0.0f) std::snprintf(closest, sizeof(closest), ", the nearest %.0f m from you", s.nearestM);
        char b[420];
        std::snprintf(b, sizeof(b), "%s (0x%016llX) %s: %s after %.0f s: %d of %d roster(s) up, %d member(s), %d person(s) "
                      "made, %d alive%s",
                      kindName, static_cast<unsigned long long>(g.mission), at, what, static_cast<double>(age) / 1000.0,
                      s.rosters, static_cast<int>(g.rosters.size()), s.members, s.persons, s.alive, closest);
        return b;
    }
    std::vector<Group>& All() { return all_; }

private:
    std::vector<Group> all_;
};

// --- The log's one line for a place the player comes to -----------------------------------------------

// "camp Farmstead 0x..: Restored (held by you): 27 of 36 of its people let in, 9 held back ...". `standing`
// -1: not counted yet.
inline std::string VisitLine(const Spot& t, float distM, const People& people, const Settings& s, int standing) {
    const Count c = people.Of(t.id);
    char b[420];
    if (!c.All()) {
        std::snprintf(b, sizeof(b), "%s (%.0f m): %s (held by %s): nobody of its own asked for yet%s", t.name.c_str(),
                      distM, territory::PhaseName(t.phase), territory::HolderName(territory::HolderOf(t.phase)),
                      Yours(t.phase) ? " (the game starts them some 150 m from it; none by then: its life mission is not on)"
                                     : "");
        return b;
    }
    std::snprintf(b, sizeof(b), "%s (%.0f m): %s (held by %s): %d of %d people let in, in %d group(s) (%d%% come in this phase)",
                  t.name.c_str(), distM, territory::PhaseName(t.phase),
                  territory::HolderName(territory::HolderOf(t.phase)), c.let, c.All(), c.rosters,
                  SharePct(t.phase, t.kind, s));
    std::string out = b;
    if (c.heldBack) out += ", " + std::to_string(c.heldBack) + " " + WhyText(Why::HeldBack);
    if (c.refused) out += ", " + std::to_string(c.refused) + " refused: " + people.Reasons(false, t.id);
    if (standing >= 0) out += "; standing there now: " + std::to_string(standing);
    return out;
}

// Which places the player is at, and when each is worth a line: on coming to it, a while later (the
// people of a group appear a moment after it starts), and when its counts changed. Few lines a visit.
class Visits {
public:
    static constexpr uint64_t kAgainMs = 20000;    // the second line: who stands there
    static constexpr uint64_t kChangeMs = 10000;   // a change waits this long
    static constexpr int kMostLines = 5;

    void Clear() { by_.clear(); }

    enum class Say : uint8_t { No, Came, Again };
    Say Step(uint64_t id, float distM, float townM, const Count& c, Phase phase, uint64_t now) {
        Visit& v = by_[id];
        if (!v.in) {
            if (distM > townM) return Say::No;
            const uint64_t left = v.leftAt;
            v = Visit{};
            v.in = true;
            v.leftAt = left;
            if (left && now - left < 60000) {  // back and forth over the edge: not a new visit
                v.lines = kMostLines - 1;
                v.saidAt = now;
                v.said = c;
                v.phase = phase;
                return Say::No;
            }
            return Said(v, c, phase, now), Say::Came;
        }
        if (distM > townM + kSlackM) {
            v.in = false;
            v.leftAt = now ? now : 1;
            return Say::No;
        }
        if (v.lines >= kMostLines) return Say::No;
        const bool changed = !(v.said == c) || v.phase != phase;
        const uint64_t since = now - v.saidAt;
        if (changed && since >= kChangeMs) return Said(v, c, phase, now), Say::Again;
        if (!v.counted && since >= kAgainMs) {
            v.counted = true;
            return Said(v, c, phase, now), Say::Again;
        }
        return Say::No;
    }

private:
    struct Visit {
        bool in = false, counted = false;
        int lines = 0;
        uint64_t saidAt = 0, leftAt = 0;
        Count said;
        Phase phase = Phase::Held;
    };
    static void Said(Visit& v, const Count& c, Phase phase, uint64_t now) {
        if (!(v.said == c) || v.phase != phase) v.counted = false;  // someone new: counted again
        v.said = c;
        v.phase = phase;
        v.saidAt = now;
        ++v.lines;
    }
    std::map<uint64_t, Visit> by_;
};

}  // namespace tsv::liberation::people
