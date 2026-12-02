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
constexpr Code kImpact{0xB20810, {0x40, 0x53, 0x57, 0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00, 0x48, 0x8B}};
constexpr Code kSoonest{0xB11AB0, {0x48, 0x89, 0x54, 0x24, 0x10, 0x53, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55}};
constexpr Code kAttackId{0x8733A0, {0x48, 0x83, 0xB9, 0xE8, 0x05, 0x00, 0x00, 0x00, 0x74, 0x07, 0x8B, 0x81}};
constexpr Code kMatch{0x871E00, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kTargetOk{0x871EE0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0xE8, 0x05, 0x00}};
constexpr Code kPush{0xB15FB0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kClose{0xB0BCC0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x0F}};
constexpr uintptr_t kGameClock = 0x1489DF4;  // int, 1/1440 s
constexpr int kTicksPerSecond = 1440;
constexpr uintptr_t kComp = 0x9C8;           // a person's melee component
constexpr uintptr_t kRing = 0x18B0;          // in the comp: head, count, then 12 entries
constexpr int kRingSize = 12;
constexpr uint32_t kOpen = 0x7FFFFFFF;
constexpr uint64_t kLongestMs = 1500;

using PushFn = void (*)(uintptr_t attacker, uintptr_t defender, const void* pair, uintptr_t ring);
using CloseFn = void (*)(uintptr_t attacker, uintptr_t defender, bool drop, uintptr_t ring);

// Jin's target (comp +0x510): the game reads it with no null check behind every ring entry
// of Jin's (+0xB11B54, bout 57 crash), so a fake attack lends him one of ours. Built by the
// game's kind-0 person constructor +0x87E020; its +0x38 is a weak link registered in the
// person's list at +0x10 (+0x842330 adds, +0x842420 removes the entry (spec+0x28)|1).
constexpr Code kSpecCtor{0x87E020, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
constexpr Code kWeakAdd{0x842330, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83}};
constexpr Code kWeakDrop{0x842420, {0x4C, 0x8B, 0xCA, 0x48, 0x3B, 0x11, 0x75, 0x08, 0x48, 0xC7, 0x01, 0x00}};
constexpr uintptr_t kTarget = 0x510;
constexpr size_t kSpecSize = 0x160;
using SpecCtorFn = void (*)(void* spec, uintptr_t person);
using WeakFn = void (*)(uintptr_t list, uintptr_t entry);
alignas(16) uint8_t g_spec[kSpecSize];
bool g_specBuilt = false;
bool g_specLent = false;   // Jin's +0x510 is our spec, put there by us
uintptr_t g_specTarget = 0;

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

bool OnSoonest(uintptr_t defComp, int* tick, uintptr_t* entry) {
    // The original reads Jin's +0x510 unchecked for his ring entries: never let it see null.
    uintptr_t jinTarget = 1;
    const uintptr_t jinComp = g_jinComp.load(std::memory_order_relaxed);
    if (jinComp && ReadValue(jinComp + kTarget, &jinTarget) && !jinTarget && OurEntry(defComp)) {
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

// +0x871E00 for our row: a key of the list is the row's key, or names a group of the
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
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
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
    }
    g_ready = all && g_impactHook && g_soonestHook && g_idHook && g_matchHook && g_targetHook;
    Log("fake attack: %s", g_ready ? "ready (fake_attack.txt turns it on)" : "NOT ready");
}

void Remove() {
    g_active.store(false);
    g_impactHook = {};
    g_soonestHook = {};
    g_idHook = {};
    g_matchHook = {};
    g_targetHook = {};
}

void SetOn(bool on) {
    if (g_on.exchange(on) != on) {
        Log("fake attack: fake_attack.txt: VR swings look like Jin's attacks to enemies: %s",
            on ? "ON" : "off");
    }
}

bool On() {
    return g_ready && g_on.load(std::memory_order_relaxed);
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
    g_active.store(true);
    for (int i = 0; i < g_foeCount; ++i) {
        Push(foes[i]);
    }
    if (logged++ < 80) {
        Log("fake attack: Jin attacks %d foe(s) with %016llX, impact in %.2f s (id %X)", g_foeCount,
            static_cast<unsigned long long>(key), seconds, g_id.load());
    }
    return true;
}

void Update(bool swinging) {
    if (!g_active.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t ms = GetTickCount64() - g_startMs;
    const bool past = Now() > g_tick.load(std::memory_order_relaxed) + kTicksPerSecond / 4;
    if ((!swinging && past) || ms > kLongestMs || !g_on.load(std::memory_order_relaxed)) {
        End();
    }
}

}  // namespace tsv::fakeattack
