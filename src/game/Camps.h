#pragma once

// The camp catalogue (docs/CAMPS-AND-FORTRESSES.md): every enemy encampment the game has
// streamed in, as one Camp per mission. The pure part, no game or Windows code; checked by
// camps_selftest. The game side (today only the read-only probe, `camps` in fortress.txt) is in
// FortressGame.cpp.
//
// The game has no camp table. A camp is a mission of the task graph: every object it places
// (rosters, encounters, props) carries the mission's task word at +0xD8, and the word resolves
// to the mission's node (its id, its mission kind MSNK at +0x40, its state). A marked camp also
// has a map location (CHeroDestination) whose Occupied-kind slot is that mission; a systemic camp
// (the systemic manager's MongolOnly / MongolTertiary proxies) has none: its mission id is the
// proxy's id. So the catalogue groups the rosters and encounters read by mission id, and links
// each group to the location that registers its mission.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace tsv::camps {

// MSNK (the mission kinds, Fortress.h MissionKindName): the ones the catalogue sorts by.
inline constexpr int32_t kMsnkBronze = 17, kMsnkWarcamp = 20, kMsnkFarmstead = 21,
                         kMsnkRoadblock = 22, kMsnkAmbient = 23, kMsnkSystemicCompletable = 26,
                         kMsnkSystemicRepeatable = 27;
// HERODESTK (location kinds, Fortress.h KindName).
inline constexpr int32_t kTown = 0, kMajorHub = 2, kFarmstead = 3, kRoadblock = 4, kWarcamp = 5,
                         kCastle = 25, kMission = 43;

enum class Class : uint8_t {
    MarkedCamp,  // a Farmstead, Roadblock or Warcamp marker, or a camp mission kind
    Village,     // a Town or MajorHub marker
    Castle,      // a Castle marker
    Systemic,    // a systemic mission (no marker): the systemic manager's groups and camps
    Story,       // a Gold (story) mission
    SideTale,    // a Silver (side tale) mission
    Other,       // anything else (activities, ambient, unread)
};

inline const char* ClassName(Class c) {
    switch (c) {
        case Class::MarkedCamp: return "marked-camp";
        case Class::Village: return "village";
        case Class::Castle: return "castle";
        case Class::Systemic: return "systemic";
        case Class::Story: return "story";
        case Class::SideTale: return "side-tale";
        case Class::Other: return "other";
    }
    return "?";
}

// One roster or one encounter as read: its owning task word (+0xD8) resolved to its mission.
struct Group {
    bool encounter = false;
    uint16_t word = 0xFFFF;
    uint64_t mission = 0;     // the mission node's id; 0: the word did not resolve
    int32_t msnk = -1;        // the mission node's +0x40
    int32_t state = -1;       // the mission's raw state (0..4)
    int total = 0, undefeated = 0;  // a roster's counts
    int enemies = 0, allies = 0;    // its spawned members by the game's side test
    int alarm = -1;           // an encounter's (+0x2D8)
    bool placed = false;      // `at` read (a spawned member's place, or the encounter's)
    float at[3] = {};
};

// A map location that registers missions in its occupation slots.
struct Marker {
    uint64_t ids[2] = {0, 0};  // NotOccupied (+0x1C0), Occupied (+0x1C8) nodes' ids; 0 none
    int32_t kind = -1;
    int occupied = -1;         // OCCUPIED_STATE
    bool placed = false;
    float at[3] = {};
};

struct Camp {
    uint64_t mission = 0;
    uint16_t word = 0xFFFF;  // the first word seen for it
    int32_t msnk = -1;
    int32_t state = -1;
    Class cls = Class::Other;
    int rosters = 0, encounters = 0;
    int members = 0, undefeated = 0, enemies = 0, allies = 0;
    int alarm = -1;  // the highest of its encounters'
    bool placed = false;
    float centre[3] = {};  // the median of its placed rosters and encounters (cm)
    float radiusM = 0.0f;  // the farthest of them from the centre, flat
    int markerKind = -1;
    int markerSlot = -1;   // 0 NotOccupied, 1 Occupied
    int markerOccupied = -1;
    bool markerPlaced = false;
    float marker[3] = {};

    bool Hostile() const { return enemies > 0; }
};

inline float FlatM(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

// A place that read as real: not NaN, not the origin (unplaced objects read (0,0,0)), not huge.
inline bool RealPlace(const float p[3]) {
    for (int i = 0; i < 3; ++i) {
        if (!(p[i] == p[i]) || p[i] < -1.0e7f || p[i] > 1.0e7f) return false;
    }
    return std::fabs(p[0]) > 1.0f || std::fabs(p[1]) > 1.0f;
}

inline Class ClassOf(int32_t markerKind, int32_t msnk) {
    switch (markerKind) {
        case kFarmstead:
        case kRoadblock:
        case kWarcamp: return Class::MarkedCamp;
        case kTown:
        case kMajorHub: return Class::Village;
        case kCastle: return Class::Castle;
        default: break;
    }
    if (msnk == kMsnkWarcamp || msnk == kMsnkFarmstead || msnk == kMsnkRoadblock) return Class::MarkedCamp;
    if (msnk == kMsnkSystemicCompletable || msnk == kMsnkSystemicRepeatable) return Class::Systemic;
    if (msnk >= 0 && msnk <= 7) return Class::Story;
    if (msnk >= 8 && msnk <= 16) return Class::SideTale;
    return Class::Other;
}

namespace detail {
inline float Median(std::vector<float> v) {
    if (v.empty()) return 0.0f;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
}
// A camp marker beats an activity's, and the Occupied slot beats the NotOccupied one.
inline int MarkerRank(int32_t kind, int slot) {
    const Class c = ClassOf(kind, -1);
    const int k = c == Class::MarkedCamp ? 0 : (c == Class::Castle ? 1 : (c == Class::Village ? 2 : 3));
    return k * 2 + (slot == 1 ? 0 : 1);
}
}  // namespace detail

// One Camp per resolved mission (groups whose word did not resolve are left out; the caller
// counts them), in no particular order.
inline std::vector<Camp> Build(const std::vector<Group>& groups, const std::vector<Marker>& markers) {
    std::map<uint64_t, std::vector<const Group*>> byMission;
    for (const Group& g : groups) {
        if (g.mission) byMission[g.mission].push_back(&g);
    }
    std::vector<Camp> out;
    out.reserve(byMission.size());
    for (const auto& [mission, list] : byMission) {
        Camp c;
        c.mission = mission;
        std::vector<float> xs, ys, zs;
        for (const Group* g : list) {
            if (c.word == 0xFFFF) c.word = g->word;
            if (c.msnk < 0) c.msnk = g->msnk;
            if (c.state < 0) c.state = g->state;
            if (g->encounter) {
                ++c.encounters;
                c.alarm = std::max(c.alarm, g->alarm);
            } else {
                ++c.rosters;
                c.members += std::max(0, g->total);
                c.undefeated += std::max(0, g->undefeated);
                c.enemies += std::max(0, g->enemies);
                c.allies += std::max(0, g->allies);
            }
            if (g->placed && RealPlace(g->at)) {
                xs.push_back(g->at[0]);
                ys.push_back(g->at[1]);
                zs.push_back(g->at[2]);
            }
        }
        if (!xs.empty()) {
            c.placed = true;
            c.centre[0] = detail::Median(xs);
            c.centre[1] = detail::Median(ys);
            c.centre[2] = detail::Median(zs);
            for (size_t i = 0; i < xs.size(); ++i) {
                const float p[3] = {xs[i], ys[i], zs[i]};
                c.radiusM = std::max(c.radiusM, FlatM(p, c.centre));
            }
        }
        int best = 1 << 30;
        for (const Marker& m : markers) {
            for (int slot = 0; slot < 2; ++slot) {
                if (m.ids[slot] != mission) continue;
                const int rank = detail::MarkerRank(m.kind, slot);
                if (rank >= best) continue;
                best = rank;
                c.markerKind = m.kind;
                c.markerSlot = slot;
                c.markerOccupied = m.occupied;
                c.markerPlaced = m.placed && RealPlace(m.at);
                for (int i = 0; i < 3; ++i) c.marker[i] = m.at[i];
            }
        }
        c.cls = ClassOf(c.markerKind, c.msnk);
        out.push_back(c);
    }
    return out;
}

// The camp Jin stands in: a placed camp with enemies (or undefeated members) whose centre is
// within its radius plus `marginM` of Jin; the one Jin is deepest in. -1: none.
inline int JinIn(const std::vector<Camp>& camps, const float jin[3], float marginM, float* distM = nullptr) {
    int best = -1;
    float bestScore = 0.0f;
    for (size_t i = 0; i < camps.size(); ++i) {
        const Camp& c = camps[i];
        if (!c.placed || (c.enemies <= 0 && c.undefeated <= 0)) continue;
        const float d = FlatM(jin, c.centre);
        const float score = d - c.radiusM;  // < 0: inside its spread
        if (score > marginM) continue;
        if (best < 0 || score < bestScore) {
            best = static_cast<int>(i);
            bestScore = score;
            if (distM) *distM = d;
        }
    }
    return best;
}

// The nearest placed camp to Jin, by its centre, or else by its marker. -1: none.
inline int Nearest(const std::vector<Camp>& camps, const float jin[3], float* distM = nullptr) {
    int best = -1;
    float bestD = 0.0f;
    for (size_t i = 0; i < camps.size(); ++i) {
        const Camp& c = camps[i];
        const float* p = c.placed ? c.centre : (c.markerPlaced ? c.marker : nullptr);
        if (!p) continue;
        const float d = FlatM(jin, p);
        if (best < 0 || d < bestD) {
            best = static_cast<int>(i);
            bestD = d;
        }
    }
    if (best >= 0 && distM) *distM = bestD;
    return best;
}

// Sort by distance from Jin (centre, else marker; unplaced last).
inline void SortByDistance(std::vector<Camp>* camps, const float jin[3]) {
    auto key = [&](const Camp& c) {
        const float* p = c.placed ? c.centre : (c.markerPlaced ? c.marker : nullptr);
        return p ? FlatM(jin, p) : 1.0e9f;
    };
    std::stable_sort(camps->begin(), camps->end(), [&](const Camp& a, const Camp& b) { return key(a) < key(b); });
}

// The log line for one camp (names come from the caller, so this header stays free of
// Fortress.h): `msnkName` the mission kind's name, `kindName` the marker kind's.
inline std::string Line(const Camp& c, const float jin[3], const char* msnkName, const char* kindName) {
    static const char* const kStates[] = {"Unavailable", "Locked", "Available", "Active", "Complete"};
    const char* state = c.state >= 0 && c.state <= 4 ? kStates[c.state] : "-";
    char head[256];
    std::snprintf(head, sizeof(head),
                  "%s 0x%016llX (MSNK %d %s, %s) word %u: %d rosters, %d encounters, %d of %d "
                  "undefeated (%d enemies, %d allies), alarm %d",
                  ClassName(c.cls), static_cast<unsigned long long>(c.mission), c.msnk, msnkName, state,
                  static_cast<unsigned>(c.word), c.rosters, c.encounters, c.undefeated, c.members, c.enemies,
                  c.allies, c.alarm);
    std::string out = head;
    char b[200];
    if (c.placed) {
        std::snprintf(b, sizeof(b), "; centre (%.0f, %.0f, %.0f) radius %.0f m, %.0f m from Jin", c.centre[0],
                      c.centre[1], c.centre[2], c.radiusM, FlatM(jin, c.centre));
    } else {
        std::snprintf(b, sizeof(b), "; not placed (no spawned member, no encounter place)");
    }
    out += b;
    if (c.markerKind >= 0) {
        if (c.markerPlaced) {
            std::snprintf(b, sizeof(b), "; marker %s [%s] at (%.0f, %.0f, %.0f), %.0f m from Jin, occupied %d",
                          kindName, c.markerSlot == 1 ? "Occupied" : "NotOccupied", c.marker[0], c.marker[1],
                          c.marker[2], FlatM(jin, c.marker), c.markerOccupied);
        } else {
            std::snprintf(b, sizeof(b), "; marker %s [%s], no place, occupied %d", kindName,
                          c.markerSlot == 1 ? "Occupied" : "NotOccupied", c.markerOccupied);
        }
        out += b;
    } else {
        out += "; no marker";
    }
    return out;
}

// How many camps of each class, for the summary line.
inline std::string CountByClass(const std::vector<Camp>& camps) {
    std::map<int, int> n;
    int hostile = 0;
    for (const Camp& c : camps) {
        ++n[static_cast<int>(c.cls)];
        if (c.Hostile()) ++hostile;
    }
    std::string out;
    for (const auto& [k, v] : n) {
        if (!out.empty()) out += ", ";
        out += std::to_string(v) + " " + ClassName(static_cast<Class>(k));
    }
    return out + "; " + std::to_string(hostile) + " with enemies";
}

}  // namespace tsv::camps
