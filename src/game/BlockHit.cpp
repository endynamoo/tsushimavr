#include "game/BlockHit.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/BladeBlock.h"
#include "xr/HeadTracking.h"

namespace tsv::blockhit {
namespace {

// (request, mode): where every hit is asked for. Who asks also cleans up, and nobody uses
// what it returns. Real hits check these bytes too, before this hook is there.
constexpr uintptr_t kSubmit = 0x85A5D0;
constexpr uint8_t kSubmitBytes[12] = {0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                      0x48, 0x83, 0xEC, 0x20, 0x83, 0x79};
constexpr uintptr_t kId = 0x04;  // in a request: the attack's id, or -1
constexpr uintptr_t kTarget = 0x18;
constexpr uintptr_t kBy = 0x30;  // the weapon
constexpr uint32_t kNoId = 0xFFFFFFFF;
constexpr uintptr_t kWeaponVtable = 0x11F6C90;
constexpr uintptr_t kWindow = 0x778;   // in a weapon: 1 while its attack can hit
constexpr uintptr_t kMatrix = 0x150;   // its place: rows X, Y, Z and the position
constexpr float kLength = 100.0f;      // cm along its Z, as the game itself uses
constexpr int kWeapons = 16;
constexpr ULONGLONG kFollowMs = 60000;
constexpr ULONGLONG kFreshMs = 100;

struct Weapon {
    uintptr_t weapon = 0;
    ULONGLONG tick = 0;
    blade::Recent recent;
    blade::Motion motion;
    blade::Cover cover;
    uint32_t id = kNoId;  // the last attack that was looked at
};

SafetyHookInline g_hook;
uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_on{false};
std::atomic<DWORD> g_thread{0};  // the camera update's. The rest is only used on it.
uintptr_t g_jin = 0;
bool g_twoHands = false;
float g_hilt[3] = {}, g_tip[3] = {};
ULONGLONG g_bladeTick = 0;
Weapon g_weapons[kWeapons];
LARGE_INTEGER g_frequency{};
float g_before = 0.0f;  // Jin's health at the last hit that could have been met
ULONGLONG g_checkTick = 0;
int g_rest = 0;  // requests of the same attack that were left out after the first

std::mutex g_metMutex;
Met g_met;
double g_metTime = 0.0;

// No C++ objects in here: it must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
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

uintptr_t OwnerOf(uintptr_t weapon) {
    uintptr_t vtable = 0, holder = 0, owner = 0;
    return ReadValue(weapon, &vtable) && vtable == g_base + kWeaponVtable &&
                   ReadValue(weapon + 0x5A8, &holder) && ReadValue(holder + 0x28, &owner)
               ? owner
               : 0;
}

double Now() {
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    return static_cast<double>(time.QuadPart) / static_cast<double>(g_frequency.QuadPart);
}

float Health() {
    float health = 0.0f;
    ReadValue(g_jin + 0x1974, &health);
    return health;
}

bool HasBlade() { return g_bladeTick != 0 && GetTickCount64() - g_bladeTick <= kFreshMs; }

void Look(Weapon* weapon, double now) {
    float m[16];
    if (!Read(weapon->weapon + kMatrix, m, sizeof(m))) {
        return;
    }
    const float size = std::sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    if (!(size > 0.5f && size < 2.0f)) {
        return;
    }
    const float way[3] = {m[8] / size, m[9] / size, m[10] / size};
    const float tip[3] = {m[12] + way[0] * kLength, m[13] + way[1] * kLength,
                          m[14] + way[2] * kLength};
    weapon->motion.Add(now, m + 12, way);
    weapon->recent.Add(now, blade::Cross(weapon->motion, m + 12, tip, g_hilt, g_tip));
}

// The one to follow it with: its own, or the one that was not used for longest.
Weapon* Follow(uintptr_t address) {
    Weapon* use = &g_weapons[0];
    for (Weapon& weapon : g_weapons) {
        if (weapon.weapon == address) {
            weapon.tick = GetTickCount64();
            return &weapon;
        }
        if (weapon.tick < use->tick) {
            use = &weapon;
        }
    }
    use->weapon = address;
    use->tick = GetTickCount64();
    use->recent.Clear();
    use->motion = blade::Motion();
    use->cover = blade::Cover();
    use->id = kNoId;
    return use;
}

// Whether the real blade meets the attack that this request is for.
bool Meets(uintptr_t request) {
    uintptr_t target = 0, address = 0;
    uint32_t id = kNoId;
    if (!g_on.load(std::memory_order_relaxed) ||
        GetCurrentThreadId() != g_thread.load(std::memory_order_relaxed) || !g_jin ||
        !ReadValue(request + kTarget, &target) || target != g_jin ||
        !ReadValue(request + kBy, &address) || !ReadValue(request + kId, &id) || id == kNoId) {
        return false;
    }
    const uintptr_t owner = OwnerOf(address);
    if (!owner || owner == g_jin) {
        return false;
    }
    Weapon* weapon = Follow(address);
    const double now = Now();
    if (weapon->cover.Covers(now)) {
        ++g_rest;
        return true;
    }
    if (weapon->id == id) {
        return false;  // it hit Jin the first time, so it is too late to meet it
    }
    weapon->id = id;
    const bool held = HasBlade();
    blade::Crossing at;
    blade::Guard guard = blade::Guard::None;
    if (held) {
        Look(weapon, now);
        guard = blade::Meet(weapon->recent, now, g_twoHands, &at);
    }
    g_before = Health();
    g_checkTick = GetTickCount64();
    g_rest = 0;
    Log("block: an attack by %llX: %s (%.1f cm apart, %.1f deg from a right angle to the "
        "attack, %.1f between the blades, %s), health %.1f",
        static_cast<unsigned long long>(owner), blade::Name(guard), at.distance, at.off,
        at.blades,
        !held ? "no blade" : g_twoHands ? "both hands" : "one hand", g_before);
    if (guard == blade::Guard::None) {
        return false;
    }
    weapon->cover.Set(now);
    {
        std::lock_guard lock(g_metMutex);
        ++g_met.number;
        g_met.guard = guard;
        g_met.twoHands = g_twoHands;
        std::memcpy(g_met.at, at.at, sizeof(g_met.at));
        std::memcpy(g_met.move, at.move, sizeof(g_met.move));
        g_metTime = now;
    }
    xr::HitPulse(guard == blade::Guard::Perfect ? 1.0f
                 : guard == blade::Guard::Soft  ? 0.7f
                                                : 0.45f);
    return true;
}

uintptr_t OnSubmit(uintptr_t request, int mode) {
    return Meets(request) ? 0 : g_hook.call<uintptr_t>(request, mode);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    QueryPerformanceFrequency(&g_frequency);
    if (std::memcmp(reinterpret_cast<const void*>(base + kSubmit), kSubmitBytes,
                    sizeof(kSubmitBytes)) == 0) {
        g_hook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSubmit),
                                           reinterpret_cast<void*>(&OnSubmit));
    }
    g_ready.store(static_cast<bool>(g_hook));
    Log("block: %s", g_hook ? "ready (physical_blocks.txt turns it on)" : "NOT ready");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
}

void SetOn(bool on) {
    const bool use = on && g_ready.load(std::memory_order_relaxed);
    if (g_on.exchange(use) != use) {
        Log("block: physical blocks: %s", use ? "ON" : "off");
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

bool Last(Met* met, float* age) {
    std::lock_guard lock(g_metMutex);
    if (g_met.number == 0) {
        return false;
    }
    *met = g_met;
    *age = static_cast<float>(Now() - g_metTime);
    return true;
}

bool Clashes(uintptr_t person) {
    if (!On() || !person) {
        return false;
    }
    const double now = Now();
    for (const Weapon& weapon : g_weapons) {
        if (!weapon.weapon || OwnerOf(weapon.weapon) != person) {
            continue;
        }
        uint8_t open = 0;
        if (weapon.cover.Clashes(now) ||
            (ReadValue(weapon.weapon + kWindow, &open) && open == 1 &&
             weapon.recent.Nearest(now).distance <= blade::kNear)) {
            return true;
        }
    }
    return false;
}

void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands) {
    g_thread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (jin != g_jin) {  // after a load, for example
        for (Weapon& weapon : g_weapons) {
            weapon = Weapon();
        }
        g_checkTick = 0;
        g_jin = jin;
    }
    if (!jin || !On()) {
        g_bladeTick = 0;
        return;
    }
    const ULONGLONG tick = GetTickCount64();
    if (g_checkTick != 0 && tick - g_checkTick >= 300) {
        Log("block: 0.3 s later, health %.1f (it was %.1f), %d more requests left out", Health(),
            g_before, g_rest);
        g_checkTick = 0;
    }
    if (!hilt || !tip) {
        if (g_bladeTick != 0) {
            for (Weapon& weapon : g_weapons) {
                weapon.recent.Clear();  // what it was before does not count when it is back
            }
        }
        g_bladeTick = 0;
        return;
    }
    std::memcpy(g_hilt, hilt, sizeof(g_hilt));
    std::memcpy(g_tip, tip, sizeof(g_tip));
    g_bladeTick = tick;
    g_twoHands = twoHands;
    const double now = Now();
    for (Weapon& weapon : g_weapons) {
        if (!weapon.weapon) {
            continue;
        }
        const uintptr_t owner = OwnerOf(weapon.weapon);
        if (tick - weapon.tick > kFollowMs || !owner || owner == jin) {
            weapon = Weapon();
        } else {
            Look(&weapon, now);
        }
    }
}

}  // namespace tsv::blockhit
