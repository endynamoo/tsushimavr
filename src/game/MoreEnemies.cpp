#include "game/MoreEnemies.h"

#include <windows.h>

#include <atomic>
#include <cstring>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::enemies {
namespace {

// The game's code at and around each hook, byte for byte (build v1053.9.0623.1807).
// mov ebx,[clock]; lea rcx,[rsi+0x10]; call random(lo..hi)
constexpr uint8_t kCooldownStart[] = {0x8B, 0x1D, 0x22, 0xCE, 0xA8, 0x00, 0x48, 0x8D,
                                      0x4E, 0x10, 0xE8, 0x65, 0xF2, 0xD6, 0xFF};
constexpr uintptr_t kCooldownStartAt = 0x9FCFCC;
// cvttsd2si eax,xmm0; mov rdx,rdi; mov rcx,rsi; mov [rsi+0x10C0],eax; mov r8d,[rdi+0x234]
constexpr uint8_t kCooldownCode[] = {0xF2, 0x0F, 0x2C, 0xC0, 0x48, 0x8B, 0xD7, 0x48,
                                     0x8B, 0xCE, 0x89, 0x86, 0xC0, 0x10, 0x00, 0x00,
                                     0x44, 0x8B, 0x87, 0x34, 0x02, 0x00, 0x00};
constexpr uintptr_t kCooldownCodeAt = 0x9FD017;
// mov eax,[rdi+0x1D0]; cmp [pawn count],eax; jge (no new systemic)
constexpr uint8_t kSuppressCode[] = {0x8B, 0x87, 0xD0, 0x01, 0x00, 0x00, 0x39, 0x05, 0xF3,
                                     0xA7, 0x9B, 0x02, 0x0F, 0x8D, 0xD8, 0x01, 0x00, 0x00};
constexpr uintptr_t kSuppressCodeAt = 0x9FA149;
// mov eax,[r13+0x1D4]; cmp [pawn count],eax; jl (keep the idle systemics)
constexpr uint8_t kUnspawnCode[] = {0x41, 0x8B, 0x85, 0xD4, 0x01, 0x00, 0x00, 0x39,
                                    0x05, 0x61, 0x5A, 0x9B, 0x02, 0x0F, 0x8C};
constexpr uintptr_t kUnspawnCodeAt = 0x9FEEDA;

// In a pool (the manager's +0x198, stride 0x10D0): its shortest and longest cooldown in
// seconds, how many may live at once, and how many do.
constexpr uintptr_t kPoolLeast = 0x10, kPoolMost = 0x14, kPoolLimit = 0x28,
                    kPoolLive = 0x1068;

uintptr_t g_base = 0;
SafetyHookMid g_cooldownHook;
SafetyHookMid g_suppressHook;
SafetyHookMid g_unspawnHook;
std::atomic<bool> g_on{false};
std::atomic<float> g_often{1.0f};
std::atomic<float> g_many{1.0f};
std::atomic<uint64_t> g_cooldowns{0};
std::atomic<uint64_t> g_lastCooldownLog{0};
std::atomic<int32_t> g_lastSuppress{0};
std::atomic<int32_t> g_lastUnspawn{0};
std::atomic<uint64_t> g_lastThresholdLog{0};

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
}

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

void SetEax(SafetyHookContext& ctx, int32_t value) {
    ctx.rax = (ctx.rax & ~uintptr_t{0xFFFFFFFF}) | static_cast<uint32_t>(value);
}

// A pool has spawned: its cooldown is shortened. At most one line a second in the log.
void OnCooldown(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const int32_t until = static_cast<int32_t>(ctx.rax);
    const int32_t now = static_cast<int32_t>(ctx.rbx);
    const int32_t shorter = Cooldown(until, now, g_often.load(std::memory_order_relaxed));
    SetEax(ctx, shorter);
    const uint64_t n = g_cooldowns.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t tick = GetTickCount64();
    if (tick - g_lastCooldownLog.load(std::memory_order_relaxed) < 1000) {
        return;
    }
    g_lastCooldownLog.store(tick, std::memory_order_relaxed);
    float least = 0.0f, most = 0.0f;
    int32_t limit = 0, live = 0;
    const uintptr_t pool = static_cast<uintptr_t>(ctx.rsi);
    Read(pool + kPoolLeast, &least, 4);
    Read(pool + kPoolMost, &most, 4);
    Read(pool + kPoolLimit, &limit, 4);
    Read(pool + kPoolLive, &live, 4);
    int32_t pawns = 0;
    Read(g_base + kPawnCount, &pawns, 4);
    Log("enemies: pool %p spawned (%llu): next in %.1f s, not %.1f (its cooldown %.1f..%.1f s; "
        "%d of %d live; %d pawns)",
        reinterpret_cast<void*>(pool), static_cast<unsigned long long>(n),
        static_cast<double>(static_cast<int64_t>(shorter) - now) / kTicksPerSecond,
        static_cast<double>(static_cast<int64_t>(until) - now) / kTicksPerSecond, least, most,
        live, limit, pawns);
}

// A threshold is raised. Logged when the game's value changes, and every 30 s.
void Raise(SafetyHookContext& ctx, std::atomic<int32_t>& last, const char* name) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const int32_t game = static_cast<int32_t>(ctx.rax);
    const int32_t raised = Threshold(game, g_many.load(std::memory_order_relaxed));
    SetEax(ctx, raised);
    const uint64_t tick = GetTickCount64();
    if (last.exchange(game, std::memory_order_relaxed) == game &&
        tick - g_lastThresholdLog.load(std::memory_order_relaxed) < 30000) {
        return;
    }
    g_lastThresholdLog.store(tick, std::memory_order_relaxed);
    int32_t pawns = 0;
    Read(g_base + kPawnCount, &pawns, 4);
    Log("enemies: %s threshold %d pawns, raised to %d (now %d pawns)", name, game, raised,
        pawns);
}

void OnSuppress(SafetyHookContext& ctx) { Raise(ctx, g_lastSuppress, "new-systemics"); }
void OnUnspawn(SafetyHookContext& ctx) { Raise(ctx, g_lastUnspawn, "unspawn"); }

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    if (Matches(kCooldownStartAt, kCooldownStart, sizeof(kCooldownStart)) &&
        Matches(kCooldownCodeAt, kCooldownCode, sizeof(kCooldownCode))) {
        g_cooldownHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kCooldownAt), &OnCooldown);
    }
    // Both or neither: a raised new-systemics threshold with the old unspawn one would
    // spawn groups only to take them away again.
    if (Matches(kSuppressCodeAt, kSuppressCode, sizeof(kSuppressCode)) &&
        Matches(kUnspawnCodeAt, kUnspawnCode, sizeof(kUnspawnCode))) {
        g_suppressHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kSuppressAt), &OnSuppress);
        g_unspawnHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kUnspawnAt), &OnUnspawn);
        if (!g_suppressHook || !g_unspawnHook) {
            g_suppressHook = {};
            g_unspawnHook = {};
        }
    }
    Log("enemies: cooldown hook %s, threshold hooks %s (more_enemies.txt turns them on)",
        g_cooldownHook ? "ready" : "NOT ready", g_suppressHook ? "ready" : "NOT ready");
}

void Remove() {
    g_on.store(false);
    g_cooldownHook = {};
    g_suppressHook = {};
    g_unspawnHook = {};
}

void Set(bool on, const Settings& settings) {
    const float often = on ? settings.often : 1.0f;
    const float many = on ? settings.many : 1.0f;
    const bool was = g_on.exchange(on);
    const float oldOften = g_often.exchange(often);
    const float oldMany = g_many.exchange(many);
    if (was == on && oldOften == often && oldMany == many) {
        return;
    }
    if (!on) {
        Log("enemies: off (%llu cooldowns were shortened)",
            static_cast<unsigned long long>(g_cooldowns.load()));
        return;
    }
    g_lastSuppress.store(0);
    g_lastUnspawn.store(0);
    Log("enemies: ON: systemic pools spawn %.1f times as often%s, pawn thresholds x%.1f%s",
        often, g_cooldownHook ? "" : " (NOT ready)", many, g_suppressHook ? "" : " (NOT ready)");
}

}  // namespace tsv::enemies
