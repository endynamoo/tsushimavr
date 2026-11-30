#include "game/RoomMove.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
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

std::mutex g_lock;  // everything below
roomfollow::Mover g_mover;
float g_left[2] = {};
ULONGLONG g_askTick = 0;
uintptr_t g_object = 0;
DWORD g_thread = 0;
LARGE_INTEGER g_last{};

void OnCopy(SafetyHookContext& ctx) {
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
    const bool fresh = g_askTick != 0 && GetTickCount64() - g_askTick <= kFreshMs;
    const float none[2] = {0.0f, 0.0f};
    g_mover.Update(now, next, fresh ? g_left : none, dt, add);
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
