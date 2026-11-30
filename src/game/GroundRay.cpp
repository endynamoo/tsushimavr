#include "game/GroundRay.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::groundray {
namespace {

// bool Ray(world, start, end, filter, hit, normal, object, part, fraction)
// hit = start + fraction * (end - start). A fraction of 2 is a miss. Any output can be null.
constexpr uintptr_t kRay = 0x594F80;
constexpr uint8_t kRayBytes[12] = {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x57,
                                   0x41, 0x55, 0x49, 0x8D, 0xAB, 0xA8};
// The filter of the game's own ground check for Jin.
constexpr uintptr_t kFilter = 0x594DC0;
constexpr uint8_t kFilterBytes[12] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57,
                                      0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B};
constexpr uintptr_t kWorld = 0x1EDDCC0;
// int SurfaceOf(object, part, hit), with what a ray gave. For the terrain it goes on to
// kTerrain. The game calls it straight after a ray, and so does the mod.
constexpr uintptr_t kSurface = 0x9E4510;
constexpr uint8_t kSurfaceBytes[16] = {0x4D, 0x8B, 0xC8, 0x4C, 0x8B, 0x01, 0x41, 0x0F,
                                       0xBF, 0x80, 0xA0, 0x00, 0x00, 0x00, 0x66, 0x83};
constexpr uintptr_t kTerrain = 0x62FCF0;
constexpr uint8_t kTerrainBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x48, 0x83,
                                       0xEC, 0x30, 0x8B, 0xDA, 0x48, 0x8B, 0xF1, 0x49};
// Inside Ray, after its last object. Every ray gets here.
constexpr uintptr_t kInside = 0x5953A5;
constexpr uint8_t kInsideBytes[5] = {0x48, 0x8B, 0x44, 0x24, 0x70};  // mov rax, [rsp+70h]

struct Filter {
    uintptr_t function;
    uintptr_t data;
};
using RayFn = bool (*)(void* world, const float* start, const float* end, const Filter* filter,
                       float* hit, float* normal, void** object, int* part, float* fraction);

using SurfaceFn = int (*)(void* object, int part, const float* hit);

SafetyHookMid g_hook;
std::atomic<bool> g_surfaces{false};
std::atomic<bool> g_ready{false};
uintptr_t g_base = 0;
thread_local bool t_ours = false;  // inside one of the mod's own rays
thread_local bool t_game = false;  // the game has cast a ray on this thread

struct Slot {
    bool waiting = false;
    bool answered = false;
    uint32_t id = 0;
    uint32_t answerId = 0;
    nativedrop::GroundAsk ask{};
    nativedrop::GroundAsk answerAsk{};
    nativedrop::GroundAnswer answer{};
};
std::mutex g_lock;  // never held during a ray
Slot g_slots[kItems];
std::atomic<int> g_waiting{0};  // a bit for each item

void OnRay(SafetyHookContext&) {
    if (!t_ours) {
        t_game = true;
    }
}

bool Cast(const float from[3], uintptr_t ignore, float* height, float normal[3],
          int* surface) {
    *surface = nativedrop::kNoSurface;
    if (!std::isfinite(from[0]) || !std::isfinite(from[1]) || !std::isfinite(from[2])) {
        return false;
    }
    alignas(16) const float start[4] = {from[0], from[1], from[2], 1.0f};
    alignas(16) const float end[4] = {from[0], from[1], from[2] - nativedrop::kRayDown, 1.0f};
    alignas(16) float hit[4]{};
    alignas(16) float direction[4]{};
    const Filter filter{g_base + kFilter, ignore};
    void* object = nullptr;
    int part = -1;
    t_ours = true;
    const bool found = reinterpret_cast<RayFn>(g_base + kRay)(
        reinterpret_cast<void*>(g_base + kWorld), start, end, &filter, hit, direction, &object,
        &part, nullptr);
    if (found && object && g_surfaces.load(std::memory_order_relaxed)) {
        *surface = reinterpret_cast<SurfaceFn>(g_base + kSurface)(object, part, hit);
    }
    t_ours = false;
    *height = hit[2];
    std::memcpy(normal, direction, 3 * sizeof(float));
    return found && std::isfinite(hit[2]);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const auto same = [base](uintptr_t offset, const uint8_t* bytes, size_t size) {
        return std::memcmp(reinterpret_cast<const void*>(base + offset), bytes, size) == 0;
    };
    if (same(kRay, kRayBytes, sizeof(kRayBytes)) &&
        same(kFilter, kFilterBytes, sizeof(kFilterBytes)) &&
        same(kInside, kInsideBytes, sizeof(kInsideBytes))) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kInside), &OnRay);
    }
    g_surfaces.store(g_hook && same(kSurface, kSurfaceBytes, sizeof(kSurfaceBytes)) &&
                     same(kTerrain, kTerrainBytes, sizeof(kTerrainBytes)));
    Log("ground: surface types %s",
        g_surfaces.load() ? "ready" : "NOT ready; the katana can stick in anything");
    g_ready.store(static_cast<bool>(g_hook));
    Log("ground: rays %s", g_hook ? "ready" : "NOT ready; dropped items land at foot height");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
}

void Post(int item, uint32_t id, const nativedrop::GroundAsk* ask) {
    if (item < 0 || item >= kItems) {
        return;
    }
    if (!ask && !(g_waiting.load(std::memory_order_relaxed) & (1 << item))) {
        return;
    }
    std::lock_guard guard(g_lock);
    Slot& slot = g_slots[item];
    slot.waiting = ask != nullptr;
    slot.id = id;
    if (ask) {
        slot.ask = *ask;
        g_waiting.fetch_or(1 << item);
    } else {
        g_waiting.fetch_and(~(1 << item));
    }
}

bool Take(int item, uint32_t id, nativedrop::GroundAsk* ask,
          nativedrop::GroundAnswer* answer) {
    if (item < 0 || item >= kItems) {
        return false;
    }
    std::lock_guard guard(g_lock);
    Slot& slot = g_slots[item];
    if (!slot.answered || slot.answerId != id) {
        return false;
    }
    slot.answered = false;
    *ask = slot.answerAsk;
    *answer = slot.answer;
    return true;
}

bool Waiting() {
    return g_ready.load(std::memory_order_relaxed) &&
           g_waiting.load(std::memory_order_relaxed) != 0;
}

void AnswerAll(uintptr_t ignore) {
    if (!Waiting() || !ignore) {
        return;
    }
    if (!t_game) {
        static std::atomic<uint32_t> refused{0};
        const uint32_t count = refused.fetch_add(1) + 1;
        if (count <= 3 || count % 500 == 0) {
            Log("ground: not cast on thread %lu: the game has not cast a ray on it (%u times)",
                GetCurrentThreadId(), count);
        }
        return;
    }
    for (int item = 0; item < kItems; ++item) {
        nativedrop::GroundAsk ask;
        uint32_t id = 0;
        {
            std::lock_guard guard(g_lock);
            Slot& slot = g_slots[item];
            if (!slot.waiting) {
                continue;
            }
            slot.waiting = false;
            g_waiting.fetch_and(~(1 << item));
            ask = slot.ask;
            id = slot.id;
        }
        nativedrop::GroundAnswer answer{};
        for (int i = 0; i < nativedrop::kRays; ++i) {
            answer.hit[i] = ask.use[i] && Cast(ask.from[i], ignore, &answer.height[i],
                                               answer.normal[i], &answer.surface[i]);
        }
        std::lock_guard guard(g_lock);
        Slot& slot = g_slots[item];
        slot.answered = true;
        slot.answerId = id;
        slot.answerAsk = ask;
        slot.answer = answer;
    }
}

}  // namespace tsv::groundray
