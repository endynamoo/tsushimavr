#include "game/LegendsBridgeGame.h"

#include <windows.h>

#include <cstddef>
#include <cstring>

#include "common/Log.h"
#include "core/SigScan.h"
#include "game/LegendsBridge.h"

// The Legends bridge's probe, the game's side (LegendsBridgeGame.h). Find-only: reads, never
// writes, never calls the game's code.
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
bool g_wasOn = false;
uint64_t g_last = 0;
int g_lastTableCount = -1;
uint64_t g_lastReqSum = 0;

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

void LogRequests() {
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
    Log("legends bridge: pack requests: %d registered, %d entries; category masks %016llX / "
        "%016llX; Legends packs asked for now: %s",
        n, entries, static_cast<unsigned long long>(maskA), static_cast<unsigned long long>(maskB),
        la ? legends : "none");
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
        Log("legends bridge: IsLegends found (+0x%X, %s): it reads +0x%X%s", at, how, reads,
            reads == f.modeByte ? " (the mode byte)" : " (NOT the mode byte found above)");
    } else {
        Log("legends bridge: IsLegends NOT found (%s)", how);
    }
    g_found = f;
}

void Tick(bool on, uint64_t nowMs) {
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

}  // namespace tsv::legendsbridge
