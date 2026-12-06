#include "game/EnemyDodge.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::enemydodge {
namespace {

// All addresses are of game build v1053.9.1110.1020 (Steam 26564530); the old build
// v1053.9.0623.1807's in brackets. Static RE of 2026-12-03 (RE-NOTES "Enemy evades").
struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
// The melee behaviour node's reaction update, +0xA87C00 [+0xA87710]. The node's update
// +0xA80DA0 [+0xA808B0] calls it every frame (+0xA8117E), right after +0xA88A80 [+0xA88590]
// refreshed the node's evade set; rcx is the node. When an incoming attack's time comes, it
// plays an evade rule with EvadeToward (+0xA8854A). Hooked at its entry: an evade we were
// asked for is fired there, on the game's own thread, as the game fires its own.
constexpr Code kReactions{0xA87C00, {0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x56, 0x49, 0x8D, 0xAB, 0x78, 0xF4, 0xFF}};
// EvadeToward(node, gadget, key, key2, yaw, tolerance) +0xA7AF40 [+0xA7AA50]: asks the
// person's navigation (+0x8874C0 on comp +0x3E0) for a target spec in the direction `yaw`
// (radians, atan2 of the world y and x), and if the spec lies within `tolerance` of it plays
// the ability `key` of `gadget` towards it: +0xA7B0D0 [+0xA7ABE0] -> +0x873320 [+0x872EB0]
// (gadget, {key}, 1, reason 0x75, spec, -1), as a solo move of his own (states 0..5). True if
// it started. Of the node it reads only +0x38 (the person) (+0xA7AFA9, +0xA7B0E4).
constexpr Code kEvadeToward{0xA7AF40, {0x40, 0x53, 0x55, 0x57, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00, 0x0F}};
// Position(entity, out): the entity's place (16 bytes), +0x93C070 [+0x93BBF0].
constexpr Code kPosition{0x93C070, {0x4C, 0x8B, 0x41, 0x38, 0x48, 0x8B, 0xC2, 0x4D, 0x85, 0xC0, 0x74, 0x5F}};

// The melee behaviour node (as +0xA87C00 reads it).
constexpr uintptr_t kNodePerson = 0x38;
constexpr uintptr_t kNodeGadget = 0x148;    // his melee weapon (+0xA884D2)
constexpr uintptr_t kNodeEvadeSet = 0x320;  // the evade set +0xA88A80 chose, or 0 (+0xA88C7A)
constexpr uintptr_t kNodeRules = 0x328;     // entries of 0x40, count at +0x330
constexpr uintptr_t kNodeRuleCount = 0x330;
constexpr uintptr_t kRuleSize = 0x40;
constexpr uintptr_t kRuleType = 0x34;       // 0: +0xA85000's, 1: the evade set (+0xA88A80), 2: +0xA85770's
constexpr int kMostRules = 64;
// A rule's row in the node's data (entry +0; rows of 0x60 at [[node+0x28]+0x80]).
constexpr uintptr_t kRowAngles = 0x20;      // float*, count at +0x28: directions from "away"
constexpr uintptr_t kRowAngleCount = 0x28;
constexpr uintptr_t kRowKey = 0x38;         // the evade's ability key on his gadget
constexpr uintptr_t kRowKey2 = 0x40;        // passed on (+0x878E50: his move's target kind)
constexpr uintptr_t kRowTolerance = 0x54;   // radians
constexpr uintptr_t kRowBothSides = 0x5C;   // byte: try each angle mirrored too
constexpr int kMostAngles = 16;
constexpr uintptr_t kArchetype = 0x3E84;    // person: his class
constexpr int kMostFoes = 64;
constexpr int kMostPending = 8;
constexpr uint64_t kPendingMs = 300;        // a request his node does not run within is dropped

using EvadeTowardFn = bool (*)(uintptr_t node, uintptr_t gadget, uint64_t key, uint64_t key2,
                               float yaw, float tolerance);
using PositionFn = const float* (*)(uintptr_t entity, float* out);

uintptr_t g_base = 0;
bool g_ready = false;
safetyhook::MidHook g_hook;
std::atomic<bool> g_on{false};
std::atomic<float> g_chance{0.6f};
std::atomic<int> g_cooldown{1500};
std::atomic<int> g_ruleType{1};

std::mutex g_lock;
struct Foe {
    uintptr_t person = 0;
    uint64_t last = 0;  // GetTickCount64 of his last evade of ours
};
Foe g_foes[kMostFoes];
// Why an evade did not start in a node update. Bouts 95 to 98 (2026-12-03): 69 asked, none
// played, and no "dodge: class" line in any of 41 logs, so Evade never got past the node's
// list: +0xA87C00 starts with `cmp dword [rcx+0x330], 0; je` (static, build 1110.1020), and
// that list (entries of 0x40) holds the reactions the node can play now. +0xA88A80 fills it
// with an evade set (type 1, the set at node +0x320) only when the node's data has one for his
// class and stance. The old line ("busy, no room, or no evade set") did not say which.
enum class Why { None, NoList, Empty, NoRule, NoRoom, NoPlace };
const char* WhyText(Why why) {
    switch (why) {
        case Why::None: return "no update of his node read";
        case Why::NoList: return "his node could not be read";
        case Why::Empty: return "his node had no reactions at all (its list was empty)";
        case Why::NoRule: return "his node had reactions, none of the rule type asked for";
        case Why::NoRoom: return "no direction had room";
        case Why::NoPlace: return "his place or Jin's could not be read";
    }
    return "?";
}

struct Pending {
    uintptr_t person = 0;
    uintptr_t jin = 0;
    uint64_t tick = 0;
    // Tried again in each update of his node until it plays or kPendingMs runs out: the
    // node's list may fill a frame or two after the swing was told.
    int updates = 0;
    Why why = Why::None;
    int count = 0;      // the node's reactions, last seen
    int rules = 0;      // of them, of the rule type asked for
    int directions = 0; // tried, in all
    uintptr_t set = 0;  // the node's evade set (+0x320), last seen, or 0
};
Pending g_pending[kMostPending];
std::atomic<int> g_pendingCount{0};
uint32_t g_seed = 0x9E3779B9u;
bool g_classSeen[256] = {};

float Roll() {
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    // 24 random bits in [0, 1). (The port to 1110.1020 shifted these two constants by
    // +0x12EA0 as if they were addresses: 0x1012E9F / 0x1012EA0 gave ~0.005 or ~0.996.)
    return static_cast<float>(g_seed & 0xFFFFFF) / static_cast<float>(0x1000000);
}

bool Read(uintptr_t address, void* out, size_t size) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool Place(uintptr_t entity, float out[4]) {
    __try {
        alignas(16) float place[4] = {};
        const float* at = reinterpret_cast<PositionFn>(g_base + kPosition.offset)(entity, place);
        std::memcpy(out, at ? at : place, sizeof(place));
        return std::isfinite(out[0]) && std::isfinite(out[1]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool EvadeToward(uintptr_t node, uintptr_t gadget, uint64_t key, uint64_t key2, float yaw,
                 float tolerance) {
    __try {
        return reinterpret_cast<EvadeTowardFn>(g_base + kEvadeToward.offset)(node, gadget, key, key2,
                                                                             yaw, tolerance);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Row {
    uint64_t key = 0;
    uint64_t key2 = 0;
    float angles[kMostAngles] = {};
    int angleCount = 0;
    float tolerance = 0.0f;
    bool bothSides = false;
};
bool ReadRow(uintptr_t row, Row* r) {
    uintptr_t angles = 0;
    uint8_t both = 0;
    if (!ReadValue(row + kRowKey, &r->key) || !ReadValue(row + kRowKey2, &r->key2) ||
        !ReadValue(row + kRowAngles, &angles) || !ReadValue(row + kRowAngleCount, &r->angleCount) ||
        !ReadValue(row + kRowTolerance, &r->tolerance) || !ReadValue(row + kRowBothSides, &both) ||
        !angles || r->angleCount <= 0 || r->angleCount > kMostAngles ||
        !std::isfinite(r->tolerance) || r->tolerance <= 0.0f ||
        !Read(angles, r->angles, sizeof(float) * static_cast<size_t>(r->angleCount))) {
        return false;
    }
    for (int i = 0; i < r->angleCount; ++i) {
        if (!std::isfinite(r->angles[i])) {
            return false;
        }
    }
    r->bothSides = both != 0;
    return true;
}

// Once per class: what his node offers, for the next RE session.
void Describe(uintptr_t person, uintptr_t entries, int count) {
    int archetype = -1;
    if (!ReadValue(person + kArchetype, &archetype) || archetype < 0 || archetype >= 256 ||
        g_classSeen[archetype]) {
        return;
    }
    g_classSeen[archetype] = true;
    int types[3] = {};
    for (int i = 0; i < count; ++i) {
        int type = -1;
        if (ReadValue(entries + i * kRuleSize + kRuleType, &type) && type >= 0 && type < 3) {
            ++types[type];
        }
    }
    Log("dodge: class %d: %d reaction rules (type 0: %d, evade set: %d, type 2: %d)", archetype,
        count, types[0], types[1], types[2]);
    for (int i = 0; i < count; ++i) {
        int type = -1;
        uintptr_t row = 0;
        Row r;
        if (!ReadValue(entries + i * kRuleSize + kRuleType, &type) ||
            !ReadValue(entries + i * kRuleSize, &row) || !row || !ReadRow(row, &r)) {
            continue;
        }
        Log("dodge: class %d rule %d type %d: key %016llX, key2 %016llX, %d angle(s) from %.2f, "
            "tolerance %.2f%s",
            archetype, i, type, static_cast<unsigned long long>(r.key),
            static_cast<unsigned long long>(r.key2), r.angleCount, r.angles[0], r.tolerance,
            r.bothSides ? ", both sides" : "");
    }
}

// As +0xA88401..+0xA88570 does for a rule whose time came: from "away from the attacker",
// each of the row's angles (mirrored in a random order when the row says so) until one
// direction has room and the evade starts.
bool Evade(uintptr_t node, uintptr_t person, uintptr_t jin, int* rules, int* tries, Why* why,
           int* listed, uintptr_t* set) {
    uintptr_t entries = 0, gadget = 0;
    int count = 0;
    *why = Why::NoList;
    if (!ReadValue(node + kNodeRuleCount, &count) || !ReadValue(node + kNodeEvadeSet, set)) {
        return false;
    }
    *listed = count;
    if (count == 0) {
        *why = Why::Empty;  // the game's own reaction update returns at once too
        return false;
    }
    if (!ReadValue(node + kNodeRules, &entries) || !ReadValue(node + kNodeGadget, &gadget) ||
        !entries || !gadget || count < 0 || count > kMostRules) {
        return false;
    }
    Describe(person, entries, count);
    float me[4] = {}, him[4] = {};
    if (!Place(person, me) || !Place(jin, him)) {
        *why = Why::NoPlace;
        return false;
    }
    *why = Why::NoRule;
    const float away = std::atan2(me[1] - him[1], me[0] - him[0]);
    const int wanted = g_ruleType.load(std::memory_order_relaxed);
    for (int i = 0; i < count; ++i) {
        const uintptr_t entry = entries + static_cast<uintptr_t>(i) * kRuleSize;
        int type = -1;
        uintptr_t row = 0;
        Row r;
        if (!ReadValue(entry + kRuleType, &type) || type != wanted || !ReadValue(entry, &row) ||
            !row || !ReadRow(row, &r)) {
            continue;
        }
        ++*rules;
        // Which mirror first: by the clock (Roll's seed belongs to OnSwing's lock).
        const float first = (GetTickCount64() / 16) % 2 ? 1.0f : -1.0f;
        for (int a = 0; a < r.angleCount; ++a) {
            for (int s = 0; s < (r.bothSides ? 2 : 1); ++s) {
                const float side = r.bothSides ? (s == 0 ? first : -first) : 1.0f;
                ++*tries;
                if (EvadeToward(node, gadget, r.key, r.key2, away + r.angles[a] * side,
                                r.tolerance)) {
                    static int logged = 0;
                    if (logged++ < 80) {
                        Log("dodge: %llX evades (rule %d, key %016llX, %.2f rad from away)",
                            static_cast<unsigned long long>(person), i,
                            static_cast<unsigned long long>(r.key), r.angles[a] * side);
                    }
                    return true;
                }
            }
        }
    }
    if (*rules > 0) {
        *why = Why::NoRoom;
    }
    return false;
}

Foe* Slot(uintptr_t person) {
    Foe* empty = nullptr;
    Foe* oldest = &g_foes[0];
    for (auto& f : g_foes) {
        if (f.person == person) {
            return &f;
        }
        if (!f.person && !empty) {
            empty = &f;
        }
        if (f.last < oldest->last) {
            oldest = &f;
        }
    }
    Foe* slot = empty ? empty : oldest;
    *slot = Foe{};
    slot->person = person;
    return slot;
}

std::atomic<NodeWatcher> g_watcher{nullptr};

// The node's reaction update, at its entry (rcx: the node).
void OnReactions(SafetyHookContext& ctx) {
    if (const NodeWatcher watcher = g_watcher.load(std::memory_order_relaxed)) {
        watcher(ctx.rcx);
    }
    if (g_pendingCount.load(std::memory_order_relaxed) == 0) {
        return;
    }
    const uintptr_t node = ctx.rcx;
    uintptr_t person = 0, jin = 0;
    if (!ReadValue(node + kNodePerson, &person) || !person) {
        return;
    }
    const uint64_t tick = GetTickCount64();
    {
        std::lock_guard lock(g_lock);
        for (auto& p : g_pending) {
            if (!p.person) {
                continue;
            }
            if (tick - p.tick > kPendingMs) {
                static int logged = 0;
                if (logged++ < 80) {
                    if (p.updates == 0) {
                        Log("dodge: %llX: no melee reaction update of his within %llu ms (not in "
                            "melee?)",
                            static_cast<unsigned long long>(p.person),
                            static_cast<unsigned long long>(kPendingMs));
                    } else {
                        Log("dodge: %llX did not evade in %llu ms (%d update(s) of his node): %s; "
                            "%d reaction(s), %d rule(s) of type %d, %d direction(s) tried; evade "
                            "set %s",
                            static_cast<unsigned long long>(p.person),
                            static_cast<unsigned long long>(kPendingMs), p.updates, WhyText(p.why),
                            p.count, p.rules, g_ruleType.load(), p.directions,
                            p.set ? "chosen" : "none");
                    }
                }
                p = Pending{};
                g_pendingCount.fetch_sub(1);
                continue;
            }
            if (p.person == person) {
                jin = p.jin;
            }
        }
    }
    if (!jin) {
        return;
    }
    int rules = 0, tries = 0, listed = 0;
    Why why = Why::None;
    uintptr_t set = 0;
    const bool evaded = Evade(node, person, jin, &rules, &tries, &why, &listed, &set);
    std::lock_guard lock(g_lock);
    Pending* mine = nullptr;
    for (auto& p : g_pending) {
        if (p.person == person) {
            mine = &p;
        }
    }
    if (evaded) {
        Slot(person)->last = tick;
        if (mine) {
            *mine = Pending{};
            g_pendingCount.fetch_sub(1);
        }
    } else if (mine) {
        // Kept: tried again in his next update, until kPendingMs.
        ++mine->updates;
        mine->why = why;
        mine->count = listed;
        mine->rules = rules;
        mine->directions += tries;
        mine->set = set;
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const auto same = [base](const Code& c) {
        return std::memcmp(reinterpret_cast<const void*>(base + c.offset), c.bytes, sizeof(c.bytes)) == 0;
    };
    if (same(kReactions) && same(kEvadeToward) && same(kPosition)) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kReactions.offset), &OnReactions);
    }
    g_ready = static_cast<bool>(g_hook);
    Log("dodge: the game's evade code %s",
        g_ready ? "found" : "NOT as expected: enemy_dodge.txt does nothing");
}

void Remove() {
    g_ready = false;
    g_hook = {};
}

void Set(bool on, float chance, int cooldownMs, int ruleType) {
    chance = chance < 0.0f ? 0.0f : (chance > 1.0f ? 1.0f : chance);
    cooldownMs = cooldownMs < 0 ? 0 : cooldownMs;
    // 1 the evade set (also the old 4 or 5), or 0. Not 2: those rules play on another gadget
    // (+0xA884BE: +0xB16A40(comp, 0x3A)), which this class does not look up.
    ruleType = ruleType == 0 ? 0 : 1;
    const bool was = g_on.exchange(on);
    const bool changed = g_chance.exchange(chance) != chance ||
                         g_cooldown.exchange(cooldownMs) != cooldownMs ||
                         g_ruleType.exchange(ruleType) != ruleType;
    if (was != on || (on && changed)) {
        Log("dodge: enemy_dodge.txt: %s (chance %.2f a swing, cooldown %d ms an enemy, rules of "
            "type %d)",
            on ? "ON" : "off", chance, cooldownMs, ruleType);
    }
}

bool On() { return g_on.load(std::memory_order_relaxed) && g_ready; }

void SetNodeWatcher(NodeWatcher watcher) { g_watcher.store(watcher); }
bool NodeWatchReady() { return g_ready; }

bool OnSwing(uintptr_t foe, uintptr_t /*holder*/, uintptr_t jin, int /*kind*/) {
    if (!On() || !foe || !jin) {
        return false;
    }
    std::lock_guard lock(g_lock);
    const uint64_t tick = GetTickCount64();
    if (tick - Slot(foe)->last < static_cast<uint64_t>(g_cooldown.load())) {
        return false;
    }
    if (Roll() >= g_chance.load()) {
        return false;
    }
    Pending* slot = &g_pending[0];
    for (auto& p : g_pending) {
        if (p.person == foe) {
            slot = &p;
            break;
        }
        if (!p.person || p.tick < slot->tick) {
            slot = &p;
        }
    }
    if (!slot->person) {
        g_pendingCount.fetch_add(1);
    }
    *slot = Pending{foe, jin, tick};
    static int logged = 0;
    if (logged++ < 80) {
        Log("dodge: %llX is asked to evade (his melee reaction update fires it)",
            static_cast<unsigned long long>(foe));
    }
    return true;
}

}  // namespace tsv::enemydodge
