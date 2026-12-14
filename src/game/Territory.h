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
};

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

    // Add or refresh a place's static facts (name, kind, region, position); keeps its state.
    void Know(const Place& p) {
        std::lock_guard<std::mutex> lock(mu_);
        for (auto& q : places_) {
            if (q.id == p.id) {
                q.name = p.name; q.kind = p.kind; q.region = p.region;
                q.x = p.x; q.y = p.y; q.z = p.z;
                return;
            }
        }
        places_.push_back(p);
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

    void Listen(Listener l) {
        std::lock_guard<std::mutex> lock(mu_);
        listeners_.push_back(std::move(l));
    }

    // Text form, one place per line (version 2):
    //   id state timesFreed timesLost changedMs fort restore fails
    // (static facts are re-learnt from the game each load, so only the war's record is kept).
    // Version 1 had the first five fields only: a v1 reader reads the first five of a v2 line
    // and ignores the rest, and Load reads a v1 line with the three new fields at 0.
    std::string Save() const {
        std::lock_guard<std::mutex> lock(mu_);
        std::ostringstream o;
        o << "territory 2\n";
        for (const auto& p : places_) {
            o << p.id << ' ' << StateName(p.state) << ' ' << p.timesFreed << ' ' << p.timesLost
              << ' ' << p.changedMs << ' ' << p.fort << ' ' << p.restore << ' ' << p.fails << '\n';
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
            }
            Place* q = FindLocked(p.id);
            if (q) {
                q->state = p.state; q->timesFreed = p.timesFreed;
                q->timesLost = p.timesLost; q->changedMs = p.changedMs;
                q->fort = p.fort; q->restore = p.restore; q->fails = p.fails;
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
