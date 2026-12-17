#include "game/OniMasksGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/OniMasks.h"

namespace tsv::onimasks {
namespace {

constexpr const char* kName = "oni";

// AddGroup +0x587700 and RemoveGroup +0x58F150 (pawn, name hash): FindGroup +0x58D4E0, then the
// group worker (+0x5875A0 shows, +0x58EFF0 hides). The same bytes SamuraiCreatorGame.cpp checks.
constexpr uint32_t kAddGroup = 0x587700, kRemoveGroup = 0x58F150;
constexpr uint8_t kAddCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0xD2, 0x5D,
                                0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x10, 0x48, 0x8B, 0xD0, 0x48, 0x8B,
                                0xCB, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xE9, 0x7D, 0xFE, 0xFF, 0xFF};
constexpr uint8_t kRemoveCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0x82, 0xE3,
                                   0xFF, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x10, 0x48, 0x8B, 0xD0, 0x48, 0x8B,
                                   0xCB, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xE9, 0x7D, 0xFE, 0xFF, 0xFF};
// The model's groups: [pawn+0x28] its model data, the groups at [def+0x90] (count [def+0x98],
// 0x40 bytes each), then a sorted {hash, group*} index; a group's bit u16 +0xC in the removed
// bits [pawn+0x4F0]; another model at [pawn+0x580] (not touched).
constexpr uintptr_t kDefAt = 0x28, kGroups = 0x90, kGroupCount = 0x98, kGroupSize = 0x40,
                    kOtherModel = 0x580, kRemovedBits = 0x4F0, kGroupBit = 0xC;
constexpr int32_t kMostGroups = 8192;
constexpr uintptr_t kStepVtable = animal::kStepVtable, kStepSwapVtable = animal::kStepSwapVtable;

constexpr int kMostMasked = 64;
constexpr int kMostHidden = 16;
constexpr int kMostPutBack = 3;     // a mask the game keeps taking off is let go after this
constexpr uint64_t kCheckMs = 1000;
constexpr uint64_t kLineMs = 10000;
constexpr int kMostLines = 200;     // the per-fighter lines in a run

std::atomic<bool> g_on{true};
std::atomic<bool> g_saidOn{false};

// The game's thread only from here.
int g_code = -1;  // -1 not checked, 0 differ, 1 as expected
bool g_faulted = false;
uintptr_t g_base = 0;

struct Masked {
    uintptr_t who = 0;
    int set = -1;
    int putBack = 0;
    int hiddenCount = 0;
    uint64_t hidden[kMostHidden] = {};
};
Masked g_masked[kMostMasked];
uint64_t g_lastCheck = 0, g_lastLine = 0;
uint64_t g_put = 0, g_none = 0, g_backs = 0, g_offCalls = 0, g_full = 0;
uint64_t g_putAtLine = ~0ull, g_backsAtLine = ~0ull;
int g_lines = 0;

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
    return Read(address, &v, sizeof(T)) ? v : fallback;
}

using GroupFn = void(__fastcall*)(uintptr_t pawn, uint64_t hash);
bool CallGroup(uintptr_t fn, uintptr_t pawn, uint64_t hash) {
    __try {
        reinterpret_cast<GroupFn>(fn)(pawn, hash);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CodeReady() {
    if (g_code >= 0) return g_code == 1;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint8_t add[sizeof(kAddCode)] = {}, remove[sizeof(kRemoveCode)] = {};
    g_code = Read(g_base + kAddGroup, add, sizeof(add)) && Read(g_base + kRemoveGroup, remove, sizeof(remove)) &&
             std::memcmp(add, kAddCode, sizeof(add)) == 0 && std::memcmp(remove, kRemoveCode, sizeof(remove)) == 0;
    Log("%s: masks: the game's AddGroup (+0x%X) and RemoveGroup (+0x%X) %s", kName, kAddGroup, kRemoveGroup,
        g_code ? "found: the Oni get their masks"
               : "NOT as expected (another game build?): no masks, the Oni rules go on");
    return g_code == 1;
}

bool IsPerson(uintptr_t object) {
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    if (vt <= g_base || vt - g_base >= 0x4000000) return false;
    return vt - g_base == kStepVtable || vt - g_base == kStepSwapVtable;
}

// The model's index: rows {hash, group*} after the groups. False if not readable.
bool Index(uintptr_t pawn, uintptr_t* index, int32_t* count) {
    const uintptr_t def = Get<uintptr_t>(pawn + kDefAt, 0);
    const uintptr_t groups = Get<uintptr_t>(def + kGroups, 0);
    const int32_t n = Get<int32_t>(def + kGroupCount, -1);
    if (!def || !groups || n <= 0 || n > kMostGroups) return false;
    *index = groups + static_cast<uintptr_t>(n) * kGroupSize;
    *count = n;
    return true;
}

// The group record of `hash` on the pawn's model, or 0.
uintptr_t GroupOf(uintptr_t index, int32_t n, uint64_t hash) {
    int lo = 0, hi = n;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        uint64_t at = 0;
        if (!Read(index + static_cast<uintptr_t>(mid) * 16, &at, sizeof(at))) return 0;
        if (at == hash) return Get<uintptr_t>(index + static_cast<uintptr_t>(mid) * 16 + 8, 0);
        if (static_cast<int64_t>(at) < static_cast<int64_t>(hash)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

// 1 removed, 0 shown, -1 not read.
int Removed(uintptr_t pawn, uintptr_t record) {
    const uint16_t bit = Get<uint16_t>(record + kGroupBit, 0xFFFF);
    const uintptr_t bits = Get<uintptr_t>(pawn + kRemovedBits, 0);
    uint64_t word = 0;
    if (bit == 0xFFFF || !bits || !Read(bits + (bit >> 6) * 8, &word, sizeof(word))) return -1;
    return static_cast<int>((word >> (bit & 63)) & 1);
}

bool Call(bool show, uintptr_t pawn, uint64_t hash) {
    if (CallGroup(g_base + (show ? kAddGroup : kRemoveGroup), pawn, hash)) return true;
    g_faulted = true;
    Log("%s: masks: the game's %s FAULTED on %llX: no more masks until the game restarts (the Oni rules go "
        "on)", kName, show ? "AddGroup" : "RemoveGroup", static_cast<unsigned long long>(pawn));
    return false;
}

void Say(uintptr_t who, int32_t archetype, const char* text) {
    if (g_lines >= kMostLines) return;
    ++g_lines;
    Log("%s: masks: %llX (%s): %s", kName, static_cast<unsigned long long>(who), animal::Name(archetype), text);
}

// Puts set `set` on the pawn: hides what goes under it (noted in `m`), shows its groups.
// Returns the groups shown (-1 on a fault).
int PutOn(uintptr_t pawn, uintptr_t index, int32_t n, int set, Masked& m, int* hiddenNow) {
    *hiddenNow = 0;
    for (int32_t i = 0; i < n; ++i) {
        uint64_t hash = 0;
        if (!Read(index + static_cast<uintptr_t>(i) * 16, &hash, sizeof(hash))) break;
        if (!HideUnder(set, hash)) continue;
        const uintptr_t record = Get<uintptr_t>(index + static_cast<uintptr_t>(i) * 16 + 8, 0);
        if (!record || Removed(pawn, record) != 0) continue;
        if (!Call(false, pawn, hash)) return -1;
        ++*hiddenNow;
        bool known = false;
        for (int k = 0; k < m.hiddenCount; ++k) known = known || m.hidden[k] == hash;
        if (!known && m.hiddenCount < kMostHidden) m.hidden[m.hiddenCount++] = hash;
    }
    int shown = 0;
    for (int g = 0; g < kSets[set].count; ++g) {
        const uint64_t hash = SetGroup(set, g);
        const uintptr_t record = GroupOf(index, n, hash);
        if (!record || Removed(pawn, record) == 0) continue;
        if (!Call(true, pawn, hash)) return -1;
        ++shown;
    }
    return shown;
}

// Whether every group of the set shows on him.
bool AllShown(uintptr_t pawn, uintptr_t index, int32_t n, int set) {
    for (int g = 0; g < kSets[set].count; ++g) {
        const uintptr_t record = GroupOf(index, n, SetGroup(set, g));
        if (record && Removed(pawn, record) == 1) return false;
    }
    return true;
}

}  // namespace

void SetOn(bool on) {
    const bool was = g_on.exchange(on);
    if (was != on || !g_saidOn.exchange(true)) {
        Log("%s: masks %s", kName,
            on ? "on: each fighter given the Oni rules wears his model's Legends Oni mask (the helmet and hair "
                 "under it hidden)"
               : "not asked (oni.txt `masks 0`): the Oni keep the game's look");
    }
}

void Put(uintptr_t person, int32_t archetype) {
    if (!person) return;
    if (!g_on.load(std::memory_order_relaxed)) {
        ++g_offCalls;
        return;
    }
    if (g_faulted || !CodeReady()) {
        ++g_none;
        Say(person, archetype, g_faulted ? "no mask (the group calls faulted earlier)"
                                         : "no mask (the game's group code is not as expected)");
        return;
    }
    for (const Masked& m : g_masked) {
        if (m.who == person) return;  // already
    }
    if (!IsPerson(person)) return;
    if (Get<uintptr_t>(person + kOtherModel, 0)) {
        ++g_none;
        Say(person, archetype, "no mask (another model is on him: groups not touched)");
        return;
    }
    uintptr_t index = 0;
    int32_t n = 0;
    if (!Index(person, &index, &n)) {
        ++g_none;
        Say(person, archetype, "no mask (his model's groups not readable)");
        return;
    }
    bool carried[kSetCount] = {};
    for (int s = 0; s < kSetCount; ++s) {
        carried[s] = true;
        for (int g = 0; g < kSets[s].count && carried[s]; ++g) carried[s] = GroupOf(index, n, SetGroup(s, g)) != 0;
    }
    const int set = Choose(carried, archetype, static_cast<uint64_t>(person));
    if (set < 0) {
        ++g_none;
        char text[128];
        std::snprintf(text, sizeof(text), "no mask (his model, %d groups, carries no Oni mask)", n);
        Say(person, archetype, text);
        return;
    }
    Masked* slot = nullptr;
    for (Masked& m : g_masked) {
        if (!m.who) {
            slot = &m;
            break;
        }
    }
    if (!slot) {
        ++g_full;
        Say(person, archetype, "no mask (64 masked at once, the most)");
        return;
    }
    Masked m;
    m.who = person;
    m.set = set;
    int hidden = 0;
    const int shown = PutOn(person, index, n, set, m, &hidden);
    if (shown < 0) return;
    *slot = m;
    ++g_put;
    char text[256];
    std::snprintf(text, sizeof(text), "the Oni mask %s on (%d of its %d groups shown, %d were already), %d helmet/hair "
                  "group(s) hidden under it%s", kSets[set].name, shown, kSets[set].count, kSets[set].count - shown,
                  hidden, AllShown(person, index, n, set) ? "" : "; NOT all its groups read as shown after");
    Say(person, archetype, text);
}

int Carries(uintptr_t person) {
    if (!g_base) g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!person || !IsPerson(person) || Get<uintptr_t>(person + kOtherModel, 0)) return -1;
    uintptr_t index = 0;
    int32_t n = 0;
    if (!Index(person, &index, &n)) return -1;
    for (int s = 0; s < kSetCount; ++s) {
        bool all = true;
        for (int g = 0; g < kSets[s].count && all; ++g) all = GroupOf(index, n, SetGroup(s, g)) != 0;
        if (all) return 1;
    }
    return 0;
}

bool Wearing(uintptr_t person) {
    if (!person) return false;
    for (const Masked& m : g_masked) {
        if (m.who == person) return true;
    }
    return false;
}

bool Release(uintptr_t person) {
    if (!person) return false;
    for (Masked& m : g_masked) {
        if (m.who == person) {
            m = Masked{};
            return true;
        }
    }
    return false;
}

void Tick(uint64_t nowMs) {
    if (g_faulted || g_code != 1) return;
    if (nowMs - g_lastCheck >= kCheckMs) {
        g_lastCheck = nowMs;
        for (Masked& m : g_masked) {
            if (!m.who) continue;
            if (!IsPerson(m.who) || !debugtools::InWorld(m.who)) {
                m = Masked{};  // gone from the world
                continue;
            }
            uintptr_t index = 0;
            int32_t n = 0;
            if (!Index(m.who, &index, &n) || AllShown(m.who, index, n, m.set)) continue;
            if (m.putBack >= kMostPutBack) continue;
            ++m.putBack;
            ++g_backs;
            int hidden = 0;
            const int32_t archetype = Get<int32_t>(m.who + animal::kArchetype, -1);
            if (PutOn(m.who, index, n, m.set, m, &hidden) < 0) return;
            char text[160];
            std::snprintf(text, sizeof(text), "the game took the mask %s off: put back (%d of %d), %d hidden again",
                          kSets[m.set].name, m.putBack, kMostPutBack, hidden);
            Say(m.who, archetype, text);
        }
    }
    if (nowMs - g_lastLine >= kLineMs) {
        g_lastLine = nowMs;
        int now = 0;
        for (const Masked& m : g_masked) now += m.who ? 1 : 0;
        if (now == 0 && g_put == g_putAtLine && g_backs == g_backsAtLine) return;
        g_putAtLine = g_put;
        g_backsAtLine = g_backs;
        Log("%s: masks: %d Oni masked in the world now; %llu masked so far, %llu without one (a line each), %llu put "
            "back after the game took one off, %llu given the Oni rules while `masks` was not asked",
            kName, now, static_cast<unsigned long long>(g_put), static_cast<unsigned long long>(g_none + g_full),
            static_cast<unsigned long long>(g_backs), static_cast<unsigned long long>(g_offCalls));
    }
}

}  // namespace tsv::onimasks
