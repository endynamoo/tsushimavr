#include "game/FakeAttack.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/CombatArbiter.h"
#include "game/CombatStatesGame.h"
#include "game/DirectAsk.h"
#include "game/DirectBlock.h"
#include "game/GameWriteGame.h"
#include "game/HeavySwing.h"
#include "game/RealHit.h"
#include "game/Tanto.h"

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
// The defender's row as the attacker's own move update builds it, at his state 1 -> 2
// (+0xB26C63..+0xB26E47, old build +0xB25D40 +0xA23..+0xC07; static RE 2026-12-03, v1110):
//   +0x00 type 1, +0x08 the defender's comp, +0x10 subtype 0, +0x18 flags 0xB,
//   +0x20 [[his comp +0x30] +0x18], +0x30 a new id from the game's pair counter
//   (++[+0x1821BFC], +0xB26D8D; old ++[+0x180CB8C], +0xB2689D), +0x70 the attacker,
//   +0x78 the lead of his half (s), +0x80 the tags below his animation has now (16 bytes each:
//   key, type 0x10), +0xC0 their count.
// The id is no table's: 35, 53, 67, 68 in bout 72 are that counter. CommitPlan puts it in his
// comp +0x1660 (+0xB214E1) and the planner names his running pair by it when it plans for him
// again (+0xB0FC2E, +0xB0FC78: the rows that end or keep the pair), so -1 named no pair.
constexpr uintptr_t kPairCounter = 0x1821BFC;
constexpr uint64_t kPairTags[] = {0xDFD5770A05E7C817ull, 0xDFD57709ECD8A454ull,
                                  0x0025BD552CE50AE2ull, 0x0025BD552CE3D14Bull,
                                  0xABD6867E14759CE0ull};
// fake_events.txt. SetMoveState (+0xB1F620; old +0xB1F130) ends every change of a move's state
// with two synchronous events on the global dispatcher, +0x4E5580(+0x1CF2A30, id, data) (old
// +0x4E5780, +0x1CDDD30): 0x98 for the mover (+0xB208C5), 0x99 for the move's target, the
// person of his comp +0x510 (+0xB2091B). The data is the game's variant list: +0x4E3C90 init,
// +0x4E4100(data, person, 0xE) add, +0x4E3DF0 free (old +0x4E3E90, +0x4E4300, +0x4E3FF0).
// An enemy's melee node (its handler +0xA7F7C0, old +0xA7F2D0) on 0x99 looks at his pair
// partner (comp +0x10B8, +0xB17CC0): once the partner's move state (+0x500) has become 4, it
// hashes the outcome on the partner's weapon (+0x570 -> +0x678 -> +0x28; +0xC7DF40, the names
// at +0x12A2E50) and runs the data-driven response picker +0xA7DD30(node, 0, {hash}) (old
// +0xA7D840): his stance (+0xA85590), mode (+0xA842D0), react mode (+0xA85000), his squad
// (+0xAED3E0). After a real X this runs for the enemy X met; a fake attack never changed
// Jin's move state, so no enemy got it.
constexpr Code kDispatch{0x4E5580, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
constexpr Code kEventInit{0x4E3C90, {0x33, 0xC0, 0x89, 0x81, 0x80, 0x00, 0x00, 0x00, 0x48, 0x89, 0x81, 0x88}};
constexpr Code kEventAdd{0x4E4100, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x48, 0x8D, 0x4C}};
constexpr Code kEventFree{0x4E3DF0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0x88, 0x00, 0x00}};
constexpr uintptr_t kDispatcher = 0x1CF2A30;
constexpr int kTargetEvent = 0x99;
constexpr int kPersonVariant = 0xE;
using EventInitFn = void* (*)(void* data);
using EventAddFn = void (*)(void* data, uintptr_t object, int type);
using EventFreeFn = void (*)(void* data);
using DispatchFn = void (*)(uintptr_t dispatcher, int id, void* data);
bool g_eventsOk = false;
std::atomic<bool> g_eventsOn{false};
// What each foe of this fake attack met (NoteContact): -1 nothing yet.
std::atomic<uintptr_t> g_metFoe[kMostFoes];
std::atomic<int> g_metOutcome[kMostFoes];
// Stands in for the outcome on the katana while one event is handled: the handler reads only
// +0x28 (+0xA7F8C6). Its count (+8) is never let down to 0.
alignas(16) uint8_t g_eventOutcome[0x300];
// plan_probe.txt, logging only: what an enemy's melee node does, to see which path raises his
// guard after X and not after a VR swing.
//   +0xA7B0D0(node, gadget, key, spec) (old +0xA7ABE0): plays one of his reactions (block, parry,
//     dodge) on his own weapon, +0x873320(gadget, {key}, 1, 117, spec, -1) (old +0x872EB0);
//     the reactions are scheduled by +0xA87C00 (old +0xA87710) 1/6 to 1/3 s before the
//     incoming attack's impact, from the sets +0xA88A80 picks by his stance and tilt.
//   +0xA85590(node, stance) (old +0xA850A0): his stance (node +0x2A0).
//   +0xA7DD30(node, context, {keys}*, hit) (old +0xA7D840): the response picker; context 0 an
//     attack on him ended (key: its outcome's hash), 1 his hit landed, 2 he was hit.
constexpr Code kReactAbility{0xA7B0D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kStance{0xA85590, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x3B, 0x91, 0xA0}};
constexpr Code kResponse{0xA7DD30, {0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20, 0x4C, 0x89, 0x40, 0x18, 0x89}};
safetyhook::InlineHook g_reactAbilityHook, g_stanceHook, g_responseHook;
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
    // The ability shown to the game as the katana's current one while it evaluates, if the
    // katana has it; 0: the combat stance when the current one is no stance (kNotStances).
    uint64_t from = 0;
};
constexpr Try kTries[] = {{0, true}, {0, false}, {117, true}};
// Jin's heavy attack (HeavySwing.h): Y plans it with reason 118 and its key (bouts 59 and 72),
// in bout 72 from the ability Y's first plan had started (kHeavyStart). Then as the light
// opener's, so that a guard that the heavy plan cannot meet still meets X's block.
constexpr Try kHeavyTries[] = {{heavy::kHeavyReason, true},
                               {heavy::kHeavyReason, true, heavy::kHeavyStart},
                               {0, true},
                               {0, false},
                               {117, true}};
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
    int outcome = -1;  // what the pair is (9 Blocked, 10 Reversed), for fake_events.txt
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
// The memory gate (GameWriteGame.h, docs/MEMORY-SAFETY.md): Jin, his comp and the katana as Begin
// took them, for the writes into them up to 1.5 s later (Plan, StartPair, LendSpec, ReturnSpec,
// TellTarget, End), and the foes Begin was given (their pawns: the generation and their vtable
// guard them). End runs on a death's or a load's frame too. The game's thread only.
game::HeroRef g_jinRef;
game::PartRef g_compRef;  // Jin's comp: while he is the hero and his +kComp still names it
game::CarriedThingRef g_katanaRef;
game::GameObjectRef g_foeRefs[kMostFoes];
// Drop: this foe's ring entry is closed already (End does not close it again).
std::atomic<bool> g_dropped[kMostFoes];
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

// +0x5892D0(person, 0x10, key), or false.
bool HasTagNow(uintptr_t person, uint64_t key) {
    if (!g_hasTagOk || !person) {
        return false;
    }
    __try {
        return reinterpret_cast<HasTagFn>(g_base + kHasTag.offset)(person, 0x10, key);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The stand-in outcome takes a real outcome object's vtable (+0), so that a virtual call on it
// lands on the game's code rather than on 0 (none was seen; static RE only).
void CaptureOutcomeVtable(uintptr_t object) {
    uintptr_t vtable = 0;
    if (object && ReadValue(object, &vtable) && vtable &&
        !*reinterpret_cast<uintptr_t*>(g_eventOutcome)) {
        std::memcpy(g_eventOutcome, &vtable, sizeof(vtable));
    }
}

// The game's choice of how the target meets the attack (see kOutcome). In our own evaluation
// with fake_guard.txt, a Damage, Stun or Miss becomes Blocked when the ability can be blocked.
void OnOutcome(uintptr_t weapon, void* desc, void* partner, const uint64_t* row, uintptr_t spec,
               uintptr_t x, uintptr_t* out) {
    g_outcomeHook.call<void>(weapon, desc, partner, row, spec, x, out);
    if (!out) {
        return;
    }
    {
        uintptr_t made = 0;
        if (ReadValue(reinterpret_cast<uintptr_t>(out), &made)) {
            CaptureOutcomeVtable(made);
        }
    }
    if (!t_describing) {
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
    // Jin's heavy attack is left as the game chose it: a heavy that his open guard does not
    // block is one the game itself does not let him block (+0x87AA70 checks the ability), as Y
    // gets through a shield, and making it Blocked would undo the heavy (HeavySwing.h).
    const bool heavyAttack = g_key.load(std::memory_order_relaxed) == heavy::kHeavyKey;
    // Bout 67: forced with his window closed, the game planned no reaction for him. Only an
    // open guard window is a block (as the game itself decides a real X).
    if (g_guardOn.load(std::memory_order_relaxed) && object && soft && key && window == 1 &&
        !heavyAttack) {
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
            : heavyAttack ? "; kept (Jin's heavy attack: the game's own choice)"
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

// --- plan_probe.txt: an enemy melee node's guard, logging only (see kReactAbility) ---------
struct NodeView {
    uintptr_t person = 0;
    int stance = -99;  // node +0x2A0
    int state = -99;   // node +0x20C, mirrored to [person +0x1670] +0x2A4 for his animation
};

NodeView ViewNode(uintptr_t node) {
    NodeView v;
    ReadValue(node + 0x38, &v.person);
    ReadValue(node + 0x2A0, &v.stance);
    ReadValue(node + 0x20C, &v.state);
    return v;
}

const char* Whose(uintptr_t person) {
    return IsFoe(person) ? "a foe of the fake attack" : "not swung at";
}

uint64_t OnReactAbility(uintptr_t node, uintptr_t gadget, uint64_t key, uintptr_t spec) {
    const uint64_t started = g_reactAbilityHook.call<uint64_t>(node, gadget, key, spec);
    static int logged = 0;
    if (g_probeOn.load(std::memory_order_relaxed) && logged < 150) {
        ++logged;
        const NodeView v = ViewNode(node);
        Log("guard probe: %llX (%s) plays reaction %016llX on gadget %llX: %s (stance %d, node "
            "state %d, fake attack %s, guard window %s)",
            static_cast<unsigned long long>(v.person), Whose(v.person),
            static_cast<unsigned long long>(key), static_cast<unsigned long long>(gadget),
            (started & 0xFF) ? "STARTED" : "refused", v.stance, v.state,
            g_active.load(std::memory_order_relaxed) ? "on" : "off",
            HasTagNow(v.person, kGuardWindowTag) ? "OPEN" : "closed");
    }
    return started;
}

uint64_t OnStance(uintptr_t node, uint32_t stance) {
    const NodeView was = ViewNode(node);
    const uint64_t result = g_stanceHook.call<uint64_t>(node, stance);
    static int logged = 0;
    if (g_probeOn.load(std::memory_order_relaxed) && logged < 150 &&
        was.stance != static_cast<int>(stance)) {
        ++logged;
        Log("guard probe: %llX (%s) stance %d -> %d (node state %d, fake attack %s)",
            static_cast<unsigned long long>(was.person), Whose(was.person), was.stance,
            static_cast<int>(stance), was.state,
            g_active.load(std::memory_order_relaxed) ? "on" : "off");
    }
    return result;
}

void OnResponse(uintptr_t node, int context, const KeyList* keys, uintptr_t hit) {
    const NodeView was = ViewNode(node);
    g_responseHook.call<void>(node, context, keys, hit);
    static int logged = 0;
    if (!g_probeOn.load(std::memory_order_relaxed) || logged >= 150) {
        return;
    }
    ++logged;
    const NodeView now = ViewNode(node);
    uint64_t key = 0;
    int32_t count = 0;
    if (keys) {
        ReadValue(reinterpret_cast<uintptr_t>(&keys->count), &count);
        if (count > 0) {
            ReadValue(reinterpret_cast<uintptr_t>(keys->keys), &key);
        }
    }
    static const char* const kContexts[] = {"an attack on him ended", "his hit landed", "he was hit"};
    Log("guard probe: %llX (%s) responds to %s (%d key(s) %016llX): stance %d -> %d, node "
        "state %d -> %d (fake attack %s)",
        static_cast<unsigned long long>(was.person), Whose(was.person),
        context >= 0 && context <= 2 ? kContexts[context] : "?", count,
        static_cast<unsigned long long>(key), was.stance, now.stance, was.state, now.state,
        g_active.load(std::memory_order_relaxed) ? "on" : "off");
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
    int outcome = -1;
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
    // From the combat stance (see kCombatStance), or from the try's own ability; put back right
    // after.
    uintptr_t current = 0, stance = 0;
    uint64_t currentKey = 0;
    ReadValue(katana + 0x5E8, &current);
    ReadValue(current, &currentKey);
    bool swapped = false;
    uint64_t shown = kCombatStance;
    if (attempt.from) {
        stance = RowOf(katana, attempt.from);
        if (!stance) {
            *due = wasDue;
            return false;  // the katana has no such ability: not evaluated, the next try goes on
        }
        swapped = stance != current;
        shown = attempt.from;
    } else {
        for (uint64_t k : kNotStances) {
            if (currentKey == k && (stance = RowOf(katana, kCombatStance)) != 0) {
                swapped = true;
            }
        }
    }
    t_describing = true;
    t_ours = true;
    __try {
        if (swapped) {  // katana == g_katanaRef's (DeflectAtContact), through the gate
            g_katanaRef.WriteValue<uintptr_t>(0x5E8, stance, "fake attack: the katana's stance row");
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
            g_katanaRef.WriteValue<uintptr_t>(0x5E8, current, "fake attack: the katana's stance row");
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
        if (swapped) {
            Log("fake attack: pair: evaluated with the katana's current ability %016llX, shown to "
                "the game as %s%016llX",
                static_cast<unsigned long long>(currentKey),
                shown == kCombatStance ? "the combat stance " : "",
                static_cast<unsigned long long>(shown));
        } else {
            Log("fake attack: pair: evaluated with the katana's current ability %016llX",
                static_cast<unsigned long long>(currentKey));
        }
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
        // As the attacker's move update builds the defender's row (see kPairCounter): type 1,
        // subtype 0, flags 0xB, a new id from the game's pair counter, his comp's +0x30 +0x18,
        // the attacker, and the tags his animation has now (the guard window among them).
        const int32_t one = 1, flags8 = 0xB;
        const float tick = 1.0f / kTicksPerSecond;
        int32_t id = -1;
        __try {
            id = ++*reinterpret_cast<int32_t*>(g_base + kPairCounter);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            id = -1;
        }
        uintptr_t o30 = 0, o18 = 0;
        if (ReadValue(foeComp + 0x30, &o30) && ReadValue(o30 + 0x18, &o18)) {
            std::memcpy(synthetic + 0x20, &o18, 8);
        }
        int32_t tagCount = 0;
        for (uint64_t tag : kPairTags) {
            if (tagCount < 4 && HasTagNow(foe, tag)) {
                const int32_t type = 0x10;
                uint8_t* t = synthetic + 0x80 + static_cast<size_t>(tagCount) * 16;
                std::memcpy(t, &tag, 8);
                std::memcpy(t + 8, &type, 4);
                ++tagCount;
            }
        }
        std::memcpy(synthetic, &one, 4);             // type 1: a pair
        std::memcpy(synthetic + 8, &foeComp, 8);     // on his comp
        std::memcpy(synthetic + 0x18, &flags8, 4);   // starts it (subtype 0)
        std::memcpy(synthetic + 0x30, &id, 4);       // the game's next pair id
        std::memcpy(synthetic + 0x70, &jin, 8);      // the attacker
        std::memcpy(synthetic + 0x78, &tick, 4);
        std::memcpy(synthetic + 0xC0, &tagCount, 4);
        found = synthetic;
        static int built = 0;
        if (built++ < 30) {
            Log("fake attack: pair:   no row for %llX in the plan: built his pair row ourselves "
                "(outcome %d %s, his half of the move found; id %d, %d tag(s))",
                static_cast<unsigned long long>(foe), g_final, OutcomeName(g_final), id, tagCount);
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
        p.outcome = g_final;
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

// Starts the planned reaction, as CommitPlan does for the enemy's row. True if he plays it.
bool StartPair(uintptr_t jin, uintptr_t comp, uintptr_t katana, const Planned& p) {
    // SetPairState reads Jin's current weapon (comp+0x570, +0xB1F0C8) unchecked. `comp` is
    // g_compRef's (DeflectAtContact): its writes through the gate.
    static const char* const kWeaponSite = "fake attack: Jin's weapon for the pair";
    uintptr_t had = 0;
    if (!ReadValue(comp + 0x570, &had)) {
        return false;
    }
    __try {
        *reinterpret_cast<int32_t*>(p.foeComp + 0x1660) = p.id;  // FRESH: read in Plan this call
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!had && !g_compRef.WriteValue<uintptr_t>(0x570, katana, kWeaponSite)) {
        return false;
    }
    CallPairState(p.foeComp, -1, kNoPair);
    CallPairState(p.foeComp, 0, p.info);
    if (!had) {
        g_compRef.WriteValue<uintptr_t>(0x570, 0, kWeaponSite);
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
        *slot = {p.foe, GetTickCount64(), p.outcome};
    }
    return animation != 0;
}

// Whether `foe`'s pair still holds Jin (his pair state is not -1, his partner is Jin), and his
// comp.
bool Holds(uintptr_t foe, uintptr_t jin, uintptr_t* foeComp) {
    uintptr_t comp = 0, partner = 0;
    int state = -1;
    if (foe && jin && ReadValue(foe + kComp, &comp) && comp >= 0x10000 &&
        ReadValue(comp + 0x10B0, &state) && state != -1 && ReadValue(comp + 0x10B8, &partner) &&
        partner == jin) {
        if (foeComp) {
            *foeComp = comp;
        }
        return true;
    }
    return false;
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

// --- The game's assassinations: the tanto's alone (Tanto.h JudgeGameAssassination) ---------
std::atomic<uint64_t> g_assassinUntil{0};    // the mod's own press (AllowAssassination)
std::atomic<uint64_t> g_assassinRefusedAt{0};  // the last refusal: what did the press do then?
std::atomic<uint32_t> g_assassinRefusals{0};
std::atomic<uint64_t> g_assassinLoggedAt{0};

// The carried thing's type ([[thing+0x28]+0x330]: 5 the game's hidden tanto, 6 the tanto at
// his waist, 7 the katana), or -1.
int32_t ThingType(uintptr_t thing) {
    uintptr_t data = 0;
    int32_t type = -1;
    if (!ReadValue(thing + 0x28, &data) || !ReadValue(data + 0x330, &type)) {
        return -1;
    }
    return type;
}

bool IsJinsComp(uintptr_t comp) {
    uintptr_t person = 0, vt = 0;
    return ReadValue(comp + 0x28, &person) && ReadValue(person, &vt) && vt == g_base + kHeroVtable;
}

// After the game's evaluator said yes to a plan: true if it is Jin's, one of the game's
// assassinations, and Tanto.h JudgeGameAssassination refuses it (the tanto is not in the hand).
// Logs the verdicts (the first five, then once a second), and, right after a refusal, what the
// same press went to instead.
bool RefuseAssassination(uintptr_t comp, uintptr_t gadget, int reason, const uint8_t* plan) {
    if (t_ours || !plan || !IsJinsComp(comp)) {
        return false;
    }
    const uint64_t ability = OwnAbility(plan, gadget);
    const uint64_t now = GetTickCount64();
    if (!tanto::IsGameAssassination(ability)) {
        uint64_t refused = g_assassinRefusedAt.load(std::memory_order_relaxed);
        if (refused && now - refused <= 60 &&
            g_assassinRefusedAt.compare_exchange_strong(refused, 0)) {
            Log("assassination: after the refusal the press went to thing %llX (type %d, reason "
                "%d): its ability %016llX%s",
                static_cast<unsigned long long>(gadget), ThingType(gadget), reason,
                static_cast<unsigned long long>(ability),
                ability == 0x74BF08798839B183ull || ability == 0x74BF08798839B184ull
                    ? " (the katana's light attack)"
                    : "");
        }
        return false;
    }
    const realhit::RightHand hand = realhit::RightHandNow();
    const bool ours = now <= g_assassinUntil.load(std::memory_order_relaxed);
    const tanto::AssassinVerdict verdict =
        tanto::JudgeGameAssassination(ability, hand.tanto, ours, hand.posed);
    const bool refuse = verdict == tanto::AssassinVerdict::Refused;
    const uint32_t n = refuse ? g_assassinRefusals.fetch_add(1, std::memory_order_relaxed) + 1 : 0;
    if (refuse) {
        g_assassinRefusedAt.store(now, std::memory_order_relaxed);
    }
    const uint64_t logged = g_assassinLoggedAt.load(std::memory_order_relaxed);
    if ((refuse && n <= 5) || now - logged >= 1000) {
        g_assassinLoggedAt.store(now, std::memory_order_relaxed);
        if (refuse) {
            Log("assassination refused: %s (the game's %016llX on thing %llX, type %d, reason "
                "%d; refusal %u): the press goes on to the katana's own X",
                hand.blade ? "katana in hand" : "nothing in hand",
                static_cast<unsigned long long>(ability), static_cast<unsigned long long>(gadget),
                ThingType(gadget), reason, n);
        } else {
            Log("assassination %s (the game's %016llX on thing %llX, type %d, reason %d)",
                tanto::AssassinVerdictText(verdict), static_cast<unsigned long long>(ability),
                static_cast<unsigned long long>(gadget), ThingType(gadget), reason);
        }
    }
    return refuse;
}

// --- The backstab: the stealth check without its awareness test, for one target (Backstab.h) ---
// [static, build v1053.9.1110.1020] +0x8E8E90(hero, target, u8 skipAware) -> bool: whether `hero`
// may stealth-kill `target`. No for a dead target (+0x3DFC 3), a status tag on either, or a
// target the game will not take (+0x6919B0, +0x5892D0 kind 7, a holder at +0x1668). Unless
// `skipAware`, also no for a target aware of him (+0x957930 on target+0x39B0 at the threshold)
// who passes the perception test (+0x94FCB0), unless the hero has status 18, Vanish
// (+0x690C40). Called with 0 by the assassination's own checks (+0xCA9048, and the condition
// +0xCEB080). The hook passes 1 only for the backstab's target until its window ends, so only the
// awareness test is skipped, and only for that ask; every other answer is the game's.
constexpr uintptr_t kStealthCheck = 0x8E8E90;
constexpr uint8_t kStealthCheckBytes[20] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                            0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40};
safetyhook::InlineHook g_stealthHook;
std::atomic<uintptr_t> g_stealthTarget{0};
std::atomic<uint64_t> g_stealthUntil{0};
std::atomic<uint32_t> g_stealthAsked{0};  // checks seen in the window
std::atomic<uint32_t> g_stealthYes{0};    // of them, answered yes

uint8_t OnStealthCheck(uintptr_t hero, uintptr_t target, uint8_t skipAware) {
    const uintptr_t mine = g_stealthTarget.load(std::memory_order_relaxed);
    const bool window = mine != 0 && target == mine &&
                        GetTickCount64() <= g_stealthUntil.load(std::memory_order_relaxed);
    const uint8_t answer =
        g_stealthHook.call<uint8_t>(hero, target, static_cast<uint8_t>(window ? 1 : skipAware));
    if (window) {
        g_stealthAsked.fetch_add(1, std::memory_order_relaxed);
        if (answer) {
            g_stealthYes.fetch_add(1, std::memory_order_relaxed);
        }
    }
    return answer;
}

bool StealthCheckMatches() {
    return std::memcmp(reinterpret_cast<const void*>(g_base + kStealthCheck), kStealthCheckBytes,
                       sizeof(kStealthCheckBytes)) == 0;
}

void InstallStealthHook(uintptr_t base) {
    if (g_stealthHook) {
        return;
    }
    if (StealthCheckMatches()) {
        g_stealthHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kStealthCheck),
                                                  reinterpret_cast<void*>(&OnStealthCheck));
    }
    Log("backstab: the stealth check +0x%X %s", static_cast<unsigned>(kStealthCheck),
        g_stealthHook ? "found and hooked (its awareness test is skipped only for a backstab's "
                        "target, in its ask)"
                      : "NOT hooked (its bytes differ): a backstab on an aware enemy is the game's "
                        "to refuse");
}

bool EvaluateLogged(uintptr_t comp, uintptr_t gadget, int reason, const void* keys,
                    uint8_t flag, uint8_t* spec, int64_t extra, uint8_t* plan);

// DirectBlock.h (migration step 5): Jin's plans for an LB reason, which the button dispatcher
// (+0xB22530) makes and commits without the ability ask. Logged (the find-only probe: the
// reason, the thing, the plan's ability, the thing's current move and the reasons it leads on
// by), learned when the mod's own LB for the game is down, and, while the mod holds a guard it
// asked by key, a yes for LB up on its thing is refused (LB is "still down"). True: refuse.
bool OnLbPlan(uintptr_t comp, uintptr_t gadget, int reason, bool ok, const uint8_t* plan) {
    namespace db = tsv::directblock;
    if (t_ours || !db::IsLbReason(reason) || !IsJinsComp(comp)) {
        return false;
    }
    const uint64_t now = GetTickCount64();
    const bool ours = directask::g_ownAsk.load(std::memory_order_relaxed);
    const bool refuse = ok && db::Held().RefuseUp(now, reason, gadget, ours);
    const uint64_t ability = ok ? OwnAbility(plan, gadget) : 0;
    const int type = ThingType(gadget);
    const bool expecting = db::Expecting(now);
    if (ok && !refuse && reason != db::kUp) {
        db::g_lbAbility.store(ability, std::memory_order_relaxed);
        db::g_lbReason.store(reason, std::memory_order_relaxed);
        db::g_lbPlan.store(reinterpret_cast<uintptr_t>(plan), std::memory_order_relaxed);
    }
    static db::Pace pace;
    static db::Pace refusals;
    // Refused plans repeat every frame (LB up on a thing whose move does not lead on by it):
    // only yes plans and those in the mod's own window are logged.
    if ((ok || expecting) && (refuse ? refusals.Take(now) : pace.Take(now))) {
        uintptr_t node = 0, list = 0;
        uint64_t current = 0;
        int32_t count = 0;
        char reasons[96] = "?";
        if (ReadValue(gadget + 0x5E8, &node) && node && ReadValue(node, &current) &&
            ReadValue(node + 0x40, &list) && ReadValue(node + 0x48, &count)) {
            int at = 0;
            reasons[0] = 0;
            for (int32_t i = 0; i < count && i < 16 && at < 88; ++i) {
                int32_t r = 0;
                ReadValue(list + static_cast<uintptr_t>(i) * 4, &r);
                at += std::snprintf(reasons + at, sizeof(reasons) - at, "%s%d", i ? "," : "", r);
            }
            if (count > 16 && at < 90) std::snprintf(reasons + at, sizeof(reasons) - at, ",...");
        }
        Log("block probe: Jin's %s (reason %d) on his type-%d thing %llX: %s%s%016llX; its move "
            "was %016llX, which leads on by [%s] (%d)%s%s",
            db::ReasonName(reason), reason, type, static_cast<unsigned long long>(gadget),
            refuse ? "REFUSED (the mod holds the guard it asked: LB is still down for the game) "
                   : ok ? "the game said yes, plan " : "the game said no",
            ok ? "starts " : " ", static_cast<unsigned long long>(ability),
            static_cast<unsigned long long>(current), reasons, count,
            expecting ? "; the mod's LB for the game is down" : "",
            db::Held().Holding(now) ? "; the mod holds an asked guard" : "");
    }
    if (ok && !refuse && db::NoteGuardPlan(now, reason, type, ability, ours)) {
        Log("direct: the guard LEARNED: the game took the mod's %s (reason %d) as ability %016llX "
            "on Jin's type-%d thing %llX; asked by key from now on (vr_input.txt block_direct)",
            db::ReasonName(reason), reason, static_cast<unsigned long long>(ability), type,
            static_cast<unsigned long long>(gadget));
    }
    return refuse;
}

// The evaluate hook: the end-suffering gate and plan_probe.txt's lines (EvaluateLogged), then
// the assassination gate on what the game planned. A refused plan is freed by the caller, as
// for any no (the dispatcher +0xB22530 at +0xB228B1, the ask +0xB12630 at +0xB1271E).
bool OnEvaluate(uintptr_t comp, uintptr_t gadget, int reason, const void* keys, uint8_t flag,
                uint8_t* spec, int64_t extra, uint8_t* plan) {
    const bool ok = EvaluateLogged(comp, gadget, reason, keys, flag, spec, extra, plan);
    if (OnLbPlan(comp, gadget, reason, ok, plan)) {
        return false;  // the dispatcher frees the plan, as for any no
    }
    const bool yes = ok && !RefuseAssassination(comp, gadget, reason, plan);
    // DirectAsk.h step 4: the plan the game took for the mod's X of a finisher or an execution
    // (its key is not in the logs: the X goes through here, never through the ability ask). Its
    // ability is asked by key from then on (RealHit.cpp AskXMove).
    if (yes && !t_ours && directask::Learn().xUntil.load(std::memory_order_relaxed) != 0 &&
        IsJinsComp(comp)) {
        const uint64_t ability = OwnAbility(plan, gadget);
        const int type = ThingType(gadget);
        const int move = directask::Learn().xMove.load(std::memory_order_relaxed);
        if (directask::NoteXPlan(GetTickCount64(), ability, type,
                                 directask::g_ownAsk.load(std::memory_order_relaxed))) {
            Log("direct: %s LEARNED: the game took the mod's X as ability %016llX on Jin's type-%d "
                "thing %llX (reason %d); asked by key from now on (vr_input.txt %s)",
                directask::kXSpecs[move].name, static_cast<unsigned long long>(ability), type,
                static_cast<unsigned long long>(gadget), reason, directask::kXSpecs[move].word);
        }
    }
    return yes;
}

bool EvaluateLogged(uintptr_t comp, uintptr_t gadget, int reason, const void* keys,
                    uint8_t flag, uint8_t* spec, int64_t extra, uint8_t* plan) {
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
        // Jin's target slot: `comp` is g_compRef's (Begin took it just before), through the gate.
        const uintptr_t ours = reinterpret_cast<uintptr_t>(g_spec);
        uintptr_t lent = 0;
        if (comp == g_compRef.Address() && g_compRef.ReadValue(kTarget, &lent) && (!lent || lent == ours) &&
            g_compRef.WriteValue<uintptr_t>(kTarget, ours, "fake attack: Jin's target lent")) {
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
    // Jin's comp as Begin took it, through the gate: after a load (another hero) nothing is
    // written; a death keeps him the hero, so his target is still given back.
    uintptr_t now = 0;
    if (g_compRef.ReadValue(kTarget, &now) && now == reinterpret_cast<uintptr_t>(g_spec)) {
        g_compRef.WriteValue<uintptr_t>(kTarget, 0, "fake attack: Jin's target given back");
    }
}

// fake_events.txt: tells `foe` that Jin's move is now in `state`, as SetMoveState tells the
// move's target (event 0x99, see kDispatch). Jin's comp shows `state` (and, at 4, the katana
// `outcome`) only while the event is handled; then all is put back. Nothing if Jin runs a real
// move (the game tells him itself) or `foe`'s pair partner is someone else.
// TellTarget's parts under SEH (apart: TellTarget holds refs, which a __try cannot sit beside).
// Our stand-in outcome (MOD-OWN, g_eventOutcome) for `outcome`.
bool StandInOutcome(int outcome) {
    __try {
        *reinterpret_cast<int32_t*>(g_eventOutcome + 8) = 0x10000000;
        *reinterpret_cast<int32_t*>(g_eventOutcome + 0x28) = outcome;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's event 0x99 to `foe` (kDispatch), as SetMoveState tells the move's target.
bool DispatchTargetEvent(uintptr_t foe) {
    alignas(16) uint8_t data[0xA0] = {};  // 8 variants of 16 bytes, +0x80 count, +0x88 owner
    __try {
        reinterpret_cast<EventInitFn>(g_base + kEventInit.offset)(data);
        reinterpret_cast<EventAddFn>(g_base + kEventAdd.offset)(data, foe, kPersonVariant);
        reinterpret_cast<DispatchFn>(g_base + kDispatch.offset)(g_base + kDispatcher, kTargetEvent, data);
        reinterpret_cast<EventFreeFn>(g_base + kEventFree.offset)(data);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void TellTarget(uintptr_t foe, const game::GameObjectRef& foeRef, int state, int outcome) {
    const uintptr_t jin = g_jin.load(), comp = g_jinComp.load(), katana = g_katana.load();
    // The memory gate: every write below goes into objects Begin took (up to 1.5 s ago; End runs
    // on a death's or a load's frame too): Jin's comp, the katana and the foe's comp.
    static const char* const kSite = "fake attack: an event told to a foe";
    if (foeRef.Address() != foe || !g_compRef.Allow(kSite) || !g_katanaRef.Allow(kSite) ||
        !foeRef.Allow(kSite)) {
        return;
    }
    uintptr_t foeComp = 0, partner = 0, weapon = 0, onKatana = 0;
    int32_t jinState = 0, pairState = 0;
    if (!g_eventsOk || !jin || !comp || !katana || !foe || !ReadValue(foe + kComp, &foeComp) ||
        foeComp < 0x10000 || !ReadValue(comp + 0x500, &jinState) || jinState != -1 ||
        !ReadValue(comp + 0x570, &weapon) || !ReadValue(katana + 0x678, &onKatana) ||
        !ReadValue(foeComp + 0x10B0, &pairState) || !ReadValue(foeComp + 0x10B8, &partner)) {
        return;
    }
    // His partner must be Jin, as after a real X that met him (it pairs him). Not paired and
    // nobody in the slot: Jin only for this event. The slot is a weak link (+0xB1F016 adds it
    // with +0x8427A0); empty, it is in no list, so a plain write and a plain clear are safe.
    const bool lend = pairState == -1 && partner == 0;
    if (partner != jin && !lend) {
        return;
    }
    CaptureOutcomeVtable(onKatana);
    if (state == 4 && outcome >= 0 && !*reinterpret_cast<uintptr_t*>(g_eventOutcome)) {
        static int skipped = 0;
        if (skipped++ < 5) {
            Log("fake attack: events: no outcome object seen yet to stand in for; %llX not told",
                static_cast<unsigned long long>(foe));
        }
        return;
    }
    // Jin's comp +0x500 (state) and +0x570 (weapon), the katana's +0x678 (outcome), the foe's
    // comp +0x10B8 (partner): each through its ref (the foe's comp as a part of his pawn).
    game::PartRef foeCompRef;
    foeCompRef.TakePart(foeComp, foeRef, kComp);
    const uintptr_t stand = reinterpret_cast<uintptr_t>(g_eventOutcome);
    bool failed = !StandInOutcome(outcome);
    // As before: a write that does not go in (a fault; the refs were valid just above) is a
    // failure, and nothing is told.
    failed = failed || !g_compRef.WriteValue<int32_t>(0x500, state, kSite);
    if (!failed && !weapon) {
        failed = !g_compRef.WriteValue<uintptr_t>(0x570, katana, kSite);
    }
    if (!failed && state == 4 && outcome >= 0) {
        failed = !g_katanaRef.WriteValue<uintptr_t>(0x678, stand, kSite);
    }
    if (!failed && lend) {
        failed = !foeCompRef.WriteValue<uintptr_t>(0x10B8, jin, kSite);
    }
    if (!failed) {
        failed = !DispatchTargetEvent(foe);
    }
    // Put back what is still ours, through the same refs (each read again first; a refusal there
    // is logged by the gate and leaves it).
    uintptr_t nowPartner = 0, nowOutcome = 0, nowWeapon = 0;
    int32_t nowState = 0;
    if (lend && foeCompRef.ReadValue(0x10B8, &nowPartner) && nowPartner == jin) {
        foeCompRef.WriteValue<uintptr_t>(0x10B8, 0, kSite);
    }
    if (g_katanaRef.ReadValue(0x678, &nowOutcome) && nowOutcome == stand) {
        g_katanaRef.WriteValue<uintptr_t>(0x678, onKatana, kSite);
    }
    if (!weapon && g_compRef.ReadValue(0x570, &nowWeapon) && nowWeapon == katana) {
        g_compRef.WriteValue<uintptr_t>(0x570, 0, kSite);
    }
    if (g_compRef.ReadValue(0x500, &nowState) && nowState == state) {
        g_compRef.WriteValue<int32_t>(0x500, -1, kSite);
    }
    static int logged = 0;
    if (failed) {
        g_eventsOk = false;
        Log("fake attack: events: telling %llX that Jin's move is in state %d FAILED; events are "
            "off until the game restarts", static_cast<unsigned long long>(foe), state);
    } else if (state == 4) {
        combatstates::NoteAttackEnded(foe);
    }
    if (!failed && state == 4 && logged++ < 60) {
        Log("fake attack: events: told %llX that Jin's move ended (state 4) with %d %s%s",
            static_cast<unsigned long long>(foe), outcome, OutcomeName(outcome),
            lend ? " (Jin his partner for the event only)" : "");
    }
}

// What `foe` met in the fake attack now ending: his NoteContact, else his pair's outcome, else -1.
int MetBy(uintptr_t foe) {
    for (int i = 0; i < kMostFoes; ++i) {
        if (g_metFoe[i].load(std::memory_order_relaxed) == foe) {
            const int outcome = g_metOutcome[i].load(std::memory_order_relaxed);
            if (outcome >= 0) {
                return outcome;
            }
        }
    }
    for (const Paired& q : g_paired) {
        if (q.foe == foe && q.ms >= g_startMs) {
            return q.outcome;
        }
    }
    return -1;
}

void End() {
    if (!g_active.exchange(false)) {
        return;
    }
    uintptr_t met[kMostFoes] = {};
    game::GameObjectRef metRefs[kMostFoes];  // the memory gate: the foes as Begin took them
    int outcomes[kMostFoes] = {};
    for (int i = 0; i < kMostFoes; ++i) {
        met[i] = g_foes[i].load();
        metRefs[i] = g_foeRefs[i];
        g_foeRefs[i].Reset();
        outcomes[i] = met[i] ? MetBy(met[i]) : -1;
        g_metFoe[i].store(0);
        g_metOutcome[i].store(-1);
    }
    for (int i = 0; i < kMostFoes; ++i) {
        const uintptr_t foe = g_foes[i].exchange(0);
        if (!g_dropped[i].exchange(false)) {
            Close(foe);
        }
    }
    g_foeCount = 0;
    // As SetMoveState does after closing the ring entries: the move "went" through state 2 to 4
    // for each foe it met (a Miss has no name to respond to, +0x12A2E50). Only while the katana
    // is still what the right hand fights with (the combat arbiter): not once the bow is out.
    if (g_eventsOn.load(std::memory_order_relaxed) && arbiter::MayFightWithSword()) {
        for (int i = 0; i < kMostFoes; ++i) {
            if (met[i] && outcomes[i] >= 0 && outcomes[i] != 7 && outcomes[i] != 8) {
                TellTarget(met[i], metRefs[i], 2, -1);  // so that his node sees a change to 4 (node +0x404)
                TellTarget(met[i], metRefs[i], 4, outcomes[i]);
            }
        }
    }
    ReturnSpec();
    // The outcome we put on the katana: taken off again, unless a real move replaced it.
    const uintptr_t katana = g_katana.load();
    uintptr_t now = 0;
    if (g_lentOutcome && katana && ReadValue(katana + 0x678, &now) && now == g_lentOutcome &&
        katana == g_katanaRef.Address() && g_katanaRef.Allow("fake attack: the lent outcome taken off the katana")) {
        LendOutcome(katana, 0);  // a game call that writes into the katana: through the gate's check
    }
    g_lentOutcome = 0;
}

// The evaluate hook alone when fake attack did not install it (no fake_attack.txt, or its other
// functions differ): the game's assassinations are the tanto's alone whatever the files say.
void InstallAssassinationGate(uintptr_t base) {
    InstallStealthHook(base);
    if (!g_evaluateHook && Matches(kEvaluate)) {
        g_evaluateHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kEvaluate.offset),
                                                   reinterpret_cast<void*>(&OnEvaluate));
    }
    Log("assassination: the gate %s (the game's assassinations only with the tanto in the "
        "right hand; the evaluator +0x%X %s)",
        g_evaluateHook ? "is in" : "is NOT in: the game's assassinations are as the game wants",
        static_cast<unsigned>(kEvaluate.offset),
        g_evaluateHook ? "found and hooked" : "NOT found (its bytes differ) or not hooked");
}

}  // namespace

void Install(uintptr_t base, bool wanted) {
    g_base = base;
    if (!wanted) {
        Log("fake attack: not installed (fake_attack.txt or plan_probe.txt at start installs it)");
        InstallAssassinationGate(base);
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
        g_eventsOk = Matches(kDispatch) && Matches(kEventInit) && Matches(kEventAdd) &&
                     Matches(kEventFree);
        // plan_probe.txt's guard lines: logging hooks on the enemies' melee node.
        if (Matches(kReactAbility) && Matches(kStance) && Matches(kResponse)) {
            g_reactAbilityHook = safetyhook::create_inline(
                reinterpret_cast<void*>(base + kReactAbility.offset), reinterpret_cast<void*>(&OnReactAbility));
            g_stanceHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kStance.offset),
                                                     reinterpret_cast<void*>(&OnStance));
            g_responseHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kResponse.offset),
                                                       reinterpret_cast<void*>(&OnResponse));
        } else {
            Log("guard probe: the melee node's functions are not as expected: not probed");
        }
    }
    g_ready = all && g_impactHook && g_soonestHook && g_idHook && g_matchHook && g_targetHook;
    InstallAssassinationGate(base);
    Log("fake attack: %s; paired reactions %s; events %s; guard probe %s",
        g_ready ? "ready (fake_attack.txt turns it on)" : "NOT ready",
        g_pairReady ? "ready" : "NOT ready", g_eventsOk ? "ready" : "NOT ready",
        g_reactAbilityHook && g_stanceHook && g_responseHook ? "ready" : "NOT ready");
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
    g_reactAbilityHook = {};
    g_stanceHook = {};
    g_responseHook = {};
}

void SetOn(bool on) {
    if (g_on.exchange(on) != on) {
        Log("fake attack: fake_attack.txt: VR swings look like Jin's attacks to enemies: %s",
            on ? "ON" : "off");
    }
}

void AllowAssassination(uint64_t untilTick) {
    g_assassinUntil.store(untilTick, std::memory_order_relaxed);
}

void AllowStealthKill(uintptr_t target, uint64_t untilTick) {
    g_stealthAsked.store(0, std::memory_order_relaxed);
    g_stealthYes.store(0, std::memory_order_relaxed);
    g_stealthUntil.store(untilTick, std::memory_order_relaxed);
    g_stealthTarget.store(target, std::memory_order_relaxed);
}

StealthChecks StealthCheckCounts() {
    return {g_stealthHook ? true : false, g_stealthAsked.load(std::memory_order_relaxed),
            g_stealthYes.load(std::memory_order_relaxed)};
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

void SetEvents(bool on) {
    if (g_eventsOn.exchange(on) != on) {
        Log("fake attack: fake_events.txt: a foe a VR swing met is told Jin's move ended (event "
            "0x99, his response to its outcome): %s (%s)", on ? "ON" : "off",
            g_eventsOk ? "ready" : "NOT ready");
    }
}

void NoteContact(uintptr_t foe, int outcome) {
    if (!foe) {
        return;
    }
    for (int i = 0; i < kMostFoes; ++i) {
        if (g_foes[i].load(std::memory_order_relaxed) == foe) {
            g_metFoe[i].store(foe, std::memory_order_relaxed);
            g_metOutcome[i].store(outcome, std::memory_order_relaxed);
            return;
        }
    }
}

void Drop(uintptr_t foe) {
    if (!foe || !g_active.load(std::memory_order_relaxed)) {
        return;
    }
    for (int i = 0; i < kMostFoes; ++i) {
        if (g_foes[i].load(std::memory_order_relaxed) == foe && !g_dropped[i].exchange(true)) {
            Close(foe);
            static int logged = 0;
            if (logged++ < 40) {
                Log("fake attack: %llX's ring entry closed at the blade's contact (enemy_react.txt: the "
                    "swing's outcome is decided, no late guard of the game's for it)",
                    static_cast<unsigned long long>(foe));
            }
            return;
        }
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

int PeekGuardWindow(uintptr_t person) {
    return person && g_hasTagOk && g_guardOn.load(std::memory_order_relaxed) ? WindowNow(person) : -1;
}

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
           float seconds, const char* why) {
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
    // The memory gate: what the writes up to 1.5 s from now may go into.
    g_jinRef.Take(jin);
    g_compRef.TakePart(comp, g_jinRef, kComp);
    g_katanaRef.Take(katana);
    g_row.store(row);
    g_key.store(key);
    g_pairKey = key;
    g_id.fetch_add(1);
    g_tick.store(Now() + static_cast<int>(seconds * kTicksPerSecond));
    g_foeCount = count < kMostFoes ? count : kMostFoes;
    for (int i = 0; i < kMostFoes; ++i) {
        g_foes[i].store(i < g_foeCount ? foes[i] : 0);
        if (i < g_foeCount) {
            g_foeRefs[i].Take(foes[i]);
        } else {
            g_foeRefs[i].Reset();
        }
        g_dropped[i].store(false);
        g_metFoe[i].store(0);
        g_metOutcome[i].store(-1);
    }
    g_startMs = GetTickCount64();
    LendSpec(comp, foes[0]);
    uintptr_t lent = 0;
    if (!ReadValue(comp + kTarget, &lent) || !lent) {
        return false;  // never push an entry of Jin's while his target is empty
    }
    // Only the warning now (bout 93, the combat arbiter): no plan, so no outcome and no pair at
    // the swing's telling. The foes' guard rises from the ring entry, as before an X lands; the
    // paired deflect waits for the blade to meet an open guard (DeflectAtContact).
    g_active.store(true);
    for (int i = 0; i < g_foeCount; ++i) {
        Push(foes[i]);
    }
    if (logged++ < 80) {
        uintptr_t onKatana = 0;
        int carried = -99;
        ReadValue(katana + 0x678, &onKatana);
        ReadValue(onKatana + 0x28, &carried);
        Log("fake attack: Jin attacks %d foe(s) with %016llX%s%s%s, impact in %.2f s (id %X); the "
            "ring entries carry outcome %d %s; paired reaction %s",
            g_foeCount, static_cast<unsigned long long>(key), why ? " (" : "", why ? why : "",
            why ? ")" : "", static_cast<double>(seconds), g_id.load(), carried,
            OutcomeName(carried),
            g_guardOn.load(std::memory_order_relaxed) ? "at contact only (an open guard met)"
                                                      : "off (fake_guard.txt)");
    }
    return true;
}

bool DeflectAtContact(uintptr_t foe) {
    static int logged = 0;
    if (!foe || !g_active.load() || !g_guardOn.load(std::memory_order_relaxed) || !g_pairReady ||
        g_pairBroken) {
        return false;
    }
    const uintptr_t jin = g_jin.load(), comp = g_jinComp.load(), katana = g_katana.load(),
                    row = g_row.load();
    const uint64_t key = g_key.load();
    if (!jin || !comp || !katana || !row) {
        return false;
    }
    // The memory gate: the pair writes into Jin's comp and the katana (and calls the game's
    // evaluator on them), taken at Begin: none once either is no longer what was taken.
    if (comp != g_compRef.Address() || katana != g_katanaRef.Address() ||
        !g_compRef.Allow("fake attack: the paired deflect") || !g_katanaRef.Allow("fake attack: the paired deflect")) {
        return false;
    }
    // The arbiter first: no plan at all in its cooldown, nor while the game has his body.
    const arbiter::PairVerdict verdict = arbiter::AskPairStart();
    if (verdict != arbiter::PairVerdict::Allowed) {
        if (logged++ < 60) {
            Log("fake attack: deflect: the blade met %llX in his open guard: no pair (%s)",
                static_cast<unsigned long long>(foe),
                verdict == arbiter::PairVerdict::Cooldown   ? "the arbiter's cooldown after the last one"
                : verdict == arbiter::PairVerdict::BodyBusy ? "the game has Jin's body"
                                                            : "the katana is not what the right hand fights with");
        }
        return false;
    }
    // As Begin planned before: the plan describes the move at him, and the hooks do not answer
    // for Jin while the game evaluates it (an opener from an idle Jin, as X does).
    LendSpec(comp, foe);
    static Planned planned;
    bool evaluated = false;
    bool pair = false;
    g_active.store(false);
    const bool heavyAttack = key == heavy::kHeavyKey;
    const Try* tries = heavyAttack ? kHeavyTries : kTries;
    const size_t count = heavyAttack ? std::size(kHeavyTries) : std::size(kTries);
    for (size_t i = 0; i < count; ++i) {
        pair = Plan(jin, comp, katana, row, key, foe, tries[i], &planned, &evaluated);
        if (evaluated) {
            if (heavyAttack && logged < 60) {
                Log("fake attack: deflect: Jin's heavy attack at %llX planned by try %zu (reason %d%s)",
                    static_cast<unsigned long long>(foe), i + 1, tries[i].reason,
                    tries[i].from ? ", from the heavy's start" : "");
            }
            break;
        }
    }
    g_active.store(true);
    if (g_heldOutcome) {
        LendOutcome(katana, g_heldOutcome);  // the katana takes its own reference
        uintptr_t now = 0;
        if (ReadValue(katana + 0x678, &now) && now == g_heldOutcome) {
            g_lentOutcome = g_heldOutcome;
        }
        Release(g_heldOutcome);
        g_heldOutcome = 0;
    }
    const bool started = pair && StartPair(jin, comp, katana, planned);
    if (started) {
        arbiter::NotePairStarted(planned.outcome);
    }
    if (logged++ < 60) {
        Log("fake attack: deflect: the blade met %llX in his open guard: %s",
            static_cast<unsigned long long>(foe),
            started ? "his paired deflect STARTED, the contact is his block"
            : pair  ? "his pair did not start (no animation): the contact is as before"
                    : "the game planned no pair for him: the contact is as before");
    }
    return started;
}

bool HeldPair(PairView* out) {
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const Paired* newest = nullptr;
    for (const Paired& q : g_paired) {
        if (q.foe && Holds(q.foe, jin, nullptr) && (!newest || q.ms > newest->ms)) {
            newest = &q;
        }
    }
    if (!newest) {
        return false;
    }
    if (out) {
        out->foe = newest->foe;
        out->startMs = newest->ms;
        out->outcome = newest->outcome;
    }
    return true;
}

int EndHeldPairs() {
    const uintptr_t jin = g_jin.load();
    int ended = 0;
    for (const Paired& q : g_paired) {
        uintptr_t foeComp = 0;
        if (q.foe && Holds(q.foe, jin, &foeComp)) {
            CallPairState(foeComp, -1, kNoPair);
            int state = 0;
            if (ReadValue(foeComp + 0x10B0, &state) && state == -1) {
                ++ended;
            }
        }
    }
    return ended;
}

bool PairHoldsJin() { return HeldPair(nullptr); }

bool GamePairOnJin(PairView* out) {
    static uintptr_t s_foe = 0;
    static uint64_t s_start = 0;
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    uintptr_t jinComp = 0, foe = 0, foeComp = 0, spec = 0, target = 0, weapon = 0, outcome = 0;
    int pairState = -1, moveState = -1, kind = -1, result = -99;
    const bool paired = jin && ReadValue(jin + kComp, &jinComp) && jinComp >= 0x10000 &&
                        ReadValue(jinComp + 0x10B0, &pairState) && pairState != -1 &&
                        ReadValue(jinComp + 0x10B8, &foe) && foe && foe != jin;
    if (!paired) {
        s_foe = 0;
        s_start = 0;
        return false;
    }
    if (foe != s_foe || s_start == 0) {
        s_foe = foe;
        s_start = GetTickCount64();
    }
    // He attacks Jin: his move runs (0 to 5, not 3), and his spec's target is Jin.
    const bool attacks = ReadValue(foe + kComp, &foeComp) && foeComp >= 0x10000 &&
                         ReadValue(foeComp + 0x500, &moveState) && moveState >= 0 &&
                         moveState <= 5 && moveState != 3 && ReadValue(foeComp + 0x510, &spec) &&
                         spec >= 0x10000 && ReadValue(spec + 0x30, &kind) &&
                         (kind == 0 || kind == 1 || kind == 7) && ReadValue(spec + 0x38, &target) &&
                         target == jin;
    if (!attacks || !ReadValue(foeComp + 0x570, &weapon) || weapon < 0x10000 ||
        !ReadValue(weapon + 0x678, &outcome) || outcome < 0x10000 ||
        !ReadValue(outcome + 0x28, &result) || (result != 9 && result != 10)) {
        return false;
    }
    if (out) {
        out->foe = foe;
        out->startMs = s_start;
        out->outcome = result;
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

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "fakeattack"; }
    // Before the hit log (the table's `after`): its probes patch the start of +0xB164A0, which
    // this checks.
    bool Install(const feature::InstallCtx& c) override {
        fakeattack::Install(c.base, switches::SwitchOn(c.dir, L"fake_attack.txt") ||
                                        switches::SwitchOn(c.dir, L"plan_probe.txt") ||
                                        switches::SwitchOn(c.dir, L"fake_guard.txt"));
        return true;
    }
    void Remove() override {
        fakeattack::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        fakeattack::SetOn(switches::SwitchOn(v.Dir(), L"fake_attack.txt"));
        fakeattack::SetProbe(switches::SwitchOn(v.Dir(), L"plan_probe.txt"));
        fakeattack::SetGuard(switches::SwitchOn(v.Dir(), L"fake_guard.txt"));
        fakeattack::SetEvents(switches::SwitchOn(v.Dir(), L"fake_events.txt"));
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::fakeattack
