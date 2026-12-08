#pragma once

// The Big Crunch's occupation (0.2b, docs/CRUNCH-OCCUPATION-RESEARCH.md): the pure part, no game
// code here, so it is checked on its own (occupation_selftest). The game side is in
// OccupationGame.cpp. Two dev switches, both off without their file:
//
//   occupation_dump.txt  read only: once per load (when the world has settled), and on Ctrl+F9
//                        or L3+R3 held for a second, every map location (CHeroDestination,
//                        CNavPainting) and every roster (CRoster) is read and written to
//                        occupation_dump_N.log (each one in full) and occupation_dump_N.csv (one
//                        compact row each, for tools/occupation_diff.py).
//   crunch_occupy.txt    the owner's test of liberation: the whole map starts under Mongol
//                        control. Once per load, each location's Occupied-kind mission
//                        (dest+0x1C8) that is Unavailable or Locked is requested Available
//                        (state 1) through the task graph's own request. Words (any order, one
//                        or more a line, # starts a comment):
//                          off          as if there were no file
//                          dry          only log what would be requested
//                          all          RISKY: completed (freed) places are put back too
//                          shared       also tasks that more than one location registers
//                          only <id>... only these task ids (hex 0x... or decimal)
//                          skip <id>... never these task ids (story missions, for example)
//                          kinds <k>... only locations of these kinds (data+0x90)
//                          delay <s>    seconds of play after a load before it runs (5)
//
// Story missions are left alone by construction and by rule: only the Occupied-kind slot is
// ever requested (never the NotOccupied one, nor the replay mission), never a task that is
// Available or Active (in play), never a completed one without "all", and by default never a
// task that more than one map location registers (a region's or the story's). The mission's
// own kind (MSNK: Gold is the story, Warcamp 20, Farmstead 21, Roadblock 22) is not found in
// memory yet; "skip" and "only" cover what the dump shows until it is.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace tsv::occupation {

// --- What is read -------------------------------------------------------------------------

// The raw task state ([graph+0x40] + slot*0x90 + 0x54; the enum at +0x17BCF08).
enum TaskState : int32_t {
    kUnread = -1,
    kUnavailable = 0,
    kLocked = 1,
    kAvailable = 2,
    kActive = 3,
    kComplete = 4,
};

inline const char* StateName(int32_t s) {
    switch (s) {
        case kUnavailable: return "Unavailable";
        case kLocked: return "Locked";
        case kAvailable: return "Available";
        case kActive: return "Active";
        case kComplete: return "Complete";
        case kUnread: return "unread";
        default: return "unknown";
    }
}

// What the request takes (+0x6C2520's third argument): 0 unavailable, 1 available, 2 complete.
inline constexpr int kRequestAvailable = 1;

inline constexpr size_t kHeadBytes = 0x60;  // a task's first bytes, logged in hex

struct Task {
    bool set = false;   // the slot held a pointer
    bool read = false;  // its fields were read
    uintptr_t ptr = 0;
    uint64_t id = 0;            // [t]
    uint16_t word8 = 0;         // [t+8]
    int16_t slot = -1;          // [t+0xA]: the state array's index
    int16_t parent = -1;        // [t+0x34]
    uint16_t childFrom = 0;     // [t+0x36]
    uint16_t childTo = 0;       // [t+0x38]
    uint8_t category = 0;       // [t+0x50]: the request's content gate
    uint8_t lock = 0;           // [t+0x54]: a request is refused while set
    int32_t state = kUnread;
    bool headRead = false;
    uint8_t head[kHeadBytes] = {};
};

// What a location's slot holds is the graph's task NODE (found by id, +0x6D0870), not the
// runtime task the state request takes. From its first bytes (the dumps' heads and a read-only
// look at the running game, 2026-12-08): +0x08 its node type (0 for a task), +0x0A the state
// slot (what +0x6CB490 reads), +0x32 the index of its runtime task in the graph's task array
// ([+0x33C9D18], as the tester loadout's +0x971795 takes it), +0x40 its mission kind (MSNK:
// Gold 0 the story, Silver 8, Warcamp 20, Farmstead 21, Roadblock 22, Ambient 23...). The
// runtime task's own +0x08 word is that index: the request's queue (+0x6D1C73) and the state
// setter (+0x6BF947) index the transaction with it.
inline constexpr size_t kNodeType = 0x08, kNodeIndex = 0x32, kNodeMissionKind = 0x40;

inline int32_t NodeMissionKind(const Task& t) {
    if (!t.set || !t.read || !t.headRead) return -1;
    int32_t k = -1;
    std::memcpy(&k, t.head + kNodeMissionKind, sizeof(k));
    return k;
}

// The runtime index the node names (-1: not a task node, or not read).
inline int32_t NodeIndex(const Task& t) {
    if (!t.set || !t.read || !t.headRead || t.head[kNodeType] != 0) return -1;
    int16_t i = -1;
    std::memcpy(&i, t.head + kNodeIndex, sizeof(i));
    return i;
}

// The slots of a location: its two occupation missions and its replay mission.
enum Slot : int { kNotOccupied = 0, kOccupied = 1, kReplay = 2, kSlotCount = 3 };

struct Location {
    uint32_t classId = 0;  // 0x116 CHeroDestination, 0x117 CNavPainting
    uintptr_t ptr = 0;
    uintptr_t vtable = 0;
    bool dataRead = false;
    int32_t kind = -1;            // data+0x90 (0..0x2F)
    uint64_t dataIds[kSlotCount] = {~0ull, ~0ull, ~0ull};  // data+0x98, +0xA0, +0xA8
    uint64_t label = ~0ull;       // +0x160
    uint64_t labelOccupied = ~0ull;  // +0x168
    uint32_t discovery = 0;       // +0x248
    uint8_t active = 0;           // +0xE2 (bit 4: registered)
    bool posRead = false;
    float pos[3] = {};
    bool occupiedRead = false;
    int32_t occupied = -1;  // OCCUPIED_STATE: 1 Occupied, 0 NotOccupied, -1 none
    Task task[kSlotCount];  // +0x1C0, +0x1C8, +0x1D0
};

struct Roster {
    uintptr_t ptr = 0;
    uintptr_t vtable = 0;
    uint16_t ownerWord = 0xFFFF;  // [r+0xD8]
    Task owner;                   // the task at that word
    Task mission;                 // its mission (the roster's "mission", +0xB4AF70)
    bool countsRead = false;
    int32_t total = 0, undefeated = 0, dead = 0;  // +0x228, +0x238, +0x244
};

// --- Text ----------------------------------------------------------------------------------

inline std::string Hex64(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(v));
    return b;
}

// A task id as the CSV and the log have it: "-" for none (no slot, or the id -1).
inline std::string IdText(const Task& t) { return t.set && t.read ? Hex64(t.id) : std::string("-"); }
inline std::string IdText(uint64_t id) { return id == ~0ull ? std::string("-") : Hex64(id); }

inline std::string StateText(const Task& t) {
    return t.set && t.read ? std::to_string(t.state) : std::string("-");
}

// The CSV's header and rows. A row's first field is its key, the same in every dump of the
// same save (no pointers): a location by its Occupied-kind task, or else its NotOccupied one,
// or else its label and place; a roster by its owning task and its order among that task's.
inline const char* CsvHeader() {
    return "key,what,kind,occupied,t_not_occupied,s_not_occupied,t_occupied,s_occupied,t_replay,"
           "s_replay,label,label_occupied,discovery,active,x,y,z,total,undefeated,dead";
}

inline std::string LocationKey(const Location& l) {
    if (l.task[kOccupied].set && l.task[kOccupied].read) {
        return "loc:" + Hex64(l.task[kOccupied].id);
    }
    if (l.task[kNotOccupied].set && l.task[kNotOccupied].read) {
        return "loc0:" + Hex64(l.task[kNotOccupied].id);
    }
    char b[96];
    std::snprintf(b, sizeof(b), "place:%s:%.0f:%.0f:%.0f", IdText(l.label).c_str(),
                  l.posRead ? l.pos[0] : 0.0f, l.posRead ? l.pos[1] : 0.0f,
                  l.posRead ? l.pos[2] : 0.0f);
    return b;
}

inline std::string LocationRow(const Location& l, const std::string& key) {
    char b[512];
    std::snprintf(b, sizeof(b), "%s,%s,%d,%d,%s,%s,%s,%s,%s,%s,%s,%s,0x%X,%u,%.1f,%.1f,%.1f,,,",
                  key.c_str(), l.classId == 0x117 ? "nav" : "dest", l.kind,
                  l.occupiedRead ? l.occupied : -9, IdText(l.task[kNotOccupied]).c_str(),
                  StateText(l.task[kNotOccupied]).c_str(), IdText(l.task[kOccupied]).c_str(),
                  StateText(l.task[kOccupied]).c_str(), IdText(l.task[kReplay]).c_str(),
                  StateText(l.task[kReplay]).c_str(), IdText(l.label).c_str(),
                  IdText(l.labelOccupied).c_str(), l.discovery, (l.active >> 2) & 1u,
                  l.posRead ? l.pos[0] : 0.0f, l.posRead ? l.pos[1] : 0.0f,
                  l.posRead ? l.pos[2] : 0.0f);
    return b;
}

inline std::string RosterRow(const Roster& r, const std::string& key) {
    char b[384];
    std::snprintf(b, sizeof(b), "%s,roster,,,%s,%s,%s,%s,,,,,,,,,,%d,%d,%d", key.c_str(),
                  IdText(r.owner).c_str(), StateText(r.owner).c_str(), IdText(r.mission).c_str(),
                  StateText(r.mission).c_str(), r.countsRead ? r.total : -1,
                  r.countsRead ? r.undefeated : -1, r.countsRead ? r.dead : -1);
    return b;
}

// The whole CSV: the header, then the rows sorted by key. Keys that repeat get "#2", "#3"...
// in a stable order (rosters of one task by their counts), so two dumps line up.
inline std::string Csv(const std::vector<Location>& locations, const std::vector<Roster>& rosters) {
    std::vector<std::pair<std::string, std::string>> rows;  // key, the rest of the row
    std::map<std::string, std::vector<std::string>> byKey;    // base key -> rows without key
    for (const Location& l : locations) {
        const std::string k = LocationKey(l);
        byKey[k].push_back(LocationRow(l, ""));
    }
    for (const Roster& r : rosters) {
        const std::string k = "roster:" + IdText(r.owner);
        byKey[k].push_back(RosterRow(r, ""));
    }
    std::string out = CsvHeader();
    out += "\n";
    for (auto& [key, list] : byKey) {
        std::sort(list.begin(), list.end());
        for (size_t i = 0; i < list.size(); ++i) {
            out += key;
            if (i > 0) out += "#" + std::to_string(i + 1);
            out += list[i];  // it starts with the empty key's comma
            out += "\n";
        }
    }
    return out;
}

// One task as the .log has it.
inline std::string TaskLine(const char* name, const Task& t, bool withHead) {
    if (!t.set) return std::string(name) + "=none";
    if (!t.read) {
        char b[96];
        std::snprintf(b, sizeof(b), "%s=%p(unreadable)", name, reinterpret_cast<void*>(t.ptr));
        return b;
    }
    char b[256];
    std::snprintf(b, sizeof(b),
                  "%s=%s state=%d(%s) w8=0x%X slot=%d parent=%d children=[%u,%u) cat=0x%02X "
                  "lock=%u",
                  name, Hex64(t.id).c_str(), t.state, StateName(t.state), t.word8, t.slot,
                  t.parent, t.childFrom, t.childTo, t.category, t.lock);
    std::string out = b;
    if (withHead && t.headRead) {
        out += " head=";
        for (size_t i = 0; i < kHeadBytes; ++i) {
            char h[4];
            std::snprintf(h, sizeof(h), "%02X", t.head[i]);
            out += h;
        }
    }
    return out;
}

// --- crunch_occupy.txt ----------------------------------------------------------------------

struct Settings {
    bool on = false;      // the file is there and not "off"
    bool dry = false;     // log only
    bool all = false;     // RISKY: also completed (freed) places
    bool shared = false;  // also tasks more than one location registers
    std::set<uint64_t> only, skip;
    std::set<int32_t> kinds;
    uint32_t delayMs = 5000;
};

inline bool ParseNumber(const std::string& word, uint64_t* out) {
    if (word.empty()) return false;
    char* end = nullptr;
    const bool hex = word.size() > 2 && word[0] == '0' && (word[1] == 'x' || word[1] == 'X');
    const unsigned long long v = std::strtoull(word.c_str(), &end, hex ? 16 : 10);
    if (!end || *end != '\0') return false;
    *out = v;
    return true;
}

// The file's text (present = the file is there). `bad` gets the words not understood.
inline Settings Parse(const std::string& text, bool present, int* bad = nullptr) {
    Settings s;
    s.on = present;
    int unknown = 0;
    enum class List { None, Only, Skip, Kinds, Delay } list = List::None;
    size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;  // a UTF-8 mark
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            if (c == ',' || c == ';' || c == '\t' || c == '\r') c = ' ';
        }
        size_t w = 0;
        while (w < line.size()) {
            while (w < line.size() && line[w] == ' ') ++w;
            size_t e = w;
            while (e < line.size() && line[e] != ' ') ++e;
            if (e == w) break;
            std::string word = line.substr(w, e - w);
            w = e;
            // Words are case-blind; numbers keep their case (0xABC).
            std::string lower = word;
            for (char& c : lower) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            if (lower == "off") {
                s.on = false;
                list = List::None;
            } else if (lower == "dry") {
                s.dry = true;
                list = List::None;
            } else if (lower == "all") {
                s.all = true;
                list = List::None;
            } else if (lower == "shared") {
                s.shared = true;
                list = List::None;
            } else if (lower == "only") {
                list = List::Only;
            } else if (lower == "skip") {
                list = List::Skip;
            } else if (lower == "kinds" || lower == "kind") {
                list = List::Kinds;
            } else if (lower == "delay") {
                list = List::Delay;
            } else {
                uint64_t v = 0;
                if (list == List::Delay) {
                    const double seconds = std::atof(word.c_str());
                    if (seconds >= 0.0 && seconds <= 600.0 && (word[0] >= '0' && word[0] <= '9')) {
                        s.delayMs = static_cast<uint32_t>(seconds * 1000.0 + 0.5);
                    } else {
                        ++unknown;
                    }
                    list = List::None;
                } else if (list != List::None && ParseNumber(lower, &v)) {
                    if (list == List::Only) s.only.insert(v);
                    if (list == List::Skip) s.skip.insert(v);
                    if (list == List::Kinds) s.kinds.insert(static_cast<int32_t>(v));
                } else {
                    ++unknown;
                }
            }
        }
        if (list == List::Delay) list = List::None;
    }
    if (bad) *bad = unknown;
    return s;
}

// --- Which tasks to request -------------------------------------------------------------------

enum class Why {
    Request,      // Unavailable or Locked: requested Available
    Reoccupy,     // Complete, and the file says "all": requested Available (RISKY)
    InPlay,       // Available or Active: occupied already, left
    Freed,        // Complete: left (no "all")
    NoTask,       // no Occupied-kind mission
    Unreadable,   // its task could not be read
    Unknown,      // a state outside 0..4
    Shared,       // more than one location registers it
    NotOnly,      // not in "only"
    Skipped,      // in "skip"
    OtherKind,    // its location's kind is not in "kinds"
    SameAsOther,  // the same task is also the location's NotOccupied or replay mission
    Duplicate,    // already planned for another location
    Count,
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Request: return "requested Available";
        case Why::Reoccupy: return "re-occupied (all: RISKY)";
        case Why::InPlay: return "occupied already (Available or Active)";
        case Why::Freed: return "freed (Complete), left";
        case Why::NoTask: return "no Occupied-kind mission";
        case Why::Unreadable: return "unreadable";
        case Why::Unknown: return "state not understood";
        case Why::Shared: return "registered by more than one location";
        case Why::NotOnly: return "not in 'only'";
        case Why::Skipped: return "in 'skip'";
        case Why::OtherKind: return "kind not in 'kinds'";
        case Why::SameAsOther: return "also its NotOccupied or replay mission";
        case Why::Duplicate: return "another location's request already";
        default: return "?";
    }
}

struct Change {
    size_t location = 0;  // index into the locations
    uintptr_t task = 0;
    uint64_t id = 0;
    int32_t from = kUnread;
    Why why = Why::Request;
};

struct Plan {
    std::vector<Change> changes;  // the requests, each task once
    std::vector<Why> verdict;     // one per location
    int count[static_cast<int>(Why::Count)] = {};
};

// How many locations register each Occupied-kind task (by id). CNavPainting objects (0x117)
// are left out: a painting may share its place's mission.
inline std::map<uint64_t, int> SharedCounts(const std::vector<Location>& locations) {
    std::map<uint64_t, int> n;
    for (const Location& l : locations) {
        const Task& t = l.task[kOccupied];
        if (l.classId == 0x116 && t.set && t.read) ++n[t.id];
    }
    return n;
}

inline Plan PlanOccupation(const std::vector<Location>& locations, const Settings& s) {
    Plan plan;
    plan.verdict.resize(locations.size(), Why::NoTask);
    const std::map<uint64_t, int> shared = SharedCounts(locations);
    std::set<uint64_t> planned;
    for (size_t i = 0; i < locations.size(); ++i) {
        const Location& l = locations[i];
        const Task& t = l.task[kOccupied];
        Why why = Why::NoTask;
        if (!t.set) {
            why = Why::NoTask;
        } else if (!t.read || t.state == kUnread) {
            why = Why::Unreadable;
        } else if (!s.only.empty() && !s.only.count(t.id)) {
            why = Why::NotOnly;
        } else if (s.skip.count(t.id)) {
            why = Why::Skipped;
        } else if (!s.kinds.empty() && !s.kinds.count(l.kind)) {
            why = Why::OtherKind;
        } else if ((l.task[kNotOccupied].set && l.task[kNotOccupied].read &&
                    l.task[kNotOccupied].id == t.id) ||
                   (l.task[kReplay].set && l.task[kReplay].read && l.task[kReplay].id == t.id)) {
            why = Why::SameAsOther;
        } else if (!s.shared && shared.count(t.id) && shared.at(t.id) > 1) {
            why = Why::Shared;
        } else if (t.state == kUnavailable || t.state == kLocked) {
            why = Why::Request;
        } else if (t.state == kAvailable || t.state == kActive) {
            why = Why::InPlay;
        } else if (t.state == kComplete) {
            why = s.all ? Why::Reoccupy : Why::Freed;
        } else {
            why = Why::Unknown;
        }
        if ((why == Why::Request || why == Why::Reoccupy) && !planned.insert(t.id).second) {
            why = Why::Duplicate;
        }
        if (why == Why::Request || why == Why::Reoccupy) {
            Change c;
            c.location = i;
            c.task = t.ptr;
            c.id = t.id;
            c.from = t.state;
            c.why = why;
            plan.changes.push_back(c);
        }
        plan.verdict[i] = why;
        ++plan.count[static_cast<int>(why)];
    }
    return plan;
}

// --- When -------------------------------------------------------------------------------------

// Once per load: a new Jin (the hero object changes on every load), then the world ready and
// in play (the gameplay camera, not a menu or a cutscene) for `settleMs` without a break.
struct LoadWatch {
    uintptr_t jin = 0;
    bool armed = false;
    bool settling = false;
    uint64_t since = 0;
    uint32_t loads = 0;

    bool Update(uint64_t now, uintptr_t jinNow, bool ready, bool play, uint32_t settleMs) {
        if (jinNow != jin) {
            jin = jinNow;
            armed = jinNow != 0;
            settling = false;
        }
        if (!armed) return false;
        if (!ready || !play) {
            settling = false;
            return false;
        }
        if (!settling) {
            settling = true;
            since = now;
        }
        if (now - since < settleMs) return false;
        armed = false;
        settling = false;
        ++loads;
        return true;
    }
};

// A button combination held for `ms`: true once per hold.
struct Hold {
    bool down = false;
    bool fired = false;
    uint64_t since = 0;

    bool Update(bool held, uint64_t now, uint32_t ms) {
        if (!held) {
            down = false;
            fired = false;
            return false;
        }
        if (!down) {
            down = true;
            since = now;
        }
        if (fired || now - since < ms) return false;
        fired = true;
        return true;
    }
};

// A sane location: a kind in the table's range. The game side counts the others and stops
// trusting the layout when too many are wrong.
inline bool KindInRange(int32_t kind) { return kind >= 0 && kind < 0x30; }

// Too many unreadable or out-of-range locations: the layout is not this build's.
inline bool LayoutLooksWrong(int good, int bad) { return good + bad >= 8 && bad * 4 > good + bad; }

}  // namespace tsv::occupation
