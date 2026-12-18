#include "game/EnemyDodge.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>
#include <intrin.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>

#include <safetyhook.hpp>

#include "game/KanashibariGame.h"
#include "common/Log.h"
#include "feature/Feature.h"
#include "game/BrutePressGame.h"
#include "game/EnemyAIReactGame.h"
#include "game/EnemySidestep.h"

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

// The sidestep (EnemySidestep.h): the game's own dodge through his AI movement controller.
struct Check {
    const char* name;
    uintptr_t offset;
    uint8_t size;
    uint8_t bytes[24];
};
// Addresses of build v1053.9.1110.1020 (old v1053.9.0623.1807 in brackets), from a
// clean-room spec, each checked here by its bytes and by the game's own dodge step calling
// them in this order (static, 2026-12-06; RE-NOTES "Enemy sidesteps").
// FindComponent(list, class) +0x88BF90 [+0x88BB20]: walks list +0x50, +0x50, ... and returns
// the component whose vtable +0x20 gives `class`. The game calls it with [person + 0x9C0]
// and 0x21D for the AI movement controller (25 places, e.g. +0x691804).
constexpr Check kFindComponent{"FindComponent", 0x88BF90, 16, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x59, 0x50, 0x8B, 0xFA}};
// MovementOfKind(ctrl, kind) +0xB59050 [+0xB58B60]: his movement entry of that kind
// ([ctrl + 0x38] is the person; his +0x16C0 has the set), or 0. Kind 7: the dodge.
constexpr Check kMovementOfKind{"MovementOfKind", 0xB59050, 19, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x8B, 0xDA, 0x48, 0x8B, 0x49, 0x38}};
// Request(ctrl, movement, 1) +0xB5A320 [+0xB59E30]: stores the movement at ctrl +0x160, builds
// its actions into ctrl +0x170 (ten slots) and, unless the third argument is 1, starts them.
// His AI calls it for every movement (42 places), so it is also where his other requests
// wait while his dodge runs (the hold).
constexpr Check kRequest{"Request", 0xB5A320, 17, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0x91, 0x60, 0x01, 0x00, 0x00}};
// Prepare(ctrl, slot) +0xB5A790 [+0xB5A2A0]: readies the action in slot (+0x170 + 8 * slot).
constexpr Check kPrepare{"Prepare", 0xB5A790, 15, {0x48, 0x83, 0xEC, 0x78, 0x48, 0x63, 0xC2, 0x4C, 0x8B, 0x94, 0xC1, 0x70, 0x01, 0x00, 0x00}};
// Aim(action, &way, &options, 0, &out float, &out place) +0xA2CCB0 [+0xA2C7C0]: turns a
// moving action toward `way`, a world direction (16 bytes, aligned) that +0xA2F010 takes into
// his own frame (rotation only) and scales by the action's reach (its definition +0xE0 and
// +0xF0), so a unit vector asks for the action's full reach that way.
constexpr Check kAim{"Aim", 0xA2CCB0, 14, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00}};
// Start(ctrl) +0xB5A870 [+0xB5A380]: starts every action in his ten slots.
constexpr Check kStart{"Start", 0xB5A870, 24, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0xBB, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8D, 0xB9, 0x70}};
// The game's own dodge step, +0xAA0250 (vtable +0x122DF18 slot 2; built by
// +0xA8DAD0 as a step of class 10, kind 7): `mov rcx, [rbx+0x10]; mov edx, 7; call` the
// lookup at +0xAA02DC, then the request, prepare, the class test (0x13E or 0x13F), aim and
// start at these places. If the game still does exactly this, so may the mod.
constexpr Check kDodgeStep{"DodgeStep", 0xAA02DC, 10, {0x48, 0x8B, 0x4B, 0x10, 0xBA, 0x07, 0x00, 0x00, 0x00, 0xE8}};
constexpr Check kDodgeClassTest{"DodgeClassTest", 0xAA032B, 9, {0x05, 0xC2, 0xFE, 0xFF, 0xFF, 0x83, 0xF8, 0x01, 0x77}};
// Where that step's request returns to: a request from here is the game's own dodge (the tally's).
constexpr uintptr_t kDodgeStepRequested = 0xAA0307;
// A place that finds the controller: mov rcx, [rcx+0x9C0] ... mov edx, 0x21D; call.
constexpr Check kFindsController{"FindsController", 0x691804, 18, {0x48, 0x8B, 0x89, 0xC0, 0x09, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x1B, 0xBA, 0x1D, 0x02, 0x00, 0x00, 0xE8}};
struct CallSite {
    uintptr_t call;    // an E8 call in the game's dodge step
    uintptr_t target;  // where it must go
};
constexpr CallSite kDodgeCalls[] = {
    {0xAA02E5, 0xB59050}, {0xAA0302, 0xB5A320}, {0xAA030D, 0xB5A790},
    {0xAA0370, 0xA2CCB0}, {0xAA0379, 0xB5A870}, {0x691815, 0x88BF90},
};
constexpr uintptr_t kPersonComponents = 0x9C0;  // the list FindComponent walks
constexpr int kControllerClass = 0x21D;
constexpr uintptr_t kControllerPerson = 0x38;
constexpr uintptr_t kControllerAction = 0x170;  // slot 0: the action his movement plays
constexpr int kDodgeKind = 7;
constexpr int kAimedClassFirst = 0x13E;         // actions that can be aimed: 0x13E, 0x13F
constexpr uintptr_t kPersonComp = 0x9C8;        // his melee component
constexpr uintptr_t kCompMoveState = 0x500;     // -1: not attacking
constexpr uintptr_t kCompPairState = 0x10B0;    // -1: in no reaction
constexpr uintptr_t kPersonDead = 0x3DFC;
constexpr uintptr_t kPersonFront = 0x150;       // his matrix's first row: his front
constexpr uintptr_t kPersonPlace = 0x180;

using FindComponentFn = uintptr_t (*)(uintptr_t list, int cls);
using MovementOfKindFn = uintptr_t (*)(uintptr_t ctrl, int kind);
using RequestFn = uintptr_t (*)(uintptr_t ctrl, uintptr_t movement, int dontStart);
using PrepareFn = void (*)(uintptr_t ctrl, int slot);
using AimFn = void (*)(uintptr_t action, const float* way, const void* options, uintptr_t zero,
                       float* outFloat, float* outPlace);
using StartFn = void (*)(uintptr_t ctrl);
using ClassFn = int (*)(uintptr_t object);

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
std::atomic<bool> g_sidestepOn{true};
bool g_stepReady = false;
safetyhook::InlineHook g_requestHook;
std::mutex g_holdLock;
sidestep::Holds g_holds;
std::atomic<int> g_holdCount{0};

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
enum class Why { None, NoList, Empty, NoRule, NoRoom, NoPlace, Bound };
const char* WhyText(Why why) {
    switch (why) {
        case Why::None: return "no update of his node read";
        case Why::NoList: return "his node could not be read";
        case Why::Empty: return "his node had no reactions at all (its list was empty)";
        case Why::NoRule: return "his node had reactions, none of the rule type asked for";
        case Why::NoRoom: return "no direction had room";
        case Why::NoPlace: return "his place or Jin's could not be read";
        case Why::Bound: return "he is bound in Kanashibari's realm (no dodge)";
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
    bool step = false;  // a sidestep first (EnemySidestep.h)
    float way[2] = {};  // its direction, x and y
    float degrees = 0;  // from straight back (away from Jin), for the log
};
Pending g_pending[kMostPending];
std::atomic<int> g_pendingCount{0};
uint32_t g_seed = 0x9E3779B9u;
brutepress::Shares g_shares;  // g_lock: each kind's share of the chance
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
    if (kanashibari::IsBound(person)) {  // a statue in the realm: no dodge
        *why = Why::Bound;
        return false;
    }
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

// The sidestep (EnemySidestep.h). Every call into the game is guarded: a fault reads as "did
// not play", and the evade rules are tried instead, as before.
uintptr_t FindController(uintptr_t person) {
    uintptr_t list = 0;
    if (!ReadValue(person + kPersonComponents, &list) || list < 0x10000) {
        return 0;
    }
    const auto find = reinterpret_cast<FindComponentFn>(g_base + kFindComponent.offset);
    __try {
        return find(list, kControllerClass);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uintptr_t DodgeMovement(uintptr_t ctrl) {
    const auto movementOfKind = reinterpret_cast<MovementOfKindFn>(g_base + kMovementOfKind.offset);
    __try {
        return movementOfKind(ctrl, kDodgeKind);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

struct Played {
    uintptr_t action = 0;  // his controller's +0x170 after the request
    int actionClass = -1;
    bool aimed = false;
    float aimFloat = 0.0f;  // what the aim gave back (the step keeps it at +0xD0)
    float aimPlace[4] = {};  // and its vector (the step's +0xE0)
    // enemy_react.txt dodge_cm (EnemyAIReact.h ReachCm, Stretch): the action's reach the asked way
    // (cm, 0 not read) and how much longer the direction was asked.
    float reachCm = 0.0f;
    float stretch = 1.0f;
};

// The action's reach the way `way` (a unit world direction, x and y) goes, from his matrix and the
// action's definition (EnemyAIReact.h: Aim +0xA2F010 scales each axis of his frame by it). 0 when
// it cannot be read.
float ReachOf(uintptr_t action, uintptr_t person, const float way[2]) {
    uintptr_t def = 0;
    float low[4] = {}, high[4] = {}, row0[4] = {}, row1[4] = {};
    if (!action || !person || !ReadValue(action + 0x28, &def) || def < 0x10000 ||
        !Read(def + 0xE0, low, sizeof(low)) || !Read(def + 0xF0, high, sizeof(high)) ||
        !Read(person + kPersonFront, row0, sizeof(row0)) || !Read(person + kPersonFront + 0x10, row1, sizeof(row1))) {
        return 0.0f;
    }
    // His frame's x and y in the world (rows of his matrix), each made unit for the rotation only.
    const float n0 = std::sqrt(row0[0] * row0[0] + row0[1] * row0[1] + row0[2] * row0[2]);
    const float n1 = std::sqrt(row1[0] * row1[0] + row1[1] * row1[1] + row1[2] * row1[2]);
    if (!(n0 > 0.1f) || !(n1 > 0.1f) || !std::isfinite(n0 + n1)) {
        return 0.0f;
    }
    const float local[2] = {(way[0] * row0[0] + way[1] * row0[1]) / n0,
                            (way[0] * row1[0] + way[1] * row1[1]) / n1};
    const float lo[2] = {low[0], low[1]}, hi[2] = {high[0], high[1]};
    return enemyai::react::ReachCm(local, lo, hi);
}

// As the game's dodge step does (+0xAA02DC to +0xAA0384), with `way` for its direction.
bool PlayDodge(uintptr_t ctrl, uintptr_t person, uintptr_t movement, const float way[2], Played* out) {
    const auto request = g_requestHook.original<RequestFn>();
    const auto prepare = reinterpret_cast<PrepareFn>(g_base + kPrepare.offset);
    const auto aim = reinterpret_cast<AimFn>(g_base + kAim.offset);
    const auto start = reinterpret_cast<StartFn>(g_base + kStart.offset);
    alignas(16) float direction[4] = {way[0], way[1], 0.0f, 0.0f};
    alignas(16) uint8_t options[32] = {};  // the step passes 12 zero bytes
    alignas(16) float place[4] = {};
    float value = 0.0f;
    if (!request) {
        return false;
    }
    __try {
        request(ctrl, movement, 1);
        prepare(ctrl, 0);
        const uintptr_t action = *reinterpret_cast<const uintptr_t*>(ctrl + kControllerAction);
        out->action = action;
        if (action) {
            const uintptr_t vtable = *reinterpret_cast<const uintptr_t*>(action);
            out->actionClass = reinterpret_cast<ClassFn>(*reinterpret_cast<const uintptr_t*>(vtable + 0x20))(action);
            if (out->actionClass == kAimedClassFirst || out->actionClass == kAimedClassFirst + 1) {
                // enemy_react.txt dodge_cm: the direction asked longer, so the game's reach that way
                // becomes about dodge_cm (Aim does not normalise it; EnemyAIReact.h).
                out->reachCm = ReachOf(action, person, way);
                out->stretch = enemyai::react::Stretch(enemyai::react::DodgeCm(), out->reachCm);
                direction[0] = way[0] * out->stretch;
                direction[1] = way[1] * out->stretch;
                aim(action, direction, options, 0, &value, place);
                out->aimed = true;
                out->aimFloat = value;
                std::memcpy(out->aimPlace, place, sizeof(place));
            }
        }
        start(ctrl);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void UpdateHoldCount() { g_holdCount.store(g_holds.Count()); }

// g_holdLock held.
void Release(sidestep::Holds::Entry* e, const char* why, uint64_t age) {
    static int logged = 0;
    if (logged++ < 80) {
        // How far it carried him (enemy_react.txt dodge_cm): his place now against its start.
        char moved[96] = "";
        float now[3] = {};
        if (e->fromKnown && Read(e->person + kPersonPlace, now, sizeof(now))) {
            const float dx = now[0] - e->from[0], dy = now[1] - e->from[1];
            std::snprintf(moved, sizeof(moved), "; it carried him %.0f cm (asked x%.2f of the game's reach)",
                          std::sqrt(dx * dx + dy * dy), e->stretch);
        }
        Log("sidestep: %llX's dodge ran %llu ms (%s); %d request(s) of his AI waited meanwhile%s",
            static_cast<unsigned long long>(e->person), static_cast<unsigned long long>(age), why,
            e->held, moved);
    }
    g_holds.Remove(e);
    UpdateHoldCount();
}

// Whether his AI's request waits (EnemySidestep.h, the pitfall).
bool HoldRequest(uintptr_t ctrl, uintptr_t movement, bool dressed) {
    uintptr_t now = 0;
    ReadValue(ctrl + kControllerAction, &now);
    std::lock_guard lock(g_holdLock);
    sidestep::Holds::Entry* e = g_holds.Find(ctrl);
    if (!e) {
        return false;
    }
    const uint64_t age = GetTickCount64() - e->since;
    const bool ours = movement == e->movement;
    if (sidestep::Hold(e->action, now, ours, age, dressed)) {
        ++e->held;
        return true;
    }
    if (!ours || now != e->action || age >= sidestep::kHoldMs) {
        Release(e, now != e->action ? "it ended"
                   : dressed        ? "his next step sets its own action up: never made to wait"
                                    : "the time was up",
                age);
    }
    return false;
}

// The controller's request (+0xB5A320), hooked: his AI's requests wait while his dodge runs.
uintptr_t OnRequest(uintptr_t ctrl, uintptr_t movement, int dontStart) {
    if (g_holdCount.load(std::memory_order_relaxed) > 0 && HoldRequest(ctrl, movement, dontStart == 1)) {
        return 0;
    }
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == g_base + kDodgeStepRequested) {
        uintptr_t person = 0;
        if (ReadValue(ctrl + kControllerPerson, &person)) {
            brutepress::Count(brutepress::Event::GameDodge, person);
        }
    }
    return g_requestHook.unsafe_call<uintptr_t>(ctrl, movement, dontStart);
}

// Holds whose controller asked nothing more (he died, or his AI is quiet) end by the clock.
void ExpireHolds(uint64_t tick) {
    if (g_holdCount.load(std::memory_order_relaxed) == 0) {
        return;
    }
    std::lock_guard lock(g_holdLock);
    for (auto& e : g_holds.entries) {
        if (e.ctrl && tick - e.since >= sidestep::kHoldMs) {
            Release(&e, "the time was up, no request of his AI came", tick - e.since);
        }
    }
}

enum class Step { Played, Busy, NoController, NoDodge, Failed };
const char* StepText(Step s) {
    switch (s) {
        case Step::Played: return "played";
        case Step::Busy: return "he began to attack or to react first";
        case Step::NoController: return "he has no AI movement controller (component 0x21D)";
        case Step::NoDodge: return "his controller has no dodge (movement kind 7)";
        case Step::Failed: return "the game's dodge calls failed";
    }
    return "?";
}

Step Sidestep(uintptr_t person, const float way[2], Played* played) {
    uintptr_t comp = 0;
    int moveState = -1, pairState = -1;
    if (ReadValue(person + kPersonComp, &comp) && comp >= 0x10000 &&
        (!ReadValue(comp + kCompMoveState, &moveState) || moveState != -1 ||
         !ReadValue(comp + kCompPairState, &pairState) || pairState != -1)) {
        return Step::Busy;
    }
    const uintptr_t ctrl = FindController(person);
    uintptr_t owner = 0;
    if (!ctrl || !ReadValue(ctrl + kControllerPerson, &owner) || owner != person) {
        return Step::NoController;
    }
    const uintptr_t movement = DodgeMovement(ctrl);
    if (!movement) {
        return Step::NoDodge;
    }
    if (!PlayDodge(ctrl, person, movement, way, played) || !played->action) {
        return Step::Failed;
    }
    float from[3] = {};
    const bool fromKnown = Read(person + kPersonPlace, from, sizeof(from));
    std::lock_guard lock(g_holdLock);
    if (sidestep::Holds::Entry* e = g_holds.Add(ctrl, person, played->action, movement, GetTickCount64())) {
        std::memcpy(e->from, from, sizeof(from));
        e->fromKnown = fromKnown;
        e->stretch = played->stretch;
    }
    UpdateHoldCount();
    return Step::Played;
}

std::atomic<NodeWatcher> g_watcher{nullptr};

// The node's reaction update, at its entry (rcx: the node).
void OnReactions(SafetyHookContext& ctx) {
    if (const NodeWatcher watcher = g_watcher.load(std::memory_order_relaxed)) {
        watcher(ctx.rcx);
    }
    const uint64_t tick = GetTickCount64();
    ExpireHolds(tick);
    if (g_pendingCount.load(std::memory_order_relaxed) == 0) {
        return;
    }
    const uintptr_t node = ctx.rcx;
    uintptr_t person = 0, jin = 0;
    if (!ReadValue(node + kNodePerson, &person) || !person) {
        return;
    }
    bool step = false;
    float way[2] = {}, degrees = 0.0f;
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
                step = p.step;
                way[0] = p.way[0];
                way[1] = p.way[1];
                degrees = p.degrees;
            }
        }
    }
    if (!jin) {
        return;
    }
    if (step) {
        Played played;
        const Step result = g_stepReady ? Sidestep(person, way, &played) : Step::Failed;
        std::lock_guard lock(g_lock);
        Pending* mine = nullptr;
        for (auto& p : g_pending) {
            if (p.person == person) {
                mine = &p;
            }
        }
        static int logged = 0;
        if (result == Step::Played) {
            Slot(person)->last = tick;
            brutepress::Count(brutepress::Event::Sidestep, person);
            enemyai::react::NoteDodge(person);
            if (logged++ < 80) {
                Log("sidestep: %llX sidesteps %s (%.0f degrees from straight back), action class "
                    "0x%X, %s (%.2f; %.0f %.0f %.0f); the game's reach that way %.0f cm, asked x%.2f "
                    "(enemy_react.txt dodge_cm %.0f)",
                    static_cast<unsigned long long>(person), sidestep::Words(degrees), degrees,
                    static_cast<unsigned>(played.actionClass),
                    played.aimed ? "aimed" : "NOT aimed (not a class 0x13E/0x13F action)",
                    played.aimFloat, played.aimPlace[0], played.aimPlace[1], played.aimPlace[2],
                    played.reachCm, played.stretch, enemyai::react::DodgeCm());
            }
        } else if (logged++ < 80) {
            Log("sidestep: %llX: %s; %s", static_cast<unsigned long long>(person), StepText(result),
                result == Step::Busy ? "no evade either" : "his evade rules instead");
        }
        if (result == Step::Played || result == Step::Busy) {
            if (mine) {
                *mine = Pending{};
                g_pendingCount.fetch_sub(1);
            }
            return;
        }
        if (mine) {
            mine->step = false;  // the evade rules, now and in his next updates
        }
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
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kReactions.offset), TSV_PERF_MID(OnReactions, "EnemyDodge: OnReactions"));
    }
    g_ready = static_cast<bool>(g_hook);
    Log("dodge: the game's evade code %s",
        g_ready ? "found" : "NOT as expected: enemy_dodge.txt does nothing");
    // The sidestep: its functions' first bytes, the game's dodge step calling them in order,
    // and a place that finds the controller as the mod does.
    const char* wrong = nullptr;
    for (const Check* c : {&kFindComponent, &kMovementOfKind, &kRequest, &kPrepare, &kAim, &kStart,
                           &kDodgeStep, &kDodgeClassTest, &kFindsController}) {
        if (!wrong && std::memcmp(reinterpret_cast<const void*>(base + c->offset), c->bytes, c->size) != 0) {
            wrong = c->name;
        }
    }
    for (const CallSite& c : kDodgeCalls) {
        int32_t rel = 0;
        std::memcpy(&rel, reinterpret_cast<const void*>(base + c.call + 1), sizeof(rel));
        if (!wrong && (*reinterpret_cast<const uint8_t*>(base + c.call) != 0xE8 ||
                       c.call + 5 + static_cast<intptr_t>(rel) != c.target)) {
            wrong = "a call of the game's dodge step";
        }
    }
    if (g_ready && !wrong) {
        g_requestHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kRequest.offset),
                                                  reinterpret_cast<void*>(&OnRequest));
    }
    g_stepReady = g_ready && static_cast<bool>(g_requestHook);
    if (g_stepReady) {
        Log("dodge: sidestep: the game's dodge movement found (his AI movement controller, "
            "component 0x21D, movement kind 7; as the game's dodge step +0xAA0250 plays it)");
    } else {
        Log("dodge: sidestep: the game's dodge movement NOT as expected (%s): the evade rules only",
            wrong ? wrong : (g_ready ? "the hook on its request" : "the evade code"));
    }
}

void Remove() {
    g_ready = false;
    g_stepReady = false;
    g_hook = {};
    g_requestHook = {};
    std::lock_guard lock(g_holdLock);
    g_holds = sidestep::Holds{};
    UpdateHoldCount();
}

void Set(bool on, float chance, int cooldownMs, int ruleType, bool sidestep,
         const brutepress::Shares& shares) {
    chance = chance < 0.0f ? 0.0f : (chance > 1.0f ? 1.0f : chance);
    cooldownMs = cooldownMs < 0 ? 0 : cooldownMs;
    // 1 the evade set (also the old 4 or 5), or 0. Not 2: those rules play on another gadget
    // (+0xA884BE: +0xB16A40(comp, 0x3A)), which this class does not look up.
    ruleType = ruleType == 0 ? 0 : 1;
    const bool was = g_on.exchange(on);
    // Not || : every exchange must run.
    const bool changedChance = g_chance.exchange(chance) != chance;
    const bool changedCooldown = g_cooldown.exchange(cooldownMs) != cooldownMs;
    const bool changedRules = g_ruleType.exchange(ruleType) != ruleType;
    const bool changedStep = g_sidestepOn.exchange(sidestep) != sidestep;
    bool changedShares = false;
    {
        std::lock_guard lock(g_lock);
        changedShares = !(g_shares == shares);
        g_shares = shares;
    }
    const bool changed = changedChance || changedCooldown || changedRules || changedStep || changedShares;
    if (was != on || (on && changed)) {
        Log("dodge: enemy_dodge.txt: %s (chance %.2f a swing, cooldown %d ms an enemy, rules of "
            "type %d, sidestep %s); of that chance a brute has x%.2f, a shield bearer x%.2f, the others "
            "x%.2f",
            on ? "ON" : "off", chance, cooldownMs, ruleType,
            !sidestep ? "off" : (g_stepReady ? "on" : "on but NOT available"),
            shares.Of(brutepress::Kind::Heavy), shares.Of(brutepress::Kind::Shield),
            shares.Of(brutepress::Kind::Light));
    }
}

bool On() { return g_on.load(std::memory_order_relaxed) && g_ready; }

void LetGo(uintptr_t person, const char* why) {
    if (!person) return;
    {
        std::lock_guard lock(g_lock);
        for (auto& p : g_pending) {
            if (p.person != person) continue;
            p = Pending{};
            g_pendingCount.fetch_sub(1);
        }
        Slot(person)->last = GetTickCount64();  // nor a new one before his cooldown
    }
    if (g_holdCount.load(std::memory_order_relaxed) == 0) return;
    std::lock_guard lock(g_holdLock);
    for (auto& e : g_holds.entries) {
        if (e.ctrl && e.person == person) Release(&e, why, GetTickCount64() - e.since);
    }
}

void SetNodeWatcher(NodeWatcher watcher) { g_watcher.store(watcher); }
bool NodeWatchReady() { return g_ready; }

bool Dodging(uintptr_t person, uint64_t* ageMs) {
    if (!person || g_holdCount.load(std::memory_order_relaxed) == 0) {
        return false;
    }
    std::lock_guard lock(g_holdLock);
    for (const auto& e : g_holds.entries) {
        if (e.ctrl && e.person == person) {
            if (ageMs) *ageMs = GetTickCount64() - e.since;
            return true;
        }
    }
    return false;
}

uint64_t SinceDodgeMs(uintptr_t person) {
    std::lock_guard lock(g_lock);
    for (const auto& f : g_foes) {
        if (f.person == person && person && f.last) {
            return GetTickCount64() - f.last;
        }
    }
    return ~0ull;
}

float ChanceFor(int32_t archetype) {
    std::lock_guard lock(g_lock);
    return g_chance.load() * g_shares.Of(brutepress::KindOf(archetype));
}

uint64_t CooldownMs() { return static_cast<uint64_t>(g_cooldown.load()); }

bool OnSwing(uintptr_t foe, uintptr_t holder, uintptr_t jin, int /*kind*/, const float* tip,
             const float* velocity, bool decided) {
    if (!On() || !foe || !jin) {
        return false;
    }
    bool step = g_stepReady && g_sidestepOn.load(std::memory_order_relaxed);
    sidestep::Foe f;
    float him[3] = {}, at[3] = {}, front[3] = {};
    if (step) {
        if (holder >= 0x10000) {
            ReadValue(holder + kCompMoveState, &f.moveState);
            ReadValue(holder + kCompPairState, &f.pairState);
        }
        ReadValue(foe + kPersonDead, &f.dead);
        step = Read(foe + kPersonPlace, him, sizeof(him)) && Read(jin + kPersonPlace, at, sizeof(at));
        if (Read(foe + kPersonFront, front, sizeof(front))) {
            f.front[0] = front[0];
            f.front[1] = front[1];
        }
        f.toJin[0] = at[0] - him[0];
        f.toJin[1] = at[1] - him[1];
    }
    int archetype = -1;
    ReadValue(foe + kArchetype, &archetype);
    const brutepress::Kind who = brutepress::KindOf(archetype);
    std::lock_guard lock(g_lock);
    const uint64_t tick = GetTickCount64();
    float way[2] = {}, degrees = 0.0f;
    // His kind's share of the chance (the owner, bout 370: "Brutes roll too much"), and whether it
    // was the share that said no.
    // `decided`: EnemyAI's React part chose the dodge (enemy_react.txt): no roll, no cooldown here.
    const float roll = decided ? 0.0f : Roll(), full = decided ? 1.0f : g_chance.load();
    const float chance = decided ? 1.0f : full * g_shares.Of(who);
    const auto heldBack = [&] {
        if (roll >= full) return false;
        brutepress::Count(brutepress::Event::HeldBack, foe);
        static int said = 0;
        if (said++ < 40) {
            Log("dodge: %llX (%s, %s) keeps his ground: his kind has x%.2f of the chance",
                static_cast<unsigned long long>(foe), animal::Name(archetype), brutepress::Name(who),
                g_shares.Of(who));
        }
        return true;
    };
    if (step) {
        const sidestep::Gate gate = sidestep::Decide(
            f, tick - Slot(foe)->last, decided ? 0 : static_cast<uint64_t>(g_cooldown.load()), roll, chance);
        if (gate != sidestep::Gate::Go) {
            if (gate == sidestep::Gate::Chance && heldBack()) {
                return false;
            }
            static int logged = 0;
            if (gate != sidestep::Gate::Cooldown && logged++ < 80) {
                Log("sidestep: %llX does not sidestep: %s", static_cast<unsigned long long>(foe),
                    sidestep::GateText(gate));
            }
            return false;
        }
        const float still[2] = {0.0f, 0.0f};
        const float tip2[2] = {tip ? tip[0] : at[0], tip ? tip[1] : at[1]};
        const float velocity2[2] = {velocity ? velocity[0] : still[0], velocity ? velocity[1] : still[1]};
        step = sidestep::Away(tip2, velocity2, him, at, Roll() < 0.5f, way);
        if (step) {
            degrees = sidestep::DegreesFromBack(way, him, at);
        }
    } else {
        if (!decided && tick - Slot(foe)->last < static_cast<uint64_t>(g_cooldown.load())) {
            return false;
        }
        if (roll >= chance) {
            heldBack();
            return false;
        }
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
    brutepress::Count(brutepress::Event::Asked, foe);
    slot->step = step;
    slot->way[0] = way[0];
    slot->way[1] = way[1];
    slot->degrees = degrees;
    static int logged = 0;
    if (logged++ < 80) {
        if (step) {
            Log("dodge: %llX is asked to sidestep %s (%.0f degrees from straight back; his melee "
                "reaction update fires it)",
                static_cast<unsigned long long>(foe), sidestep::Words(degrees), degrees);
        } else {
            Log("dodge: %llX is asked to evade (his melee reaction update fires it)",
                static_cast<unsigned long long>(foe));
        }
    }
    return true;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "enemydodge"; }
    bool Install(const feature::InstallCtx& c) override {
        enemydodge::Install(c.base);
        return true;
    }
    void Remove() override {
        enemydodge::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        {
            // enemy_dodge.txt: "<chance> <cooldown ms> <rule type> [sidestep]"; empty: 0.6 1500 1
            // (the evade set; the old 4 or 5 still mean 1). The sidestep (2026-12-06) is on
            // unless a fourth number 0 turns it off. Words after the numbers (BrutePress.h):
            // `brute 0.05`, `shield 0.05`, `light 1`, each kind's share of the chance.
            float chance = 0.6f;
            int cooldown = 1500, ruleType = 1, sidestep = 1;
            switches::Stream file(v.Dir(), L"enemy_dodge.txt");
            const bool on = static_cast<bool>(file);
            std::string text;
            if (on) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            std::istringstream numbers(text);
            if (on && numbers >> chance >> cooldown >> ruleType) {
                int value = 1;
                if (numbers >> value) {
                    sidestep = value;
                }
            }
            enemydodge::Set(on, chance, cooldown, ruleType, sidestep != 0, brutepress::ParseShares(text));
        }
        {
            // enemy_react.txt (EnemyAIReact.h, docs/ENEMY-REACTIONS.md): one answer and one outcome a
            // swing, the enemies' soft parry, the chase, the sidestep's reach. On with no file.
            switches::Stream react(v.Dir(), L"enemy_react.txt");
            std::string reactText;
            if (react) {
                reactText.assign(std::istreambuf_iterator<char>(react), {});
            }
            enemyai::react::SetFile(static_cast<bool>(react), reactText);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::enemydodge
