#include "game/OccupationGame.h"
#include "feature/Feature.h"
#include "game/TaskGraphGateGame.h"
#include "game/FastTravelUnlockGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "game/Occupation.h"

namespace tsv::occupation {
namespace {

// --- The game's (docs/CRUNCH-OCCUPATION-RESEARCH.md; static, build v1053.9.1110.1020) ----------
//
// The game object (+0x1ED1FD0, MainMenuGame.cpp's IsTitleWorld reads it too) holds the registry
// of every live object by class: the slot of class `id` is game + 0x194C8 + id*0x10 (+0x85F2A0),
// its qword the first object, each object's next at +0x70. The task graph is a static object
// (+0x33C9CF0): +0x100 its readiness (a request needs 2), [+0x28] the task array (by a task's
// word), [+0x40] the state array (0x90 a slot; the raw state at +0x54).
constexpr uintptr_t kGame = 0x1ED1FD0;
constexpr uintptr_t kRegistry = 0x194C8;
constexpr uintptr_t kNext = 0x70;
constexpr uintptr_t kWorldHash = 0x1E9C8;         // the loaded world's hash (IsTitleWorld)
constexpr uint64_t kTitleWorld = 0x0362F519A3D60AEAull;
constexpr uintptr_t kGraph = 0x33C9CF0;
constexpr uintptr_t kGraphReady = 0x100;
constexpr uintptr_t kTaskArray = 0x28;
constexpr uintptr_t kStateArray = 0x40;
constexpr uintptr_t kStateStride = 0x90;
constexpr uintptr_t kStateField = 0x54;
constexpr uintptr_t kLocationsUp = 0x34EA1D0;     // byte: the location system started
constexpr uintptr_t kLocalHero = 0x34DBC30;       // Jin (StandoffWatch.h): a new one each load
constexpr uint32_t kDestination = 0x116, kNavPainting = 0x117, kRoster = 0x1AD;
constexpr int kMostObjects = 4096;

// A location (CHeroDestination).
constexpr uintptr_t kDestData = 0x28;
constexpr uintptr_t kDataKind = 0x90, kDataIds = 0x98;
constexpr uintptr_t kDestActive = 0xE2, kDestLabel = 0x160, kDestLabelOccupied = 0x168;
constexpr uintptr_t kDestTasks = 0x1C0, kDestDiscovery = 0x248;
// A roster (CRoster).
constexpr uintptr_t kRosterOwner = 0xD8, kRosterTotal = 0x228, kRosterUndefeated = 0x238,
                    kRosterDead = 0x244;
// A task.
constexpr uintptr_t kTaskWord8 = 0x8, kTaskSlot = 0xA, kTaskParent = 0x34, kTaskChildFrom = 0x36,
                    kTaskChildTo = 0x38, kTaskCategory = 0x50, kTaskLock = 0x54;

// The game's functions the mod calls (each checked below).
constexpr uintptr_t kOccupiedStateFn = 0x962080;  // OCCUPIED_STATE(dest) -> 1, 0, -1
constexpr uintptr_t kPositionFn = 0x93C070;       // (object, out[4]) -> out: its world place
constexpr uintptr_t kMissionOfFn = 0x6CD560;      // (graph, word) -> the mission of a task word
constexpr uintptr_t kRequestFn = 0x6C2520;        // (graph, task, state, 1, flag): queue a state
constexpr uintptr_t kProcessFn = 0x6C5B80;        // (graph): run the queue now

// --- The byte checks: each spot's code on the pinned build. If one differs (another build),
// nothing is read; if a write spot differs, nothing is written. -------------------------------
struct Spot {
    uintptr_t at;
    const uint8_t* code;
    size_t size;
    const char* what;
    bool write;  // needed only by crunch_occupy.txt
};

// +0x85F2A0: movsxd rax, edx; shl rax, 4; add rax, 0x194C8; add rax, rcx; ret.
constexpr uint8_t kSlotCode[] = {0x48, 0x63, 0xC2, 0x48, 0xC1, 0xE0, 0x04, 0x48, 0x05,
                                 0xC8, 0x94, 0x01, 0x00, 0x48, 0x03, 0xC1, 0xC3};
// +0x962238: the game's own walk of 0x116..0x117: lea rcx, [+0x1ED1FD0]; call +0x85F2A0.
constexpr uint8_t kWalkCode[] = {0x8B, 0xD3, 0x48, 0x8D, 0x0D, 0x8F, 0xFD, 0x56,
                                 0x01, 0x8B, 0xF3, 0xE8, 0x58, 0xD0, 0xEF, 0xFF};
// +0x9622DE: lea r14, [rcx + 0x70] (the next object).
constexpr uint8_t kNextCode[] = {0x4C, 0x8D, 0x71, 0x70};
// +0x96220C: mov byte [+0x34EA1D0], 1 (the location system started).
constexpr uint8_t kUpCode[] = {0xC6, 0x05, 0xBD, 0x7F, 0xB8, 0x02, 0x01};
// +0x962080: OCCUPIED_STATE's start; +0x9620C0 reads dest+0x1C0[i]; +0x9620DF data+0xA8.
constexpr uint8_t kOccupiedCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                     0xEC, 0x20, 0x48, 0x8B, 0xF9, 0xE8, 0xCE, 0x16,
                                     0x00, 0x00, 0x48, 0x8B, 0xD8, 0x48, 0x85, 0xC0};
constexpr uint8_t kOccupiedSlotsCode[] = {0x48, 0x63, 0xC8, 0x48, 0x8B, 0x8C,
                                          0xCF, 0xC0, 0x01, 0x00, 0x00};
constexpr uint8_t kOccupiedReplayCode[] = {0x48, 0x8B, 0x47, 0x28, 0x48, 0x8B,
                                           0x88, 0xA8, 0x00, 0x00, 0x00};
// +0x6CB490: the raw task state: [[+0x33C9D30] + slot*0x90 + 0x54].
constexpr uint8_t kStateCode[] = {0x48, 0x0F, 0xBF, 0x41, 0x0A, 0x48, 0x8D, 0x0C,
                                  0xC0, 0x48, 0x8B, 0x05, 0x90, 0xE8, 0xCF, 0x02,
                                  0x48, 0x03, 0xC9, 0x8B, 0x44, 0xC8, 0x54, 0xC3};
// +0x963120: the registration reads data+0x98 + kind*8.
constexpr uint8_t kRegisterCode[] = {0x48, 0x63, 0xD3, 0x44, 0x8B, 0xC3, 0x48, 0x8B, 0xCF,
                                     0x48, 0x8B, 0x94, 0xD6, 0x98, 0x00, 0x00, 0x00};
// +0xBF89F0: the location's kind: [[dest+0x28]+0x90].
constexpr uint8_t kKindCode[] = {0x48, 0x8B, 0x41, 0x28, 0x8B, 0x80, 0x90, 0x00, 0x00, 0x00, 0xC3};
// +0xBF6CA0: DEFEATED_COUNT = [r+0x228] - [r+0x238].
constexpr uint8_t kCountsCode[] = {0x8B, 0x81, 0x28, 0x02, 0x00, 0x00, 0x2B,
                                   0x81, 0x38, 0x02, 0x00, 0x00, 0xC3};
// +0xB4AF70: the roster's mission: movzx edx, word [r+0xD8]; lea rcx, [graph]; jmp +0x6CD560.
constexpr uint8_t kRosterTaskCode[] = {0x0F, 0xB7, 0x91, 0xD8, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x0D,
                                       0x72, 0xED, 0x87, 0x02, 0xE9, 0xDD, 0x25, 0xB8, 0xFF};
// +0x6CD560: its start, with the task array [+0x33C9D18].
constexpr uint8_t kMissionCode[] = {0x4C, 0x8B, 0xC9, 0x66, 0x83, 0xFA, 0xFF, 0x74,
                                    0x40, 0x48, 0x8B, 0x05, 0xA8, 0xC7, 0xCF, 0x02};
// +0x93C070: the world place of a scene object.
constexpr uint8_t kPositionCode[] = {0x4C, 0x8B, 0x41, 0x38, 0x48, 0x8B, 0xC2, 0x4D, 0x85, 0xC0,
                                     0x74, 0x5F, 0x80, 0xB9, 0xF4, 0x00, 0x00, 0x00, 0x00};
// +0x50FD50: IsTitleWorld: the world hash at game+0x1E9C8.
constexpr uint8_t kTitleCode[] = {0x48, 0xB8, 0xEA, 0x0A, 0xD6, 0xA3, 0x19, 0xF5, 0x62, 0x03, 0x48,
                                  0x39, 0x81, 0xC8, 0xE9, 0x01, 0x00, 0x0F, 0x94, 0xC0, 0xC3};
// +0x6C2520: the request's start; +0x6C255F the graph's readiness (>= 2, +0x33C9DF0); +0x6C2584
// the queue at graph+0x238.
constexpr uint8_t kRequestCode[] = {0x45, 0x85, 0xC9, 0x0F, 0x8E, 0xA7, 0x00, 0x00, 0x00, 0x48,
                                    0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18};
constexpr uint8_t kRequestReadyCode[] = {0x83, 0x3D, 0x8A, 0x78, 0xD0, 0x02, 0x02, 0x7C, 0x4E};
constexpr uint8_t kRequestQueueCode[] = {0x49, 0x8D, 0x8E, 0x38, 0x02, 0x00,
                                         0x00, 0xE8, 0x80, 0xB0, 0xFF, 0xFF};
// +0x6C5B80: the queue's runner: the count at graph+0x240.
constexpr uint8_t kProcessCode[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x8B, 0x81,
                                    0x40, 0x02, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0x85};

// +0x971795 (the tester loadout, ENSURE_TASK_AVAILABLE): movsx rcx, word [rax+0x32]; cmp cx, -1;
// and +0x9717A5: mov rax, [+0x33C9D18]; mov rbx, [rax+rcx*8]: a task node's runtime task.
constexpr uint8_t kNodeIndexCode[] = {0x48, 0x0F, 0xBF, 0x48, 0x32, 0x66, 0x83, 0xF9, 0xFF};
constexpr uint8_t kTaskArrayCode[] = {0x48, 0x8B, 0x05, 0x6C, 0x85, 0xA5, 0x02, 0x48, 0x8B, 0x1C, 0xC8};
// +0x6BF943, the state setter: lea rbx, [r8+8]; movsx r8, word [r8+8] (the queued task's index).
constexpr uint8_t kSetterIndexCode[] = {0x49, 0x8D, 0x58, 0x08, 0x4D, 0x0F, 0xBF, 0x40, 0x08};
// +0x6D1C73, the queue's case 1: mov r8, [rsi+8] (the queued task); lea rdx, [rbp+7]; mov rcx, r13.
constexpr uint8_t kQueueTaskCode[] = {0x4C, 0x8B, 0x46, 0x08, 0x48, 0x8D, 0x55, 0x07, 0x49, 0x8B, 0xCD};

const Spot kSpots[] = {
    {0x85F2A0, kSlotCode, sizeof(kSlotCode), "the registry's slot", false},
    {0x962238, kWalkCode, sizeof(kWalkCode), "the locations' walk", false},
    {0x9622DE, kNextCode, sizeof(kNextCode), "the next object (+0x70)", false},
    {0x96220C, kUpCode, sizeof(kUpCode), "the location system's flag", false},
    {kOccupiedStateFn, kOccupiedCode, sizeof(kOccupiedCode), "OCCUPIED_STATE", false},
    {0x9620C0, kOccupiedSlotsCode, sizeof(kOccupiedSlotsCode), "the occupation slots (+0x1C0)", false},
    {0x9620DF, kOccupiedReplayCode, sizeof(kOccupiedReplayCode), "the replay id (data+0xA8)", false},
    {0x6CB490, kStateCode, sizeof(kStateCode), "the raw task state", false},
    {0x963120, kRegisterCode, sizeof(kRegisterCode), "the occupation ids (data+0x98)", false},
    {0xBF89F0, kKindCode, sizeof(kKindCode), "the location's kind (data+0x90)", false},
    {0xBF6CA0, kCountsCode, sizeof(kCountsCode), "the roster's counts", false},
    {0xB4AF70, kRosterTaskCode, sizeof(kRosterTaskCode), "the roster's task (+0xD8)", false},
    {kMissionOfFn, kMissionCode, sizeof(kMissionCode), "a task's mission", false},
    {kPositionFn, kPositionCode, sizeof(kPositionCode), "an object's place", false},
    {0x50FD50, kTitleCode, sizeof(kTitleCode), "the title world's hash", false},
    {kRequestFn, kRequestCode, sizeof(kRequestCode), "the state request", true},
    {0x6C255F, kRequestReadyCode, sizeof(kRequestReadyCode), "the request's readiness", true},
    {0x6C2584, kRequestQueueCode, sizeof(kRequestQueueCode), "the request's queue", true},
    {kProcessFn, kProcessCode, sizeof(kProcessCode), "the queue's runner", true},
    {0x971795, kNodeIndexCode, sizeof(kNodeIndexCode), "a task node's runtime index (+0x32)", true},
    {0x9717A5, kTaskArrayCode, sizeof(kTaskArrayCode), "the graph's task array", true},
    {0x6BF943, kSetterIndexCode, sizeof(kSetterIndexCode), "the setter's task index (+8)", true},
    {0x6D1C73, kQueueTaskCode, sizeof(kQueueTaskCode), "the queue's task", true},
};

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// --- Guarded reads and calls (no C++ objects in these: SEH) ---------------------------------

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool Read(uintptr_t from, T* out) {
    return Copy(from, out, sizeof(T));
}

uintptr_t g_imageFrom = 0, g_imageTo = 0;

bool InImage(uintptr_t v) { return v >= g_imageFrom && v < g_imageTo; }
// A heap pointer: not small, not in the image, canonical user space, 8-aligned.
bool HeapLike(uintptr_t v) {
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !InImage(v) && (v & 7) == 0;
}

bool CallOccupied(uintptr_t dest, int32_t* out) {
    using Fn = int32_t(__fastcall*)(uintptr_t);
    const Fn fn = reinterpret_cast<Fn>(Base() + kOccupiedStateFn);
    __try {
        *out = fn(dest);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallPosition(uintptr_t object, float out[4]) {
    using Fn = float*(__fastcall*)(uintptr_t, float*);
    const Fn fn = reinterpret_cast<Fn>(Base() + kPositionFn);
    __try {
        fn(object, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallMissionOf(uint16_t word, uintptr_t* out) {
    using Fn = uintptr_t(__fastcall*)(uintptr_t, uint16_t);
    const Fn fn = reinterpret_cast<Fn>(Base() + kMissionOfFn);
    __try {
        *out = fn(Base() + kGraph, word);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallRequest(uintptr_t task, int state) {
    using Fn = void(__fastcall*)(uintptr_t, uintptr_t, int, int, uint8_t);
    const Fn fn = reinterpret_cast<Fn>(Base() + kRequestFn);
    __try {
        fn(Base() + kGraph, task, state, 1, 0);  // as the tester loadout: count 1, flag 0
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallProcess() {
    using Fn = void(__fastcall*)(uintptr_t);
    const Fn fn = reinterpret_cast<Fn>(Base() + kProcessFn);
    __try {
        fn(Base() + kGraph);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- The checks ----------------------------------------------------------------------------

// -1 not checked, 0 failed, 1 ready.
std::atomic<int> g_readOk{-1}, g_writeOk{-1};

void CheckCode() {
    if (g_readOk.load(std::memory_order_relaxed) >= 0) return;
    const uintptr_t base = Base();
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    g_imageFrom = base;
    g_imageTo = base + nt->OptionalHeader.SizeOfImage;
    bool read = true, write = true;
    for (const Spot& s : kSpots) {
        uint8_t code[64] = {};
        const bool same = s.size <= sizeof(code) && Copy(base + s.at, code, s.size) &&
                          std::memcmp(code, s.code, s.size) == 0;
        if (!same) {
            Log("occupation: the code at +0x%X is not %s (another game build?)",
                static_cast<unsigned>(s.at), s.what);
            (s.write ? write : read) = false;
        }
    }
    g_readOk.store(read ? 1 : 0, std::memory_order_relaxed);
    g_writeOk.store(read && write ? 1 : 0, std::memory_order_relaxed);
    Log("occupation: the game's code %s; crunch_occupy %s",
        read ? "found (registry, locations, rosters, task graph)" : "NOT found: no dumps",
        read && write ? "can request task states" : "is OFF (its code was not found)");
}

// --- Reading ------------------------------------------------------------------------------

bool GraphReady() {
    int32_t ready = 0;
    return Read(Base() + kGraph + kGraphReady, &ready) && ready >= 2;
}

bool TitleWorld() {
    uint64_t hash = 0;
    return Read(Base() + kGame + kWorldHash, &hash) && hash == kTitleWorld;
}

bool LocationsUp() {
    uint8_t up = 0;
    return Read(Base() + kLocationsUp, &up) && up != 0;
}

uintptr_t Jin() {
    uintptr_t jin = 0;
    return Read(Base() + kLocalHero, &jin) && HeapLike(jin) ? jin : 0;
}

// The graph's runtime task for a location's task node: tasks[node+0x32], checked: the node is a
// task node (+8 == 0), the runtime task names the same index (+8) and the same state slot
// (+0xA). 0 when any of it does not hold. (Passing the node itself, as crunch_occupy did
// before 2026-12-08, would make the setter index the transaction with the node's +8 word, 0.)
uintptr_t GraphTaskOf(uintptr_t node) {
    if (!HeapLike(node)) return 0;
    uint8_t type = 0xFF;
    int16_t index = -1, slot = -1;
    uintptr_t tasks = 0, task = 0;
    if (!Read(node + kNodeType, &type) || type != 0 || !Read(node + kNodeIndex, &index) || index < 0 ||
        !Read(node + kTaskSlot, &slot) || !Read(Base() + kGraph + kTaskArray, &tasks) || !HeapLike(tasks) ||
        !Read(tasks + static_cast<uintptr_t>(index) * 8, &task) || !HeapLike(task)) {
        return 0;
    }
    uint16_t taskIndex = 0xFFFF;
    int16_t taskSlot = -2;
    if (!Read(task + kTaskWord8, &taskIndex) || taskIndex != static_cast<uint16_t>(index) ||
        !Read(task + kTaskSlot, &taskSlot) || taskSlot != slot) {
        return 0;
    }
    return task;
}

int32_t RawState(int16_t slot) {
    uintptr_t states = 0;
    int32_t state = kUnread;
    if (slot < 0 || !Read(Base() + kGraph + kStateArray, &states) || !HeapLike(states) ||
        !Read(states + static_cast<uintptr_t>(slot) * kStateStride + kStateField, &state)) {
        return kUnread;
    }
    return state;
}

void ReadTask(uintptr_t ptr, bool head, Task* t) {
    *t = Task();
    t->ptr = ptr;
    t->set = ptr != 0;
    if (!t->set || !HeapLike(ptr)) return;
    bool ok = Read(ptr, &t->id) && Read(ptr + kTaskWord8, &t->word8) &&
              Read(ptr + kTaskSlot, &t->slot) && Read(ptr + kTaskParent, &t->parent) &&
              Read(ptr + kTaskChildFrom, &t->childFrom) && Read(ptr + kTaskChildTo, &t->childTo) &&
              Read(ptr + kTaskCategory, &t->category) && Read(ptr + kTaskLock, &t->lock);
    if (!ok) return;
    t->read = true;
    t->state = RawState(t->slot);
    if (head) t->headRead = Copy(ptr, t->head, kHeadBytes);
}

uintptr_t FirstOf(uint32_t classId) {
    uintptr_t first = 0;
    Read(Base() + kGame + kRegistry + static_cast<uintptr_t>(classId) * 0x10, &first);
    return first;
}

// Every object of a class, as the game walks them (at most kMostObjects; a pointer that is not
// heap-like ends the walk).
std::vector<uintptr_t> Objects(uint32_t classId, bool* cut) {
    std::vector<uintptr_t> out;
    uintptr_t p = FirstOf(classId);
    while (p) {
        if (!HeapLike(p) || static_cast<int>(out.size()) >= kMostObjects) {
            *cut = true;
            break;
        }
        out.push_back(p);
        if (!Read(p + kNext, &p)) {
            *cut = true;
            break;
        }
    }
    return out;
}

void ReadLocation(uint32_t classId, uintptr_t p, Location* l) {
    *l = Location();
    l->classId = classId;
    l->ptr = p;
    Read(p, &l->vtable);
    uintptr_t data = 0;
    if (Read(p + kDestData, &data) && HeapLike(data) && Read(data + kDataKind, &l->kind) &&
        Read(data + kDataIds, &l->dataIds)) {
        l->dataRead = true;
    }
    Read(p + kDestLabel, &l->label);
    Read(p + kDestLabelOccupied, &l->labelOccupied);
    Read(p + kDestDiscovery, &l->discovery);
    Read(p + kDestActive, &l->active);
    float place[4] = {};
    if (CallPosition(p, place) && place[0] == place[0] && place[1] == place[1] &&
        place[2] == place[2]) {
        std::memcpy(l->pos, place, sizeof(l->pos));
        l->posRead = true;
    }
    l->occupiedRead = CallOccupied(p, &l->occupied);
    uintptr_t tasks[kSlotCount] = {};
    if (Read(p + kDestTasks, &tasks)) {
        for (int i = 0; i < kSlotCount; ++i) ReadTask(tasks[i], true, &l->task[i]);
    }
}

void ReadRoster(uintptr_t p, Roster* r) {
    *r = Roster();
    r->ptr = p;
    Read(p, &r->vtable);
    if (Read(p + kRosterOwner, &r->ownerWord) && r->ownerWord != 0xFFFF) {
        uintptr_t tasks = 0, owner = 0;
        if (Read(Base() + kGraph + kTaskArray, &tasks) && HeapLike(tasks) &&
            Read(tasks + static_cast<uintptr_t>(r->ownerWord) * 8, &owner)) {
            ReadTask(owner, false, &r->owner);
        }
        uintptr_t mission = 0;
        if (CallMissionOf(r->ownerWord, &mission)) ReadTask(mission, false, &r->mission);
    }
    r->countsRead = Read(p + kRosterTotal, &r->total) &&
                    Read(p + kRosterUndefeated, &r->undefeated) && Read(p + kRosterDead, &r->dead);
}

// One dump, taken on the game's thread, written on the control thread.
struct Dump {
    const char* why = "";
    uint64_t tick = 0;
    std::vector<Location> locations;
    std::vector<Roster> rosters;
    bool cut = false;  // a walk stopped early
    int good = 0, bad = 0;
};

void Take(Dump* d, bool rosters) {
    bool cut = false;
    for (uint32_t id : {kDestination, kNavPainting}) {
        for (uintptr_t p : Objects(id, &cut)) {
            d->locations.emplace_back();
            ReadLocation(id, p, &d->locations.back());
            const Location& l = d->locations.back();
            if (l.dataRead && KindInRange(l.kind) && InImage(l.vtable)) {
                ++d->good;
            } else {
                ++d->bad;
            }
        }
    }
    for (uintptr_t p : rosters ? Objects(kRoster, &cut) : std::vector<uintptr_t>()) {
        d->rosters.emplace_back();
        ReadRoster(p, &d->rosters.back());
    }
    d->cut = cut;
}

// --- State shared between the threads -------------------------------------------------------

std::atomic<bool> g_dumpOn{false};
std::atomic<bool> g_occupyOn{false};
std::atomic<bool> g_padHeld{false};
std::mutex g_mutex;
Settings g_settings;           // crunch_occupy.txt (under g_mutex)
std::vector<Dump> g_pending;   // taken, not written yet (under g_mutex)
std::vector<std::string> g_lines;  // log lines from the game thread (under g_mutex)

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 20000) g_lines.push_back(line);
}

// --- The game thread's ---------------------------------------------------------------------

LoadWatch g_watch;
Hold g_padHold;
bool g_keyWas = false;
uint64_t g_dumpAt = 0;          // a dump is due at this tick (0 none)
const char* g_dumpWhy = "";
uint64_t g_lastManual = 0;
// crunch_occupy's request after a load, waiting while another part holds the task graph's gate
// (the story stamp, through the spirit start: TaskGraphGateGame.h).
bool g_occupyDue = false;
bool g_saidOccupyHeld = false;

struct Requested {
    uintptr_t task = 0;
    uint64_t id = 0;
    int16_t slot = -1;
    int32_t from = kUnread;
};
std::vector<Requested> g_requested;
uint64_t g_verifyAt = 0;

std::string Where(const Location& l) {
    char b[160];
    std::snprintf(b, sizeof(b), "%s kind %d label %s at (%.0f, %.0f, %.0f)",
                  l.classId == kNavPainting ? "nav painting" : "location", l.kind,
                  IdText(l.label).c_str(), l.pos[0], l.pos[1], l.pos[2]);
    return b;
}

void Occupy(const Settings& s, uint64_t now) {
    Dump d;
    Take(&d, false);
    if (LayoutLooksWrong(d.good, d.bad)) {
        Say("occupation: occupy: NOT done: " + std::to_string(d.bad) + " of " +
            std::to_string(d.good + d.bad) +
            " locations do not read as this build's (kind, vtable): the layout is not trusted");
        return;
    }
    const Plan plan = PlanOccupation(d.locations, s);
    char head[256];
    std::snprintf(head, sizeof(head),
                  "occupation: occupy (crunch_occupy.txt%s%s%s): %zu locations, %zu requests",
                  s.dry ? ", dry" : "", s.all ? ", ALL: freed places too (risky)" : "",
                  s.shared ? ", shared" : "", d.locations.size(), plan.changes.size());
    Say(head);
    for (int w = 0; w < static_cast<int>(Why::Count); ++w) {
        if (plan.count[w]) {
            Say("occupation:   " + std::to_string(plan.count[w]) + " " +
                WhyText(static_cast<Why>(w)));
        }
    }
    const bool canWrite = g_writeOk.load(std::memory_order_relaxed) == 1;
    if (!s.dry && !canWrite) {
        Say("occupation: occupy: NOT done: the request's code was not found");
        return;
    }
    if (!s.dry && !GraphReady()) {
        Say("occupation: occupy: NOT done: the task graph is not ready");
        return;
    }
    g_requested.clear();
    for (const Change& c : plan.changes) {
        const Location& l = d.locations[c.location];
        const Task& t = l.task[kOccupied];
        std::string line = "occupation: " + std::string(s.dry ? "would request" : "request") +
                           " task " + Hex64(c.id) + " " + StateName(c.from) +
                           " -> Available (1)" +
                           (c.why == Why::Reoccupy ? " [re-occupy, all]" : "") + ": " + Where(l);
        const uintptr_t graphTask = GraphTaskOf(c.task);
        if (!graphTask) {
            Say(line + ": NOT requested (its graph task was not found as expected)");
            continue;
        }
        if (!s.dry) {
            // Through the task graph's gate (TaskGraphGateGame.h), as every other writer.
            if (!taskgate::Admit(taskgate::Writer::Occupation, graphTask, kRequestAvailable)) {
                Say(line + ": NOT requested (the task graph's gate: another part holds it)");
                continue;
            }
            if (!CallRequest(graphTask, kRequestAvailable)) line += " FAILED (an exception)";
            g_requested.push_back({graphTask, c.id, t.slot, c.from});
        }
        Say(line);
    }
    if (!s.dry && !g_requested.empty()) {
        const bool ran = taskgate::AdmitRun(taskgate::Writer::Occupation) && CallProcess();
        Say(std::string("occupation: the queue ") + (ran ? "ran" : "FAILED to run (an exception)") +
            "; the states are checked in 2 s");
        g_verifyAt = now + 2000;
    }
}

void Verify() {
    int changed = 0, same = 0;
    std::map<std::string, int> how;
    for (const Requested& r : g_requested) {
        const int32_t now = RawState(r.slot);
        if (now != r.from) {
            ++changed;
        } else {
            ++same;
            Say("occupation: task " + Hex64(r.id) + " is still " + StateName(now) +
                " (refused: its lock or the content gate?)");
        }
        ++how[std::string(StateName(r.from)) + " -> " + StateName(now)];
    }
    std::string line = "occupation: after the requests: " + std::to_string(changed) +
                       " changed, " + std::to_string(same) + " did not;";
    for (const auto& [k, n] : how) line += " " + k + " x" + std::to_string(n) + ";";
    Say(line);
    g_requested.clear();
}

void ScheduleDump(uint64_t at, const char* why) {
    if (!g_dumpAt || at < g_dumpAt) g_dumpAt = at;
    g_dumpWhy = why;
}

bool KeyPressed() {
    const bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0 &&
                      (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool edge = down && !g_keyWas;
    g_keyWas = down;
    if (!edge) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

}  // namespace

// --- The entry points --------------------------------------------------------------------------

void NotePad(bool leftThumb, bool rightThumb) {
    g_padHeld.store(leftThumb && rightThumb, std::memory_order_relaxed);
}

bool PadHeld() { return g_padHeld.load(std::memory_order_relaxed); }

void NoteImage(bool gameplay, bool menu) {
    // unlock_fast_travel.txt (a dev switch, FastTravelUnlockGame.cpp): the same locations, shown.
    fasttravel::NoteImage(gameplay, menu);
    const bool dumpOn = g_dumpOn.load(std::memory_order_relaxed);
    const bool occupyOn = g_occupyOn.load(std::memory_order_relaxed);
    if (!dumpOn && !occupyOn) return;
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1) return;
    const uint64_t now = GetTickCount64();
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    const bool ready = GraphReady() && LocationsUp() && !TitleWorld();
    const bool play = gameplay && !menu;
    const uint32_t settle = occupyOn ? s.delayMs : 5000;
    if (g_watch.Update(now, Jin(), ready, play, settle)) {
        Say("occupation: load " + std::to_string(g_watch.loads) + ": the world has settled");
        if (occupyOn) {
            g_occupyDue = true;
        } else if (dumpOn) {
            ScheduleDump(now, "load");
        }
    }
    if (g_occupyDue && (!occupyOn || TitleWorld())) g_occupyDue = false;
    if (g_occupyDue && ready) {
        if (taskgate::Allows(taskgate::Writer::Occupation)) {
            g_occupyDue = false;
            g_saidOccupyHeld = false;
            Occupy(s, now);
            if (dumpOn) ScheduleDump(now + 4000, "load, after crunch_occupy");
        } else if (!g_saidOccupyHeld) {
            g_saidOccupyHeld = true;
            Say("occupation: occupy waits: another part holds the task graph (the spirit start)");
        }
    }
    if (g_verifyAt && now >= g_verifyAt) {
        g_verifyAt = 0;
        Verify();
    }
    if (dumpOn) {
        const bool key = KeyPressed();
        const bool pad = g_padHold.Update(g_padHeld.load(std::memory_order_relaxed), now, 1000);
        if ((key || pad) && now - g_lastManual > 1500) {
            g_lastManual = now;
            Say(std::string("occupation: dump asked (") + (key ? "Ctrl+F9" : "L3+R3") + ")");
            ScheduleDump(now, key ? "Ctrl+F9" : "L3+R3");
        }
    }
    if (dumpOn && g_dumpAt && now >= g_dumpAt) {
        if (!ready) {
            if (now - g_dumpAt > 30000) {
                Say("occupation: dump dropped: the world was not ready for 30 s");
                g_dumpAt = 0;
            }
            return;
        }
        Dump d;
        d.why = g_dumpWhy;
        d.tick = now;
        Take(&d, true);
        g_dumpAt = 0;
        std::lock_guard lock(g_mutex);
        if (g_pending.size() < 4) g_pending.push_back(std::move(d));
    }
}

bool ReadLocations(std::vector<Location>* out, int* bad) {
    if (!out) return false;
    out->clear();
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1) return false;
    if (!GraphReady() || !LocationsUp() || TitleWorld()) return false;
    Dump d;
    Take(&d, false);
    if (bad) *bad = d.bad;
    *out = std::move(d.locations);
    return true;
}

bool PlaceOf(uintptr_t object, float out[3]) {
    CheckCode();
    if (g_readOk.load(std::memory_order_relaxed) != 1 || !HeapLike(object)) return false;
    float p[4] = {};
    if (!CallPosition(object, p)) return false;
    for (int i = 0; i < 3; ++i) {
        if (!(p[i] > -1.0e8f && p[i] < 1.0e8f)) return false;  // NaN and the infinities too
    }
    if (p[0] == 0.0f && p[1] == 0.0f && p[2] == 0.0f) return false;
    out[0] = p[0];
    out[1] = p[1];
    out[2] = p[2];
    return true;
}

uintptr_t JinNow() {
    CheckCode();
    return g_readOk.load(std::memory_order_relaxed) == 1 ? Jin() : 0;
}

bool CanRequest() {
    CheckCode();
    return g_writeOk.load(std::memory_order_relaxed) == 1;
}

uintptr_t GraphTask(const Task& node) {
    if (!CanRequest() || !node.set || !node.read) return 0;
    return GraphTaskOf(node.ptr);
}

bool RequestState(uintptr_t graphTask, int state) {
    if (!CanRequest() || !GraphReady() || !HeapLike(graphTask) || state < 0 || state > 2) return false;
    return CallRequest(graphTask, state);
}

bool RunRequests() {
    if (!CanRequest() || !GraphReady()) return false;
    return CallProcess();
}

int32_t StateNow(int16_t slot) {
    CheckCode();
    return g_readOk.load(std::memory_order_relaxed) == 1 ? RawState(slot) : kUnread;
}

namespace {

std::string ReadText(const std::wstring& path, bool* present) {
    switches::Stream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

int g_nextFile = 0;  // the next N of occupation_dump_N (0: not looked for yet)

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void Write(const std::wstring& dir, const Dump& d) {
    if (g_nextFile == 0) {
        g_nextFile = 1;
        while (g_nextFile < 100000 &&
               Exists(dir + L"occupation_dump_" + std::to_wstring(g_nextFile) + L".csv")) {
            ++g_nextFile;
        }
    }
    const int n = g_nextFile++;
    const std::wstring stem = dir + L"occupation_dump_" + std::to_wstring(n);

    // The summary in the mod's log.
    int withTask = 0, occupied = 0, freed = 0, none = 0;
    std::map<int32_t, std::pair<int, int>> kinds;  // kind -> locations, occupied
    std::map<int32_t, int> states;                 // the Occupied-kind tasks' states
    for (const Location& l : d.locations) {
        if (l.task[kOccupied].set) ++withTask;
        if (l.task[kOccupied].set && l.task[kOccupied].read) ++states[l.task[kOccupied].state];
        if (l.occupied == 1) ++occupied;
        if (l.occupied == 0) ++freed;
        if (l.occupied == -1) ++none;
        auto& k = kinds[l.kind];
        ++k.first;
        if (l.occupied == 1) ++k.second;
    }
    int rosterLive = 0;
    for (const Roster& r : d.rosters) {
        if (r.countsRead && r.undefeated > 0) ++rosterLive;
    }
    Log("occupation: dump %d (%s): %zu locations (%d with an Occupied-kind mission; "
        "OCCUPIED_STATE: %d occupied, %d free, %d none), %zu rosters (%d with undefeated "
        "members)%s; %d locations did not read as expected",
        n, d.why, d.locations.size(), withTask, occupied, freed, none, d.rosters.size(), rosterLive,
        d.cut ? "; a walk was CUT short" : "", d.bad);
    std::string line = "occupation:   Occupied-kind missions by state:";
    for (const auto& [state, count] : states) {
        line += " " + std::string(StateName(state)) + " " + std::to_string(count) + ";";
    }
    Log("%s", line.c_str());
    line = "occupation:   kinds (locations/occupied):";
    for (const auto& [kind, c] : kinds) {
        line += " " + std::to_string(kind) + ":" + std::to_string(c.first) + "/" +
                std::to_string(c.second);
    }
    Log("%s", line.c_str());

    // Every location and roster in full.
    std::ofstream log(stem + L".log", std::ios::binary | std::ios::trunc);
    if (log) {
        char b[512];
        std::snprintf(b, sizeof(b),
                      "# TsushimaVR occupation dump %d (%s), tick %llu: %zu locations, %zu rosters\n",
                      n, d.why, static_cast<unsigned long long>(d.tick), d.locations.size(),
                      d.rosters.size());
        log << b;
        log << "# location: class ptr vtable kind occupied label label_occupied discovery active "
               "place data_ids | the three slots (NotOccupied, Occupied, replay)\n";
        for (const Location& l : d.locations) {
            std::snprintf(b, sizeof(b),
                          "location\t%s\t%p\t+0x%llX\tkind=%d\toccupied=%d\tlabel=%s\tlabel_occupied=%s"
                          "\tdiscovery=0x%X\tactive=0x%02X\tat=(%.1f,%.1f,%.1f)\tdata=%s,%s,%s",
                          l.classId == kNavPainting ? "nav" : "dest", reinterpret_cast<void*>(l.ptr),
                          static_cast<unsigned long long>(InImage(l.vtable) ? l.vtable - g_imageFrom : l.vtable),
                          l.kind, l.occupiedRead ? l.occupied : -9, IdText(l.label).c_str(),
                          IdText(l.labelOccupied).c_str(), l.discovery, l.active, l.pos[0],
                          l.pos[1], l.pos[2], IdText(l.dataIds[0]).c_str(),
                          IdText(l.dataIds[1]).c_str(), IdText(l.dataIds[2]).c_str());
            log << b << "\t" << TaskLine("not_occupied", l.task[kNotOccupied], true) << "\t"
                << TaskLine("occupied", l.task[kOccupied], true) << "\t"
                << TaskLine("replay", l.task[kReplay], true) << "\n";
        }
        for (const Roster& r : d.rosters) {
            std::snprintf(b, sizeof(b),
                          "roster\t%p\t+0x%llX\tword=0x%X\ttotal=%d\tundefeated=%d\tdead=%d",
                          reinterpret_cast<void*>(r.ptr),
                          static_cast<unsigned long long>(InImage(r.vtable) ? r.vtable - g_imageFrom : r.vtable),
                          r.ownerWord, r.total, r.undefeated, r.dead);
            log << b << "\t" << TaskLine("owner", r.owner, false) << "\t"
                << TaskLine("mission", r.mission, false) << "\n";
        }
    }
    std::ofstream csv(stem + L".csv", std::ios::binary | std::ios::trunc);
    if (csv) csv << Csv(d.locations, d.rosters);
    Log("occupation: dump %d written: occupation_dump_%d.log and .csv in the game folder%s", n, n,
        log && csv ? "" : " (a file could NOT be written)");
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool dump = false;
    ReadText(dir + L"occupation_dump.txt", &dump);
    if (dump != g_dumpOn.load(std::memory_order_relaxed)) {
        Log("occupation: occupation_dump.txt %s", dump ? "on: a dump once per load, and on Ctrl+F9 "
                                                         "or L3+R3 held 1 s"
                                                       : "off");
        g_dumpOn.store(dump, std::memory_order_relaxed);
    }
    bool present = false;
    const std::string text = ReadText(dir + L"crunch_occupy.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        Settings s = Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("occupation: crunch_occupy.txt %s%s%s%s: %zu only, %zu skipped, %zu kinds, after "
                "%.1f s of play; %d words not understood",
                s.on ? "on" : "off", s.dry ? ", dry (log only)" : "",
                s.all ? ", ALL: freed places are re-occupied too (RISKY)" : "",
                s.shared ? ", shared tasks too" : "", s.only.size(), s.skip.size(), s.kinds.size(),
                s.delayMs / 1000.0, bad);
        }
        g_occupyOn.store(s.on, std::memory_order_relaxed);
        std::lock_guard lock(g_mutex);
        g_settings = std::move(s);
        lastText = text;
        lastPresent = present;
    }
    std::vector<Dump> dumps;
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        dumps.swap(g_pending);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
    for (const Dump& d : dumps) Write(dir, d);
    fasttravel::ReadSwitch(dir);
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "occupation"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        occupation::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        occupation::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::occupation
