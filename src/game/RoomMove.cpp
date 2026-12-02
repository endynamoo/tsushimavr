#include "game/RoomMove.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/CombatPace.h"
#include "game/RoomFollow.h"

namespace tsv::roommove {
namespace {

// In +0x93F600, after it has checked the next position and before it copies it. rbx is
// the object.
constexpr uintptr_t kOffset = 0x93F765;
constexpr uint8_t kBytes[7] = {0x0F, 0x10, 0x83, 0x20, 0x02, 0x00, 0x00};  // movups xmm0, [rbx+220h]
constexpr uintptr_t kCurrent = 0x120;
constexpr uintptr_t kNext = 0x220;
constexpr ULONGLONG kFreshMs = 100;

SafetyHookMid g_hook;
std::atomic<bool> g_ready{false};
std::atomic<uintptr_t> g_jin{0};

// Combat pace and the finisher pull (CombatPace.h).
constexpr uintptr_t kCombatFlags = 0x5AC;  // in Jin: 0x20 while the game is in a fight [live]
constexpr uint8_t kInCombat = 0x20;
std::atomic<bool> g_paceOn{false};
std::atomic<float> g_stick{0.0f};
std::atomic<ULONGLONG> g_stickTick{0};
std::atomic<bool> g_free{false};
std::atomic<uintptr_t> g_foe{0};          // in a finisher, the enemy
std::atomic<ULONGLONG> g_foeSeenTick{0};  // the enemy goes through this hook too
std::atomic<float> g_foeAdd[2] = {};      // his share of the pull, for his next turn

std::mutex g_lock;  // everything below
roomfollow::Mover g_mover;
float g_left[2] = {};
ULONGLONG g_askTick = 0;
uintptr_t g_object = 0;
DWORD g_thread = 0;
LARGE_INTEGER g_last{};

bool ReadPlace(uintptr_t object, float out[2]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(object + kCurrent), 2 * sizeof(float));
        return std::isfinite(out[0]) && std::isfinite(out[1]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t ReadByte(uintptr_t address) {
    __try {
        return *reinterpret_cast<const uint8_t*>(address);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

combatpace::Pace g_pace;  // under g_lock
float g_paceLogged = 1.0f;
ULONGLONG g_paceLogTick = 0;

void OnFoe(SafetyHookContext& ctx) {
    g_foeSeenTick.store(GetTickCount64(), std::memory_order_relaxed);
    const float add[2] = {g_foeAdd[0].exchange(0.0f), g_foeAdd[1].exchange(0.0f)};
    if (add[0] == 0.0f && add[1] == 0.0f) {
        return;
    }
    float next[2];
    std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
    next[0] += add[0];
    next[1] += add[1];
    std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
}

void OnCopy(SafetyHookContext& ctx) {
    const uintptr_t foe = g_foe.load(std::memory_order_relaxed);
    if (ctx.rbx && foe && ctx.rbx == foe) {
        OnFoe(ctx);
        return;
    }
    if (!ctx.rbx || ctx.rbx != g_jin.load(std::memory_order_relaxed)) {
        return;
    }
    // The game has just read the next position, and is about to write the current one.
    float now[2], next[2], add[2];
    std::memcpy(now, reinterpret_cast<const void*>(ctx.rbx + kCurrent), sizeof(now));
    std::memcpy(next, reinterpret_cast<const void*>(ctx.rbx + kNext), sizeof(next));
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);

    std::lock_guard guard(g_lock);
    float dt = static_cast<float>(static_cast<double>(time.QuadPart - g_last.QuadPart) /
                                  static_cast<double>(frequency.QuadPart));
    g_last = time;
    if (ctx.rbx != g_object) {  // a new Jin, such as after a load
        g_object = ctx.rbx;
        dt = 0.0f;
    }
    g_thread = GetCurrentThreadId();
    const ULONGLONG tick = GetTickCount64();
    const bool fresh = g_askTick != 0 && tick - g_askTick <= kFreshMs;
    const float none[2] = {0.0f, 0.0f};
    // The game's own step this frame, before the room's: in a fight, at the player's pace.
    float step[2] = {next[0] - now[0], next[1] - now[1]};
    const float game[2] = {step[0], step[1]};
    if (g_paceOn.load(std::memory_order_relaxed)) {
        const bool stickFresh = tick - g_stickTick.load(std::memory_order_relaxed) <= kFreshMs;
        const bool combat = (ReadByte(ctx.rbx + kCombatFlags) & kInCombat) != 0;
        const float scale =
            g_pace.Update(step, dt, stickFresh ? g_stick.load(std::memory_order_relaxed) : 0.0f,
                          combat, g_free.load(std::memory_order_relaxed));
        if (std::fabs(scale - g_paceLogged) > 0.25f && tick - g_paceLogTick >= 500) {
            g_paceLogged = scale;
            g_paceLogTick = tick;
            Log("pace: the game walks him at %.0f cm/s; %.1f times that",
                dt > 0.0f ? std::sqrt(game[0] * game[0] + game[1] * game[1]) / dt : 0.0f, scale);
        }
    }
    g_mover.Update(now, next, fresh ? g_left : none, dt, add);
    add[0] += step[0] - game[0];
    add[1] += step[1] - game[1];
    // In a finisher: toward the enemy, and he toward Jin (CombatPace.h).
    float foePlace[2];
    if (foe && ReadPlace(foe, foePlace)) {
        const bool both = tick - g_foeSeenTick.load(std::memory_order_relaxed) <= kFreshMs;
        float jinMove[2], foeMove[2];
        combatpace::Pull(now, foePlace, dt, both, jinMove, foeMove);
        add[0] += jinMove[0];
        add[1] += jinMove[1];
        g_foeAdd[0].store(foeMove[0], std::memory_order_relaxed);
        g_foeAdd[1].store(foeMove[1], std::memory_order_relaxed);
    }
    if (add[0] != 0.0f || add[1] != 0.0f) {
        next[0] += add[0];
        next[1] += add[1];
        std::memcpy(reinterpret_cast<void*>(ctx.rbx + kNext), next, sizeof(next));
    }
}

}  // namespace

void Install(uintptr_t base) {
    if (std::memcmp(reinterpret_cast<const void*>(base + kOffset), kBytes, sizeof(kBytes)) ==
        0) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kOffset), &OnCopy);
    }
    g_ready.store(static_cast<bool>(g_hook));
    Log("room: %s", g_hook ? "ready (room_scale.txt turns it on)" : "NOT ready");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

void SetJin(uintptr_t pawn) { g_jin.store(pawn, std::memory_order_relaxed); }

void SetPace(bool on) {
    if (g_paceOn.exchange(on) != on) {
        Log("pace: Jin keeps his pace in a fight: %s", on ? "ON" : "off");
    }
}

void SetStick(float amount) {
    g_stick.store(amount, std::memory_order_relaxed);
    g_stickTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void SetScene(bool free, uintptr_t finishing) {
    g_free.store(free, std::memory_order_relaxed);
    if (g_foe.exchange(finishing, std::memory_order_relaxed) != finishing) {
        g_foeAdd[0].store(0.0f);
        g_foeAdd[1].store(0.0f);
        if (finishing) {
            Log("pull: Jin and %llX float together for the finisher",
                static_cast<unsigned long long>(finishing));
        }
    }
}

void Ask(const float left[2]) {
    std::lock_guard guard(g_lock);
    g_left[0] = left[0];
    g_left[1] = left[1];
    g_askTick = GetTickCount64();
}

State Read() {
    std::lock_guard guard(g_lock);
    return {{g_mover.total()[0], g_mover.total()[1]},
            g_mover.added(),
            g_mover.pushed(),
            g_mover.blocked(),
            g_thread};
}

}  // namespace tsv::roommove
