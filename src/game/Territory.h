// Territory: the shared model of the Big Crunch's map (0.2b, 0.2c and 0.2d).
//
// One book of every place the war is fought over: its state (occupied, being cleared, freed,
// raided, lost), its region, and what freeing it gives. Every system reads and writes the map
// through this book, never through each other:
//   - 0.2b Liberation writes Occupied -> Clearing -> Freed, and repopulates freed towns.
//   - 0.2c Raids writes Freed -> Raided -> Freed (held) or Lost (retaken).
//   - 0.2d the war table and the village board only read it, plus upgrades and loadouts.
// The game itself is still written through the TaskGraphGate (feature/TaskGraphGate.h); this
// book is the mod's own record, saved next to the mod's save (one text file per slot).
//
// Pure: no game or Windows code; thread-safe; selftested by tests/territory_selftest.cpp.
#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::territory {

enum class State : uint8_t { Occupied, Clearing, Freed, Raided, Lost };

inline const char* StateName(State s) {
    switch (s) {
        case State::Occupied: return "occupied";
        case State::Clearing: return "clearing";
        case State::Freed:    return "freed";
        case State::Raided:   return "raided";
        case State::Lost:     return "lost";
    }
    return "?";
}

inline bool StateFromName(const std::string& n, State* out) {
    for (State s : {State::Occupied, State::Clearing, State::Freed, State::Raided, State::Lost}) {
        if (n == StateName(s)) { *out = s; return true; }
    }
    return false;
}

// Which moves are legal. Anything else is refused (and logged by the caller).
inline bool CanMove(State from, State to) {
    switch (from) {
        case State::Occupied: return to == State::Clearing || to == State::Freed;
        case State::Clearing: return to == State::Freed || to == State::Occupied;
        case State::Freed:    return to == State::Raided;
        case State::Raided:   return to == State::Freed || to == State::Lost;
        case State::Lost:     return to == State::Clearing || to == State::Freed;
    }
    return false;
}

enum class Kind : uint8_t { Camp, Village, Fortress, Other };

struct Place {
    uint64_t id = 0;          // the game's destination id (stable across loads)
    std::string name;         // for logs and the war table
    Kind kind = Kind::Other;
    int region = -1;          // the game's region/zone index, -1 unknown
    float x = 0, y = 0, z = 0;
    State state = State::Occupied;
    uint64_t changedMs = 0;   // when state last changed (mod clock)
    int timesFreed = 0;
    int timesLost = 0;
    // Book v2 (fortress_react.txt, FortressReact.h, docs/FORTRESS-REACT-RESEARCH.md): how far the
    // Mongols have dug in (0 occupied as the game made it .. 3 stronghold), how far a freed place
    // is restored (0 nothing yet, 1 cleared out, 2 its people back, 3 its shops open), and how
    // many attempts on it failed (ride-offs, deaths in it, raids and counter-attacks lost).
    int fort = 0;
    int restore = 0;
    int fails = 0;
    // Book v3 (docs/MACRO-LOOP.md 2.4, appended): the stock a freed village has made and not yet
    // collected (ms of production at its rate; the economy's, WP4), the heat the onryō left there
    // (x1000, 0..100000; the relief director's, WP3, or the fall's coarse reading), and when the
    // onryō was last at it (the mod's clock; 0 never).
    uint64_t stockMs = 0;
    int heatMilli = 0;
    uint64_t lastVisitMs = 0;
    // Not saved: the place was read from the game at least once (Know keeps that first place: a
    // marker read again after a reload mid-fight can follow the onryō, CAMPS-AND-FORTRESSES.md 4).
    bool placed = false;
};

// --- Phases: who controls a place, derived from the book (docs/MACRO-LOOP.md 2.1) ---------------
//
// No new states: the five states and the v2 fields already say it. Player-facing names.
enum class Phase : uint8_t { Held, DugIn1, DugIn2, DugIn3, Contested, Freed, Restored, Thriving, UnderThreat, Retaken };
inline constexpr int kPhases = 10;

inline Phase PhaseOf(State s, int fort, int restore) {
    switch (s) {
        case State::Occupied:
            if (fort >= 3) return Phase::DugIn3;
            if (fort == 2) return Phase::DugIn2;
            if (fort == 1) return Phase::DugIn1;
            return Phase::Held;
        case State::Clearing: return Phase::Contested;
        case State::Freed:
            if (restore >= 3) return Phase::Thriving;
            if (restore == 2) return Phase::Restored;
            return Phase::Freed;
        case State::Raided: return Phase::UnderThreat;
        case State::Lost: return Phase::Retaken;
    }
    return Phase::Held;
}
inline Phase PhaseOf(const Place& p) { return PhaseOf(p.state, p.fort, p.restore); }

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Held: return "Held";
        case Phase::DugIn1: return "Dug in 1";
        case Phase::DugIn2: return "Dug in 2";
        case Phase::DugIn3: return "Dug in 3";
        case Phase::Contested: return "Contested";
        case Phase::Freed: return "Freed";
        case Phase::Restored: return "Restored";
        case Phase::Thriving: return "Thriving";
        case Phase::UnderThreat: return "Under threat";
        case Phase::Retaken: return "Retaken";
    }
    return "?";
}

// Who holds it: 0 the Mongols, 1 nobody (the fight), 2 the onryō, 3 contested by a raid.
enum class Holder : uint8_t { Mongols, Nobody, You, Raid };
inline Holder HolderOf(Phase p) {
    switch (p) {
        case Phase::Contested: return Holder::Nobody;
        case Phase::Freed:
        case Phase::Restored:
        case Phase::Thriving: return Holder::You;
        case Phase::UnderThreat: return Holder::Raid;
        default: return Holder::Mongols;
    }
}
inline const char* HolderName(Holder h) {
    switch (h) {
        case Holder::Mongols: return "the Mongols";
        case Holder::Nobody: return "nobody (the fight)";
        case Holder::You: return "you";
        case Holder::Raid: return "contested (a raid)";
    }
    return "?";
}
// How many places are in each phase (index by Phase).
struct PhaseCount {
    int n[kPhases] = {};
    int Of(Phase p) const { return n[static_cast<int>(p)]; }
    int DugIn() const { return Of(Phase::DugIn1) + Of(Phase::DugIn2) + Of(Phase::DugIn3); }
    int Yours() const { return Of(Phase::Freed) + Of(Phase::Restored) + Of(Phase::Thriving); }
};
template <typename Places>
inline PhaseCount CountPhases(const Places& places) {
    PhaseCount c;
    for (const Place& p : places) ++c.n[static_cast<int>(PhaseOf(p))];
    return c;
}
// "40 held, 5 dug in (2/2/1), 1 contested, 3 freed, 1 restored, 0 thriving, 0 under threat, 0 retaken"
inline std::string PhaseLine(const PhaseCount& c) {
    std::ostringstream o;
    o << c.Of(Phase::Held) << " held, " << c.DugIn() << " dug in (" << c.Of(Phase::DugIn1) << '/' << c.Of(Phase::DugIn2)
      << '/' << c.Of(Phase::DugIn3) << "), " << c.Of(Phase::Contested) << " contested, " << c.Of(Phase::Freed)
      << " freed, " << c.Of(Phase::Restored) << " restored, " << c.Of(Phase::Thriving) << " thriving, "
      << c.Of(Phase::UnderThreat) << " under threat, " << c.Of(Phase::Retaken) << " retaken";
    return o.str();
}

// Production by phase (MACRO-LOOP.md 2.1: Freed x0.5, Restored x1.0, Thriving x1.5, none else).
inline float ProductionOf(Phase p) {
    switch (p) {
        case Phase::Freed: return 0.5f;
        case Phase::Restored: return 1.0f;
        case Phase::Thriving: return 1.5f;
        default: return 0.0f;
    }
}

struct Change {
    uint64_t id = 0;
    State from = State::Occupied;
    State to = State::Occupied;
    std::string why;          // "camp cleared", "raid beaten", "raid lost", ...
    uint64_t atMs = 0;
};

class Book {
public:
    using Listener = std::function<void(const Change&)>;

    // Add or refresh a place's static facts (name, kind, region); keeps its state. Its position is
    // the FIRST real one read (a marker read again after a reload mid-fight can follow the onryō:
    // CAMPS-AND-FORTRESSES.md 4): a later reading does not move it. Returns how far (flat m) the new
    // reading is from the kept place, -1 for a place new or not placed before.
    float Know(const Place& p) {
        const bool real = RealSpot(p.x, p.y);
        std::lock_guard<std::mutex> lock(mu_);
        for (auto& q : places_) {
            if (q.id == p.id) {
                q.name = p.name; q.kind = p.kind; q.region = p.region;
                if (!q.placed && real) {
                    q.x = p.x; q.y = p.y; q.z = p.z;
                    q.placed = true;
                    return -1.0f;
                }
                if (!real) return -1.0f;
                const float dx = q.x - p.x, dy = q.y - p.y;
                return static_cast<float>(std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy) / 100.0);
            }
        }
        places_.push_back(p);
        places_.back().placed = real;
        return -1.0f;
    }

    // A place moved to where it is surely known to be (LiberationPeople.h KnownPlaces: read with the
    // player far from it), when its first reading was not. False: unknown, or not a place.
    bool SetPlace(uint64_t id, float x, float y, float z) {
        if (!RealSpot(x, y)) return false;
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        p->x = x; p->y = y; p->z = z;
        p->placed = true;
        return true;
    }

    // A reading of the ground that is a place (not the origin an unplaced object reads, not NaN).
    static bool RealSpot(float x, float y) {
        if (!(x == x) || !(y == y) || x < -1.0e8f || x > 1.0e8f || y < -1.0e8f || y > 1.0e8f) return false;
        return (x > 1.0f || x < -1.0f) || (y > 1.0f || y < -1.0f);
    }

    // Move a place to a new state. Returns false (and changes nothing) if the place is unknown
    // or the move is not legal. Listeners are called after the lock is released.
    bool Move(uint64_t id, State to, const std::string& why, uint64_t nowMs) {
        Change c;
        {
            std::lock_guard<std::mutex> lock(mu_);
            Place* p = FindLocked(id);
            if (!p || !CanMove(p->state, to)) return false;
            c = Change{id, p->state, to, why, nowMs};
            p->state = to;
            p->changedMs = nowMs;
            if (to == State::Freed && c.from != State::Raided) p->timesFreed++;
            if (to == State::Lost) p->timesLost++;
            ++revision_;
        }
        std::vector<Listener> ls;
        {
            std::lock_guard<std::mutex> lock(mu_);
            ls = listeners_;
        }
        for (auto& l : ls) l(c);
        return true;
    }

    bool Get(uint64_t id, Place* out) const {
        std::lock_guard<std::mutex> lock(mu_);
        for (const auto& p : places_) {
            if (p.id == id) { if (out) *out = p; return true; }
        }
        return false;
    }

    std::vector<Place> Snapshot() const {
        std::lock_guard<std::mutex> lock(mu_);
        return places_;
    }

    int Count(State s) const {
        std::lock_guard<std::mutex> lock(mu_);
        int n = 0;
        for (const auto& p : places_) n += p.state == s;
        return n;
    }

    // One failed attempt on `id`: its fail count up, and its fortify level up by one up to
    // `maxLevel` (0..3). Returns the level before (-1: unknown place); `*after` the level now.
    int Fortify(uint64_t id, int maxLevel, int* after = nullptr) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return -1;
        const int before = p->fort;
        const int top = maxLevel < 0 ? 0 : (maxLevel > kMostFort ? kMostFort : maxLevel);
        p->fails++;
        if (p->fort < top) p->fort++;
        if (after) *after = p->fort;
        ++revision_;
        return before;
    }

    // The fortify level and the restore stage set outright (freeing a place: level 0; the
    // restore's steps). False: unknown place.
    bool SetFort(uint64_t id, int level) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        const int v = level < 0 ? 0 : (level > kMostFort ? kMostFort : level);
        if (p->fort != v) { p->fort = v; ++revision_; }
        return true;
    }
    bool SetRestore(uint64_t id, int stage) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        const int v = stage < 0 ? 0 : (stage > kMostRestore ? kMostRestore : stage);
        if (p->restore != v) { p->restore = v; ++revision_; }
        return true;
    }

    // Book v3's fields set outright (the economy's stock, the heat left, the last visit). False:
    // unknown place.
    bool SetStock(uint64_t id, uint64_t stockMs) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        if (p->stockMs != stockMs) { p->stockMs = stockMs; ++revision_; }
        return true;
    }
    // The economy's hold on a place's stock (Economy.h; docs/MACRO-LOOP.md 5.2): `take` gets the place
    // and its stock and may change the stock, all in one locked step, so what it decides (from the
    // phase) and what it takes can never be two different moments: a retake or a raid that lands
    // meanwhile comes wholly before or wholly after it. It runs with the book's lock held, so it must
    // not call the book. False: unknown place.
    template <typename Take>
    bool TakeStock(uint64_t id, Take&& take) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        const uint64_t before = p->stockMs;
        take(static_cast<const Place&>(*p), &p->stockMs);
        if (p->stockMs != before) ++revision_;
        return true;
    }
    // The same for production, about once a second for each freed village: like the visit's clock it is
    // no change of the war's record (no revision bump). A bump every second would keep the book's write
    // from ever coming (it waits for 2 s of quiet) and wake everything that follows the revision. The
    // stock is written with the next change, and with every slot the game writes.
    template <typename Grow>
    bool GrowStock(uint64_t id, Grow&& grow) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        grow(static_cast<const Place&>(*p), &p->stockMs);
        return true;
    }
    bool SetHeat(uint64_t id, int heatMilli) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        const int v = heatMilli < 0 ? 0 : (heatMilli > kMostHeatMilli ? kMostHeatMilli : heatMilli);
        if (p->heatMilli != v) { p->heatMilli = v; ++revision_; }
        return true;
    }
    // The visit's clock is not a change of the war's record: it is written with the next change
    // (no revision bump, so standing near a place does not rewrite the book every tick).
    bool SetLastVisit(uint64_t id, uint64_t atMs) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        p->lastVisitMs = atMs;
        return true;
    }

    // A place's level and fail count raised to at least these (a death's fortify kept over the
    // reload that follows the death, which may read the book back from the slot's file). False:
    // unknown place.
    bool AtLeast(uint64_t id, int fort, int fails) {
        std::lock_guard<std::mutex> lock(mu_);
        Place* p = FindLocked(id);
        if (!p) return false;
        const int f = fort < 0 ? 0 : (fort > kMostFort ? kMostFort : fort);
        if (p->fort < f) { p->fort = f; ++revision_; }
        if (p->fails < fails) { p->fails = fails; ++revision_; }
        return true;
    }

    // Counts every change of the war's record (moves, levels, stages, loads): the game side
    // writes the book when it moves.
    uint64_t Revision() const {
        std::lock_guard<std::mutex> lock(mu_);
        return revision_;
    }

    static constexpr int kMostFort = 3;
    static constexpr int kMostRestore = 3;
    static constexpr int kMostHeatMilli = 100000;

    void Listen(Listener l) {
        std::lock_guard<std::mutex> lock(mu_);
        listeners_.push_back(std::move(l));
    }

    // Text form, one place per line (version 3):
    //   id state timesFreed timesLost changedMs fort restore fails stockMs heatMilli lastVisitMs
    // (static facts are re-learnt from the game each load, so only the war's record is kept).
    // Version 1 had the first five fields, version 2 the first eight: an older reader reads its
    // own fields of a newer line and ignores the rest (and skips any `territory ` header), and
    // Load reads an older line with the newer fields at 0.
    std::string Save() const {
        std::lock_guard<std::mutex> lock(mu_);
        std::ostringstream o;
        o << "territory 3\n";
        for (const auto& p : places_) {
            o << p.id << ' ' << StateName(p.state) << ' ' << p.timesFreed << ' ' << p.timesLost
              << ' ' << p.changedMs << ' ' << p.fort << ' ' << p.restore << ' ' << p.fails << ' ' << p.stockMs
              << ' ' << p.heatMilli << ' ' << p.lastVisitMs << '\n';
        }
        return o.str();
    }

    // Restores states from Save()'s text. Unknown places are added with their state; lines that
    // don't parse are skipped and counted. Returns the number of lines skipped.
    int Load(const std::string& text) {
        std::istringstream in(text);
        std::string line;
        int skipped = 0;
        bool header = false;
        std::lock_guard<std::mutex> lock(mu_);
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (!header) {
                header = true;
                if (line.rfind("territory ", 0) == 0) continue;
            }
            std::istringstream ls(line);
            Place p;
            std::string st;
            if (!(ls >> p.id >> st >> p.timesFreed >> p.timesLost >> p.changedMs) ||
                !StateFromName(st, &p.state)) {
                skipped++;
                continue;
            }
            // v2's three fields, all or none (a v1 line, or one cut short: 0 0 0).
            int fort = 0, restore = 0, fails = 0;
            if (ls >> fort >> restore >> fails) {
                p.fort = fort < 0 ? 0 : (fort > kMostFort ? kMostFort : fort);
                p.restore = restore < 0 ? 0 : (restore > kMostRestore ? kMostRestore : restore);
                p.fails = fails < 0 ? 0 : fails;
                // v3's three, all or none (a v2 line: 0 0 0).
                uint64_t stock = 0, visit = 0;
                long long heat = 0;
                if (ls >> stock >> heat >> visit) {
                    p.stockMs = stock;
                    p.heatMilli = heat < 0 ? 0 : (heat > kMostHeatMilli ? kMostHeatMilli : static_cast<int>(heat));
                    p.lastVisitMs = visit;
                }
            }
            Place* q = FindLocked(p.id);
            if (q) {
                q->state = p.state; q->timesFreed = p.timesFreed;
                q->timesLost = p.timesLost; q->changedMs = p.changedMs;
                q->fort = p.fort; q->restore = p.restore; q->fails = p.fails;
                q->stockMs = p.stockMs; q->heatMilli = p.heatMilli; q->lastVisitMs = p.lastVisitMs;
            } else {
                places_.push_back(p);
            }
        }
        ++revision_;
        return skipped;
    }

private:
    Place* FindLocked(uint64_t id) {
        for (auto& p : places_) if (p.id == id) return &p;
        return nullptr;
    }

    mutable std::mutex mu_;
    uint64_t revision_ = 0;
    std::vector<Place> places_;
    std::vector<Listener> listeners_;
};

// The one book the game side uses (defined in TerritoryGame.cpp by 0.2b).
Book& Global();

}  // namespace tsv::territory
