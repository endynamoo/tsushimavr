#pragma once

// Who spawned each person near Jin (battlefield.txt `probe`, the "people" section of each pass;
// docs/NPC-SPAWN-TRACE.md). The goal (the owner, 2026-12-10): every living NPC near Jin traced
// to the game system that spawned it, so the mod can later take over every spawn.
//
// Two sources of evidence:
//   1. Pointers, read on the probe's own thread (BattlefieldDeadGame.cpp): the person's roster
//      member (a CRoster's list +0x220/+0x228, a member's person +0x70), the roster's encounter
//      (CEncounter/CDefendEncounter's rosters +0x2A0/+0x2A8), the mod's own members (the spawn
//      system's registry), and every systemic pool's live slots (their instance +8, place +0x20).
//      A link is "verified" only when one object holds the other's address; a live slot near the
//      person is a guess and is printed as one.
//   2. The stack at "add to the world" (+0x6984B0, every person and horse goes through it;
//      debug/AllFoes.h): while the probe is on, DebugTools.cpp's hook there unwinds the game's
//      stack (its own .pdata) and keeps the return addresses and the functions they are in, per
//      person, in AddLog below. A known spawner function on that stack names the system.
//
// Pure (no game or Windows code): the known functions, the add log, the owner's text and the
// summary line. Tested in tests/npc_trace_selftest.cpp.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace tsv::npctrace {

// --- The functions a spawn may pass through [static, build v1053.9.1110.1020] ------------------
// Matched against a frame's function start (RtlLookupFunctionEntry's BeginAddress), so a match
// is exact. Where they come from: IntroHorde.h (the roster), RE-NOTES "Open-world spawns" (the
// systemic manager), BATTLEFIELD-DEAD.md step B (the prefab instance).
struct KnownFn {
    uint32_t rva;
    const char* name;
    const char* system;  // "roster", "systemic", "instance"
};

inline constexpr KnownFn kKnown[] = {
    {0xB4A890, "CRoster start", "roster"},
    {0xB4AE80, "CRoster end", "roster"},
    {0xB93BC0, "spawn manager MakeMember", "roster"},
    {0xB93120, "spawn manager MaySpawn", "roster"},
    {0x945020, "roster member constructor", "roster"},
    {0x5F5970, "roster AddToList", "roster"},
    {0x9F9A30, "systemic manager tick", "systemic"},
    {0x9FA780, "systemic manager try-to-spawn", "systemic"},
    {0x9FA9F0, "systemic manager spawn", "systemic"},
    {0x9F9B30, "systemic manager place pick", "systemic"},
    {0x9FE250, "systemic manager requests", "systemic"},
    {0x9FE4A0, "systemic manager state run", "systemic"},
    {0x9FE990, "systemic manager state step", "systemic"},
    {0x9FC8F0, "systemic manager state set", "systemic"},
    {0x9F82F0, "systemic pool picker", "systemic"},
    {0x9FDA30, "systemic pool after cooldown", "systemic"},
    {0x5A3760, "prefab instance (by kind)", "instance"},
    {0x5A3AB0, "instance made", "instance"},
};
inline constexpr int kKnownCount = static_cast<int>(sizeof(kKnown) / sizeof(kKnown[0]));

inline const KnownFn* Known(uint32_t fnRva) {
    for (const KnownFn& k : kKnown) {
        if (k.rva == fnRva) return &k;
    }
    return nullptr;
}

// --- The add log (written by the add-to-world hook, any game thread; read by the probe) --------

inline constexpr int kFrames = 10;

struct Added {
    uintptr_t person = 0;
    uint64_t tickMs = 0;
    int frames = 0;
    uint32_t ret[kFrames] = {};  // return addresses (RVA into the game; 0 outside it)
    uint32_t fn[kFrames] = {};   // the function each is in (RVA of its start; 0 not found)
};

// Fixed size, lock-free: one writer at a time per slot in practice (a slot is reused only after
// kSize more adds). A reader takes a slot only if its person reads the same before and after.
class AddLog {
public:
    static constexpr int kSize = 2048;

    void Note(const Added& a) {
        if (!a.person) return;
        const uint32_t i = next_.fetch_add(1, std::memory_order_relaxed) % kSize;
        Slot& s = slots_[i];
        s.person.store(0, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        s.tick.store(a.tickMs, std::memory_order_relaxed);
        const int n = a.frames < 0 ? 0 : (a.frames > kFrames ? kFrames : a.frames);
        s.frames.store(n, std::memory_order_relaxed);
        for (int f = 0; f < kFrames; ++f) {
            s.ret[f].store(f < n ? a.ret[f] : 0, std::memory_order_relaxed);
            s.fn[f].store(f < n ? a.fn[f] : 0, std::memory_order_relaxed);
        }
        s.person.store(a.person, std::memory_order_release);
        total_.fetch_add(1, std::memory_order_relaxed);
    }

    // The newest record of `person` (its address may be reused: the newest is the one alive).
    bool Find(uintptr_t person, Added* out) const {
        if (!person) return false;
        bool found = false;
        for (const Slot& s : slots_) {
            if (s.person.load(std::memory_order_acquire) != person) continue;
            Added a;
            a.person = person;
            a.tickMs = s.tick.load(std::memory_order_relaxed);
            a.frames = s.frames.load(std::memory_order_relaxed);
            for (int f = 0; f < kFrames; ++f) {
                a.ret[f] = s.ret[f].load(std::memory_order_relaxed);
                a.fn[f] = s.fn[f].load(std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (s.person.load(std::memory_order_relaxed) != person) continue;  // rewritten meanwhile
            if (!found || a.tickMs >= out->tickMs) *out = a;
            found = true;
        }
        return found;
    }

    uint64_t Total() const { return total_.load(std::memory_order_relaxed); }

private:
    struct Slot {
        std::atomic<uintptr_t> person{0};
        std::atomic<uint64_t> tick{0};
        std::atomic<int> frames{0};
        std::atomic<uint32_t> ret[kFrames] = {};
        std::atomic<uint32_t> fn[kFrames] = {};
    };
    Slot slots_[kSize];
    std::atomic<uint32_t> next_{0};
    std::atomic<uint64_t> total_{0};
};

// The first known function on the stack (the nearest the add), or nullptr.
inline const KnownFn* FirstKnown(const Added& a) {
    for (int f = 0; f < a.frames && f < kFrames; ++f) {
        if (const KnownFn* k = Known(a.fn[f])) return k;
    }
    return nullptr;
}

// "+0x9FAB12 in +0x9FA9F0 systemic manager spawn <- +0x6A0011 in +0x69FF00 <- ...".
inline std::string StackText(const Added& a) {
    std::string out;
    char b[128];
    for (int f = 0; f < a.frames && f < kFrames; ++f) {
        const KnownFn* k = Known(a.fn[f]);
        if (a.fn[f]) {
            std::snprintf(b, sizeof(b), "%s+0x%X in +0x%X%s%s", f ? " <- " : "", a.ret[f], a.fn[f],
                          k ? " " : "", k ? k->name : "");
        } else {
            std::snprintf(b, sizeof(b), "%s+0x%X", f ? " <- " : "", a.ret[f]);
        }
        out += b;
    }
    return out.empty() ? std::string("(no frames)") : out;
}

// --- The owner ---------------------------------------------------------------------------------

// What a pass found for one person, strongest first.
struct Links {
    bool modMade = false;           // the spawn system's registry has its person
    const char* modCaller = "";     // its caller ("" not known)
    uintptr_t roster = 0;           // its roster (verified: the roster's list holds its member)
    uintptr_t member = 0;
    int memberIndex = -1;
    int memberCount = 0;
    uint16_t taskWord = 0xFFFF;     // roster+0xD8
    bool rosterFromHooks = false;   // found by the horde's tracked rosters, not the registry walk
    uintptr_t encounter = 0;        // the encounter whose rosters list holds that roster
    uint32_t encounterClass = 0;
    int alarm = -100;
    // A systemic pool: verified (a pointer between its live slot's instance and the person, the
    // roster or the encounter) or guessed (its live slot within kPoolNearCm).
    int pool = -1;
    uint64_t poolName = 0;
    std::string poolKinds;          // "Japanese, JapaneseTertiary"
    bool poolVerified = false;
    std::string poolHow;            // "roster+0x1A8 == slot instance" / "slot 9 m away"
    // The systemic manager's list of live objects (manager+0x248): verified by a pointer only.
    int liveSystemic = -1;
    std::string liveHow;
    // The add-to-world stack.
    bool added = false;
    std::string addedBy;            // a known function's system and name, or ""
};

inline constexpr float kPoolNearCm = 6000.0f;  // the groups' own test (MoreEnemies.h kSlotNearCm)

// The owner in a few words, for the summary: "mod overrun", "pool 3 Japanese", "encounter",
// "roster", "added by systemic", "owner unknown". Guesses carry a "?".
inline std::string OwnerKey(const Links& l) {
    if (l.modMade) return std::string("mod ") + (l.modCaller && *l.modCaller ? l.modCaller : "?");
    char b[96];
    if (l.pool >= 0 && l.poolVerified) {
        std::snprintf(b, sizeof(b), "pool %d %s", l.pool, l.poolKinds.c_str());
        return b;
    }
    if (l.liveSystemic >= 0) return "systemic object";
    if (l.encounter) return "encounter";
    if (l.roster) return "roster (no encounter)";
    if (l.pool >= 0) {
        std::snprintf(b, sizeof(b), "pool %d %s?", l.pool, l.poolKinds.c_str());
        return b;
    }
    if (!l.addedBy.empty()) return "added by " + l.addedBy;
    return "owner unknown";
}

// The owner's line(s) for the probe file.
inline std::string OwnerText(const Links& l) {
    std::string out;
    char b[400];
    if (l.modMade) {
        std::snprintf(b, sizeof(b), "    owner: the MOD (spawn system, caller %s) [verified: its registry]\n",
                      l.modCaller && *l.modCaller ? l.modCaller : "?");
        out += b;
    }
    if (l.roster) {
        std::snprintf(b, sizeof(b),
                      "    roster 0x%016llX, member %d of %d (0x%016llX), task word 0x%04X [verified: %s]\n",
                      static_cast<unsigned long long>(l.roster), l.memberIndex, l.memberCount,
                      static_cast<unsigned long long>(l.member), static_cast<unsigned>(l.taskWord),
                      l.rosterFromHooks ? "the roster's list, found by the horde's roster hooks"
                                        : "the roster's list, found by the registry walk");
        out += b;
    }
    if (l.encounter) {
        std::snprintf(b, sizeof(b), "    encounter 0x%016llX (class 0x%X), alarm %d [verified: its rosters list]\n",
                      static_cast<unsigned long long>(l.encounter), l.encounterClass, l.alarm);
        out += b;
    } else if (l.roster) {
        out += "    encounter: none lists this roster (a story/script roster, or one the walk missed)\n";
    }
    if (l.pool >= 0) {
        std::snprintf(b, sizeof(b), "    systemic pool %d (name %016llX, %s) [%s: %s]\n", l.pool,
                      static_cast<unsigned long long>(l.poolName), l.poolKinds.c_str(),
                      l.poolVerified ? "verified" : "GUESSED", l.poolHow.c_str());
        out += b;
    }
    if (l.liveSystemic >= 0) {
        std::snprintf(b, sizeof(b), "    systemic manager's live object %d [verified: %s]\n", l.liveSystemic,
                      l.liveHow.c_str());
        out += b;
    }
    if (!l.modMade && !l.roster && !l.encounter && l.pool < 0 && l.liveSystemic < 0) {
        out += "    owner: unknown (no roster holds it, no encounter, not the mod's, no pool slot near)\n";
    }
    return out;
}

// --- The summary line (tsushimavr.log, one a pass) ---------------------------------------------

// "people near Jin (40 m): 2 alive (1 pool 3 Japanese?, 1 owner unknown), 8 dead".
inline std::string SummaryLine(const std::vector<std::string>& aliveOwners, int dead, float radiusM) {
    std::vector<std::pair<std::string, int>> counts;
    for (const std::string& k : aliveOwners) {
        auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& c) { return c.first == k; });
        if (it == counts.end()) counts.push_back({k, 1});
        else ++it->second;
    }
    std::stable_sort(counts.begin(), counts.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    char b[96];
    std::snprintf(b, sizeof(b), "people near Jin (%.0f m): %d alive", radiusM, static_cast<int>(aliveOwners.size()));
    std::string out = b;
    for (size_t i = 0; i < counts.size(); ++i) {
        out += i ? ", " : " (";
        out += std::to_string(counts[i].second) + " " + counts[i].first;
    }
    if (!counts.empty()) out += ")";
    out += ", " + std::to_string(dead) + " dead";
    return out;
}

// Whether a 64-bit word is one of the addresses (a sorted list).
inline bool Holds(const std::vector<uintptr_t>& sorted, uintptr_t v) {
    return v && std::binary_search(sorted.begin(), sorted.end(), v);
}

// The first offset (a multiple of 8, below words*8) at which `words` holds `target`, or -1.
inline int OffsetOf(const uint64_t* words, int count, uintptr_t target) {
    if (!words || !target) return -1;
    for (int i = 0; i < count; ++i) {
        if (words[i] == target) return i * 8;
    }
    return -1;
}

}  // namespace tsv::npctrace
