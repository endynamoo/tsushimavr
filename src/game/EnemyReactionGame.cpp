#include "game/EnemyReactionGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/CombatStatesGame.h"

namespace tsv::enemyreaction {
namespace {

// The start of each game function, as in build v1053.9.1110.1020 (read from the exe,
// 2026-12-06). Also in tools/signature_targets.txt, so a game update that moves them is found.
struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
constexpr Code kStartByHash{0x58D1D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63}};
constexpr Code kCreate{0x9EBC40, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kLaunch{0x9EF590, {0x4C, 0x8B, 0xDC, 0x56, 0x48, 0x83, 0xEC, 0x60, 0x0F, 0xB6, 0x81, 0x62}};
constexpr Code kSetSequence{0xA2E360, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
constexpr Code kReactionOf{0xB4ED70, {0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53, 0x56}};
constexpr Code kSequenceInit{0xA1FC20, {0x33, 0xC0, 0xC7, 0x81, 0x30, 0x04, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF}};
constexpr Code kSyncTagOf{0xB3DAB0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kFinish{0xA22CC0, {0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x56, 0x41, 0x57, 0x49, 0x8D, 0x6B, 0xB8}};

// StartActionByHash's kind check and tail jump (+0x58D1F0..+0x58D226):
//   mov r9d,[rax+0x10]; cmp r9d,ebx; jl; lea r8,[rbx+rbx*4]; shl r8,5; lea rcx,[table]
//   cmp r9d,[r8+rcx]; jg; xor r8d,r8d; mov rdx,rdi; mov rcx,rax; ...; jmp +0x9EBC40
// The table's address is read from the lea, and the jump must reach kCreate.
constexpr uintptr_t kKindHead = 0x58D1F0;
constexpr uint8_t kKindHeadBytes[] = {0x44, 0x8B, 0x48, 0x10, 0x44, 0x3B, 0xCB, 0x7C, 0x2D, 0x4C,
                                      0x8D, 0x04, 0x9B, 0x49, 0xC1, 0xE0, 0x05, 0x48, 0x8D, 0x0D};
constexpr uintptr_t kKindTail = 0x58D208;  // after the lea's displacement
constexpr uint8_t kKindTailBytes[] = {0x45, 0x3B, 0x0C, 0x08, 0x7F, 0x18, 0x45, 0x33, 0xC0,
                                      0x48, 0x8B, 0xD7, 0x48, 0x8B, 0xC8, 0x48, 0x8B, 0x5C,
                                      0x24, 0x30, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xE9};
constexpr uintptr_t kKindJumpEnd = 0x58D226;
constexpr uintptr_t kKindTableAt = 0x17CC3CC;  // where the lea reaches in this build

// The game appending a segment (+0xA23290..+0xA232CE): the time at +0x88, the timing table
// (+0x158 count, +0x150 entries of 0x20) or its default (a lea), the int at +0x10 to +0x8C,
// a rate of 1.0 at +0x90. FirstSegment writes the same fields.
constexpr uintptr_t kAppendHead = 0xA23290;
constexpr uint8_t kAppendHeadBytes[] = {
    0xF3, 0x45, 0x0F, 0x11, 0x86, 0x88, 0x00, 0x00, 0x00, 0x41, 0x83, 0xBC, 0x24,
    0x58, 0x01, 0x00, 0x00, 0x00, 0x74, 0x0E, 0x48, 0xC1, 0xE6, 0x05, 0x49, 0x03,
    0xB4, 0x24, 0x50, 0x01, 0x00, 0x00, 0xEB, 0x07, 0x48, 0x8D, 0x35};
constexpr uintptr_t kAppendTail = 0xA232B9;  // after the lea's displacement
constexpr uintptr_t kDefaultTimingAt = 0x34EF600;  // where the lea reaches in this build
constexpr uint8_t kAppendTailBytes[] = {0x8B, 0x46, 0x10, 0x41, 0x89, 0x86, 0x8C, 0x00, 0x00, 0x00, 0x41,
                                        0xC7, 0x86, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F};
// ... and the weights only for a state of more than one clip: cmp dword [rdx+0xA0], 1.
constexpr uintptr_t kAppendClips = 0xA23196;
constexpr uint8_t kAppendClipsBytes[] = {0x83, 0xBA, 0xA0, 0x00, 0x00, 0x00, 0x01};

constexpr uintptr_t kPersonVtable = 0x113FB70;  // enemies and other people on foot (RealHit)

using ReactionOfFn = uintptr_t (*)(uintptr_t set, int code, uintptr_t attacker, uintptr_t person);
using CreateFn = uintptr_t (*)(uintptr_t resource, uintptr_t person, uintptr_t parent);
using ClassFn = int (*)(uintptr_t action);
using SetSequenceFn = void (*)(uintptr_t action, const void* seq, uintptr_t flag);
using LaunchFn = void (*)(uintptr_t action);
using SequenceInitFn = void* (*)(void* seq);
using SyncTagFn = uintptr_t (*)(uintptr_t state, int kind, int64_t key);
struct Mask {
    const uint8_t* allowed;
    int32_t count;
};
using FinishFn = void (*)(uintptr_t resource, const Mask* mask, void* seq);

uintptr_t g_base = 0;
uintptr_t g_kindTable = 0;      // StartActionByHash's records
uintptr_t g_defaultTiming = 0;  // the game's default timing entry
std::atomic<bool> g_ready{false};
std::atomic<bool> g_failed{false};
std::mutex g_switchLock;
Switch g_block = ParseBlock("", false);
Switch g_kill = ParseKill("", false);
Recent g_recent;  // the game thread only
alignas(16) uint8_t g_seq[kSequenceSize];
uint8_t g_allowed[kMostStates];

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

bool Same(uintptr_t offset, const uint8_t* bytes, size_t size) {
    uint8_t got[64] = {};
    return size <= sizeof(got) && Read(g_base + offset, got, size) && std::memcmp(got, bytes, size) == 0;
}
bool Matches(const Code& code) { return Same(code.offset, code.bytes, sizeof(code.bytes)); }

// A rel32 at `at` (the instruction ends at `end`): the address it reaches.
uintptr_t Reach(uintptr_t at, uintptr_t end) {
    int32_t rel = 0;
    return ReadValue(g_base + at, &rel) ? g_base + end + static_cast<intptr_t>(rel) : 0;
}

template <typename F>
F Fn(const Code& code) {
    return reinterpret_cast<F>(g_base + code.offset);
}

// Each call into the game alone, so a fault is caught and the rest is not run.
bool CallReactionOf(uintptr_t set, int code, uintptr_t jin, uintptr_t person, uintptr_t* entry) {
    __try {
        *entry = Fn<ReactionOfFn>(kReactionOf)(set, code, jin, person);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallCreate(uintptr_t resource, uintptr_t person, uintptr_t* action) {
    __try {
        *action = Fn<CreateFn>(kCreate)(resource, person, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallClass(uintptr_t action, int* out) {
    __try {
        const uintptr_t vtable = *reinterpret_cast<const uintptr_t*>(action);
        *out = reinterpret_cast<ClassFn>(*reinterpret_cast<const uintptr_t*>(vtable + 0x20))(action);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallSyncTag(uintptr_t state, uintptr_t* tag) {
    __try {
        *tag = Fn<SyncTagFn>(kSyncTagOf)(state, kSyncTag, -1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallInit(void* seq) {
    __try {
        Fn<SequenceInitFn>(kSequenceInit)(seq);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallFinish(uintptr_t resource, const Mask* mask, void* seq) {
    __try {
        Fn<FinishFn>(kFinish)(resource, mask, seq);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallSetSequence(uintptr_t action, const void* seq) {
    __try {
        Fn<SetSequenceFn>(kSetSequence)(action, seq, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallLaunch(uintptr_t action) {
    __try {
        Fn<LaunchFn>(kLaunch)(action);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Fail(const char* step) {
    g_failed.store(true);
    Log("reaction: %s FAULTED: off until the game restarts", step);
}

Person ReadPerson(uintptr_t person) {
    Person p;
    uintptr_t vtable = 0, animator = 0, set = 0, comp = 0;
    uint8_t flags = 0;
    float health = 0.0f;
    p.person = ReadValue(person, &vtable) && vtable == g_base + kPersonVtable;
    p.removing = !ReadValue(person + kRemoving, &flags) || (flags & kRemovingBits) != 0;
    p.animator = ReadValue(person + kAnimator, &animator) && animator >= 0x10000;
    p.set = ReadValue(person + kReactionSet, &set) && set >= 0x10000;
    p.alive = ReadValue(person + kHealth, &health) && health > 0.0f;
    p.comp = ReadValue(person + kComp, &comp) && comp >= 0x10000 &&
             ReadValue(comp + kMoveState, &p.moveState) && ReadValue(comp + kPairState, &p.pairState);
    return p;
}

// The timing value of `state`: the resource's table, or the game's default entry (+0xA232A4).
bool TimingOf(uintptr_t resource, int state, int32_t* out) {
    int32_t count = 0;
    uintptr_t table = 0;
    if (!ReadValue(resource + kResourceTimingCount, &count)) {
        return false;
    }
    if (count != 0) {
        return ReadValue(resource + kResourceTiming, &table) && table >= 0x10000 &&
               ReadValue(table + static_cast<uintptr_t>(state) * kTimingEntrySize + kTimingValue, out);
    }
    return ReadValue(g_defaultTiming + kTimingValue, out);
}

// The timing sequence for the reaction's resource, with no partner (EnemyReaction.h): the
// game's init, a first segment on the first state with a sync tag, then the game follows the
// states from there. Null with `why` set if it cannot be built.
const uint8_t* BuildSequence(uintptr_t resource, int* firstState, const char** why) {
    int32_t states = 0;
    uintptr_t handles = 0;
    if (!ReadValue(resource + kResourceStateCount, &states) || states <= 0 || states > kMostStates ||
        !ReadValue(resource + kResourceStates, &handles) || handles < 0x10000) {
        *why = "its states cannot be read";
        return nullptr;
    }
    int first = -1;
    uintptr_t firstHandle = 0;
    for (int i = 0; i < states && first < 0; ++i) {
        uintptr_t handle = 0, state = 0, tag = 0;
        if (!ReadValue(handles + i * sizeof(uintptr_t), &handle) || !handle ||
            !ReadValue(handle, &state) || !state) {
            continue;
        }
        if (!CallSyncTag(state, &tag)) {
            Fail("the sync tag lookup (+0xB3DAB0)");
            *why = "the sync tag lookup faulted";
            return nullptr;
        }
        if (tag) {
            first = i;
            firstHandle = state;
        }
    }
    if (first < 0) {
        *why = "none of its states has a sync tag";
        return nullptr;
    }
    int32_t clips = 0, timing = 0;
    if (!ReadValue(firstHandle + kStateClips, &clips) || !TimingOf(resource, first, &timing)) {
        *why = "its first state cannot be read";
        return nullptr;
    }
    std::memset(g_seq, 0, sizeof(g_seq));
    if (!CallInit(g_seq)) {
        Fail("the sequence init (+0xA1FC20)");
        *why = "the sequence init faulted";
        return nullptr;
    }
    FirstSegment(g_seq, first, clips, timing);
    std::memset(g_allowed, 1, static_cast<size_t>(states));
    const Mask mask{g_allowed, states};
    if (!CallFinish(resource, &mask, g_seq)) {
        Fail("finishing the sequence (+0xA22CC0)");
        *why = "finishing the sequence faulted";
        return nullptr;
    }
    // +0xA2E360 skips the sync group only for -1 (+0xA2E384).
    Put<int32_t>(g_seq + kSequenceSync, -1);
    if (!SequenceUsable(g_seq, states)) {
        *why = "the game made no usable sequence of it";
        return nullptr;
    }
    *firstState = first;
    return g_seq;
}

const char* CodeName(int code) {
    return code == kBlocked ? "Blocked" : code == kKill ? "Kill" : code == 10 ? "Reversed" : "reaction";
}

// He plays his own reaction for outcome `code` against Jin. True if it was launched. `what`
// is said in the log line.
bool Play(uintptr_t person, uintptr_t jin, int code, const char* what, bool overMove = false) {
    const Person p = ReadPerson(person);
    if (const char* refused = Refused(p, code, overMove)) {
        Log("reaction: %s: %llX does not play his %s reaction (%d): %s", what,
            static_cast<unsigned long long>(person), CodeName(code), code, refused);
        return false;
    }
    uintptr_t set = 0, entry = 0, resource = 0;
    int32_t kind = 0, last = 0;
    uint64_t id = 0;
    ReadValue(person + kReactionSet, &set);
    if (!CallReactionOf(set, code, jin, person, &entry)) {
        Fail("the reaction lookup (+0xB4ED70)");
        return false;
    }
    if (!entry || !ReadValue(entry + kEntryResource, &resource) || resource < 0x10000) {
        Log("reaction: %s: %llX has no %s reaction (%d) of his own", what,
            static_cast<unsigned long long>(person), CodeName(code), code);
        return false;
    }
    if (!ReadValue(resource + kResourceKind, &kind) ||
        !ReadValue(g_kindTable + kActionKind * kKindRecord, &last) ||
        !KindFits(kind, kActionKind, last)) {
        Log("reaction: %s: %llX's %s reaction %llX is of kind 0x%X, not an action's (0x%X..0x%X)",
            what, static_cast<unsigned long long>(person), CodeName(code),
            static_cast<unsigned long long>(resource), kind, kActionKind, last);
        return false;
    }
    ReadValue(resource + kResourceId, &id);
    // The sequence first, from the resource alone: an action the game made and that is never
    // launched is not left with it (launched without one, a sequence-driven action would sit
    // in an empty default state and end).
    const char* why = nullptr;
    int first = -1;
    const uint8_t* seq = BuildSequence(resource, &first, &why);
    if (!seq) {
        Log("reaction: %s: %llX's %s reaction %016llX NOT played: %s", what,
            static_cast<unsigned long long>(person), CodeName(code),
            static_cast<unsigned long long>(id), why ? why : "?");
        return false;
    }
    uintptr_t action = 0;
    if (!CallCreate(resource, person, &action)) {
        Fail("making the action (+0x9EBC40)");
        return false;
    }
    if (!action) {
        Log("reaction: %s: the game made no action of %llX's %s reaction %016llX",
            what, static_cast<unsigned long long>(person), CodeName(code),
            static_cast<unsigned long long>(id));
        return false;
    }
    int actionClass = -1;
    if (!CallClass(action, &actionClass)) {
        Fail("the action's class (vtable +0x20)");
        return false;
    }
    int segments = 0;
    if (TakesSequence(actionClass)) {
        segments = SegmentCount(seq);
        if (!CallSetSequence(action, seq)) {
            Fail("handing the sequence over (+0xA2E360)");
            return false;
        }
    }
    if (!CallLaunch(action)) {
        Fail("the launch (+0x9EF590)");
        return false;
    }
    combatstates::NoteReaction(person, code, what);  // who raised his guard, for the `states:` lines
    char shape[64] = "no sequence (its class takes none)";
    if (segments > 0) {
        std::snprintf(shape, sizeof(shape), "a sequence of %d segment(s) from state %d", segments, first);
    }
    Log("reaction: %s: %llX PLAYS his %s reaction (%d) %016llX: action %llX of class 0x%X, %s",
        what, static_cast<unsigned long long>(person), CodeName(code), code,
        static_cast<unsigned long long>(id), static_cast<unsigned long long>(action), actionClass,
        shape);
    return true;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_ready.store(false);
    const Code* codes[] = {&kStartByHash, &kCreate,   &kLaunch,  &kSetSequence,
                           &kReactionOf,  &kSequenceInit, &kSyncTagOf, &kFinish};
    bool all = true;
    for (const Code* c : codes) {
        if (!Matches(*c)) {
            Log("reaction: +0x%llX is not as expected", static_cast<unsigned long long>(c->offset));
            all = false;
        }
    }
    // The kind table and the action maker, through StartActionByHash's own code.
    if (!Same(kKindHead, kKindHeadBytes, sizeof(kKindHeadBytes)) ||
        !Same(kKindTail, kKindTailBytes, sizeof(kKindTailBytes)) ||
        Reach(kKindJumpEnd - 4, kKindJumpEnd) != base + kCreate.offset) {
        Log("reaction: StartActionByHash's kind check (+0x%llX) is not as expected",
            static_cast<unsigned long long>(kKindHead));
        all = false;
    } else {
        g_kindTable = Reach(kKindTail - 4, kKindTail);
    }
    // The segment layout and the default timing entry, through the game's own append.
    if (!Same(kAppendHead, kAppendHeadBytes, sizeof(kAppendHeadBytes)) ||
        !Same(kAppendTail, kAppendTailBytes, sizeof(kAppendTailBytes)) ||
        !Same(kAppendClips, kAppendClipsBytes, sizeof(kAppendClipsBytes))) {
        Log("reaction: the game's segment append (+0x%llX) is not as expected",
            static_cast<unsigned long long>(kAppendHead));
        all = false;
    } else {
        g_defaultTiming = Reach(kAppendTail - 4, kAppendTail);
    }
    // Read through the game's code, they are where this build has them; elsewhere, the code was
    // checked above, so they are still used, and the line says so.
    if (g_kindTable && g_kindTable != base + kKindTableAt) {
        Log("reaction: the kind table is at +0x%llX, not +0x%llX as in v1110",
            static_cast<unsigned long long>(g_kindTable - base), static_cast<unsigned long long>(kKindTableAt));
    }
    if (g_defaultTiming && g_defaultTiming != base + kDefaultTimingAt) {
        Log("reaction: the default timing is at +0x%llX, not +0x%llX as in v1110",
            static_cast<unsigned long long>(g_defaultTiming - base),
            static_cast<unsigned long long>(kDefaultTimingAt));
    }
    g_ready.store(all && g_kindTable && g_defaultTiming);
    std::lock_guard lock(g_switchLock);
    Log("reaction: %s (kind table +0x%llX, default timing +0x%llX); block %s (code %d), "
        "Kage-Kubi kill %s (code %d)",
        g_ready.load() ? "ready: enemies can play their own reactions" : "NOT ready: nothing changes",
        static_cast<unsigned long long>(g_kindTable ? g_kindTable - base : 0),
        static_cast<unsigned long long>(g_defaultTiming ? g_defaultTiming - base : 0),
        g_block.on ? "on" : "off", g_block.code, g_kill.on ? "ON" : "off", g_kill.code);
}

void Remove() { g_ready.store(false); }

bool Ready() { return g_ready.load(std::memory_order_relaxed) && !g_failed.load(std::memory_order_relaxed); }

void SetSwitches(Switch block, Switch kill) {
    std::lock_guard lock(g_switchLock);
    if (block.on != g_block.on || block.code != g_block.code) {
        Log("reaction: enemy_block_anim.txt: a guarded swing plays his own reaction: %s (code %d)",
            block.on ? "ON" : "off", block.code);
    }
    if (kill.on != g_kill.on || kill.code != g_kill.code) {
        Log("reaction: kage_kill_anim.txt: Kage-Kubi's cut plays his own reaction: %s (code %d)",
            kill.on ? "ON" : "off", kill.code);
    }
    g_block = block;
    g_kill = kill;
}

bool OnGuarded(uintptr_t person, uintptr_t jin, uint32_t swing, const char* skip) {
    Switch s;
    {
        std::lock_guard lock(g_switchLock);
        s = g_block;
    }
    if (!s.on || !Ready() || !person) {
        return false;
    }
    if (skip) {
        Log("reaction: swing %u at %llX: no block of his own: %s", swing,
            static_cast<unsigned long long>(person), skip);
        return false;
    }
    const uint64_t now = GetTickCount64();
    if (!g_recent.May(person, now)) {
        return false;
    }
    g_recent.Note(person, now);
    char what[48];
    std::snprintf(what, sizeof(what), "guard of swing %u", swing);
    return Play(person, jin, s.code, what);
}

bool OnKageCut(uintptr_t person, uintptr_t jin) {
    Switch s;
    {
        std::lock_guard lock(g_switchLock);
        s = g_kill;
    }
    if (!s.on || !Ready() || !person) {
        return false;
    }
    return Play(person, jin, s.code, "Kage-Kubi's cut");
}

bool OnKicked(uintptr_t person, uintptr_t jin, int code) {
    if (!Ready() || !person || code < 0) {
        return false;
    }
    return Play(person, jin, code, "the parry kick");
}

uint64_t ReactionId(uintptr_t person, uintptr_t jin, int code) {
    if (!Ready() || !person || code < 0) {
        return 0;
    }
    const Person p = ReadPerson(person);
    if (!p.person || p.removing || !p.set) {
        return 0;
    }
    uintptr_t set = 0, entry = 0, resource = 0;
    uint64_t id = 0;
    ReadValue(person + kReactionSet, &set);
    if (!CallReactionOf(set, code, jin, person, &entry)) {
        Fail("the reaction lookup (+0xB4ED70)");
        return 0;
    }
    if (!entry || !ReadValue(entry + kEntryResource, &resource) || resource < 0x10000 ||
        !ReadValue(resource + kResourceId, &id)) {
        return 0;
    }
    return id;
}

bool OnAsked(uintptr_t person, uintptr_t jin, int code, const char* what, bool overMove) {
    if (!Ready() || !person || code < 0) {
        return false;
    }
    return Play(person, jin, code, what, overMove);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "enemyreaction"; }
    // Optional: without it, a guarded swing shows only the sparks.
    bool Install(const feature::InstallCtx& c) override {
        enemyreaction::Install(c.base);
        return true;
    }
    void Remove() override {
        enemyreaction::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        {
            // enemy_block_anim.txt (on with no file) and kage_kill_anim.txt (off with no file):
            // an enemy plays his own Blocked or Kill reaction (EnemyReaction.h).
            switches::Stream block(v.Dir(), L"enemy_block_anim.txt");
            switches::Stream kill(v.Dir(), L"kage_kill_anim.txt");
            std::string blockText, killText;
            if (block) {
                blockText.assign(std::istreambuf_iterator<char>(block), std::istreambuf_iterator<char>());
            }
            if (kill) {
                killText.assign(std::istreambuf_iterator<char>(kill), std::istreambuf_iterator<char>());
            }
            enemyreaction::SetSwitches(enemyreaction::ParseBlock(blockText, static_cast<bool>(block)),
                                       enemyreaction::ParseKill(killText, static_cast<bool>(kill)));
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::enemyreaction
