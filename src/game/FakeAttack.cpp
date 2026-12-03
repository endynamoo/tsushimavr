#include "game/FakeAttack.h"

#include <windows.h>

#include <atomic>
#include <cstring>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::fakeattack {
namespace {

struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
constexpr Code kImpact{0xB20D00, {0x40, 0x53, 0x57, 0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00, 0x48, 0x8B}};
constexpr Code kSoonest{0xB11FA0, {0x48, 0x89, 0x54, 0x24, 0x10, 0x53, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55}};
constexpr Code kAttackId{0x873810, {0x48, 0x83, 0xB9, 0xE8, 0x05, 0x00, 0x00, 0x00, 0x74, 0x07, 0x8B, 0x81}};
constexpr Code kMatch{0x872270, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kTargetOk{0x872350, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0xE8, 0x05, 0x00}};
constexpr Code kPush{0xB164A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kClose{0xB0C1B0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x0F}};
constexpr uintptr_t kGameClock = 0x149EDF4;  // int, 1/1440 s
constexpr int kTicksPerSecond = 1440;
constexpr uintptr_t kComp = 0x9C8;           // a person's melee component
constexpr uintptr_t kRing = 0x18B0;          // in the comp: head, count, then 12 entries
constexpr int kRingSize = 12;
constexpr uint32_t kOpen = 0x7FFFFFFF;
constexpr uint64_t kLongestMs = 1500;

using PushFn = void (*)(uintptr_t attacker, uintptr_t defender, const void* pair, uintptr_t ring);
using CloseFn = void (*)(uintptr_t attacker, uintptr_t defender, bool drop, uintptr_t ring);

// Jin's target (comp +0x510): the game reads it with no null check behind every ring entry
// of Jin's (+0xB12044, bout 57 crash), so a fake attack lends him one of ours. Built by the
// game's kind-0 person constructor +0x87E490; its +0x38 is a weak link registered in the
// person's list at +0x10 (+0x8427A0 adds, +0x842890 removes the entry (spec+0x28)|1).
constexpr Code kSpecCtor{0x87E490, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
constexpr Code kWeakAdd{0x8427A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83}};
constexpr Code kWeakDrop{0x842890, {0x4C, 0x8B, 0xCA, 0x48, 0x3B, 0x11, 0x75, 0x08, 0x48, 0xC7, 0x01, 0x00}};
constexpr uintptr_t kTarget = 0x510;
constexpr size_t kSpecSize = 0x160;
using SpecCtorFn = void (*)(void* spec, uintptr_t person);
using WeakFn = void (*)(uintptr_t list, uintptr_t entry);
alignas(16) uint8_t g_spec[kSpecSize];
bool g_specBuilt = false;
bool g_specLent = false;   // Jin's +0x510 is our spec, put there by us
uintptr_t g_specTarget = 0;

// Phase 2, the enemy's paired reaction (block, parry, stagger, hit), as the game plans it.
// The evaluator +0xB0EDD0(comp, gadget, reason, {keys, n}*, u8, spec, int, plan*) builds a plan
// and starts nothing (its caller +0xB12630 commits it with +0xB212F0). It describes the move
// with +0xB18610(comp, desc, 0, 0, params*), whose partner half (params +0x4B0 animation set,
// +0x4C0 sequence of 0x480, +0x958 sync key) is what Jin's SetMoveState copies to comp
// +0xA10/+0xA20/+0xF00 and CommitPlan hands to the enemy. It only describes when the target
// spec's +0x150 tick is after now. Then, for the enemy's row (type 1 on his comp, subtype 0,
// flag 8), as +0xB214D9 does: [comp+0x1660] = row+0x30, SetPairState(-1), SetPairState(0, info)
// with info {row+0x70, katana, ability row, &partner, sync, row+0x78, tags row+0x80 (row+0xC0)}.
constexpr Code kEvaluate{0xB0EDD0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D}};
constexpr Code kDescribe{0xB18610, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41}};
constexpr Code kFreePlan{0xB0A3C0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63, 0xB9, 0x00, 0x1D, 0x00}};
constexpr Code kPairState{0xB1EE70, {0x4C, 0x8B, 0xDC, 0x55, 0x56, 0x41, 0x54, 0x41, 0x55, 0x48, 0x8D, 0x6C}};
// The 7th argument is 64 bits: an ability key the plan must hold, or -1 for none. The game
// writes it as a qword and compares all 64 bits with -1 (+0xB0F183); passed as an int, its top
// half is stack garbage and every plan is refused (bout 62: nobody could attack).
// The outcome of an attack at a target (only from describe, +0xB18979): +0x87AF60(weapon, desc,
// partner info, row*, spec, x, outcome**) makes the pooled outcome object (+0x28 the outcome,
// +0x60 "soft" byte = outcome is 3, 4, 7 or 8, +0x258 its build state) by the weapon's mode
// (+0x6E8: -1 the script's event 100, 0 native +0x8709E0 whose candidates come from +0x86F0F0,
// 1 a special). +0x86F0F0 gives Blocked (9, then 1 Break) when the defender's animation has the
// tag (type 0x10) 0x25BD552CE3D14B now (+0x5892D0) and +0x87AA70(weapon, key, defender) == 0;
// +0x872590(weapon, key, outcome) says whether the ability has an animation for an outcome.
// Describe then asks the target's table (+0x1720, +0xB4ED70) for his half of that outcome.
constexpr Code kOutcome{0x87AF60, {0x40, 0x55, 0x56, 0x57, 0x41, 0x55, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48}};
constexpr Code kSupports{0x872590, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
// +0x87CA80(weapon, outcome): weapon +0x678 = outcome (ref counted), as SetMoveState state 0
// does with the move's params +0x980; the incoming ring entries copy it (+0xB164A0).
constexpr Code kWeaponOutcome{0x87CA80, {0x48, 0x8B, 0xC4, 0x56, 0x57, 0x48, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00}};
using OutcomeFn = void (*)(uintptr_t weapon, void* desc, void* partner, const uint64_t* row,
                           uintptr_t spec, uintptr_t x, uintptr_t* out);
using SupportsFn = bool (*)(uintptr_t weapon, uint64_t key, int outcome);
using WeaponOutcomeFn = void (*)(uintptr_t weapon, uintptr_t outcome);
constexpr int kBlocked = 9;
constexpr int kReversed = 10;
std::atomic<bool> g_guardOn{false};
safetyhook::InlineHook g_outcomeHook;
int g_natural = -99;      // the last outcome the game chose in our evaluation
int g_final = -99;        // and what it was after us
bool g_forced = false;
uintptr_t g_lentOutcome = 0;  // an outcome object we put on the katana
uintptr_t g_heldOutcome = 0;  // a Blocked/Reversed outcome of our evaluation, one reference ours
// +0x7E0560(object): frees a ref-counted object whose count (+8) reached 0 (its vtable +0x10).
constexpr Code kRelease{0x7E0560, {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00, 0x00}};
using ReleaseFn = void (*)(uintptr_t object);
// +0x5892D0(person, 0x10, key): his animation has this tag now. +0x86F0F0 blocks only with
// 0x25BD552CE3D14B (logged only: is the foe in a guard window, as the game sees it).
constexpr Code kHasTag{0x5892D0, {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}};
constexpr uint64_t kGuardWindowTag = 0x25BD552CE3D14Bull;
using HasTagFn = bool (*)(uintptr_t person, int type, uint64_t key);
bool g_hasTagOk = false;
using EvaluateFn = bool (*)(uintptr_t comp, uintptr_t gadget, int reason, const void* keys,
                            uint8_t flag, void* spec, int64_t mustHold, void* plan);
using FreePlanFn = void (*)(void* rows);
using PairStateFn = void (*)(uintptr_t comp, int state, const void* info);
// The reasons tried, in order. Bouts 60-61 (live read): the katana's current ability takes the
// input reasons 88, 60, 0 and 1, and reason 0 leads to entry 18 (reasons 0, 1 and 117), which
// holds the light opener; 118 is no transition of it, so every plan was refused. X itself
// evaluates with its input reason and no keys (+0xB2287E).
struct Try {
    int reason;
    bool withKey;  // only plans that hold the opener's key, or any the reason allows
};
constexpr Try kTries[] = {{0, true}, {0, false}, {117, true}};
constexpr size_t kPlanSize = 0x1D20;   // rows of 0xE8 from +0x18, count at +0x1D18
constexpr size_t kRowSize = 0xE8;
constexpr int kMostRows = 32;
constexpr size_t kSequenceSize = 0x480;  // entries of 0xB0, count at +0x420
constexpr size_t kInfoSize = 0x78;
constexpr uint64_t kPairMs = 1500;     // a pair of ours still with Jin after this is ended
alignas(16) uint8_t g_plan[kPlanSize];
alignas(16) uint8_t g_partner[0x10 + kSequenceSize];  // +0 animation set, +0x10 sequence
uint8_t g_syncKey[16];
thread_local bool t_describing = false;
thread_local bool t_ours = false;  // our own evaluation (the probe leaves it alone)
std::atomic<bool> g_probeOn{false};
safetyhook::InlineHook g_evaluateHook;
constexpr uintptr_t kHeroVtable = 0x1214EF0;
constexpr uintptr_t kEnemyVtable = 0x113FB70;
int g_described = 0;          // describes in our evaluation
bool g_partnerFound = false;  // the last one had a partner half
bool g_pairReady = false;
bool g_pairBroken = false;
safetyhook::InlineHook g_describeHook;
struct Paired {
    uintptr_t foe = 0;
    uint64_t ms = 0;
};
Paired g_paired[kMostFoes];

uintptr_t g_base = 0;
std::atomic<bool> g_on{false};
bool g_ready = false;
safetyhook::InlineHook g_impactHook, g_soonestHook, g_idHook, g_matchHook, g_targetHook;

// The fake attack now (written on the game thread, read by the hooks).
std::atomic<bool> g_active{false};
std::atomic<uintptr_t> g_jin{0}, g_jinComp{0}, g_katana{0}, g_row{0};
std::atomic<uint64_t> g_key{0};
std::atomic<int> g_tick{0};
std::atomic<int> g_id{0x5A000000};
std::atomic<uintptr_t> g_foes[kMostFoes];
uint64_t g_startMs = 0;
int g_foeCount = 0;
uint64_t g_pairKey = 0;  // the key the ring entries point at

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* OutcomeName(int outcome) {
    static const char* const kNames[] = {"Damage", "Break", "Kill", "Stun", "NoReaction",
                                         "Deflected", "Bound", "Miss", "PerfectMiss", "Blocked",
                                         "Reversed", "PerfectReversed", "Punished"};
    return outcome >= 0 && outcome <= 12 ? kNames[outcome] : "none";
}

// The game's choice of how the target meets the attack (see kOutcome). In our own evaluation
// with fake_guard.txt, a Damage, Stun or Miss becomes Blocked when the ability can be blocked.
void OnOutcome(uintptr_t weapon, void* desc, void* partner, const uint64_t* row, uintptr_t spec,
               uintptr_t x, uintptr_t* out) {
    g_outcomeHook.call<void>(weapon, desc, partner, row, spec, x, out);
    if (!t_describing || !out) {
        return;
    }
    uintptr_t object = 0, target = 0;
    int outcome = -99, mode = -99, specKind = -9;
    uint64_t key = 0;
    ReadValue(reinterpret_cast<uintptr_t>(out), &object);
    ReadValue(object + 0x28, &outcome);
    ReadValue(weapon + 0x6E8, &mode);
    ReadValue(reinterpret_cast<uintptr_t>(row), &key);
    ReadValue(spec + 0x30, &specKind);
    if (specKind == 0 || specKind == 1 || specKind == 7) {
        ReadValue(spec + 0x38, &target);
    }
    if (!t_ours) {
        // Jin's real evaluations (plan_probe.txt): what a real X gets.
        static int logged = 0;
        if (g_probeOn.load(std::memory_order_relaxed) && logged < 40) {
            ++logged;
            Log("outcome: JIN's real move %016llX (weapon mode %d) at %llX: the game chose %d %s",
                static_cast<unsigned long long>(key), mode, static_cast<unsigned long long>(target),
                outcome, OutcomeName(outcome));
        }
        return;
    }
    g_natural = outcome;
    g_final = outcome;
    g_forced = false;
    int window = -1, moveState = -99;  // -1 unknown
    uintptr_t targetComp = 0;
    if (target && g_hasTagOk) {
        __try {
            window = reinterpret_cast<HasTagFn>(g_base + kHasTag.offset)(target, 0x10, kGuardWindowTag) ? 1 : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            window = -1;
        }
    }
    if (ReadValue(target + kComp, &targetComp)) {
        ReadValue(targetComp + 0x500, &moveState);
    }
    const bool soft = outcome == 0 || outcome == 3 || outcome == 7;
    bool supported = false;
    // Bout 67: forced with his window closed, the game planned no reaction for him. Only an
    // open guard window is a block (as the game itself decides a real X).
    if (g_guardOn.load(std::memory_order_relaxed) && object && soft && key && window == 1) {
        __try {
            supported = reinterpret_cast<SupportsFn>(g_base + kSupports.offset)(weapon, key, kBlocked);
            if (supported) {
                *reinterpret_cast<int32_t*>(object + 0x28) = kBlocked;
                *reinterpret_cast<uint8_t*>(object + 0x60) = 0;  // 9 is not a "soft" outcome
                g_final = kBlocked;
                g_forced = true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("fake attack: guard: making the outcome Blocked FAILED");
        }
    }
    static int logged = 0;
    if (logged < 80) {
        ++logged;
        Log("fake attack: guard: the game chose %d %s for %016llX at %llX (weapon mode %d, his guard "
            "window %s, his move state %d)%s",
            outcome, OutcomeName(outcome), static_cast<unsigned long long>(key),
            static_cast<unsigned long long>(target), mode,
            window == 1 ? "OPEN" : window == 0 ? "closed" : "unknown", moveState,
            g_forced ? "; made it 9 Blocked"
            : !g_guardOn.load(std::memory_order_relaxed) ? "; left (fake_guard.txt off)"
            : !soft ? "; kept"
            : window != 1 ? "; kept (his guard window is not open)"
            : "; NOT blockable (no Blocked animation for this ability)");
    }
}

// One reference of ours to an outcome object: taken, or given back (freed at 0 as the game does).
void Release(uintptr_t object) {
    if (!object) {
        return;
    }
    __try {
        int32_t* count = reinterpret_cast<int32_t*>(object + 8);
        if (--*count == 0) {
            reinterpret_cast<ReleaseFn>(g_base + kRelease.offset)(object);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("fake attack: guard: releasing an outcome FAILED");
    }
}

void Hold(uintptr_t object) {
    if (object == g_heldOutcome) {
        return;
    }
    Release(g_heldOutcome);
    g_heldOutcome = 0;
    __try {
        ++*reinterpret_cast<int32_t*>(object + 8);
        g_heldOutcome = object;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Puts `outcome` (or none) on the katana as the game's own move start does (+0x87CA80).
void LendOutcome(uintptr_t katana, uintptr_t outcome) {
    __try {
        reinterpret_cast<WeaponOutcomeFn>(g_base + kWeaponOutcome.offset)(katana, outcome);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("fake attack: guard: putting the outcome on the katana FAILED");
    }
}

uint64_t OnDescribe(uintptr_t comp, void* desc, void* out12, void* out32, uint8_t* params,
                    uint64_t sixth, uint64_t seventh) {
    const uint64_t result =
        g_describeHook.call<uint64_t>(comp, desc, out12, out32, params, sixth, seventh);
    if (t_describing && t_ours && params && g_guardOn.load(std::memory_order_relaxed)) {
        // The move's outcome (params +0x980): a Blocked or Reversed one is kept (a reference of
        // ours) while the plan still holds it; Begin puts it on the katana after the evaluation,
        // so the foes' ring entries carry it as a real X's do.
        uintptr_t object = 0;
        int outcome = -99;
        if (ReadValue(reinterpret_cast<uintptr_t>(params) + 0x980, &object) && object &&
            ReadValue(object + 0x28, &outcome) && (outcome == kBlocked || outcome == kReversed)) {
            Hold(object);
        }
    }
    if (t_describing && params) {
        ++g_described;
        uintptr_t set = 0;
        g_partnerFound = ReadValue(reinterpret_cast<uintptr_t>(params) + 0x4B0, &set) && set;
        if (g_partnerFound) {
            __try {
                std::memcpy(g_partner, &set, sizeof(set));
                std::memcpy(g_partner + 0x10, params + 0x4C0, kSequenceSize);
                std::memcpy(g_syncKey, params + 0x958, sizeof(g_syncKey));
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                g_partnerFound = false;
            }
        }
    }
    return result;
}

bool IsFoe(uintptr_t person) {
    for (int i = 0; i < kMostFoes; ++i) {
        if (person && g_foes[i].load(std::memory_order_relaxed) == person) {
            return true;
        }
    }
    return false;
}

int* OnImpact(uintptr_t comp, int* out) {
    if (g_active.load(std::memory_order_relaxed) &&
        comp == g_jinComp.load(std::memory_order_relaxed) && out) {
        *out = g_tick.load(std::memory_order_relaxed);
        return out;
    }
    return g_impactHook.call<int*>(comp, out);
}

// Our open entry in `defComp`'s ring, or 0.
uintptr_t OurEntry(uintptr_t defComp) {
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const uint64_t key = g_key.load(std::memory_order_relaxed);
    for (int i = 0; i < kRingSize; ++i) {
        const uintptr_t e = defComp + kRing + 8 + static_cast<uintptr_t>(i) * 0x30;
        uintptr_t attacker = 0;
        uint64_t k = 0;
        uint32_t end = 0;
        if (ReadValue(e, &attacker) && attacker == jin && ReadValue(e + 0x18, &k) && k == key &&
            ReadValue(e + 0x2C, &end) && end == kOpen) {
            return e;
        }
    }
    return 0;
}

// An open entry (its end 0x7FFFFFFF) in `defComp`'s ring whose attacker has no exchange
// (his comp +0x510 is null), or 0: the original reads [[person+0x9C8]+0x510]+0x30 for each
// open entry with no check (+0xB12036..+0xB12044).
uintptr_t UnsafeEntry(uintptr_t defComp) {
    for (int i = 0; i < kRingSize; ++i) {
        const uintptr_t e = defComp + kRing + 8 + static_cast<uintptr_t>(i) * 0x30;
        uintptr_t person = 0, comp = 0, exchange = 1;
        uint32_t end = 0;
        if (!ReadValue(e + 0x2C, &end) || end != kOpen || !ReadValue(e, &person) || !person) {
            continue;
        }
        if (!ReadValue(person + kComp, &comp) || !comp || !ReadValue(comp + kTarget, &exchange) ||
            !exchange) {
            return person;
        }
    }
    return 0;
}

bool OnSoonest(uintptr_t defComp, int* tick, uintptr_t* entry) {
    // Never let the original see an open entry whose attacker has no exchange. Bout 84
    // (2026-12-03) crashed at +0xB12044 when a finisher was cut short by the enemy's hit: the
    // ring held open entries of earlier fake swings, with other keys than the current one,
    // which the old check (Jin's +0x510 and OurEntry, the current key only) let through.
    if (const uintptr_t person = UnsafeEntry(defComp)) {
        static int logged = 0;
        if (logged++ < 20) {
            Log("fake attack: an attack check on %llX skipped: an open ring entry of %llX, whose "
                "+0x510 is null (it would crash, +0xB12044)",
                static_cast<unsigned long long>(defComp), static_cast<unsigned long long>(person));
        }
        // As the original's first writes (+0xB11FB4, +0xB11FBA): no time, no entry.
        if (tick) {
            *tick = -14400;
        }
        if (entry) {
            *entry = 0;
        }
        return false;
    }
    const bool found = g_soonestHook.call<bool>(defComp, tick, entry);
    if (!g_active.load(std::memory_order_relaxed)) {
        return found;
    }
    uintptr_t defender = 0;
    if (!ReadValue(defComp + 0x28, &defender) || !IsFoe(defender)) {
        return found;
    }
    const int ours = g_tick.load(std::memory_order_relaxed);
    if (found && tick && *tick <= ours) {
        return found;
    }
    const uintptr_t e = OurEntry(defComp);
    if (!e || !tick || !entry) {
        return found;
    }
    *tick = ours;
    *entry = e;
    return true;
}

int OnAttackId(uintptr_t weapon) {
    if (g_active.load(std::memory_order_relaxed) &&
        weapon == g_katana.load(std::memory_order_relaxed)) {
        return g_id.load(std::memory_order_relaxed);
    }
    return g_idHook.call<int>(weapon);
}

struct KeyList {
    const uint64_t* keys;
    int32_t count;
};

// +0x872270 for our row: a key of the list is the row's key, or names a group of the
// katana's (def +0x360: 0x18 each {key, row** rows, int count}, count at def +0x368) with it.
bool MatchRow(uintptr_t weapon, const KeyList* list) {
    const uintptr_t row = g_row.load(std::memory_order_relaxed);
    uint64_t rowKey = 0;
    uintptr_t def = 0, groups = 0;
    int32_t groupCount = 0;
    if (!list || !ReadValue(row, &rowKey) || !ReadValue(weapon + 0x28, &def)) {
        return false;
    }
    ReadValue(def + 0x360, &groups);
    ReadValue(def + 0x368, &groupCount);
    for (int32_t i = 0; i < list->count && i < 64; ++i) {
        uint64_t k = 0;
        if (!ReadValue(reinterpret_cast<uintptr_t>(list->keys + i), &k)) {
            return false;
        }
        if (k == rowKey) {
            return true;
        }
        for (int32_t g = 0; g < groupCount && g < 512; ++g) {
            const uintptr_t entry = groups + static_cast<uintptr_t>(g) * 0x18;
            uint64_t gk = 0;
            if (!ReadValue(entry, &gk) || gk != k) {
                continue;
            }
            uintptr_t rows = 0;
            int32_t n = 0;
            ReadValue(entry + 8, &rows);
            ReadValue(entry + 0x10, &n);
            for (int32_t r = 0; r < n && r < 256; ++r) {
                uintptr_t p = 0;
                if (ReadValue(rows + static_cast<uintptr_t>(r) * 8, &p) && p == row) {
                    return true;
                }
            }
            break;
        }
    }
    return false;
}

bool OnMatch(uintptr_t weapon, const KeyList* list) {
    if (g_active.load(std::memory_order_relaxed) &&
        weapon == g_katana.load(std::memory_order_relaxed)) {
        return MatchRow(weapon, list);
    }
    return g_matchHook.call<bool>(weapon, list);
}

bool OnTargetOk(uintptr_t weapon) {
    if (g_active.load(std::memory_order_relaxed) &&
        weapon == g_katana.load(std::memory_order_relaxed)) {
        return true;
    }
    return g_targetHook.call<bool>(weapon);
}

bool Matches(const Code& code) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + code.offset), code.bytes,
                       sizeof(code.bytes)) == 0;
}

int Now() {
    int now = 0;
    ReadValue(g_base + kGameClock, &now);
    return now;
}

void Push(uintptr_t foe) {
    uintptr_t comp = 0;
    if (!ReadValue(foe + kComp, &comp) || comp < 0x10000) {
        return;
    }
    struct {
        uintptr_t weapon;
        const uint64_t* key;
    } pair{g_katana.load(), &g_pairKey};
    __try {
        reinterpret_cast<PushFn>(g_base + kPush.offset)(g_jin.load(), foe, &pair, comp + kRing);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("fake attack: pushing onto %llX's ring failed", static_cast<unsigned long long>(foe));
    }
}

void Close(uintptr_t foe) {
    uintptr_t comp = 0;
    if (!foe || !ReadValue(foe + kComp, &comp) || comp < 0x10000) {
        return;
    }
    __try {
        reinterpret_cast<CloseFn>(g_base + kClose.offset)(g_jin.load(), foe, true, comp + kRing);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("fake attack: closing %llX's ring entry failed", static_cast<unsigned long long>(foe));
    }
}

const char* Who(uintptr_t object, uintptr_t foeComp, uintptr_t jinComp, uintptr_t katana) {
    return object == foeComp ? "the foe" : object == jinComp ? "Jin" : object == katana ? "the katana" : "other";
}

int OutcomeOf(uintptr_t object) {
    int value = -99;
    if (object) {
        ReadValue(object + 0x28, &value);
    }
    return value;
}

// What Jin's attack `key` would make `foe` do, from the game's own evaluator; `info` is ready
// for SetPairState. False if the game plans no paired reaction for him.
struct Planned {
    uintptr_t foe = 0;
    uintptr_t foeComp = 0;
    int32_t id = 0;
    alignas(16) uint8_t info[kInfoSize] = {};
};

// The katana's row with `key` (def +0x350, 0xE0 each, count +0x358), or 0.
uintptr_t RowOf(uintptr_t katana, uint64_t key) {
    uintptr_t def = 0, table = 0;
    int32_t rows = 0;
    if (!ReadValue(katana + 0x28, &def) || !ReadValue(def + 0x350, &table) ||
        !ReadValue(def + 0x358, &rows) || rows <= 0 || rows > 4096) {
        return 0;
    }
    for (int32_t i = 0; i < rows; ++i) {
        uint64_t k = 0;
        if (ReadValue(table + static_cast<uintptr_t>(i) * 0xE0, &k) && k == key) {
            return table + static_cast<uintptr_t>(i) * 0xE0;
        }
    }
    return 0;
}

// Bout 67: the evaluator refuses the opener unless the katana's current ability (+0x5E8, a row)
// is the drawn combat stance B268C4A0500EBF05 (or an attack). With the VR sword it is mostly
// 4F37F6D4C369785B or 002BCE9A6151379D (or 002869B366F7F9B3), and 59 of 60 plans were refused.
constexpr uint64_t kCombatStance = 0xB268C4A0500EBF05ull;
constexpr uint64_t kNotStances[] = {0x4F37F6D4C369785Bull, 0x002BCE9A6151379Dull,
                                    0x002869B366F7F9B3ull};

// A plan's rows (the struct CommitPlan takes: rows of 0xE8 from +0x18, count at +0x1D18): the
// foe's paired reaction row (type 1 on his comp, subtype 0, flag 8), or 0.
uintptr_t FoeRowIn(uintptr_t plan, uintptr_t foeComp, int32_t* count) {
    *count = -1;
    if (!ReadValue(plan + 0x1D18, count) || *count <= 0 || *count > kMostRows) {
        return 0;
    }
    for (int32_t i = 0; i < *count; ++i) {
        const uintptr_t r = plan + 0x18 + static_cast<uintptr_t>(i) * kRowSize;
        int32_t type = -1, subtype = -1;
        uint32_t flags = 0;
        uintptr_t object = 0;
        if (ReadValue(r, &type) && type == 1 && ReadValue(r + 8, &object) && object == foeComp &&
            ReadValue(r + 0x10, &subtype) && subtype == 0 && ReadValue(r + 0x18, &flags) && (flags & 8)) {
            return r;
        }
    }
    return 0;
}

bool Plan(uintptr_t jin, uintptr_t comp, uintptr_t katana, uintptr_t row, uint64_t key,
          uintptr_t foe, const Try& attempt, Planned* out, bool* evaluated) {
    *evaluated = false;
    static int logged = 0, refusedLogged = 0;
    bool log = logged < 40;
    uintptr_t foeComp = 0;
    int pair = 0, dead = 1;
    uintptr_t partner = 0;
    if (!g_pairReady || g_pairBroken || !ReadValue(foe + kComp, &foeComp) || foeComp < 0x10000 ||
        !ReadValue(foeComp + 0x10B0, &pair) || !ReadValue(foe + 0x3DFC, &dead) || dead != 0 ||
        !ReadValue(foeComp + 0x10B8, &partner) || (pair != -1 && partner != jin)) {
        return false;
    }
    std::memset(g_plan, 0, 0x18);
    const int64_t none = -1;
    std::memcpy(g_plan + 0x10, &none, sizeof(none));
    *reinterpret_cast<int32_t*>(g_plan + 0x1D18) = 0;
    struct {
        const uint64_t* keys;
        int32_t count;
        int32_t pad;
    } list{&key, attempt.withKey ? 1 : 0, 0};
    int32_t* due = reinterpret_cast<int32_t*>(g_spec + 0x150);
    const int32_t wasDue = *due;
    *due = Now() + 1;  // so it describes the move (and the impact always comes after)
    g_described = 0;
    g_partnerFound = false;
    g_natural = g_final = -99;
    g_forced = false;
    bool ok = false;
    // From the combat stance (see kCombatStance), put back right after.
    uintptr_t current = 0, stance = 0;
    uint64_t currentKey = 0;
    ReadValue(katana + 0x5E8, &current);
    ReadValue(current, &currentKey);
    bool swapped = false;
    for (uint64_t k : kNotStances) {
        if (currentKey == k && (stance = RowOf(katana, kCombatStance)) != 0) {
            swapped = true;
        }
    }
    t_describing = true;
    t_ours = true;
    __try {
        if (swapped) {
            *reinterpret_cast<uintptr_t*>(katana + 0x5E8) = stance;
        }
        ok = reinterpret_cast<EvaluateFn>(g_base + kEvaluate.offset)(comp, katana, attempt.reason, &list, 1,
                                                                     g_spec, int64_t{-1}, g_plan);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pairBroken = true;
        Log("fake attack: pair: the evaluator FAILED; pairs are off until the game restarts");
    }
    if (swapped) {
        uintptr_t now = 0;
        if (ReadValue(katana + 0x5E8, &now) && now == stance) {
            *reinterpret_cast<uintptr_t*>(katana + 0x5E8) = current;
        }
    }
    t_describing = false;
    t_ours = false;
    *due = wasDue;
    *evaluated = ok;
    int32_t rows = *reinterpret_cast<int32_t*>(g_plan + 0x1D18);
    if (rows < 0 || rows > kMostRows) {
        rows = 0;
    }
    if (!ok) {
        log = refusedLogged < 15;
    }
    if (log) {
        ++(ok ? logged : refusedLogged);
        Log("fake attack: pair: evaluated with the katana's current ability %016llX%s",
            static_cast<unsigned long long>(currentKey),
            swapped ? ", shown to the game as the combat stance B268C4A0500EBF05" : "");
        uint8_t flags = 0;
        uintptr_t busy1 = 0, busy2 = 0;
        ReadValue(katana + 0xE2, &flags);
        ReadValue(comp + 0x1CB8, &busy1);
        ReadValue(comp + 0x1CC0, &busy2);
        Log("fake attack: pair: plan of %016llX (reason %d, %s) at %llX: %s, %d rows, %d describe(s), "
            "outcome %d %s (the game's %d%s), partner half %s (katana flags %02X, Jin busy %llX %llX)",
            static_cast<unsigned long long>(key), attempt.reason, attempt.withKey ? "with the key" : "any",
            static_cast<unsigned long long>(foe),
            ok ? "YES" : "refused", rows, g_described, g_final, OutcomeName(g_final), g_natural,
            g_forced ? ", forced" : "", g_partnerFound ? "found" : "none", flags,
            static_cast<unsigned long long>(busy1), static_cast<unsigned long long>(busy2));
    }
    uint8_t* found = nullptr;
    for (int32_t i = 0; i < rows; ++i) {
        uint8_t* r = g_plan + 0x18 + static_cast<size_t>(i) * kRowSize;
        int32_t type = 0, subtype = 0, id = 0, tags = 0;
        uint32_t flags = 0;
        uintptr_t object = 0, attacker = 0, o58 = 0, o60 = 0, o68 = 0;
        float f78 = 0.0f;
        std::memcpy(&type, r, 4);
        std::memcpy(&object, r + 8, 8);
        std::memcpy(&subtype, r + 0x10, 4);
        std::memcpy(&flags, r + 0x18, 4);
        std::memcpy(&id, r + 0x30, 4);
        std::memcpy(&o58, r + 0x58, 8);
        std::memcpy(&o60, r + 0x60, 8);
        std::memcpy(&o68, r + 0x68, 8);
        std::memcpy(&attacker, r + 0x70, 8);
        std::memcpy(&f78, r + 0x78, 4);
        std::memcpy(&tags, r + 0xC0, 4);
        if (log) {
            Log("fake attack: pair:   row %d: type %d on %s (%llX), subtype %d, flags %X, id %d, "
                "attacker %s, %.3f, %d tags; objects' +0x28: %d %d %d",
                i, type, Who(object, foeComp, comp, katana), static_cast<unsigned long long>(object),
                subtype, flags, id, attacker == jin ? "Jin" : attacker ? "other" : "none", f78, tags,
                OutcomeOf(o58), OutcomeOf(o60), OutcomeOf(o68));
        }
        if (type == 1 && object == foeComp && subtype == 0 && (flags & 8) && !found) {
            found = r;
        }
        // Bout 67: Jin's own plan never holds the foe's row. The game commits a second plan to
        // the target at Jin's move state 2 (+0xB1F620: CommitPlan(target's comp, params
        // +0x988)); the move's params come from Jin's row's objects, so look in them.
        const uintptr_t objects[] = {o58, o60, o68};
        for (int j = 0; j < 3 && !found && type == 0; ++j) {
            int32_t count = -1;
            const uintptr_t inner = objects[j] ? FoeRowIn(objects[j], foeComp, &count) : 0;
            if (log && count > 0) {
                Log("fake attack: pair:     row %d's object %d is a plan of %d rows%s", i, j, count,
                    inner ? ": it holds the foe's reaction row" : "");
            }
            if (inner) {
                found = reinterpret_cast<uint8_t*>(inner);
            }
        }
    }
    // Bouts 67-70: no plan object held the foe's row. The row CommitPlan turns into his pair is
    // small (as bout 70's enemy attacks give Jin: attacker, f78 one tick, no tags), so with a
    // Blocked/Reversed outcome and his half of the move found, build it ourselves.
    alignas(16) static uint8_t synthetic[kRowSize];
    if (ok && !found && g_partnerFound && (g_final == kBlocked || g_final == kReversed) &&
        g_guardOn.load(std::memory_order_relaxed)) {
        std::memset(synthetic, 0, sizeof(synthetic));
        // Flags 0xB as the game's own defender row (bout 72 infighting: type 1, subtype 0,
        // flags B, a real id, the attacker); the id is not known yet, so -1.
        const int32_t one = 1, none = -1, flags8 = 0xB;
        const float tick = 1.0f / kTicksPerSecond;
        std::memcpy(synthetic, &one, 4);             // type 1: a pair
        std::memcpy(synthetic + 8, &foeComp, 8);     // on his comp
        std::memcpy(synthetic + 0x18, &flags8, 4);   // starts it (subtype 0)
        std::memcpy(synthetic + 0x30, &none, 4);     // no row id
        std::memcpy(synthetic + 0x70, &jin, 8);      // the attacker
        std::memcpy(synthetic + 0x78, &tick, 4);
        found = synthetic;
        static int built = 0;
        if (built++ < 30) {
            Log("fake attack: pair:   no row for %llX in the plan: built his pair row ourselves "
                "(outcome %d %s, his half of the move found)",
                static_cast<unsigned long long>(foe), g_final, OutcomeName(g_final));
        }
    }
    bool ready = false;
    if (ok && found && g_partnerFound) {
        // The sync, as +0xA28F60 finds it: {index of the step whose first int is the key's, key+4}.
        int32_t wanted = 0, phase = 0, steps = 0, index = -1;
        std::memcpy(&wanted, g_syncKey, 4);
        std::memcpy(&phase, g_syncKey + 4, 4);
        std::memcpy(&steps, g_partner + 0x10 + 0x420, 4);
        for (int32_t s = 0; wanted >= 0 && s < steps && s < 6 && index < 0; ++s) {
            int32_t first = 0;
            std::memcpy(&first, g_partner + 0x10 + static_cast<size_t>(s) * 0xB0, 4);
            if (first == wanted) {
                index = s;
            }
        }
        if (index < 0) {
            phase = 0;
        }
        Planned& p = *out;
        p = {};
        p.foe = foe;
        p.foeComp = foeComp;
        std::memcpy(&p.id, found + 0x30, 4);
        std::memcpy(p.info, found + 0x70, 8);  // the attacker: Jin
        std::memcpy(p.info + 8, &katana, 8);
        std::memcpy(p.info + 0x10, &row, 8);
        const uintptr_t partnerData = reinterpret_cast<uintptr_t>(g_partner);
        std::memcpy(p.info + 0x18, &partnerData, 8);
        std::memcpy(p.info + 0x20, &index, 4);
        std::memcpy(p.info + 0x24, &phase, 4);
        std::memcpy(p.info + 0x28, found + 0x78, 4);
        int32_t tags = 0;
        std::memcpy(&tags, found + 0xC0, 4);
        tags = tags < 0 ? 0 : tags > 4 ? 4 : tags;
        std::memcpy(p.info + 0x30, found + 0x80, static_cast<size_t>(tags) * 16);
        std::memcpy(p.info + 0x70, &tags, 4);
        ready = true;
        if (log) {
            Log("fake attack: pair:   the foe's reaction: id %d, sync step %d of %d, %d tags",
                p.id, index, steps, tags);
        }
    }
    __try {
        reinterpret_cast<FreePlanFn>(g_base + kFreePlan.offset)(g_plan + 0x18);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pairBroken = true;
        Log("fake attack: pair: freeing the plan FAILED");
    }
    std::memset(g_plan, 0, 0x18);
    *reinterpret_cast<int32_t*>(g_plan + 0x1D18) = 0;
    return ready;
}

void CallPairState(uintptr_t comp, int state, const void* info) {
    __try {
        reinterpret_cast<PairStateFn>(g_base + kPairState.offset)(comp, state, info);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pairBroken = true;
        Log("fake attack: pair: SetPairState(%d) FAILED", state);
    }
}

alignas(16) const uint8_t kNoPair[kInfoSize] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0xFF, 0xFF, 0xFF, 0xFF};  // +0x20 = -1, the rest 0 (as +0xB2157E builds it)

// Starts the planned reaction, as CommitPlan does for the enemy's row.
void StartPair(uintptr_t jin, uintptr_t comp, uintptr_t katana, const Planned& p) {
    // SetPairState reads Jin's current weapon (comp+0x570, +0xB1F0C8) unchecked.
    uintptr_t* weapon = reinterpret_cast<uintptr_t*>(comp + 0x570);
    uintptr_t had = 0;
    if (!ReadValue(comp + 0x570, &had)) {
        return;
    }
    __try {
        *reinterpret_cast<int32_t*>(p.foeComp + 0x1660) = p.id;
        if (!had) {
            *weapon = katana;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    CallPairState(p.foeComp, -1, kNoPair);
    CallPairState(p.foeComp, 0, p.info);
    if (!had) {
        *weapon = 0;
    }
    uintptr_t animation = 0;
    int state = -1;
    ReadValue(p.foeComp + 0x1560, &animation);
    ReadValue(p.foeComp + 0x10B0, &state);
    if (!animation && state != -1) {
        CallPairState(p.foeComp, -1, kNoPair);  // the pair tick would read a null animation
    }
    static int logged = 0;
    if (logged++ < 60) {
        Log("fake attack: pair: %llX %s (pair state %d)", static_cast<unsigned long long>(p.foe),
            animation ? "PLAYS his planned reaction to Jin" : "did NOT start it (no animation), undone",
            state);
    }
    if (animation) {
        Paired* slot = &g_paired[0];
        for (Paired& q : g_paired) {
            if (q.foe == p.foe || !q.foe) {
                slot = &q;
                break;
            }
            if (q.ms < slot->ms) {
                slot = &q;
            }
        }
        *slot = {p.foe, GetTickCount64()};
    }
}

// Ends our pairs that still hold Jin after kPairMs (the game ends them when Jin's move ends).
void EndOldPairs(bool all) {
    const uint64_t now = GetTickCount64();
    const uintptr_t jin = g_jin.load();
    for (Paired& q : g_paired) {
        if (!q.foe || (!all && now - q.ms < kPairMs)) {
            continue;
        }
        uintptr_t foeComp = 0, partner = 0, vt = 0;
        int state = -1;
        if (ReadValue(q.foe, &vt) && ReadValue(q.foe + kComp, &foeComp) && foeComp >= 0x10000 &&
            ReadValue(foeComp + 0x10B0, &state) && state != -1 &&
            ReadValue(foeComp + 0x10B8, &partner) && partner == jin) {
            CallPairState(foeComp, -1, kNoPair);
        }
        q = {};
    }
}

// What a comp or gadget in a plan row is, for the probe's log.
const char* Kind(uintptr_t object, uintptr_t comp, uintptr_t gadget) {
    if (object == comp) {
        return "Jin's comp";
    }
    if (object == gadget) {
        return "the gadget";
    }
    uintptr_t person = 0, vt = 0;
    if (ReadValue(object + 0x28, &person) && ReadValue(person, &vt)) {
        if (vt == g_base + kEnemyVtable) {
            return "an enemy's comp";
        }
        if (vt == g_base + kHeroVtable) {
            return "a hero comp";
        }
    }
    return "other";
}

std::atomic<uint64_t> g_endSufferingUntil{0};
std::atomic<int> g_endSufferingResult{0};
constexpr uint64_t kEndSufferingKey = 0x7C81438F87D68CB5ull;

// The ability Jin's own row of a plan starts on `gadget`, or 0.
uint64_t OwnAbility(const uint8_t* plan, uintptr_t gadget) {
    int32_t rows = 0;
    if (!plan || !ReadValue(reinterpret_cast<uintptr_t>(plan) + 0x1D18, &rows) || rows <= 0 ||
        rows > kMostRows) {
        return 0;
    }
    for (int32_t j = 0; j < rows; ++j) {
        const uintptr_t o = reinterpret_cast<uintptr_t>(plan) + 0x18 + static_cast<uintptr_t>(j) * kRowSize;
        int32_t t = -1;
        uintptr_t mine = 0, ability = 0;
        uint64_t key = 0;
        ReadValue(o, &t);
        ReadValue(o + 8, &mine);
        if (t == 0 && mine == gadget) {
            ReadValue(o + 0x40, &ability);
            ReadValue(ability, &key);
            return key;
        }
    }
    return 0;
}

bool OnEvaluate(uintptr_t comp, uintptr_t gadget, int reason, const void* keys, uint8_t flag,
                uint8_t* spec, int64_t extra, uint8_t* plan);

// While an end-suffering press is pending: Jin's X plans that are not the end-suffering are
// refused, so X is never a whiff. False: not Jin's X in that window (the caller goes on).
bool EndSufferingGate(uintptr_t comp, uintptr_t gadget, int reason, const void* keys, uint8_t flag,
                      uint8_t* spec, int64_t extra, uint8_t* plan, bool* result) {
    const uint64_t until = g_endSufferingUntil.load(std::memory_order_relaxed);
    if (!until || (reason != 0 && reason != 117) || t_ours) {
        return false;
    }
    if (GetTickCount64() > until) {
        g_endSufferingUntil.store(0, std::memory_order_relaxed);
        return false;
    }
    uintptr_t person = 0, vt = 0;
    if (!ReadValue(comp + 0x28, &person) || !ReadValue(person, &vt) || vt != g_base + kHeroVtable) {
        return false;
    }
    const bool ok = g_evaluateHook.call<bool>(comp, gadget, reason, keys, flag, spec, extra, plan);
    const uint64_t ability = ok ? OwnAbility(plan, gadget) : 0;
    if (!ok) {
        *result = false;
        return true;
    }
    if (ability == kEndSufferingKey) {
        g_endSufferingResult.store(1, std::memory_order_relaxed);
        g_endSufferingUntil.store(0, std::memory_order_relaxed);
        Log("finisher: end-suffering: the game offers it (reason %d, gadget %llX): X goes in", reason,
            static_cast<unsigned long long>(gadget));
        *result = true;
        return true;
    }
    g_endSufferingResult.store(-1, std::memory_order_relaxed);
    Log("finisher: end-suffering: the game does not offer it (no prompt; X would start %016llX on "
        "gadget %llX, reason %d): refused, no whiff",
        static_cast<unsigned long long>(ability), static_cast<unsigned long long>(gadget), reason);
    *result = false;
    return true;
}

bool OnEvaluate(uintptr_t comp, uintptr_t gadget, int reason, const void* keys, uint8_t flag,
                uint8_t* spec, int64_t extra, uint8_t* plan) {
    {
        bool result = false;
        if (EndSufferingGate(comp, gadget, reason, keys, flag, spec, extra, plan, &result)) {
            return result;
        }
    }
    uintptr_t person = 0, vt = 0;
    if (!g_probeOn.load(std::memory_order_relaxed) || t_ours || !ReadValue(comp + 0x28, &person) ||
        !ReadValue(person, &vt)) {
        return g_evaluateHook.call<bool>(comp, gadget, reason, keys, flag, spec, extra, plan);
    }
    if (vt != g_base + kHeroVtable) {
        // An enemy's plan that pairs its target (enemies fighting each other, or Jin): how a
        // non-player attacker makes the defender guard, parry or stagger.
        const bool ok = g_evaluateHook.call<bool>(comp, gadget, reason, keys, flag, spec, extra, plan);
        static int pairsLogged = 0;
        int32_t rows = 0;
        if (!ok || !plan || pairsLogged >= 60 ||
            !ReadValue(reinterpret_cast<uintptr_t>(plan) + 0x1D18, &rows) || rows <= 0 ||
            rows > kMostRows) {
            return ok;
        }
        for (int32_t i = 0; i < rows; ++i) {
            const uintptr_t r = reinterpret_cast<uintptr_t>(plan) + 0x18 + static_cast<uintptr_t>(i) * kRowSize;
            int32_t type = 0, subtype = 0, id = 0, archetype = -1;
            uint32_t flags = 0;
            uintptr_t object = 0, defender = 0, keyPtr = 0, mine = 0, defVt = 0, ability = 0;
            uint64_t key = 0, abilityKey = 0;
            int32_t keyCount = 0;
            float f78 = 0.0f;
            ReadValue(r, &type);
            ReadValue(r + 8, &object);
            ReadValue(r + 0x10, &subtype);
            ReadValue(r + 0x18, &flags);
            if (type != 1 || !(flags & 8) || subtype != 0) {
                continue;
            }
            ReadValue(r + 0x30, &id);
            ReadValue(r + 0x78, &f78);
            ReadValue(object + 0x28, &defender);
            ReadValue(defender, &defVt);
            ReadValue(person + 0x3E84, &archetype);
            if (keys) {
                ReadValue(reinterpret_cast<uintptr_t>(keys), &keyPtr);
                ReadValue(reinterpret_cast<uintptr_t>(keys) + 8, &keyCount);
                if (keyCount > 0) {
                    ReadValue(keyPtr, &key);
                }
            }
            // The attacker's own row: the ability he starts.
            for (int32_t j = 0; j < rows; ++j) {
                const uintptr_t o = reinterpret_cast<uintptr_t>(plan) + 0x18 + static_cast<uintptr_t>(j) * kRowSize;
                int32_t t = -1;
                ReadValue(o, &t);
                ReadValue(o + 8, &mine);
                if (t == 0 && mine == gadget) {
                    ReadValue(o + 0x40, &ability);
                    ReadValue(ability, &abilityKey);
                    break;
                }
            }
            ++pairsLogged;
            Log("plan probe: ENEMY %llX (class %d) evaluates reason %d, %d key(s) %016llX, flag %d, "
                "extra %lld, starts %016llX; pairs %s %llX: row %d flags %X id %d %.3f",
                static_cast<unsigned long long>(person), archetype, reason, keyCount,
                static_cast<unsigned long long>(key), flag, static_cast<long long>(extra),
                static_cast<unsigned long long>(abilityKey),
                defVt == g_base + kHeroVtable ? "JIN" : defVt == g_base + kEnemyVtable ? "enemy" : "other",
                static_cast<unsigned long long>(defender), i, flags, id, f78);
        }
        return ok;
    }
    // Before: the arguments, and the spec as the game made it.
    uintptr_t keyPtr = 0, current = 0, specTarget = 0, curKey = 0;
    int32_t keyCount = 0, specKind = -9, specDue = 0;
    uint64_t firstKey = 0;
    if (keys) {
        ReadValue(reinterpret_cast<uintptr_t>(keys), &keyPtr);
        ReadValue(reinterpret_cast<uintptr_t>(keys) + 8, &keyCount);
        if (keyCount > 0) {
            ReadValue(keyPtr, &firstKey);
        }
    }
    if (spec) {
        ReadValue(reinterpret_cast<uintptr_t>(spec) + 0x30, &specKind);
        ReadValue(reinterpret_cast<uintptr_t>(spec) + 0x38, &specTarget);
        ReadValue(reinterpret_cast<uintptr_t>(spec) + 0x150, &specDue);
    }
    ReadValue(gadget + 0x5E8, &current);
    ReadValue(current, &curKey);
    const int now = Now();
    const bool wasDescribing = t_describing;
    t_describing = true;
    g_described = 0;
    g_partnerFound = false;
    const bool ok = g_evaluateHook.call<bool>(comp, gadget, reason, keys, flag, spec, extra, plan);
    t_describing = wasDescribing;
    // Refused plans repeat every frame (bout 62: reasons 117 and 122 on other gadgets): log a
    // refused one only when it differs from the last, at most 20; every plan that passes.
    // Plans that repeat the last one exactly (gadget, reason, key, result) are skipped too.
    static int logged = 0, refusedLogged = 0;
    static uintptr_t lastGadget = 0;
    static int lastReason = -1;
    static uint64_t lastKey = 0;
    static bool lastOk = false;
    if (gadget == lastGadget && reason == lastReason && firstKey == lastKey && ok == lastOk) {
        return ok;
    }
    if (ok ? logged >= 300 : refusedLogged >= 20) {
        return ok;
    }
    ++(ok ? logged : refusedLogged);
    lastGadget = gadget;
    lastReason = reason;
    lastKey = firstKey;
    lastOk = ok;
    int32_t rows = 0;
    if (plan) {
        ReadValue(reinterpret_cast<uintptr_t>(plan) + 0x1D18, &rows);
    }
    rows = rows < 0 || rows > kMostRows ? 0 : rows;
    Log("plan probe: JIN evaluates reason %d on gadget %llX (current %016llX), %d key(s) %016llX, "
        "flag %d, spec %llX kind %d at %llX due %d (now %d), extra %lld, plan %llX -> %s, %d rows, "
        "%d describe(s), partner half %s",
        reason, static_cast<unsigned long long>(gadget), static_cast<unsigned long long>(curKey),
        keyCount, static_cast<unsigned long long>(firstKey), flag,
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(spec)), specKind,
        static_cast<unsigned long long>(specTarget), specDue, now, static_cast<long long>(extra),
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(plan)), ok ? "YES" : "refused",
        rows, g_described, g_partnerFound ? "found" : "none");
    for (int32_t i = 0; i < rows; ++i) {
        const uintptr_t r = reinterpret_cast<uintptr_t>(plan) + 0x18 + static_cast<uintptr_t>(i) * kRowSize;
        int32_t type = 0, subtype = 0, id = 0, tags = 0;
        uint32_t flags = 0;
        uintptr_t object = 0, attacker = 0, o58 = 0, o60 = 0, o68 = 0, ability = 0;
        uint64_t abilityKey = 0;
        float f78 = 0.0f;
        ReadValue(r, &type);
        ReadValue(r + 8, &object);
        ReadValue(r + 0x10, &subtype);
        ReadValue(r + 0x18, &flags);
        ReadValue(r + 0x30, &id);
        ReadValue(r + 0x40, &ability);
        ReadValue(ability, &abilityKey);
        ReadValue(r + 0x58, &o58);
        ReadValue(r + 0x60, &o60);
        ReadValue(r + 0x68, &o68);
        ReadValue(r + 0x70, &attacker);
        ReadValue(r + 0x78, &f78);
        ReadValue(r + 0xC0, &tags);
        Log("plan probe:   row %d: type %d on %s (%llX), subtype %d, flags %X, id %d, ability "
            "%016llX, attacker %s, %.3f, %d tags; objects' +0x28: %d %d %d",
            i, type, Kind(object, comp, gadget), static_cast<unsigned long long>(object), subtype,
            flags, id, static_cast<unsigned long long>(type == 0 ? abilityKey : 0),
            attacker == person ? "Jin" : attacker ? "other" : "none", f78, tags, OutcomeOf(o58),
            OutcomeOf(o60), OutcomeOf(o68));
    }
    return ok;
}

uintptr_t SpecEntry() {
    return (reinterpret_cast<uintptr_t>(g_spec) + 0x28) | 1;
}

// Points our spec at `foe` (building it the first time) and lends it to Jin if his is empty.
void LendSpec(uintptr_t comp, uintptr_t foe) {
    __try {
        if (!g_specBuilt) {
            reinterpret_cast<SpecCtorFn>(g_base + kSpecCtor.offset)(g_spec, foe);
            *reinterpret_cast<uint32_t*>(g_spec + 8) = 0x10000000;  // never released
            g_specBuilt = true;
            g_specTarget = foe;
        } else if (g_specTarget != foe) {
            uintptr_t* object = reinterpret_cast<uintptr_t*>(g_spec + 0x38);
            if (*object) {
                reinterpret_cast<WeakFn>(g_base + kWeakDrop.offset)(*object + 0x10, SpecEntry());
            }
            *reinterpret_cast<int32_t*>(g_spec + 0x30) = 0;  // kind: a person
            *object = foe;
            reinterpret_cast<WeakFn>(g_base + kWeakAdd.offset)(foe + 0x10, SpecEntry());
            g_specTarget = foe;
        }
        uintptr_t* slot = reinterpret_cast<uintptr_t*>(comp + kTarget);
        if (!*slot || *slot == reinterpret_cast<uintptr_t>(g_spec)) {
            *slot = reinterpret_cast<uintptr_t>(g_spec);
            g_specLent = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("fake attack: lending Jin a target failed");
    }
}

void ReturnSpec() {
    if (!g_specLent) {
        return;
    }
    g_specLent = false;
    const uintptr_t comp = g_jinComp.load();
    uintptr_t now = 0;
    if (comp && ReadValue(comp + kTarget, &now) && now == reinterpret_cast<uintptr_t>(g_spec)) {
        *reinterpret_cast<uintptr_t*>(comp + kTarget) = 0;
    }
}

void End() {
    if (!g_active.exchange(false)) {
        return;
    }
    for (int i = 0; i < kMostFoes; ++i) {
        Close(g_foes[i].exchange(0));
    }
    g_foeCount = 0;
    ReturnSpec();
    // The outcome we put on the katana: taken off again, unless a real move replaced it.
    const uintptr_t katana = g_katana.load();
    uintptr_t now = 0;
    if (g_lentOutcome && katana && ReadValue(katana + 0x678, &now) && now == g_lentOutcome) {
        LendOutcome(katana, 0);
    }
    g_lentOutcome = 0;
}

}  // namespace

void Install(uintptr_t base, bool wanted) {
    g_base = base;
    if (!wanted) {
        Log("fake attack: not installed (fake_attack.txt or plan_probe.txt at start installs it)");
        return;
    }
    const Code* codes[] = {&kImpact, &kSoonest, &kAttackId, &kMatch, &kTargetOk, &kPush, &kClose, &kSpecCtor, &kWeakAdd, &kWeakDrop};
    bool all = true;
    for (const Code* c : codes) {
        if (!Matches(*c)) {
            Log("fake attack: +0x%llX is not as expected", static_cast<unsigned long long>(c->offset));
            all = false;
        }
    }
    if (all) {
        g_impactHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kImpact.offset),
                                                 reinterpret_cast<void*>(&OnImpact));
        g_soonestHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSoonest.offset),
                                                  reinterpret_cast<void*>(&OnSoonest));
        g_idHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kAttackId.offset),
                                             reinterpret_cast<void*>(&OnAttackId));
        g_matchHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kMatch.offset),
                                                reinterpret_cast<void*>(&OnMatch));
        g_targetHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kTargetOk.offset),
                                                 reinterpret_cast<void*>(&OnTargetOk));
        const Code* pairCodes[] = {&kEvaluate, &kDescribe, &kFreePlan, &kPairState, &kOutcome,
                                   &kSupports, &kWeaponOutcome, &kRelease};
        bool pairs = true;
        for (const Code* c : pairCodes) {
            if (!Matches(*c)) {
                Log("fake attack: pair: +0x%llX is not as expected",
                    static_cast<unsigned long long>(c->offset));
                pairs = false;
            }
        }
        if (pairs) {
            g_describeHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kDescribe.offset),
                                                       reinterpret_cast<void*>(&OnDescribe));
            g_evaluateHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kEvaluate.offset),
                                                       reinterpret_cast<void*>(&OnEvaluate));
            g_outcomeHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kOutcome.offset),
                                                      reinterpret_cast<void*>(&OnOutcome));
        }
        g_pairReady = pairs && g_describeHook && g_outcomeHook;
        g_hasTagOk = Matches(kHasTag);
    }
    g_ready = all && g_impactHook && g_soonestHook && g_idHook && g_matchHook && g_targetHook;
    Log("fake attack: %s; paired reactions %s", g_ready ? "ready (fake_attack.txt turns it on)" : "NOT ready",
        g_pairReady ? "ready" : "NOT ready");
}

void Remove() {
    g_active.store(false);
    g_impactHook = {};
    g_soonestHook = {};
    g_idHook = {};
    g_matchHook = {};
    g_targetHook = {};
    g_describeHook = {};
    g_evaluateHook = {};
    g_outcomeHook = {};
}

void SetOn(bool on) {
    if (g_on.exchange(on) != on) {
        Log("fake attack: fake_attack.txt: VR swings look like Jin's attacks to enemies: %s",
            on ? "ON" : "off");
    }
}

void SetProbe(bool on) {
    if (g_probeOn.exchange(on) != on) {
        Log("plan probe: plan_probe.txt: log the plans the game evaluates for Jin: %s (hook %s)",
            on ? "ON" : "off", g_evaluateHook ? "ready" : "NOT ready");
    }
}

void SetGuard(bool on) {
    if (g_guardOn.exchange(on) != on) {
        Log("fake attack: fake_guard.txt: the foe's paired reaction (Blocked outcome, SetPairState): %s "
            "(%s)", on ? "ON" : "off", g_pairReady ? "ready" : "NOT ready");
    }
}

bool On() {
    return g_ready && g_on.load(std::memory_order_relaxed);
}

namespace {
// When each person's guard window was last seen open (a short memory, so a window that closes
// between the swing's start and the blade's contact still counts).
struct OpenSeen {
    uintptr_t person = 0;
    uint64_t ms = 0;
};
OpenSeen g_openSeen[16];
std::atomic<uint64_t> g_lastLookMs{0};

int WindowNow(uintptr_t person) {
    __try {
        return reinterpret_cast<HasTagFn>(g_base + kHasTag.offset)(person, 0x10, kGuardWindowTag) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void SeenOpen(uintptr_t person, uint64_t now) {
    OpenSeen* slot = &g_openSeen[0];
    for (OpenSeen& o : g_openSeen) {
        if (o.person == person) {
            slot = &o;
            break;
        }
        if (o.ms < slot->ms) {
            slot = &o;
        }
    }
    *slot = {person, now};
}
}  // namespace

int GuardWindow(uintptr_t person, uint64_t* sinceMs) {
    if (sinceMs) {
        *sinceMs = ~0ull;
    }
    if (!person || !g_hasTagOk || !g_guardOn.load(std::memory_order_relaxed)) {
        return -1;
    }
    const uint64_t now = GetTickCount64();
    const int open = WindowNow(person);
    if (open == 1) {
        SeenOpen(person, now);
    }
    for (const OpenSeen& o : g_openSeen) {
        if (o.person == person && sinceMs) {
            *sinceMs = now - o.ms;
        }
    }
    if (open != 1 && sinceMs && *sinceMs <= kGuardMemoryMs) {
        return 2;
    }
    return open;
}

bool Begin(uintptr_t jin, uintptr_t katana, const uintptr_t* foes, int count, uint64_t key,
           float seconds) {
    End();
    if (!On() || !jin || !katana || count <= 0) {
        return false;
    }
    uintptr_t comp = 0, def = 0, table = 0;
    int32_t rows = 0;
    if (!ReadValue(jin + kComp, &comp) || !ReadValue(katana + 0x28, &def) ||
        !ReadValue(def + 0x350, &table) || !ReadValue(def + 0x358, &rows) || rows <= 0 ||
        rows > 4096) {
        return false;
    }
    uintptr_t row = 0;
    for (int32_t i = 0; i < rows && !row; ++i) {
        uint64_t k = 0;
        if (ReadValue(table + static_cast<uintptr_t>(i) * 0xE0, &k) && k == key) {
            row = table + static_cast<uintptr_t>(i) * 0xE0;
        }
    }
    static int logged = 0;
    if (!row) {
        if (logged++ < 20) {
            Log("fake attack: the katana has no ability %016llX (%d rows)",
                static_cast<unsigned long long>(key), rows);
        }
        return false;
    }
    g_jin.store(jin);
    g_jinComp.store(comp);
    g_katana.store(katana);
    g_row.store(row);
    g_key.store(key);
    g_pairKey = key;
    g_id.fetch_add(1);
    g_tick.store(Now() + static_cast<int>(seconds * kTicksPerSecond));
    g_foeCount = count < kMostFoes ? count : kMostFoes;
    for (int i = 0; i < kMostFoes; ++i) {
        g_foes[i].store(i < g_foeCount ? foes[i] : 0);
    }
    g_startMs = GetTickCount64();
    LendSpec(comp, foes[0]);
    uintptr_t lent = 0;
    if (!ReadValue(comp + kTarget, &lent) || !lent) {
        return false;  // never push an entry of Jin's while his target is empty
    }
    // Plan before the hooks answer for Jin: the game evaluates an opener from an idle Jin, as X
    // does. The first reason that gives a plan is used.
    // Phase 2 only with fake_guard.txt (bout 64: without the Blocked outcome it never paired).
    static Planned planned;
    bool evaluated = false;
    bool pair = false;
    for (const Try& attempt : kTries) {
        if (!g_guardOn.load(std::memory_order_relaxed)) {
            break;
        }
        pair = Plan(jin, comp, katana, row, key, foes[0], attempt, &planned, &evaluated);
        if (evaluated) {
            break;
        }
    }
    if (g_heldOutcome) {
        LendOutcome(katana, g_heldOutcome);  // the katana takes its own reference
        uintptr_t now = 0;
        if (ReadValue(katana + 0x678, &now) && now == g_heldOutcome) {
            g_lentOutcome = g_heldOutcome;
        }
        Release(g_heldOutcome);
        g_heldOutcome = 0;
    }
    g_active.store(true);
    for (int i = 0; i < g_foeCount; ++i) {
        Push(foes[i]);
    }
    if (pair) {
        StartPair(jin, comp, katana, planned);
    }
    if (logged++ < 80) {
        uintptr_t onKatana = 0;
        int carried = -99;
        ReadValue(katana + 0x678, &onKatana);
        ReadValue(onKatana + 0x28, &carried);
        Log("fake attack: Jin attacks %d foe(s) with %016llX, impact in %.2f s (id %X); the ring "
            "entries carry outcome %d %s; paired reaction %s",
            g_foeCount, static_cast<unsigned long long>(key), static_cast<double>(seconds), g_id.load(),
            carried, OutcomeName(carried),
            !g_guardOn.load(std::memory_order_relaxed) ? "off (fake_guard.txt)" : pair ? "STARTED" : "none");
    }
    return true;
}

void ExpectEndSuffering(uint64_t untilTick) {
    g_endSufferingResult.store(0, std::memory_order_relaxed);
    g_endSufferingUntil.store(untilTick, std::memory_order_relaxed);
}

int EndSufferingResult() { return g_endSufferingResult.load(std::memory_order_relaxed); }

void Update(bool swinging) {
    EndOldPairs(!g_on.load(std::memory_order_relaxed));
    if (!g_active.load(std::memory_order_relaxed)) {
        return;
    }
    // While a fake attack lasts, keep looking at the foes' guard windows (GuardWindow's memory).
    if (g_hasTagOk && g_guardOn.load(std::memory_order_relaxed)) {
        const uint64_t now = GetTickCount64();
        for (int i = 0; i < kMostFoes; ++i) {
            const uintptr_t foe = g_foes[i].load(std::memory_order_relaxed);
            if (foe && WindowNow(foe) == 1) {
                SeenOpen(foe, now);
            }
        }
    }
    const uint64_t ms = GetTickCount64() - g_startMs;
    const bool past = Now() > g_tick.load(std::memory_order_relaxed) + kTicksPerSecond / 4;
    if ((!swinging && past) || ms > kLongestMs || !g_on.load(std::memory_order_relaxed)) {
        End();
    }
}

}  // namespace tsv::fakeattack
