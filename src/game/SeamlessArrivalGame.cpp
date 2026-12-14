#include "game/SeamlessArrivalGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/SeamlessBoot.h"
#include "safetyhook.hpp"

namespace tsv::seamless::arrival {
namespace {

// The game's own force-animation skill (static RE 2026-12-08, build v1053.9.1110.1020;
// captures/SEAMLESS-ARRIVAL-2026-12-08.md). The hero controller's mode 9 (ForceAnimation, entered
// at +0x8F8FA1 in SetControllerMode) hands its skill a key and an action table; the skill's start +0x88AEA0 then does, in this order:
//   +0x88AF03  StartActionByHash(owner [skill+0x38], 0x3E9, key [skill+0x60], table)
//   +0x88AF43  the weak handle on the action (+0x8427A0(action+0x10, slot))
//   +0x88AF52  +0x9EE7F0(action, 0)
//   +0x88AF5A  ActionLaunch(action)
// The mod does the same on Jin, with Jin's own table: *[[person+0x28]+0x30], as the hero
// controller reads it at +0x8FAFC1 and the action native at +0xCEF516. Each function's first
// bytes are checked at start, and both of the game's own sequences.
struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
constexpr Code kStartByHash{0x58D1D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63}};
constexpr Code kSetFlag{0x9EE7F0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kLaunch{0x9EF590, {0x4C, 0x8B, 0xDC, 0x56, 0x48, 0x83, 0xEC, 0x60, 0x0F, 0xB6, 0x81, 0x62}};
constexpr Code kStop{0x849E30, {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x48, 0x8D, 0xA8, 0x28, 0xFE, 0xFF, 0xFF}};
constexpr Code kWeakAdd{0x8427A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83}};
// The skill's start: mov r9,rsi; mov r8,[rdi+0x60]; mov edx,0x3E9 (+0x88AF03).
constexpr Code kForceStart{0x88AF03, {0x4C, 0x8B, 0xCE, 0x4C, 0x8B, 0x47, 0x60, 0xBA, 0xE9, 0x03, 0x00, 0x00}};
// The controller reading its owner's table: mov rax,[rbp+0x28]; ...; mov rax,[rax+0x30]; test;
// je; mov rax,[rax] (+0x8FAFC1).
constexpr uintptr_t kTableRead = 0x8FAFC1;
constexpr uint8_t kTableReadBytes[] = {0x48, 0x8B, 0x45, 0x28, 0x48, 0x89, 0x9C, 0x24, 0x38, 0x01, 0x00, 0x00,
                                       0x48, 0x8B, 0x40, 0x30, 0x48, 0x85, 0xC0, 0x74, 0x03, 0x48, 0x8B, 0x00};

constexpr uintptr_t kHeroVtable = 0x1214EF0;
constexpr uintptr_t kTemplate = 0x28;       // person: his template
constexpr uintptr_t kTemplateTable = 0x30;  // template: a pointer to his action table
constexpr uintptr_t kTableEntries = 0x30;   // table: entries of 16 bytes (key, holder), sorted
constexpr uintptr_t kTableCount = 0x38;     // table: int
constexpr int kMostEntries = 200000;
constexpr uintptr_t kResourceKind = 0x10;
constexpr uintptr_t kResourceId = 0x18;
constexpr int kActionKind = 0x3E9;
constexpr uintptr_t kActionDefinition = 0x28;  // action: its resource
constexpr uintptr_t kActionOwner = 0x38;
constexpr uintptr_t kActionRemoving = 0xE2;    // byte: & 0x18 while it is being removed
constexpr uint8_t kRemovingBits = 0x18;

using StartFn = uintptr_t (*)(uintptr_t person, int kind, uint64_t key, uintptr_t table);
using SetFlagFn = void (*)(uintptr_t action, uint8_t flag);
using ActionFn = void (*)(uintptr_t action);
using WeakFn = void (*)(uintptr_t list, uintptr_t slot);
using ClassFn = int (*)(uintptr_t action);

uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_failed{false};
std::atomic<bool> g_playing{false};
std::wstring g_dir;

// The game's thread only.
uintptr_t g_slot = 0;        // the weak handle: the game sets it to 0 when the action goes
uintptr_t g_action = 0;      // the action launched (compared only; read while g_slot holds it)
uint64_t g_launchedAt = 0;
uint64_t g_key = 0;
bool g_tableWritten = false;

// The probe's hook (any thread the game launches on).
SafetyHookMid g_probeHook;
std::mutex g_probeMutex;
constexpr int kProbeIds = 512;
constexpr int kProbeLines = 400;
uint64_t g_probeId[kProbeIds] = {};
uint32_t g_probeCount[kProbeIds] = {};
int g_probeIds = 0;
int g_probeLinesUsed = 0;

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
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

template <typename F>
F Fn(const Code& code) {
    return reinterpret_cast<F>(g_base + code.offset);
}

bool IsJin(uintptr_t person) {
    uintptr_t vtable = 0;
    return person && ReadValue(person, &vtable) && vtable == g_base + kHeroVtable;
}

// Jin's action table (*[[person+0x28]+0x30]), its entries and their count; false if unreadable.
bool Table(uintptr_t person, uintptr_t* table, uintptr_t* entries, int* count) {
    uintptr_t tmpl = 0, holder = 0;
    if (!ReadValue(person + kTemplate, &tmpl) || !ReadValue(tmpl + kTemplateTable, &holder) ||
        !ReadValue(holder, table) || *table < 0x10000 || !ReadValue(*table + kTableEntries, entries) ||
        !ReadValue(*table + kTableCount, count)) {
        return false;
    }
    return *entries >= 0x10000 && *count > 0 && *count <= kMostEntries;
}

// Entry `i`: its key and its resource (0 if none).
bool Entry(uintptr_t entries, int i, uint64_t* key, uintptr_t* resource) {
    uintptr_t holder = 0;
    *resource = 0;
    if (!ReadValue(entries + static_cast<uintptr_t>(i) * 16, key)) return false;
    if (ReadValue(entries + static_cast<uintptr_t>(i) * 16 + 8, &holder) && holder) {
        ReadValue(holder, resource);
    }
    return true;
}

// `key` in Jin's table: as a key of the table, or as the id of one of its resources (the probe
// logs both). The table's key and the resource; false if it is not there.
bool Find(uintptr_t entries, int count, uint64_t key, uint64_t* tableKey, uintptr_t* resource) {
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < count; ++i) {
            uint64_t k = 0, id = 0;
            uintptr_t r = 0;
            if (!Entry(entries, i, &k, &r)) return false;
            if (pass == 0 ? k == key : (r && ReadValue(r + kResourceId, &id) && id == key)) {
                *tableKey = k;
                *resource = r;
                return true;
            }
        }
    }
    return false;
}

// The resource's table key in Jin's table (0: not in it). For the probe's lines.
uint64_t KeyOf(uintptr_t person, uintptr_t resource) {
    uintptr_t table = 0, entries = 0;
    int count = 0;
    if (!resource || !Table(person, &table, &entries, &count)) return 0;
    for (int i = 0; i < count; ++i) {
        uint64_t k = 0;
        uintptr_t r = 0;
        if (!Entry(entries, i, &k, &r)) return 0;
        if (r == resource) return k;
    }
    return 0;
}

// Each call into the game alone, so a fault is caught and nothing more is run.
bool CallStart(uintptr_t person, uint64_t key, uintptr_t table, uintptr_t* action) {
    __try {
        *action = Fn<StartFn>(kStartByHash)(person, kActionKind, key, table);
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
bool CallSetFlag(uintptr_t action) {
    __try {
        Fn<SetFlagFn>(kSetFlag)(action, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallWeakAdd(uintptr_t action, uintptr_t* slot) {
    __try {
        *slot = action;
        Fn<WeakFn>(kWeakAdd)(action + 0x10, reinterpret_cast<uintptr_t>(slot));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *slot = 0;
        return false;
    }
}
bool CallAction(const Code& code, uintptr_t action) {
    __try {
        Fn<ActionFn>(code)(action);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Fail(const char* step) {
    g_failed.store(true);
    Log("arrival: %s FAULTED: no arrival move until the game restarts", step);
}

// The probe: each move the game launches on Jin (+0x9EF590's first instruction, rcx the action).
void OnLaunch(SafetyHookContext& ctx) {
    const uintptr_t action = static_cast<uintptr_t>(ctx.rcx);
    uintptr_t owner = 0, resource = 0;
    if (!ReadValue(action + kActionOwner, &owner) || !IsJin(owner) ||
        !ReadValue(action + kActionDefinition, &resource)) {
        return;
    }
    uint64_t id = 0;
    int32_t kind = -1;
    ReadValue(resource + kResourceId, &id);
    ReadValue(resource + kResourceKind, &kind);
    uint32_t times = 0;
    bool fresh = false;
    {
        std::lock_guard lock(g_probeMutex);
        int at = -1;
        for (int i = 0; i < g_probeIds; ++i) {
            if (g_probeId[i] == id) {
                at = i;
                break;
            }
        }
        if (at < 0 && g_probeIds < kProbeIds) {
            at = g_probeIds++;
            g_probeId[at] = id;
            fresh = true;
        }
        if (at >= 0) times = ++g_probeCount[at];
        // Each new move, then every 10th launch of one, within the line budget.
        if ((!fresh && times % 10 != 0) || g_probeLinesUsed >= kProbeLines) return;
        ++g_probeLinesUsed;
    }
    const uint64_t key = KeyOf(owner, resource);
    char where[64];
    if (key) {
        std::snprintf(where, sizeof(where), "key %016llX in his table", static_cast<unsigned long long>(key));
    } else {
        std::snprintf(where, sizeof(where), "NOT in his table (a scene's or a usable's)");
    }
    Log("arrival probe: JIN %s move %016llX (kind 0x%X, %s; launch %u)%s", fresh ? "starts a NEW" : "starts",
        static_cast<unsigned long long>(id), static_cast<unsigned>(kind), where, times,
        fresh && key ? ": \"arrival <key>\" in seamless_boot.txt plays it at the next boot" : "");
}

}  // namespace

bool Setup(bool probe, const std::wstring& dir) {
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    g_dir = dir;
    bool all = true;
    for (const Code* c : {&kStartByHash, &kSetFlag, &kLaunch, &kStop, &kWeakAdd, &kForceStart}) {
        if (!Matches(*c)) {
            Log("arrival: the game's code at +0x%llX is not as expected", static_cast<unsigned long long>(c->offset));
            all = false;
        }
    }
    if (!Same(kTableRead, kTableReadBytes, sizeof(kTableReadBytes))) {
        Log("arrival: the hero's action table read (+0x%llX) is not as expected",
            static_cast<unsigned long long>(kTableRead));
        all = false;
    }
    g_ready.store(all);
    if (probe) {
        if (Matches(kLaunch)) {
            g_probeHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kLaunch.offset), TSV_PERF_MID(OnLaunch, "SeamlessArrivalGame: OnLaunch"));
        }
        Log("arrival probe: %s: every move the game launches on Jin is logged (\"arrival probe:\" lines), "
            "and his action table goes to arrival_moves.log once he is in the world",
            g_probeHook ? "ON" : "FAILED (the launch's code is not as expected)");
    }
    return all;
}

bool Start(uintptr_t jin, uint64_t key, const char** why) {
    *why = nullptr;
    if (!g_ready.load() || g_failed.load()) {
        *why = "the game's code is not as expected";
        return false;
    }
    if (g_playing.load()) {
        *why = "a move of ours is playing already";
        return false;
    }
    if (!IsJin(jin)) {
        *why = "Jin is not known";
        return false;
    }
    uintptr_t table = 0, entries = 0, resource = 0;
    int count = 0;
    uint64_t tableKey = 0;
    if (!Table(jin, &table, &entries, &count)) {
        *why = "his action table cannot be read";
        return false;
    }
    if (!Find(entries, count, key, &tableKey, &resource)) {
        *why = "the move is not in his action table now";
        Log("arrival: %016llX is not among the %d moves of Jin's table", static_cast<unsigned long long>(key),
            count);
        return false;
    }
    uint64_t id = 0;
    int32_t kind = -1;
    ReadValue(resource + kResourceId, &id);
    ReadValue(resource + kResourceKind, &kind);
    uintptr_t action = 0;
    if (!CallStart(jin, tableKey, table, &action)) {
        Fail("StartActionByHash (+0x58D1D0)");
        *why = "the game's start faulted";
        return false;
    }
    if (!action) {
        Log("arrival: the game made no action of %016llX (resource kind 0x%X: not an action's, or not now)",
            static_cast<unsigned long long>(tableKey), static_cast<unsigned>(kind));
        *why = "the game made no action of it";
        return false;
    }
    int actionClass = -1;
    if (!CallClass(action, &actionClass)) {
        Fail("the action's class (vtable +0x20)");
        *why = "the action's class faulted";
        return false;
    }
    if (!CallSetFlag(action)) {
        Fail("+0x9EE7F0");
        *why = "the action's flag faulted";
        return false;
    }
    if (!CallWeakAdd(action, &g_slot)) {
        Fail("the weak handle (+0x8427A0)");
        *why = "the weak handle faulted";
        return false;
    }
    if (!CallAction(kLaunch, action)) {
        Fail("the launch (+0x9EF590)");
        *why = "the launch faulted";
        return false;
    }
    g_action = action;
    g_key = tableKey;
    g_launchedAt = GetTickCount64();
    g_playing.store(true);
    Log("arrival: Jin PLAYS %016llX (id %016llX, kind 0x%X, action %llX of class 0x%X%s): the fade reveals it",
        static_cast<unsigned long long>(tableKey), static_cast<unsigned long long>(id), static_cast<unsigned>(kind),
        static_cast<unsigned long long>(action), actionClass,
        actionClass == 0x13E || actionClass == 0x13F ? ", a sequence-driven class: it may end at once" : "");
    return true;
}

bool Update(uint64_t now) {
    if (!g_playing.load(std::memory_order_relaxed)) return false;
    uint8_t flags = 0;
    const bool gone = g_slot != g_action || !ReadValue(g_action + kActionRemoving, &flags) ||
                      (flags & kRemovingBits) != 0;
    const ArrivalStep step = ArrivalNext(true, gone, now, g_launchedAt);
    if (step == ArrivalStep::Playing) return true;
    if (step == ArrivalStep::Stop) {
        // The game's own stop, as its force-animation skill stops the one before (+0x88AEC4).
        const bool stopped = CallAction(kStop, g_action);
        if (!stopped) Fail("the stop (+0x849E30)");
        Log("arrival: %016llX still playing after %.0f s: %s", static_cast<unsigned long long>(g_key),
            kArrivalCapMs / 1000.0, stopped ? "stopped (the game's stop): Jin is the player's" : "the stop faulted");
    } else {
        Log("arrival: %016llX is over after %.2f s: Jin is the player's", static_cast<unsigned long long>(g_key),
            static_cast<double>(now - g_launchedAt) / 1000.0);
    }
    // The weak handle stays registered if the action is still there: g_slot is never freed,
    // and the game clears it when the action goes.
    g_playing.store(false);
    return false;
}

bool Playing() { return g_playing.load(std::memory_order_relaxed); }

void ProbeTable(uintptr_t jin) {
    if (g_tableWritten || !g_probeHook || !IsJin(jin)) return;
    uintptr_t table = 0, entries = 0;
    int count = 0;
    if (!Table(jin, &table, &entries, &count)) return;
    g_tableWritten = true;
    FILE* file = nullptr;
    if (_wfopen_s(&file, (g_dir + L"arrival_moves.log").c_str(), L"w") != 0 || !file) {
        Log("arrival probe: Jin's table has %d entries; arrival_moves.log could not be written", count);
        return;
    }
    std::fprintf(file, "# Jin's action table (arrival probe): %d entries. key, resource id, resource kind.\n"
                       "# Kind 0x3E9 and up are actions. \"arrival <key>\" in seamless_boot.txt plays one.\n",
                 count);
    int actions = 0;
    bool wake = false;
    for (int i = 0; i < count; ++i) {
        uint64_t k = 0, id = 0;
        uintptr_t r = 0;
        int32_t kind = -1;
        if (!Entry(entries, i, &k, &r)) break;
        if (r) {
            ReadValue(r + kResourceId, &id);
            ReadValue(r + kResourceKind, &kind);
        }
        if (kind >= kActionKind) ++actions;
        wake = wake || k == kWakeKey || id == kWakeKey;
        std::fprintf(file, "%016llX %016llX 0x%X\n", static_cast<unsigned long long>(k),
                     static_cast<unsigned long long>(id), static_cast<unsigned>(kind));
    }
    std::fclose(file);
    Log("arrival probe: Jin's action table: %d entries (%d of an action's kind) in arrival_moves.log; the "
        "default wake (%016llX) is %s",
        count, actions, static_cast<unsigned long long>(kWakeKey), wake ? "IN it" : "NOT in it");
}

}  // namespace tsv::seamless::arrival
