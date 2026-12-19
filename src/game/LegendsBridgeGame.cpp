#include "game/LegendsBridgeGame.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <string>

#include "common/Log.h"
#include "core/SigScan.h"
#include "game/ClassBankGame.h"
#include "game/ClassSounds.h"
#include "game/LegendsBridge.h"
#include "game/ModSaveGame.h"
#include "game/OniGroups.h"
#include "game/SaveBackup.h"

// The Legends bridge, the game's side (LegendsBridgeGame.h). The probe reads only; the loader
// (`bridge_load`) calls the game's own pack request API, on the game's thread, as
// ENSURE_DEFAULT_CHARACTERS does.
namespace tsv::legendsbridge {
namespace {

constexpr uint64_t kEveryMs = 10000;
constexpr int kMostRequests = 256;
constexpr int kMostEntries = 64;
// The request's fields (91DF40, 91C5D0, 91CD10) and the requests object's.
constexpr uintptr_t kReqsFirst = 0x08, kReqNext = 0x28, kReqEntries = 0x38, kReqCount = 0x40,
                    kReqPriority = 0x58, kReqRegistered = 0x5C;
constexpr uintptr_t kReqsMaskA = 0x78, kReqsMaskB = 0x80;  // per category bits (pending, loaded?)
constexpr uintptr_t kTable = 0x08, kTableCount = 0x10, kTableHashes = 0x18;
constexpr int kSlotMortar = 0xF, kSlotMortarFragment = 0x10, kSlotMolotov = 0x2E;

uintptr_t g_base = 0;
Found g_found;
// The class sounds' pieces (ClassSounds.h), found at start by their bytes (RVAs; 0 not found).
struct ClassFound {
    uint32_t limits = 0, pool = 0, audioMgr = 0, chooser = 0;
    bool chooserOk = false;
    bool ok = false;  // the limits agree with the pool config, the audio manager and its request known
};
ClassFound g_class;
bool g_wasOn = false;
uint64_t g_last = 0;
int g_lastTableCount = -1;
uint64_t g_lastReqSum = 0;
std::atomic<bool> g_hubOn{false};      // `bridge_hub` (the hub probe, its own thread)
std::atomic<bool> g_hubWorker{false};  // its thread started
std::atomic<uint32_t> g_gameTicks{0}, g_playingTicks{0};  // the game-thread tick, counted for the hub probe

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
T Get(uintptr_t address, T fallback) {
    T v{};
    return Read(address, &v, sizeof(v)) ? v : fallback;
}

bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size) {
    IMAGE_DOS_HEADER dos{};
    if (!Read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!Read(ntAt, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t sections =
        ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!Read(sections + i * sizeof(s), &s, sizeof(s))) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The piece at its build's place when its bytes are there, else its only place by its bytes.
// 0 when neither (`how` says which).
uint32_t Locate(uint32_t textBegin, uint32_t textSize, uint32_t at, const char* pattern, size_t size,
                const char** how) {
    sigs::Pattern p;
    if (!sigs::Parse(pattern, p) || p.bytes.size() != size) {
        *how = "its pattern is bad";
        return 0;
    }
    const uint8_t* text = reinterpret_cast<const uint8_t*>(g_base + textBegin);
    if (at >= textBegin && at + size <= textBegin + textSize) {
        size_t where = 0;
        if (sigs::FindAll(text + (at - textBegin), size, p, &where, 1) == 1 && where == 0) {
            *how = "at its place";
            return at;
        }
    }
    size_t where[2] = {};
    const size_t n = sigs::FindAll(text, textSize, p, where, 1);
    if (n == 1) {
        *how = "by its bytes";
        return textBegin + static_cast<uint32_t>(where[0]);
    }
    *how = n ? "its bytes match more than one place" : "its bytes match nowhere";
    return 0;
}

const uint8_t* Code(uint32_t rva) { return reinterpret_cast<const uint8_t*>(g_base + rva); }

// Whether `pattern` matches at `at` (inside .text).
bool BytesAt(uint32_t textBegin, uint32_t textSize, uint32_t at, const char* pattern) {
    sigs::Pattern p;
    if (!at || !sigs::Parse(pattern, p)) return false;
    if (at < textBegin || at + p.bytes.size() > textBegin + textSize) return false;
    size_t where = 0;
    return sigs::FindAll(Code(at), p.bytes.size(), p, &where, 1) == 1 && where == 0;
}

void LogTable() {
    const uintptr_t table = Get<uintptr_t>(g_base + g_found.packs + kTable, 0);
    const int count = table ? Get<int32_t>(table + kTableCount, -1) : -1;
    const uintptr_t hashes = table ? Get<uintptr_t>(table + kTableHashes, 0) : 0;
    if (count == g_lastTableCount) return;
    g_lastTableCount = count;
    if (count <= 0 || !hashes) {
        Log("legends bridge: the pack table is not readable now (table %p, count %d)",
            reinterpret_cast<void*>(table), count);
        return;
    }
    char listed[2048], missing[1024];
    size_t a = 0, b = 0;
    listed[0] = missing[0] = 0;
    int legendsListed = 0, legendsAll = 0;
    for (const PackName& p : kPacks) {
        const int i = FindPack(count, PackHash(p), [&](int k, uint64_t* out) {
            return Read(hashes + static_cast<uintptr_t>(k) * 8, out, 8);
        });
        if (p.legends) ++legendsAll;
        if (i >= 0) {
            if (p.legends) ++legendsListed;
            Append(listed, sizeof(listed), &a, "%s%s #%d", a ? ", " : "", p.name, i);
        } else {
            Append(missing, sizeof(missing), &b, "%s%s", b ? ", " : "", p.name);
        }
    }
    Log("legends bridge: the pack table: %d packs; the Legends packs listed %d of %d; listed: %s; "
        "NOT listed: %s",
        count, legendsListed, legendsAll, a ? listed : "none", b ? missing : "none");
}

void LogRequests(bool summary = true) {
    const uintptr_t reqs = g_base + g_found.requests;
    uintptr_t req = Get<uintptr_t>(reqs + kReqsFirst, 0);
    int n = 0, entries = 0, legendsWanted = 0;
    uint64_t sum = 0;
    char legends[1024], all[3072];
    size_t la = 0, aa = 0;
    legends[0] = all[0] = 0;
    while (req && n < kMostRequests) {
        ++n;
        const int count = Get<int32_t>(req + kReqCount, 0);
        const uintptr_t at = Get<uintptr_t>(req + kReqEntries, 0);
        const int prio = Get<int32_t>(req + kReqPriority, -1);
        Append(all, sizeof(all), &aa, "%s[req %d prio %d:", n > 1 ? " " : "", n, prio);
        for (int i = 0; at && i < count && i < kMostEntries; ++i) {
            const uint64_t hash = Get<uint64_t>(at + static_cast<uintptr_t>(i) * 16, 0);
            const uint8_t cat = Get<uint8_t>(at + static_cast<uintptr_t>(i) * 16 + 8, 0xFF);
            const int8_t state = Get<int8_t>(at + static_cast<uintptr_t>(i) * 16 + 9, -1);
            ++entries;
            sum = sum * 1099511628211ull + hash + cat * 131u + static_cast<uint8_t>(state);
            char hex[24];
            const char* name = PackText(hash, hex, sizeof(hex));
            Append(all, sizeof(all), &aa, " %s c%u s%d", name, cat, state);
            for (const PackName& p : kPacks) {
                if (p.legends && PackHash(p) == hash) {
                    ++legendsWanted;
                    Append(legends, sizeof(legends), &la, "%s%s (category %u, state %d)",
                           la ? ", " : "", p.name, cat, state);
                }
            }
        }
        Append(all, sizeof(all), &aa, "]");
        req = Get<uintptr_t>(req + kReqNext, 0);
    }
    const uint64_t maskA = Get<uint64_t>(reqs + kReqsMaskA, 0);
    const uint64_t maskB = Get<uint64_t>(reqs + kReqsMaskB, 0);
    if (summary) {
        Log("legends bridge: pack requests: %d registered, %d entries; category masks %016llX / "
            "%016llX; Legends packs asked for now: %s",
            n, entries, static_cast<unsigned long long>(maskA), static_cast<unsigned long long>(maskB),
            la ? legends : "none");
    }
    if (sum != g_lastReqSum) {
        g_lastReqSum = sum;
        Log("legends bridge: the requests changed: %s", aa ? all : "none");
    }
}

void LogMode() {
    const uint8_t mode = Get<uint8_t>(g_base + g_found.modeByte, 0xFF);
    const uintptr_t inv = g_base + g_found.inventory;
    const uint8_t fieldMode = Get<uint8_t>(inv + g_found.modeField, 0xFF);
    const int32_t slot = Get<int32_t>(inv + g_found.modeField + 4, -1);
    const uint8_t pending = Get<uint8_t>(inv + g_found.modeField + 8, 0xFF);
    Log("legends bridge: the mode byte %u (%s); the inventory's mode field +0x%X: mode %u, slot %d, "
        "pending %u%s",
        mode, ModeName(mode), static_cast<unsigned>(g_found.modeField), fieldMode, slot, pending,
        g_found.modeByte == g_found.inventory + static_cast<uint32_t>(g_found.modeField)
            ? " (the byte IS the field: one mode, saved with the inventory)"
            : " (the byte is NOT the field: read both)");
}

void LogSlots() {
    const uintptr_t slots = g_base + g_found.slots;
    int filled = 0;
    char empty[512];
    size_t e = 0;
    empty[0] = 0;
    for (int i = 0; i < kFactorySlotCount; ++i) {
        if (Get<uintptr_t>(slots + static_cast<uintptr_t>(i) * 8, 0)) {
            ++filled;
        } else {
            Append(empty, sizeof(empty), &e, "%s%d", e ? " " : "", i);
        }
    }
    auto has = [&](int i) { return Get<uintptr_t>(slots + static_cast<uintptr_t>(i) * 8, 0) != 0; };
    Log("legends bridge: the factory slots: %d of %d filled; OniArrowMortar (slot %d) %s, its "
        "fragment (slot %d) %s, OniShieldMolotov (slot %d) %s; empty: %s",
        filled, kFactorySlotCount, kSlotMortar, has(kSlotMortar) ? "FILLED" : "empty",
        kSlotMortarFragment, has(kSlotMortarFragment) ? "FILLED" : "empty", kSlotMolotov,
        has(kSlotMolotov) ? "FILLED" : "empty", e ? empty : "none");
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0;
    if (!base || !ImageText(base, &textBegin, &textSize)) {
        Log("legends bridge: NOT found (the game's .text not read): no bridge probe");
        return;
    }
    Found f;
    const char* how = "";
    if (const uint32_t at = Locate(textBegin, textSize, kEnsure, kEnsurePattern, kEnsureSize, &how)) {
        FollowEnsure(Code(at), at, &f);
        Log("legends bridge: the runtime pack request found (ENSURE_DEFAULT_CHARACTERS' body +0x%X, "
            "%s): requests +0x%X, NewPackReq +0x%X, RegisterReq +0x%X, the pack table +0x%X, "
            "FindPack +0x%X, AddPackToReq +0x%X, its own request +0x%X",
            at, how, f.requests, f.newReq, f.registerReq, f.packs, f.findPack, f.addPack, f.ensureReq);
    } else {
        Log("legends bridge: the runtime pack request NOT found (%s)", how);
    }
    if (const uint32_t at =
            Locate(textBegin, textSize, kFactorySet, kFactoryPattern, kFactorySize, &how)) {
        f.factorySet = at;
        f.slots = Target(Code(at), at, kFactorySlots);
        Log("legends bridge: the factory slots found (+0x%X, %s): %d slots at +0x%X", at, how,
            kFactorySlotCount, f.slots);
    } else {
        Log("legends bridge: the factory slots NOT found (%s)", how);
    }
    if (const uint32_t at = Locate(textBegin, textSize, kModeRead, kModePattern, kModeSize, &how)) {
        f.modeByte = Target(Code(at), at, kModeByte);
        f.inventory = Target(Code(at), at, kModeInventory);
        f.setMode = Target(Code(at), at, kModeSetter);
        sigs::Pattern p;
        size_t where = 0;
        if (f.setMode >= textBegin && f.setMode + kSetModeSize <= textBegin + textSize &&
            sigs::Parse(kSetModePattern, p) &&
            sigs::FindAll(Code(f.setMode), kSetModeSize, p, &where, 1) == 1 && where == 0) {
            std::memcpy(&f.modeField, Code(f.setMode) + kSetModeField, 4);
        }
        Log("legends bridge: the mode found (+0x%X, %s): the mode byte +0x%X, the inventory +0x%X, "
            "SetMode +0x%X, its field +0x%X%s",
            at, how, f.modeByte, f.inventory, f.setMode, static_cast<unsigned>(f.modeField),
            f.modeField > 0 ? "" : " (SetMode's bytes differ: the field NOT known)");
    } else {
        Log("legends bridge: the mode NOT found (%s)", how);
    }
    if (const uint32_t at =
            Locate(textBegin, textSize, kIsLegends, kIsLegendsPattern, kIsLegendsSize, &how)) {
        f.isLegends = at;
        const uint32_t reads = Target(Code(at), at, kIsLegendsByte);
        f.isLegendsReadsMode = f.modeByte && reads == f.modeByte;
        Log("legends bridge: IsLegends found (+0x%X, %s): it reads +0x%X%s", at, how, reads,
            reads == f.modeByte ? " (the mode byte)" : " (NOT the mode byte found above)");
    } else {
        Log("legends bridge: IsLegends NOT found (%s)", how);
    }
    if (f.ensure) {
        struct Callee {
            uint32_t at;
            const char* pattern;
            const char* what;
        };
        const Callee callees[] = {{f.newReq, kNewReqPattern, "NewPackReq"},
                                  {f.registerReq, kRegisterPattern, "RegisterReq"},
                                  {f.addPack, kAddPattern, "AddPackToReq (deduplicating)"},
                                  {f.release, kReleasePattern, "Release"},
                                  {f.flow, kFlowPattern, "the flow test"}};
        bool all = true;
        char bad[256];
        size_t b = 0;
        bad[0] = 0;
        for (const Callee& c : callees) {
            if (!BytesAt(textBegin, textSize, c.at, c.pattern)) {
                all = false;
                Append(bad, sizeof(bad), &b, "%s%s +0x%X", b ? ", " : "", c.what, c.at);
            }
        }
        f.calleesChecked = all;
        Log("legends bridge: the loader's callees (bridge_load): flow test +0x%X (on +0x%X), Release +0x%X, "
            "the registration flag's owner +0x%X; their first bytes %s%s",
            f.flow, f.flowArg, f.release, f.regFlag, all ? "match this build's" : "DIFFER: ",
            all ? "" : bad);
    }
    const char* why = "";
    const bool guard = GuardOk(f, &why);
    Log("legends bridge: bridge_load's guard: %s (%s)", guard ? "PASSED" : "FAILED: bridge_load is refused", why);
    {
        // The class sounds' pieces (ClassSounds.h): the resolver's per-category limits, the pack
        // loader's pool config (the limits are its +2: two independent reads of one place), the
        // audio manager and its sound package chooser (whose bytes hold its request's +0x160).
        namespace cs = classsounds;
        ClassFound c;
        const char* hLimit = "";
        const char* hPool = "";
        const char* hWarp = "";
        if (const uint32_t at = Locate(textBegin, textSize, cs::kLimitAt, cs::kLimitPattern, cs::kLimitSize, &hLimit)) {
            c.limits = Target(Code(at), at, Rel{cs::kLimitField, cs::kLimitEnd});
        }
        if (const uint32_t at = Locate(textBegin, textSize, cs::kPoolAt, cs::kPoolPattern, cs::kPoolSize, &hPool)) {
            c.pool = Target(Code(at), at, Rel{cs::kPoolField, cs::kPoolEnd});
        }
        if (const uint32_t at = Locate(textBegin, textSize, cs::kWarpAt, cs::kWarpPattern, cs::kWarpSize, &hWarp)) {
            c.audioMgr = Target(Code(at), at, Rel{cs::kWarpMgrField, cs::kWarpMgrEnd});
            c.chooser = Target(Code(at), at, Rel{cs::kWarpCallField, cs::kWarpCallEnd});
            c.chooserOk = BytesAt(textBegin, textSize, c.chooser, cs::kChooserPattern);
        }
        c.ok = cs::LimitsAgree(c.limits, c.pool) && c.audioMgr && c.chooserOk;
        g_class = c;
        Log("classsounds: the pack resolver's category limits +0x%X (%s), the pack loader's pool config +0x%X (%s): "
            "%s; the audio manager +0x%X and its sound package chooser +0x%X (%s; its bytes %s): the class sounds' "
            "pieces %s",
            c.limits, hLimit, c.pool, hPool, cs::LimitsAgree(c.limits, c.pool) ? "they agree" : "they DISAGREE",
            c.audioMgr, c.chooser, hWarp, c.chooserOk ? "match (its request at +0x160)" : "DIFFER",
            c.ok ? "FOUND" : "NOT found: creator.txt `classsounds pack` will be refused");
    }
    g_found = f;
    if (g_hubOn.load(std::memory_order_relaxed)) SetHubProbe(true);  // oni.txt was read before the start
}

namespace {


// --- The probe (`bridge_probe`) --------------------------------------------------------------

void ProbeTick(bool on, uint64_t nowMs) {
    if (!on) {
        if (g_wasOn) Log("legends bridge: probe off (oni.txt has no `bridge_probe`)");
        g_wasOn = false;
        return;
    }
    if (!g_wasOn) {
        g_wasOn = true;
        g_last = 0;
        g_lastTableCount = -1;
        g_lastReqSum = 0;
        Log("legends bridge: probe ON (oni.txt `bridge_probe`, development): reads the pack "
            "requests, the pack table, the mode and the factory slots every %llu s; writes nothing",
            static_cast<unsigned long long>(kEveryMs / 1000));
    }
    if (g_last && nowMs - g_last < kEveryMs) return;
    g_last = nowMs;
    if (g_found.Mode()) LogMode();
    if (g_found.Packs()) {
        LogTable();
        LogRequests();
    }
    if (g_found.slots) LogSlots();
}

// --- The loader (`bridge_load <package>`) ---------------------------------------------------

using NewReqFn = uintptr_t (*)(uintptr_t requests, int priority, float f);
using RegisterFn = void (*)(uintptr_t requests, uintptr_t req);
using AddFn = int (*)(uintptr_t requests, uintptr_t req, uint64_t hash, int category);
using ReleaseFn = void (*)(uintptr_t req);
using FlowFn = bool (*)(uintptr_t game);  // true: not now (ENSURE returns at once)

constexpr uintptr_t kReqRefs = 0x08;
constexpr uint64_t kWatchAfterDropMs = 60000;  // roster starts and the masks watched this long after
constexpr uint64_t kDropLogMs = 30000;         // after a drop, the status every second this long

LoadState g_state = LoadState::Off;
std::string g_word;             // the package word the state is for
Plan g_plan;
uintptr_t g_req = 0;            // our request (one reference ours)
uint64_t g_reqAt = 0, g_lastStatus = 0, g_droppedAt = 0, g_settledAt = 0;
bool g_settledOnce = false;
uint64_t g_slotsAtReq = 0, g_slotsLast = 0;
int g_tableAtReq = -1;
savebackup::Job g_backup;
bool g_announced = false;
bool g_movesReported = false;
std::atomic<bool> g_watching{false};
std::atomic<uint32_t> g_rosterStarts{0}, g_oniRosterStarts{0};
std::atomic<uint64_t> g_lastRosterKind{0};
std::atomic<int> g_lastRosterEntries{0};

uint8_t ModeNow() { return Get<uint8_t>(g_base + g_found.modeByte, 0xFF); }

int TableCount() {
    const uintptr_t table = Get<uintptr_t>(g_base + g_found.packs + kTable, 0);
    return table ? Get<int32_t>(table + kTableCount, -1) : -1;
}

int ListedIndex(uint64_t hash) {
    const uintptr_t table = Get<uintptr_t>(g_base + g_found.packs + kTable, 0);
    const int count = table ? Get<int32_t>(table + kTableCount, -1) : -1;
    const uintptr_t hashes = table ? Get<uintptr_t>(table + kTableHashes, 0) : 0;
    if (count <= 0 || !hashes) return -1;
    return FindPack(count, hash, [&](int k, uint64_t* out) {
        return Read(hashes + static_cast<uintptr_t>(k) * 8, out, 8);
    });
}

uint64_t SlotMask() {
    uint64_t m = 0;
    if (!g_found.slots) return 0;
    for (int i = 0; i < kFactorySlotCount; ++i) {
        if (Get<uintptr_t>(g_base + g_found.slots + static_cast<uintptr_t>(i) * 8, 0)) m |= 1ull << i;
    }
    return m;
}

int Bits(uint64_t m) {
    int n = 0;
    for (; m; m &= m - 1) ++n;
    return n;
}

// ENSURE's own test: true when the game's flow allows a request now. Its registration flag too.
bool FlowNow() {
    bool notNow = true;
    __try {
        notNow = reinterpret_cast<FlowFn>(g_base + g_found.flow)(g_base + g_found.flowArg);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return !notNow;
}

bool RegisterFlag() {
    const uintptr_t owner = Get<uintptr_t>(g_base + g_found.regFlag, 0);
    return owner && Get<uint8_t>(owner + 4, 0) != 0;
}

// The request: made, our reference taken, registered, the package added (ENSURE's order).
// 0 on any failure (what failed in *why; a request made but not used is released).
uintptr_t MakeRequest(uint64_t hash, int category, int* index, const char** why, int priority = 1) {
    const uintptr_t requests = g_base + g_found.requests;
    uintptr_t req = 0;
    __try {
        req = reinterpret_cast<NewReqFn>(g_base + g_found.newReq)(requests, priority, 0.0f);
        if (!req) {
            *why = "NewPackReq gave none (the pool of 32 requests is full)";
            return 0;
        }
        ++*reinterpret_cast<volatile int32_t*>(req + kReqRefs);
        reinterpret_cast<RegisterFn>(g_base + g_found.registerReq)(requests, req);
        *index = reinterpret_cast<AddFn>(g_base + g_found.addPack)(requests, req, hash, category);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *why = "an exception in the game's request calls";
        return 0;  // the request (if any) is left as it is: touching it again is not safe
    }
    return req;
}

// Our reference given back; at 0 the game's destructor (the vtable's third slot, checked by its
// bytes first) unlinks it and marks the requests for the resolver. The refcount after, or -1.
int DropRequest(uintptr_t req, bool* destroyed) {
    *destroyed = false;
    const uintptr_t vt = Get<uintptr_t>(req, 0);
    const uintptr_t dtor = vt ? Get<uintptr_t>(vt + 0x10, 0) : 0;
    uint32_t textBegin = 0, textSize = 0;
    const bool dtorOk = dtor > g_base && ImageText(g_base, &textBegin, &textSize) &&
                        BytesAt(textBegin, textSize, static_cast<uint32_t>(dtor - g_base), kReqDtorPattern);
    int left = -1;
    __try {
        volatile int32_t* refs = reinterpret_cast<volatile int32_t*>(req + kReqRefs);
        if (*refs <= 0) return -1;
        if (*refs == 1 && !dtorOk) return -2;  // would run a destructor we do not recognise
        left = --*refs;
        if (left == 0) {
            reinterpret_cast<ReleaseFn>(g_base + g_found.release)(req);
            *destroyed = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -3;
    }
    return left;
}

void Status(uint64_t nowMs, const char* when) {
    const uintptr_t reqs = g_base + g_found.requests;
    const uint64_t maskA = Get<uint64_t>(reqs + kReqsMaskA, 0);
    const uint64_t maskB = Get<uint64_t>(reqs + kReqsMaskB, 0);
    int state = -1, cat = -1, count = -1, refs = -1, registered = -1;
    if (g_req) {
        count = Get<int32_t>(g_req + kReqCount, -1);
        refs = Get<int32_t>(g_req + kReqRefs, -1);
        registered = Get<uint8_t>(g_req + kReqRegistered, 0xFF);
        const uintptr_t at = Get<uintptr_t>(g_req + kReqEntries, 0);
        for (int i = 0; at && i < count && i < kMostEntries; ++i) {
            if (Get<uint64_t>(at + static_cast<uintptr_t>(i) * 16, 0) == g_plan.hash) {
                cat = Get<uint8_t>(at + static_cast<uintptr_t>(i) * 16 + 8, 0xFF);
                state = Get<int8_t>(at + static_cast<uintptr_t>(i) * 16 + 9, -1);
            }
        }
    }
    const uint64_t slots = SlotMask();
    char change[512];
    SlotChange(g_slotsAtReq, slots, change, sizeof(change));
    const int table = TableCount();
    const uint64_t kind = g_lastRosterKind.load();
    const char* phase = CategoryPhase(maskA, maskB, kMissionBit);
    Log("legends bridge: load %s, %s +%llu s: our entry %s (category %d, state %d; the request: %d "
        "entries, refcount %d, registered %d); category 29: %s; masks %016llX / %016llX; the mode byte %u; "
        "the pack table %d packs (%d at the request); the factory slots %d of 60 filled, since the "
        "request: %s; roster starts since the request: %u (of Oni kinds %u; the last: kind %016llX, %d "
        "entries)",
        g_plan.name ? g_plan.name : "?", when, static_cast<unsigned long long>((nowMs - g_reqAt) / 1000),
        g_req ? (state >= 0 ? "in" : "NOT in the request") : "(dropped)", cat, state, count, refs, registered,
        phase, static_cast<unsigned long long>(maskA), static_cast<unsigned long long>(maskB), ModeNow(),
        table, g_tableAtReq, Bits(slots), change, g_rosterStarts.load(), g_oniRosterStarts.load(),
        static_cast<unsigned long long>(kind), g_lastRosterEntries.load());
    if (slots != g_slotsLast) {
        char now[512];
        SlotChange(g_slotsLast, slots, now, sizeof(now));
        Log("legends bridge: the factory slots changed: %s (OniArrowMortar slot 15 %s, its fragment slot 16 %s, "
            "OniShieldMolotov slot 46 %s)",
            now, (slots >> 15) & 1 ? "FILLED" : "empty", (slots >> 16) & 1 ? "FILLED" : "empty",
            (slots >> 46) & 1 ? "FILLED" : "empty");
        g_slotsLast = slots;
    }
    LogRequests(false);  // logs the whole request list when it changed (the resolver's or a script's)
    if (g_req && !g_settledOnce && (maskA & kMissionBit) == 0 && (maskB & kMissionBit) == 0 && state >= 0) {
        g_settledOnce = true;
        g_settledAt = nowMs;
        Log("legends bridge: load %s: category 29 settled %.1f s after the request (our entry state %d). "
            "Now watch: the `oni:` lines (do the Oni charge or teleport-dash?), `genuine` in oni.txt (does a "
            "Legends kind get a person?), and any roster start or new pack request above (a script or a "
            "spawn started by the load)",
            g_plan.name, (nowMs - g_reqAt) / 1000.0, state);
    }
}

void ReportMoves(bool on) {
    if (!on) {
        g_movesReported = false;
        return;
    }
    if (g_movesReported) return;
    if (g_state == LoadState::Held && !g_settledOnce) return;  // after the load settles
    g_movesReported = true;
    Log("legends bridge: oni_moves: OniCharge (0x20000), OniChargeBackDash (0x10000) and OniTeleportDash "
        "(0x4) are bits of an AI action mask named by +0x82EC00 (a data enum's names); no per-fighter "
        "reader of that mask is located in this build, and no loaded package names them, so their move "
        "data is NOT found: nothing is given to our Oni (report only). %s",
        g_state == LoadState::Held ? "The package is loaded: watch whether the Oni now charge or teleport-dash "
                                     "on their own (the `oni:` lines)"
                                   : "No package is loaded (write `bridge_load m_lm_soul_link` to try one)");
}

void Drop(uint64_t nowMs, const char* why) {
    if (!g_req) return;
    bool destroyed = false;
    const int left = DropRequest(g_req, &destroyed);
    if (left >= 0) {
        Log("legends bridge: load %s: DROPPED (%s) %.1f s after the request: our reference given back "
            "(refcount now %d)%s; the resolver unloads what no request wants",
            g_plan.name, why, (nowMs - g_reqAt) / 1000.0, left,
            destroyed ? ", the game's destructor ran (the request unlinked)" : ", another holder keeps it");
    } else {
        Log("legends bridge: load %s: the drop FAILED (%s; %s): the request is left as it is",
            g_plan.name, why,
            left == -2 ? "its destructor's bytes are not this build's" :
            left == -3 ? "an exception" : "its refcount was already 0");
    }
    g_req = 0;
    g_droppedAt = nowMs;
    g_lastStatus = 0;
}

void LoadTick(const Words& w, bool playing, uint64_t nowMs) {
    const std::string word = w.load ? w.load : "";
    const bool wanted = !word.empty() && !w.unload;
    if (!word.empty() && word != g_word) {
        // A new package word: the old request goes first, then this one starts from Off.
        if (g_state == LoadState::Held) Drop(nowMs, "the package word changed");
        g_state = LoadState::Off;
        g_word = word;
        g_announced = false;
        g_settledOnce = false;
    }
    if (wanted && !g_announced) {
        g_announced = true;
        Log("legends bridge: bridge_load %s (oni.txt, DEVELOPMENT): USE A THROWAWAY SAVE AND QUIT WITHOUT "
            "SAVING. The save folder is backed up first (refused if that fails); the request is the game's own "
            "(category 29); the mode byte is never set; no task, nothing online. Remove the word or write "
            "`bridge_unload` to drop it",
            word.c_str());
    }
    g_plan = PlanFor(word.c_str());
    LoadInput in;
    in.wanted = wanted;
    in.playing = playing;
    const char* guardWhy = "";
    in.guardOk = GuardOk(g_found, &guardWhy);
    in.planOk = g_plan.ok;
    in.listed = in.guardOk && g_plan.ok && ListedIndex(g_plan.hash) >= 0;
    in.modeStory = in.guardOk && ModeNow() == 0;
    if (g_state == LoadState::Backup) {
        in.backup = g_backup.Step(true, modsave::SavesBase(), modsave::PlayerFolder(), nowMs, "legends bridge",
                                  [](const std::string& line) { Log("%s", line.c_str()); });
        if (in.backup != 0) in.flowOk = playing && FlowNow() && RegisterFlag();
    }
    const LoadState was = g_state;
    const LoadDecision d = Decide(g_state, in);
    g_state = d.next;
    switch (d.act) {
        case LoadDo::Refuse:
            Log("legends bridge: bridge_load %s REFUSED: %s (%s); nothing is asked for until the word is "
                "removed and written again",
                word.c_str(), d.why, !in.guardOk ? guardWhy : (!in.planOk ? g_plan.why : "the checks above"));
            break;
        case LoadDo::StartBackup:
            Log("legends bridge: bridge_load %s: the guard PASSED (%s); the pack table lists it (#%d); the mode "
                "byte 0; %s",
                word.c_str(), guardWhy, ListedIndex(g_plan.hash), d.why);
            g_backup.Reset();
            g_backup.Step(true, modsave::SavesBase(), modsave::PlayerFolder(), nowMs, "legends bridge",
                          [](const std::string& line) { Log("%s", line.c_str()); });
            break;
        case LoadDo::Request: {
            Log("legends bridge: bridge_load %s: the save folder backed up to %ls", word.c_str(),
                g_backup.Folder().c_str());
            g_slotsAtReq = g_slotsLast = SlotMask();
            g_tableAtReq = TableCount();
            g_rosterStarts = 0;
            g_oniRosterStarts = 0;
            g_lastRosterKind = 0;
            g_lastRosterEntries = 0;
            g_settledOnce = false;
            g_lastReqSum = 0;
            LogRequests(true);  // the requests before ours
            int index = -1;
            const char* why = "";
            g_req = MakeRequest(g_plan.hash, g_plan.category, &index, &why);
            g_reqAt = nowMs;
            g_lastStatus = 0;
            if (!g_req || index < 0) {
                Log("legends bridge: bridge_load %s: the request FAILED (%s): nothing asked for",
                    word.c_str(), g_req ? "AddPackToReq refused the entry" : why);
                if (g_req) Drop(nowMs, "the add failed");
                g_state = LoadState::Refused;
                break;
            }
            g_watching = true;
            Log("legends bridge: bridge_load %s: REQUEST SENT: request %p (priority 1, refcount %d, registered %u), "
                "entry %d = %s (hash %016llX, category %d); the factory slots %d of 60 filled",
                word.c_str(), reinterpret_cast<void*>(g_req), Get<int32_t>(g_req + kReqRefs, -1),
                Get<uint8_t>(g_req + kReqRegistered, 0xFF), index, g_plan.name,
                static_cast<unsigned long long>(g_plan.hash), g_plan.category, Bits(g_slotsAtReq));
            break;
        }
        case LoadDo::Drop:
            Drop(nowMs, d.why);
            break;
        case LoadDo::Forget:
            Log("legends bridge: bridge_load: %s (it was %s)", d.why, LoadStateName(was));
            break;
        case LoadDo::WaitBackup:
        case LoadDo::WaitFlow:
        case LoadDo::Nothing:
            break;
    }
    if (d.act == LoadDo::WaitFlow && (g_lastStatus == 0 || nowMs - g_lastStatus >= kSlowEveryMs)) {
        g_lastStatus = nowMs;
        Log("legends bridge: bridge_load %s: backed up; waiting for the game's flow to allow a request "
            "(ENSURE's own test) and its registration flag",
            word.c_str());
    }
    // The status: held, every second for 30 s then every 10 s; after a drop, every second for 30 s.
    if (g_req && g_state == LoadState::Held) {
        if (StatusDue(nowMs - g_reqAt, nowMs - g_lastStatus, g_lastStatus == 0)) {
            g_lastStatus = nowMs;
            Status(nowMs, "held");
        }
    } else if (g_droppedAt && nowMs - g_droppedAt <= kDropLogMs) {
        if (g_lastStatus == 0 || nowMs - g_lastStatus >= kFastEveryMs) {
            g_lastStatus = nowMs;
            Status(nowMs, "after the drop");
        }
    }
    if (g_droppedAt && nowMs - g_droppedAt > kWatchAfterDropMs && !g_req) {
        g_droppedAt = 0;
        g_watching = false;
    }
    if (word.empty() && g_state == LoadState::Off) g_word.clear();
}

// --- The class sounds (creator.txt `classsounds pack`, ClassSounds.h; `on` is the bank below) ---------------------------
//
// `legends_mode_sound.sprig` asked for beside the story's sound package, through a request of our own
// at priority 8 (after the audio manager's 3), only when the game's runtime limit for category 0x23
// leaves a slot free. Every read guarded; the game's code is called only on its own thread, here.

constexpr uint64_t kClassBit = 1ull << classsounds::kSoundCategory;
constexpr int kMostKept = 8192;  // the resolver's kept-package list, walked at most this far
constexpr uint64_t kClassAfterDropMs = 30000, kClassAfterDropEveryMs = 5000;

std::atomic<int> g_classMode{0};  // classsounds::Mode (creator.txt `classsounds`)
bool g_bankPlayedOnce = false;    // the bank path asks once the samurai has been played
bool g_bankRefusedSaid = false;
std::atomic<bool> g_classHeld{false};
classsounds::State g_classState = classsounds::State::Off;
uintptr_t g_classReq = 0;
uint64_t g_classReqAt = 0, g_classLastStatus = 0, g_classLastWait = 0, g_classDroppedAt = 0;
bool g_classLoadedSaid = false;

int ClassLimit() {
    if (!g_class.ok) return -1;
    return Get<uint16_t>(g_base + g_class.limits + 2u * classsounds::kSoundCategory, 0xFFFF);
}

// The other requests' wishes for category 0x23, and the audio manager's own request.
struct ClassOthers {
    int distinct = 0;                // distinct category-0x23 packages other requests want (not ours)
    bool othersWantOurs = false;     // another request already wants legends_mode_sound
    uintptr_t audioReq = 0;
    int audioPriority = -1;
    bool audioRegistered = false;    // its byte +0x5C
    bool audioInList = false;        // met while walking the registered requests
    bool audioHoldsStory = false;    // it wants single_player_sound.sprig with category 0x23
    char list[256] = {};
};

ClassOthers ReadClassOthers(uintptr_t ours) {
    ClassOthers o;
    uint64_t seen[16] = {};
    size_t la = 0;
    o.audioReq = g_class.ok ? Get<uintptr_t>(g_base + g_class.audioMgr + classsounds::kAudioRequest, 0) : 0;
    if (o.audioReq) {
        o.audioPriority = Get<int32_t>(o.audioReq + kReqPriority, -1);
        o.audioRegistered = Get<uint8_t>(o.audioReq + kReqRegistered, 0) != 0;
    }
    uintptr_t req = Get<uintptr_t>(g_base + g_found.requests + kReqsFirst, 0);
    for (int n = 0; req && n < kMostRequests; ++n) {
        const bool audio = req == o.audioReq;
        if (audio) o.audioInList = true;
        if (req != ours) {
            const int count = Get<int32_t>(req + kReqCount, 0);
            const uintptr_t at = Get<uintptr_t>(req + kReqEntries, 0);
            for (int i = 0; at && i < count && i < kMostEntries; ++i) {
                const uintptr_t e = at + static_cast<uintptr_t>(i) * 16;
                if (Get<uint8_t>(e + 8, 0xFF) != classsounds::kSoundCategory) continue;
                const uint64_t h = Get<uint64_t>(e, 0);
                if (audio && h == classsounds::kStoryPackHash) o.audioHoldsStory = true;
                if (h == classsounds::kPackHash) {
                    o.othersWantOurs = true;
                    continue;
                }
                bool dup = false;
                for (int k = 0; k < o.distinct && k < 16; ++k) dup = dup || seen[k] == h;
                if (dup) continue;
                if (o.distinct < 16) seen[o.distinct] = h;
                ++o.distinct;
                char hex[24];
                Append(o.list, sizeof(o.list), &la, "%s%s (priority %d)", la ? ", " : "", PackText(h, hex, sizeof(hex)),
                       Get<int32_t>(req + kReqPriority, -1));
            }
        }
        req = Get<uintptr_t>(req + kReqNext, 0);
    }
    return o;
}

// A package in the resolver's kept list: its pack's byte +0xB9 and its loader's state (-1: none).
struct Kept {
    bool there = false;
    int category = -1;
    int packByte = -1;
    int loaderState = -1;
};

Kept FindKept(uint64_t hash) {
    Kept k;
    uintptr_t node = Get<uintptr_t>(g_base + g_found.requests + classsounds::kKeptHead, 0);
    for (int n = 0; node && n < kMostKept; ++n) {
        if (Get<uint64_t>(node + classsounds::kNodeHash, 0) == hash) {
            k.there = true;
            k.category = Get<uint8_t>(node + classsounds::kNodeCategory, 0xFF);
            const uintptr_t pack = Get<uintptr_t>(node + classsounds::kNodePack, 0);
            const uintptr_t loader = Get<uintptr_t>(node + classsounds::kNodeLoader, 0);
            if (pack) k.packByte = Get<int8_t>(pack + classsounds::kPackByte, -1);
            if (loader) k.loaderState = Get<int32_t>(loader + classsounds::kLoaderState, -1);
            return k;
        }
        node = Get<uintptr_t>(node + classsounds::kNodeNext, 0);
    }
    return k;
}

void ClassStatus(uint64_t nowMs, const char* when) {
    const uintptr_t reqs = g_base + g_found.requests;
    const uint64_t maskA = Get<uint64_t>(reqs + kReqsMaskA, 0);
    const uint64_t maskB = Get<uint64_t>(reqs + kReqsMaskB, 0);
    int state = -1, count = -1, refs = -1;
    if (g_classReq) {
        count = Get<int32_t>(g_classReq + kReqCount, -1);
        refs = Get<int32_t>(g_classReq + kReqRefs, -1);
        const uintptr_t at = Get<uintptr_t>(g_classReq + kReqEntries, 0);
        for (int i = 0; at && i < count && i < kMostEntries; ++i) {
            if (Get<uint64_t>(at + static_cast<uintptr_t>(i) * 16, 0) == classsounds::kPackHash) {
                state = Get<int8_t>(at + static_cast<uintptr_t>(i) * 16 + 9, -1);
            }
        }
    }
    const Kept ours = FindKept(classsounds::kPackHash);
    const Kept story = FindKept(classsounds::kStoryPackHash);
    const bool same = ours.there && story.there && ours.packByte == story.packByte &&
                      ours.loaderState == story.loaderState;
    const bool busy = ((maskA | maskB) & kClassBit) != 0;
    const ClassOthers o = ReadClassOthers(g_classReq);
    Log("classsounds: legends_mode_sound %s +%.1f s: our entry %s (state %d; the request: refcount %d); category "
        "0x23 bits %s (masks %016llX / %016llX); the resolver keeps ours: %s (category %d, pack byte %d, loader "
        "state %d), the story's single_player_sound: %s (pack byte %d, loader state %d): %s; the limit %d, other "
        "category-0x23 packages %d (%s); the mode byte %u",
        when, (nowMs - (g_classReq ? g_classReqAt : g_classDroppedAt)) / 1000.0,
        g_classReq ? (state >= 0 ? "in the request" : "NOT in the request") : "(dropped)", state, refs,
        busy ? "PENDING" : "clear", static_cast<unsigned long long>(maskA), static_cast<unsigned long long>(maskB),
        ours.there ? "YES" : "no", ours.category, ours.packByte, ours.loaderState, story.there ? "kept" : "NOT kept",
        story.packByte, story.loaderState, same ? "the same state" : "not the same state", ClassLimit(), o.distinct,
        o.distinct ? o.list : "none", ModeNow());
    if (g_classReq && same && !busy && !g_classLoadedSaid) {
        g_classLoadedSaid = true;
        Log("classsounds: legends_mode_sound looks LOADED %.1f s after the request (kept by the resolver, in the "
            "same state as the story's own sound package, category 0x23 clear). The class efforts now post "
            "0x0F446139; the `grunts:` lines say whether Wwise plays them",
            (nowMs - g_classReqAt) / 1000.0);
    }
}

void ClassDrop(uint64_t nowMs, const char* why) {
    if (!g_classReq) return;
    bool destroyed = false;
    const int left = DropRequest(g_classReq, &destroyed);
    if (left >= 0) {
        Log("classsounds: legends_mode_sound DROPPED (%s) %.1f s after the request: our reference given back "
            "(refcount now %d)%s; the resolver unloads it (no other request wants it)",
            why, (nowMs - g_classReqAt) / 1000.0, left,
            destroyed ? ", the game's destructor ran (the request unlinked)" : ", another holder keeps it");
    } else {
        Log("classsounds: legends_mode_sound: the drop FAILED (%s; %s): the request is left as it is", why,
            left == -2 ? "its destructor's bytes are not this build's" :
            left == -3 ? "an exception" : "its refcount was already 0");
    }
    g_classReq = 0;
    g_classHeld.store(false, std::memory_order_relaxed);
    g_classDroppedAt = nowMs;
    g_classLastStatus = 0;
}

// The bank path (creator.txt `classsounds on`, ClassBank.h): our own small bank, wanted in story only
// (the mode byte read, never written); the worker thread builds, loads and unloads it.
void BankTick(bool wanted, bool playing) {
    if (playing) g_bankPlayedOnce = true;
    const bool modeKnown = g_found.Mode() && g_found.isLegendsReadsMode;
    if (wanted && !modeKnown) {
        if (!g_bankRefusedSaid) {
            g_bankRefusedSaid = true;
            Log("classsounds: our bank REFUSED: the mode byte was not found by its bytes, so story cannot be told from "
                "Legends: nothing loaded");
        }
        classbank::Want(false);
        return;
    }
    if (!wanted) g_bankRefusedSaid = false;
    classbank::Want(wanted && g_bankPlayedOnce && ModeNow() == 0);
}

void ClassTick(bool playing, uint64_t nowMs) {
    namespace cs = classsounds;
    const cs::Mode mode = static_cast<cs::Mode>(g_classMode.load(std::memory_order_relaxed));
    BankTick(mode == cs::Mode::Bank, playing);
    const bool wanted = mode == cs::Mode::Pack;
    cs::Input in;
    in.wanted = wanted;
    in.playing = playing;
    const char* guardWhy = "";
    in.guardOk = GuardOk(g_found, &guardWhy);
    in.found = g_class.ok;
    ClassOthers o;
    const char* slotWhy = "";
    int limit = -1;
    if (wanted && in.guardOk) {
        in.modeStory = ModeNow() == 0;
        if (g_classState == cs::State::Off && playing) {
            in.listed = ListedIndex(cs::kPackHash) >= 0;
            in.flowOk = in.modeStory && FlowNow() && RegisterFlag();
            if (in.found && in.flowOk) {
                o = ReadClassOthers(0);
                in.audioFirst = o.audioReq && o.audioRegistered && o.audioInList && o.audioHoldsStory &&
                                o.audioPriority >= 0 && o.audioPriority < cs::kPriority;
                limit = ClassLimit();
                // Another request already wanting it (the audio manager's, in Legends) is no new slot,
                // but the mode test refuses that case first.
                in.slotFree = cs::SlotFree(limit, o.distinct, &slotWhy);
            }
        }
    }
    const cs::State was = g_classState;
    const cs::Decision d = cs::Decide(g_classState, in);
    g_classState = d.next;
    switch (d.act) {
        case cs::Do::Refuse:
            Log("classsounds: legends_mode_sound REFUSED, nothing asked for: %s (%s; the limit of category 0x23 %d, "
                "the other category-0x23 packages %d: %s; the audio manager's request %p: priority %d, registered "
                "%d, in the list %d, holds single_player_sound %d). Again only when the class or the word is "
                "chosen again",
                d.why, !in.guardOk ? guardWhy : slotWhy, limit, o.distinct, o.distinct ? o.list : "none",
                reinterpret_cast<void*>(o.audioReq), o.audioPriority, o.audioRegistered ? 1 : 0, o.audioInList ? 1 : 0,
                o.audioHoldsStory ? 1 : 0);
            break;
        case cs::Do::Wait:
            if (!g_classLastWait || nowMs - g_classLastWait >= kSlowEveryMs) {
                g_classLastWait = nowMs;
                Log("classsounds: legends_mode_sound: %s", d.why);
            }
            break;
        case cs::Do::Request: {
            LogRequests(true);  // the requests before ours
            int index = -1;
            const char* why = "";
            g_classReq = MakeRequest(cs::kPackHash, cs::kSoundCategory, &index, &why, cs::kPriority);
            g_classReqAt = nowMs;
            g_classLastStatus = 0;
            g_classLoadedSaid = false;
            if (!g_classReq || index < 0) {
                Log("classsounds: legends_mode_sound: the request FAILED (%s): nothing asked for",
                    g_classReq ? "AddPackToReq refused the entry" : why);
                if (g_classReq) ClassDrop(nowMs, "the add failed");
                g_classState = cs::State::Refused;
                break;
            }
            g_classHeld.store(true, std::memory_order_relaxed);
            Log("classsounds: legends_mode_sound: REQUEST SENT (%s): request %p (priority %d, after the audio manager's "
                "%d; refcount %d, registered %u), entry %d (hash %016llX, category 0x%X); the limit of category 0x23 "
                "%d, other category-0x23 packages %d (%s); about 53 MB resident once loaded; the mode byte is never "
                "written",
                slotWhy, reinterpret_cast<void*>(g_classReq), cs::kPriority, o.audioPriority,
                Get<int32_t>(g_classReq + kReqRefs, -1), Get<uint8_t>(g_classReq + kReqRegistered, 0xFF), index,
                static_cast<unsigned long long>(cs::kPackHash), cs::kSoundCategory, limit, o.distinct,
                o.distinct ? o.list : "none");
            break;
        }
        case cs::Do::Drop:
            ClassDrop(nowMs, d.why);
            break;
        case cs::Do::Forget:
            Log("classsounds: legends_mode_sound: %s (it was %s)", d.why, cs::StateName(was));
            break;
        case cs::Do::Nothing:
            break;
    }
    if (g_classReq && g_classState == cs::State::Held) {
        if (StatusDue(nowMs - g_classReqAt, nowMs - g_classLastStatus, g_classLastStatus == 0)) {
            g_classLastStatus = nowMs;
            ClassStatus(nowMs, "held");
        }
    } else if (g_classDroppedAt && nowMs - g_classDroppedAt <= kClassAfterDropMs) {
        if (g_classLastStatus == 0 || nowMs - g_classLastStatus >= kClassAfterDropEveryMs) {
            g_classLastStatus = nowMs;
            ClassStatus(nowMs, "after the drop");
        }
    }
}

// --- The hub probe (`bridge_hub`, docs/LEGENDS-HUB-MENU.md) ------------------------------------
//
// Find-only, on a worker thread of its own (the title may not run the game-thread tick): the world
// the game object holds, its record's kinds, and whether ENSURE's rule allows a runtime pack request
// there. Reads only, every read guarded; never calls the game.


void NoteGameTick(bool playing) {
    g_gameTicks.fetch_add(1, std::memory_order_relaxed);
    if (playing) g_playingTicks.fetch_add(1, std::memory_order_relaxed);
}

// The world record's offset in the game object, from the flow test's own bytes (0 if unknown).
uint32_t RecordOffset() {
    if (!g_found.flow || !g_found.flowArg || !g_found.calleesChecked) return 0;
    uint32_t off = 0;
    if (!Read(g_base + g_found.flow + kFlowRecordField, &off, 4)) return 0;
    return off;
}

void HubLook(uint64_t nowMs, uint64_t* last, uint64_t* lastSum, uint32_t* lastTicks, uint32_t* lastPlaying,
             uint64_t* lastAt) {
    const uint32_t off = RecordOffset();
    const uintptr_t game = g_base + g_found.flowArg;
    const uint64_t hash = Get<uint64_t>(game + kGameWorldHash, 0);
    const uintptr_t rec = off ? game + off : 0;
    char name[40] = "?";
    if (rec) {
        const uintptr_t str = Get<uintptr_t>(rec + kRecName, 0);
        char raw[33] = {};
        if (str && Read(str + 4, raw, 32)) {
            size_t n = 0;
            while (n < 32 && raw[n] >= 0x20 && raw[n] < 0x7F) ++n;
            raw[n] = 0;
            std::snprintf(name, sizeof(name), "\"%s\"", raw);
        } else {
            std::snprintf(name, sizeof(name), "%s", str ? "(not readable)" : "(none)");
        }
    }
    int kinds[kMostRows] = {};
    int count = rec ? Get<int32_t>(rec + kRecCount, -1) : -1;
    const uintptr_t rows = rec ? Get<uintptr_t>(rec + kRecRows, 0) : 0;
    int n = 0;
    char list[256];
    size_t la = 0;
    list[0] = 0;
    for (int i = 0; rows && i < count && i < kMostRows; ++i) {
        kinds[n] = Get<int32_t>(rows + static_cast<uintptr_t>(i) * kRowSize + kRowKind, -1);
        Append(list, sizeof(list), &la, "%s%d", la ? " " : "", kinds[n]);
        ++n;
    }
    const int first = FirstWorldKind(kinds, n);
    uint64_t sum = hash * 1099511628211ull + static_cast<uint64_t>(count);
    for (int i = 0; i < n; ++i) sum = sum * 31u + static_cast<uint32_t>(kinds[i]);
    const bool changed = sum != *lastSum;
    if (!HubDue(*last == 0, changed, nowMs - *last)) return;
    // The pack requests now: how many, and which Legends packs anyone asks for (no shared state).
    int reqs = 0, entries = 0;
    char legends[512];
    size_t lg = 0;
    legends[0] = 0;
    if (g_found.Packs()) {
        uintptr_t req = Get<uintptr_t>(g_base + g_found.requests + kReqsFirst, 0);
        while (req && reqs < kMostRequests) {
            ++reqs;
            const int c = Get<int32_t>(req + kReqCount, 0);
            const uintptr_t at = Get<uintptr_t>(req + kReqEntries, 0);
            for (int i = 0; at && i < c && i < kMostEntries; ++i) {
                ++entries;
                const uint64_t h = Get<uint64_t>(at + static_cast<uintptr_t>(i) * 16, 0);
                for (const PackName& p : kPacks) {
                    if (p.legends && PackHash(p) == h) {
                        Append(legends, sizeof(legends), &lg, "%s%s (category %u)", lg ? ", " : "", p.name,
                               Get<uint8_t>(at + static_cast<uintptr_t>(i) * 16 + 8, 0xFF));
                    }
                }
            }
            req = Get<uintptr_t>(req + kReqNext, 0);
        }
    }
    int menuAt = -1, trainingAt = -1;
    for (const PackName& p : kPacks) {
        if (std::strcmp(p.name, "m_lm_menu") == 0) menuAt = g_found.Packs() ? ListedIndex(PackHash(p)) : -1;
        if (std::strcmp(p.name, "m_lm_training") == 0) trainingAt = g_found.Packs() ? ListedIndex(PackHash(p)) : -1;
    }
    const uint32_t ticks = g_gameTicks.load(std::memory_order_relaxed);
    const uint32_t playing = g_playingTicks.load(std::memory_order_relaxed);
    const double secs = *lastAt ? (nowMs - *lastAt) / 1000.0 : 0.0;
    const char* known = WorldNameOf(hash);
    char hex[24];
    std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(hash));
    Log("legends bridge: hub: world %s (hash %s: %s)%s; its record (+0x%X): %d rows, kinds [%s]; first kind %d "
        "(+0x5102F0's pick of 1/3/14/22): a runtime pack request is %s here by ENSURE's rule (3 or 22); "
        "m_lm_menu listed %s%d, m_lm_training listed %s%d; pack requests now: %d registered, %d entries, Legends "
        "packs asked for: %s; the mode byte %u; the bridge's game-thread tick: %u (%u while playing) in the last "
        "%.1f s",
        name, hex, known ? known : "not a world the hub names", changed && *last ? " CHANGED" : "", off, count,
        la ? list : "none", first, PackRequestAllowed(first) ? "ALLOWED" : "NOT allowed",
        menuAt >= 0 ? "#" : "NO ", menuAt, trainingAt >= 0 ? "#" : "NO ", trainingAt, reqs, entries,
        lg ? legends : "none", Get<uint8_t>(g_base + g_found.modeByte, 0xFF), ticks - *lastTicks,
        playing - *lastPlaying, secs);
    *last = nowMs;
    *lastSum = sum;
    *lastTicks = ticks;
    *lastPlaying = playing;
    *lastAt = nowMs;
}

DWORD WINAPI HubWorker(void*) {
    uint64_t last = 0, lastSum = 0, lastAt = 0;
    uint32_t lastTicks = 0, lastPlaying = 0;
    bool was = false;
    for (;;) {
        const bool on = g_hubOn.load(std::memory_order_relaxed);
        if (on != was) {
            was = on;
            if (on) {
                last = lastSum = 0;
                const uint32_t off = RecordOffset();
                Log("legends bridge: hub probe ON (oni.txt `bridge_hub`, development): reads the world, its "
                    "record's kinds and the pack requests on each world change and every %llu s, from its own "
                    "thread; writes nothing, calls nothing (the game object +0x%X, its world record +0x%X%s)",
                    static_cast<unsigned long long>(kHubEveryMs / 1000), g_found.flowArg, off,
                    off ? "" : ": NOT known (the flow test's bytes were not checked), the kinds are not read");
            } else {
                Log("legends bridge: hub probe off (oni.txt has no `bridge_hub`)");
            }
        }
        if (on && g_found.flowArg) HubLook(GetTickCount64(), &last, &lastSum, &lastTicks, &lastPlaying, &lastAt);
        Sleep(500);
    }
}

}  // namespace

void SetHubProbe(bool on) {
    g_hubOn.store(on, std::memory_order_relaxed);
    if (on && g_base && !g_hubWorker.exchange(true)) {
        if (HANDLE worker = CreateThread(nullptr, 0, HubWorker, nullptr, 0, nullptr)) {
            CloseHandle(worker);
        } else {
            g_hubWorker = false;
            Log("legends bridge: hub probe: its thread could not start (nothing is read)");
        }
    }
}

void Tick(const Words& words, bool playing, uint64_t nowMs) {
    NoteGameTick(playing);
    ProbeTick(words.probe && playing, nowMs);
    LoadTick(words, playing, nowMs);
    ReportMoves(words.oniMoves && playing);
    ClassTick(playing, nowMs);
}

void SetClassSounds(int mode) {
    if (g_classMode.exchange(mode, std::memory_order_relaxed) != mode) {
        Log("classsounds: the class efforts' source: %s (creator.txt `classsounds` and the Sounds row's class)",
            mode == 0 ? "none" : classsounds::ModeName(static_cast<classsounds::Mode>(mode)));
    }
}

bool ClassSoundsHeld() { return g_classHeld.load(std::memory_order_relaxed) || classbank::Loaded(); }

void Remove() {
    // Not the game's thread: the request is not touched here (the game's code is called only from
    // its own thread); the process is ending, and its pack system with it.
    if (g_req) {
        Log("legends bridge: load %s: the mod is unloading with the request held (left to the game)",
            g_plan.name ? g_plan.name : "?");
    }
    if (g_classReq) Log("classsounds: the mod is unloading with legends_mode_sound's request held (left to the game)");
    classbank::Remove();
}

bool Watching() { return g_watching.load(std::memory_order_relaxed); }

void NoteRosterStart(uint64_t firstKind, int entries) {
    if (!Watching()) return;
    g_rosterStarts.fetch_add(1, std::memory_order_relaxed);
    if (onigroups::DefaultOniArchetype(firstKind) >= 0) g_oniRosterStarts.fetch_add(1, std::memory_order_relaxed);
    g_lastRosterKind.store(firstKind, std::memory_order_relaxed);
    g_lastRosterEntries.store(entries, std::memory_order_relaxed);
}

}  // namespace tsv::legendsbridge
