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

    void Listen(Listener l) {
        std::lock_guard<std::mutex> lock(mu_);
        listeners_.push_back(std::move(l));
    }

    // Text form, one place per line: id state timesFreed timesLost changedMs
    // (static facts are re-learnt from the game each load, so only the war's record is kept).
    std::string Save() const {
        std::lock_guard<std::mutex> lock(mu_);
        std::ostringstream o;
        o << "territory 1\n";
        for (const auto& p : places_) {
            o << p.id << ' ' << StateName(p.state) << ' ' << p.timesFreed << ' ' << p.timesLost
              << ' ' << p.changedMs << '\n';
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
            Place* q = FindLocked(p.id);
            if (q) {
                q->state = p.state; q->timesFreed = p.timesFreed;
                q->timesLost = p.timesLost; q->changedMs = p.changedMs;
            } else {
                places_.push_back(p);
            }
        }
        return skipped;
    }

private:
    Place* FindLocked(uint64_t id) {
        for (auto& p : places_) if (p.id == id) return &p;
        return nullptr;
    }

    mutable std::mutex mu_;
    std::vector<Place> places_;
    std::vector<Listener> listeners_;
};

// The one book the game side uses (defined in TerritoryGame.cpp by 0.2b).
Book& Global();

}  // namespace tsv::territory
