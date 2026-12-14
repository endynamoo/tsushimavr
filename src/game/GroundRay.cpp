#include "game/GroundRay.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <intrin.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/PerfMeter.h"  // perf/game-thread
#include "feature/Feature.h"
#include "game/ContactSparks.h"
#include "game/PropKind.h"
#include "game/RayWatch.h"

namespace tsv::groundray {
namespace {

// bool Ray(world, start, end, filter, hit, normal, object, part, fraction)
// hit = start + fraction * (end - start). A fraction of 2 is a miss. Any output can be null.
constexpr uintptr_t kRay = 0x5950E0;
constexpr uint8_t kRayBytes[12] = {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x57,
                                   0x41, 0x55, 0x49, 0x8D, 0xAB, 0xA8};
// The filter of the game's own ground check for Jin.
constexpr uintptr_t kFilter = 0x594F20;
constexpr uint8_t kFilterBytes[12] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57,
                                      0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B};
constexpr uintptr_t kWorld = 0x1EF29D0;
// int SurfaceOf(object, part, hit), with what a ray gave. For the terrain it goes on to
// kTerrain. The game calls it straight after a ray, and so does the mod.
constexpr uintptr_t kSurface = 0x9E4A00;
constexpr uint8_t kSurfaceBytes[16] = {0x4D, 0x8B, 0xC8, 0x4C, 0x8B, 0x01, 0x41, 0x0F,
                                       0xBF, 0x80, 0xA0, 0x00, 0x00, 0x00, 0x66, 0x83};
constexpr uintptr_t kTerrain = 0x62FDF0;
constexpr uint8_t kTerrainBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x48, 0x83,
                                       0xEC, 0x30, 0x8B, 0xDA, 0x48, 0x8B, 0xF1, 0x49};
// Inside Ray, after its last object. Every ray gets here.
constexpr uintptr_t kInside = 0x595505;
constexpr uint8_t kInsideBytes[5] = {0x48, 0x8B, 0x44, 0x24, 0x70};  // mov rax, [rsp+70h]

// Inside Ray, where it finds its thread's TLS (RayWatch.h MayCast): `mov rax, gs:[58h]; xorps
// xmm0, xmm0; mov ecx, [rip + _tls_index]`. The scratch stack is at [TLS + 0x18], set up once
// the byte at [TLS + 0x160] is (`mov eax, 160h` at +0x5951C9, `mov eax, 18h` at +0x5951E6).
constexpr uintptr_t kTlsRead = 0x5951A0;
constexpr uint8_t kTlsReadBytes[14] = {0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00,
                                       0x00, 0x00, 0x0F, 0x57, 0xC0, 0x8B, 0x0D};
constexpr uintptr_t kTlsReadyAt = 0x5951C9;
constexpr uint8_t kTlsReadyBytes[5] = {0xB8, 0x60, 0x01, 0x00, 0x00};
constexpr uintptr_t kScratchAt = 0x5951E6;
constexpr uint8_t kScratchBytes[5] = {0xB8, 0x18, 0x00, 0x00, 0x00};
constexpr uintptr_t kTlsReady = 0x160;
constexpr uintptr_t kScratch = 0x18;

struct Filter {
    uintptr_t function;
    uintptr_t data;
};
using RayFn = bool (*)(void* world, const float* start, const float* end, const Filter* filter,
                       float* hit, float* normal, void** object, int* part, float* fraction);

using SurfaceFn = int (*)(void* object, int part, const float* hit);

SafetyHookMid g_hook;
SafetyHookMid g_startHook;  // at the start of the ray function: deferred rays (RayBatch.h)
std::atomic<uintptr_t> g_lastIgnore{0};  // AnswerAll's, for the dropped items in the hook
std::atomic<unsigned> g_deferredCast{0};
std::atomic<bool> g_surfaces{false};
std::atomic<bool> g_ready{false};
uintptr_t g_base = 0;
// perf/game-thread: the game's ray function as the mod calls it, timed in the perf meter
// (core/PerfMeter.h), every caller's rays together.
bool CallRay(void* world, const float* start, const float* end, const Filter* filter, float* hit,
             float* normal, void** object, int* part, float* fraction) {
    TSV_PERF("rays: the mod's own ray casts");
    return reinterpret_cast<RayFn>(g_base + kRay)(world, start, end, filter, hit, normal, object, part,
                                                  fraction);
}
thread_local bool t_ours = false;  // inside one of the mod's own rays
thread_local bool t_game = false;  // the game has cast a ray on this thread
thread_local bool t_inStart = false;  // in the start hook (OnRayStart): its answers are counted
thread_local bool t_camera = false;  // the camera update's thread (Heartbeat)
const uint32_t* g_tlsIndex = nullptr;  // the game's _tls_index, read from Ray's own code
std::atomic<bool> g_ownLogged{false};

// RayWatch.h MayCast: this thread's TLS as Ray would find it.
raywatch::Scratch ReadScratch() {
    raywatch::Scratch s;
    if (!g_tlsIndex) {
        return s;
    }
    s.known = true;
    const auto* slots = reinterpret_cast<const uintptr_t*>(__readgsqword(0x58));
    const uintptr_t tls = slots ? slots[*g_tlsIndex] : 0;
    if (tls < 0x10000) {
        return s;
    }
    s.tlsReady = *reinterpret_cast<const uint8_t*>(tls + kTlsReady) != 0;
    s.stack = *reinterpret_cast<const uintptr_t*>(tls + kScratch);
    return s;
}

raywatch::Route CurrentRoute() {
    if (t_game) {
        return raywatch::Route::GameCast;
    }
    if (!t_camera) {
        return raywatch::Route::None;
    }
    const raywatch::Route route = raywatch::MayCast(false, true, ReadScratch());
    if (route == raywatch::Route::OwnScratch && !g_ownLogged.exchange(true)) {
        Log("ground: the camera's thread %lu casts on its own scratch stack (the game has not "
            "cast a ray there yet; bout 239)", GetCurrentThreadId());
    }
    return route;
}

bool ThreadMayCast() { return CurrentRoute() != raywatch::Route::None; }

// RayWatch.h: the counts that tell why the rays found nothing (bout 234).
std::atomic<uint64_t> g_gameRays{0};
std::atomic<unsigned> g_gameThreads{0};
std::atomic<uint64_t> g_startOnGame{0};
std::atomic<uint64_t> g_cameraAnswers{0};
std::atomic<uint64_t> g_hookAnswers{0};
std::atomic<uint64_t> g_refused{0};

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
        if (!t_game) {
            t_game = true;
            const unsigned threads = g_gameThreads.fetch_add(1, std::memory_order_relaxed) + 1;
            if (threads <= 8) {
                Log("ground: the game casts on thread %lu (%u so far)", GetCurrentThreadId(),
                    threads);
            }
        }
        g_gameRays.fetch_add(1, std::memory_order_relaxed);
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
    const bool found = CallRay(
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

// The hands' own filter. The game calls it for each object near the ray, as it
// calls its own. An entry points to the object's data, which has its flags.
constexpr uint32_t kFlags = 0x68;
constexpr uintptr_t kCarriedVtable = 0x1208CB0;  // Jin's sword, scabbard and so on
// Measured on 2026-11-30 (RE-NOTES.md): walls, rocks, trees, posts, people and horses have
// it. Grass, water, and the place of one invisible wall did not.
constexpr uint32_t kTouchFlag = 0x2;
constexpr int kBodySurface = 8;  // "Body": people and horses (RE-NOTES.md)

// The entries that a filter kept, with their flags and owners, to tell what was met.
struct Kept {
    static constexpr int kSize = 16;
    mutable int count = 0;
    mutable uintptr_t entry[kSize] = {};
    mutable uint32_t flags[kSize] = {};
    mutable uintptr_t owner[kSize] = {};

    void Note(uintptr_t e, uint32_t f, uintptr_t o) const {
        if (count < kSize) {
            entry[count] = e;
            flags[count] = f;
            owner[count] = o;
            ++count;
        }
    }
};

struct TouchFilter {
    uint32_t mask;
    uintptr_t ignore;
    uintptr_t jin;  // 0: nothing that anybody carries. Otherwise, only nothing of Jin's.
    bool noPawns = false;  // not people, horses or other animals either
    Kept kept;
    bool passProps = false;  // not breakable props either (PropKind.h)
};

// Pawns: people (+0x113FB70), Jin (+0x1214EF0), the others whose type getter returns 14 to
// 17 (EnemyScan.cpp), and horses (+0x1270860).
constexpr uintptr_t kPawnVtables[] = {0x113FB70, 0x11849C0, 0x1214EF0, 0x12A82A8,
                                      0x12A8368, 0x12A8428, 0x1270860};

uintptr_t At(uintptr_t address) { return *reinterpret_cast<const uintptr_t*>(address); }

// The object that an entry is part of, found the way the game's own filters do, or 0.
uintptr_t OwnerOf(uintptr_t entry) {
    const uintptr_t part = At(entry + 0x10);
    return part ? At(part + 0x10) : 0;
}

// An object's type number, from its vtable's getter (PropKind.h). Only an object that a
// filter was given, and only a getter in the game's code.
constexpr uintptr_t kImageSize = 0x4000000;
int TypeOfOwner(uintptr_t owner) {
    const uintptr_t vtable = At(owner);
    if (vtable < g_base || vtable >= g_base + kImageSize) {
        return -1;
    }
    const uintptr_t getter = At(vtable + 0x20);
    if (getter < g_base || getter >= g_base + kImageSize) {
        return -1;
    }
    return propkind::TypeFromGetter(reinterpret_cast<const uint8_t*>(getter));
}

bool KeepTouch(const TouchFilter* filter, uintptr_t owner) {
    if (!owner) {
        return true;
    }
    if (filter->passProps && propkind::Breakable(TypeOfOwner(owner))) {
        return false;
    }
    if (At(owner) == g_base + kCarriedVtable) {
        const uintptr_t holder = filter->jin ? At(owner + 0x5A8) : 0;
        return holder && At(holder + 0x28) != filter->jin;
    }
    if (filter->noPawns) {
        const uintptr_t vtable = At(owner);
        for (const uintptr_t pawn : kPawnVtables) {
            if (vtable == g_base + pawn) {
                return false;
            }
        }
    }
    const uintptr_t body = At(owner + 0x328);
    return owner != filter->ignore &&
           !(body && At(body + 0x40) == filter->ignore);
}

bool OnTouchFilter(const TouchFilter* filter, uintptr_t entry) {
    const uintptr_t data = At(entry);
    if (!data) {
        return false;
    }
    const uint32_t flags = *reinterpret_cast<const uint32_t*>(data + kFlags);
    if (!(flags & filter->mask)) {
        return false;
    }
    const uintptr_t owner = OwnerOf(entry);
    if (!KeepTouch(filter, owner)) {
        return false;
    }
    filter->kept.Note(entry, flags, owner);
    return true;
}

// What the filter knew of the entry that the ray met.
void Find(const Kept& kept, void* object, Met* met) {
    *met = {};
    met->entry = reinterpret_cast<uintptr_t>(object);
    for (int i = 0; i < kept.count; ++i) {
        if (kept.entry[i] == met->entry) {
            met->flags = kept.flags[i];
            met->vtable = kept.owner[i] ? At(kept.owner[i]) - g_base : 0;
            met->type = kept.owner[i] ? TypeOfOwner(kept.owner[i]) : -1;
        }
    }
}

// The filter of CastHard: what the hands' filter leaves out for lack of a flag. It notes the
// entries that it lets through, so that the flags of the one that is met can be told.
struct HardFilter {
    uint32_t mask;
    uintptr_t ignore;
    bladelayers::Rule rule;
    Kept kept;
};

bool OnHardFilter(const HardFilter* filter, uintptr_t entry) {
    const uintptr_t data = At(entry);
    if (!data) {
        return false;
    }
    const uint32_t flags = *reinterpret_cast<const uint32_t*>(data + kFlags);
    if (!bladelayers::SecondKeeps(flags, filter->mask, filter->rule)) {
        return false;
    }
    const uintptr_t owner = OwnerOf(entry);
    if (owner) {
        if (filter->rule.passProps && propkind::Breakable(TypeOfOwner(owner))) {
            return false;
        }
        const uintptr_t vtable = At(owner);
        if (vtable == g_base + kCarriedVtable) {
            return false;
        }
        for (const uintptr_t pawn : kPawnVtables) {
            if (vtable == g_base + pawn) {
                return false;
            }
        }
        const uintptr_t body = At(owner + 0x328);
        if (owner == filter->ignore || (body && At(body + 0x40) == filter->ignore)) {
            return false;
        }
    }
    filter->kept.Note(entry, flags, owner);
    return true;
}

// The filter of CastProp: breakable props only, whatever their flags.
struct PropFilter {
    uintptr_t ignore;
    mutable uintptr_t owner[8] = {};
    mutable uintptr_t entry[8] = {};
    mutable int type[8] = {};
    mutable int count = 0;
};

bool OnPropFilter(const PropFilter* filter, uintptr_t entry) {
    if (!At(entry)) {
        return false;
    }
    const uintptr_t owner = OwnerOf(entry);
    if (!owner || owner == filter->ignore) {
        return false;
    }
    const int type = TypeOfOwner(owner);
    if (!propkind::Breakable(type)) {
        return false;
    }
    if (filter->count < 8) {
        filter->owner[filter->count] = owner;
        filter->entry[filter->count] = entry;
        filter->type[filter->count] = type;
        ++filter->count;
    }
    return true;
}

// The census filter (Look): every entry but Jin's and what he carries. `keep` false: it notes
// them and keeps none.
struct LookFilter {
    uintptr_t ignore;
    bool keep;
    mutable int asked = 0;
    Kept kept;
};

bool OnLookFilter(const LookFilter* filter, uintptr_t entry) {
    const uintptr_t data = At(entry);
    if (!data) {
        return false;
    }
    const uint32_t flags = *reinterpret_cast<const uint32_t*>(data + kFlags);
    const uintptr_t owner = OwnerOf(entry);
    if (owner) {
        if (At(owner) == g_base + kCarriedVtable) {
            return false;
        }
        const uintptr_t body = At(owner + 0x328);
        if (owner == filter->ignore || (body && At(body + 0x40) == filter->ignore)) {
            return false;
        }
    }
    ++filter->asked;
    filter->kept.Note(entry, flags, owner);
    return filter->keep;
}

}  // namespace

void OnRayStart(SafetyHookContext&);  // below, once the casts are declared

void Install(uintptr_t base) {
    g_base = base;
    const auto same = [base](uintptr_t offset, const uint8_t* bytes, size_t size) {
        return std::memcmp(reinterpret_cast<const void*>(base + offset), bytes, size) == 0;
    };
    if (same(kRay, kRayBytes, sizeof(kRayBytes)) &&
        same(kFilter, kFilterBytes, sizeof(kFilterBytes)) &&
        same(kInside, kInsideBytes, sizeof(kInsideBytes))) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kInside), TSV_PERF_MID(OnRay, "GroundRay: OnRay"));
        if (g_hook) {
            // Its first 12 bytes were checked above (kRayBytes).
            g_startHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kRay),
                                                 &OnRayStart);
        }
    }
    Log("ground: rays for other threads %s",
        g_startHook ? "ready (cast where the game casts its own)"
                    : "NOT ready; real hits wait for a ray of the game's on the camera's thread");
    g_surfaces.store(g_hook && same(kSurface, kSurfaceBytes, sizeof(kSurfaceBytes)) &&
                     same(kTerrain, kTerrainBytes, sizeof(kTerrainBytes)));
    Log("ground: surface types %s",
        g_surfaces.load() ? "ready" : "NOT ready; the katana can stick in anything");
    if (g_hook && same(kTlsRead, kTlsReadBytes, sizeof(kTlsReadBytes)) &&
        same(kTlsReadyAt, kTlsReadyBytes, sizeof(kTlsReadyBytes)) &&
        same(kScratchAt, kScratchBytes, sizeof(kScratchBytes))) {
        int32_t offset = 0;
        std::memcpy(&offset, reinterpret_cast<const void*>(base + kTlsRead + 14), sizeof(offset));
        g_tlsIndex = reinterpret_cast<const uint32_t*>(base + kTlsRead + 18 + offset);
    }
    Log("ground: the camera's thread %s",
        g_tlsIndex ? "may cast once its scratch stack is there (not only after a game ray)"
                   : "casts only after a game ray there (Ray's TLS code is not as expected)");
    g_ready.store(static_cast<bool>(g_hook));
    Log("ground: rays %s", g_hook ? "ready" : "NOT ready; dropped items land at foot height");
}

void Remove() {
    g_ready.store(false);
    g_startHook = {};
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
    if (ignore) {
        g_lastIgnore.store(ignore, std::memory_order_relaxed);
    }
    if (!Waiting() || !ignore) {
        return;
    }
    if (!ThreadMayCast()) {
        g_refused.fetch_add(1, std::memory_order_relaxed);
        static std::atomic<uint32_t> refused{0};
        const uint32_t count = refused.fetch_add(1) + 1;
        if (count <= 3 || count % 500 == 0) {
            Log("ground: not cast on thread %lu: the game has not cast a ray on it, and it is not "
                "the camera's with a scratch stack (%u times)",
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
            if (!ask.use[i]) {
                continue;
            }
            if (ask.sweep[i]) {
                // Along a path (weapon_physics.txt): what the ground filter keeps, but not
                // people, horses or what anybody carries (CastSolid).
                answer.hit[i] = CastSolid(ask.from[i], ask.to[i], ignore, kGroundFlags,
                                          answer.at[i], answer.normal[i], &answer.surface[i]);
                answer.height[i] = answer.at[i][2];
                continue;
            }
            answer.hit[i] = Cast(ask.from[i], ignore, &answer.height[i], answer.normal[i],
                                 &answer.surface[i]);
            answer.at[i][0] = ask.from[i][0];
            answer.at[i][1] = ask.from[i][1];
            answer.at[i][2] = answer.height[i];
        }
        std::lock_guard guard(g_lock);
        Slot& slot = g_slots[item];
        slot.answered = true;
        slot.answerId = id;
        (t_inStart ? g_hookAnswers : g_cameraAnswers).fetch_add(1, std::memory_order_relaxed);
        slot.answerAsk = ask;
        slot.answer = answer;
    }
}

bool CanCast() {
    return g_ready.load(std::memory_order_relaxed) && ThreadMayCast();
}

namespace {

bool CastAt(const float from[3], const float to[3], uintptr_t ignore, float at[3],
            float normal[3], void** object, uintptr_t jin, int* surface = nullptr) {
    if (!CanCast() || !ignore) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(from[i]) || !std::isfinite(to[i])) {
            return false;
        }
    }
    alignas(16) const float start[4] = {from[0], from[1], from[2], 1.0f};
    alignas(16) const float end[4] = {to[0], to[1], to[2], 1.0f};
    alignas(16) float hit[4]{};
    alignas(16) float direction[4]{};
    const TouchFilter data{kTouchFlag, ignore, jin};
    const Filter filter{reinterpret_cast<uintptr_t>(&OnTouchFilter),
                        reinterpret_cast<uintptr_t>(&data)};
    void* met = nullptr;
    int part = -1;
    t_ours = true;
    const bool found = CallRay(
        reinterpret_cast<void*>(g_base + kWorld), start, end, &filter, hit, direction, &met,
        &part, nullptr);
    if (surface) {
        *surface = found && met && g_surfaces.load(std::memory_order_relaxed)
                       ? reinterpret_cast<SurfaceFn>(g_base + kSurface)(met, part, hit)
                       : -1;
    }
    t_ours = false;
    if (object) {
        *object = met;
    }
    std::memcpy(at, hit, 3 * sizeof(float));
    std::memcpy(normal, direction, 3 * sizeof(float));
    return found;
}

}  // namespace

bool CastTouch(const float from[3], const float to[3], uintptr_t ignore, float at[3],
               float normal[3]) {
    return CastAt(from, to, ignore, at, normal, nullptr, 0);
}

bool CastBlade(const float from[3], const float to[3], uintptr_t ignore, BladeHit* out) {
    return CastCarried(from, to, ignore, 0, out);
}

bool CastSolid(const float from[3], const float to[3], uintptr_t ignore, uint32_t mask,
               float at[3], float normal[3], int* surface, Met* met, bool passProps) {
    *surface = -1;
    if (met) {
        *met = {};
    }
    if (!CanCast() || !ignore || !mask) {
        return false;
    }
    float start[3];
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(from[i]) || !std::isfinite(to[i])) {
            return false;
        }
        start[i] = from[i];
    }
    const bool surfaces = g_surfaces.load(std::memory_order_relaxed);
    for (int attempt = 0; attempt < 3; ++attempt) {
        TouchFilter data{mask, ignore, 0, true};
        data.passProps = passProps;
        const Filter filter{reinterpret_cast<uintptr_t>(&OnTouchFilter),
                            reinterpret_cast<uintptr_t>(&data)};
        alignas(16) const float begin[4] = {start[0], start[1], start[2], 1.0f};
        alignas(16) const float end[4] = {to[0], to[1], to[2], 1.0f};
        alignas(16) float hit[4]{};
        alignas(16) float direction[4]{};
        void* object = nullptr;
        int part = -1;
        t_ours = true;
        const bool found = CallRay(
            reinterpret_cast<void*>(g_base + kWorld), begin, end, &filter, hit, direction,
            &object, &part, nullptr);
        int type = -1;
        if (found && object && surfaces) {
            type = reinterpret_cast<SurfaceFn>(g_base + kSurface)(object, part, hit);
        }
        t_ours = false;
        if (!found) {
            return false;
        }
        if (type != kBodySurface) {
            std::memcpy(at, hit, 3 * sizeof(float));
            std::memcpy(normal, direction, 3 * sizeof(float));
            *surface = type;
            if (met) {
                Find(data.kept, object, met);
            }
            return true;
        }
        // A body that the filter did not know: on from just past it.
        const float way[3] = {to[0] - start[0], to[1] - start[1], to[2] - start[2]};
        const float length = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        const float done = std::sqrt((hit[0] - start[0]) * (hit[0] - start[0]) +
                                     (hit[1] - start[1]) * (hit[1] - start[1]) +
                                     (hit[2] - start[2]) * (hit[2] - start[2]));
        if (!(length > 0.0f) || !(length - done > 1.0f)) {
            return false;
        }
        for (int i = 0; i < 3; ++i) {
            start[i] = hit[i] + way[i] / length;
        }
    }
    return false;
}

bool CastCarried(const float from[3], const float to[3], uintptr_t ignore, uintptr_t jin,
                 BladeHit* out) {
    *out = {};
    void* object = nullptr;
    if (!CastAt(from, to, ignore, out->at, out->normal, &object, jin, &out->surface)) {
        return false;
    }
    out->part = reinterpret_cast<uintptr_t>(object);
    return true;
}

bool CastHard(const float from[3], const float to[3], uintptr_t ignore, uint32_t mask,
              float at[3], float normal[3], int* surface, int64_t* flags, Passed* passed,
              const bladelayers::Rule* rule, Met* met, bladelayers::Stop* why) {
    *surface = -1;
    *flags = -1;
    *passed = {};
    if (met) {
        *met = {};
    }
    if (why) {
        *why = bladelayers::Stop::Through;
    }
    const bladelayers::Rule used = rule ? *rule : bladelayers::Rule{};
    // Without surface types nothing can be told apart, so nothing is met.
    if (!CanCast() || !ignore || !g_surfaces.load(std::memory_order_relaxed)) {
        return false;
    }
    float start[3];
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(from[i]) || !std::isfinite(to[i])) {
            return false;
        }
        start[i] = from[i];
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        HardFilter data{mask, ignore, used};
        const Filter filter{reinterpret_cast<uintptr_t>(&OnHardFilter),
                            reinterpret_cast<uintptr_t>(&data)};
        alignas(16) const float begin[4] = {start[0], start[1], start[2], 1.0f};
        alignas(16) const float end[4] = {to[0], to[1], to[2], 1.0f};
        alignas(16) float hit[4]{};
        alignas(16) float direction[4]{};
        void* object = nullptr;
        int part = -1;
        t_ours = true;
        const bool found = CallRay(
            reinterpret_cast<void*>(g_base + kWorld), begin, end, &filter, hit, direction,
            &object, &part, nullptr);
        const int type = found && object
                             ? reinterpret_cast<SurfaceFn>(g_base + kSurface)(object, part, hit)
                             : -1;
        t_ours = false;
        if (!found) {
            return false;
        }
        Met metHere;
        Find(data.kept, object, &metHere);
        const int64_t known = metHere.flags;
        const bladelayers::Stop stop = bladelayers::SecondStops(type, known, used);
        if (stop != bladelayers::Stop::Through) {
            std::memcpy(at, hit, 3 * sizeof(float));
            std::memcpy(normal, direction, 3 * sizeof(float));
            *surface = type;
            *flags = known;
            if (met) {
                *met = metHere;
            }
            if (why) {
                *why = stop;
            }
            return true;
        }
        if (passed->count < 2) {
            passed->surface[passed->count] = type;
            passed->flags[passed->count] = known;
            ++passed->count;
        }
        // Not hard: on from just past it.
        const float way[3] = {to[0] - start[0], to[1] - start[1], to[2] - start[2]};
        const float length = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        const float done = std::sqrt((hit[0] - start[0]) * (hit[0] - start[0]) +
                                     (hit[1] - start[1]) * (hit[1] - start[1]) +
                                     (hit[2] - start[2]) * (hit[2] - start[2]));
        if (!(length > 0.0f) || !(length - done > 1.0f)) {
            return false;
        }
        for (int i = 0; i < 3; ++i) {
            start[i] = hit[i] + way[i] / length;
        }
    }
    return false;
}

int TypeOf(uintptr_t object) {
    return object && g_base ? TypeOfOwner(object) : -1;
}

uintptr_t CastProp(const float from[3], const float to[3], uintptr_t ignore, BladeHit* out,
                   int* type) {
    *out = {};
    *type = -1;
    if (!CanCast() || !ignore) {
        return 0;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(from[i]) || !std::isfinite(to[i])) {
            return 0;
        }
    }
    const PropFilter data{ignore};
    const Filter filter{reinterpret_cast<uintptr_t>(&OnPropFilter),
                        reinterpret_cast<uintptr_t>(&data)};
    alignas(16) const float begin[4] = {from[0], from[1], from[2], 1.0f};
    alignas(16) const float end[4] = {to[0], to[1], to[2], 1.0f};
    alignas(16) float hit[4]{};
    alignas(16) float direction[4]{};
    void* object = nullptr;
    int part = -1;
    t_ours = true;
    const bool found = CallRay(
        reinterpret_cast<void*>(g_base + kWorld), begin, end, &filter, hit, direction, &object,
        &part, nullptr);
    out->surface = found && object && g_surfaces.load(std::memory_order_relaxed)
                       ? reinterpret_cast<SurfaceFn>(g_base + kSurface)(object, part, hit)
                       : -1;
    t_ours = false;
    if (!found) {
        return 0;
    }
    std::memcpy(out->at, hit, 3 * sizeof(float));
    std::memcpy(out->normal, direction, 3 * sizeof(float));
    out->part = reinterpret_cast<uintptr_t>(object);
    for (int i = 0; i < data.count; ++i) {
        if (data.entry[i] == out->part) {
            *type = data.type[i];
            return data.owner[i];
        }
    }
    return 0;
}

bool Look(const float from[3], const float to[3], uintptr_t ignore, Census* out) {
    *out = {};
    if (!CanCast() || !ignore) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(from[i]) || !std::isfinite(to[i])) {
            return false;
        }
    }
    const float way[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float length = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (!(length > 0.1f)) {
        return false;
    }
    const bool surfaces = g_surfaces.load(std::memory_order_relaxed);
    // 1. What the game asks the filter about, keeping none.
    {
        const LookFilter data{ignore, false};
        const Filter filter{reinterpret_cast<uintptr_t>(&OnLookFilter),
                            reinterpret_cast<uintptr_t>(&data)};
        alignas(16) const float begin[4] = {from[0], from[1], from[2], 1.0f};
        alignas(16) const float end[4] = {to[0], to[1], to[2], 1.0f};
        alignas(16) float hit[4]{};
        alignas(16) float direction[4]{};
        void* object = nullptr;
        int part = -1;
        t_ours = true;
        CallRay(reinterpret_cast<void*>(g_base + kWorld), begin,
                                               end, &filter, hit, direction, &object, &part,
                                               nullptr);
        t_ours = false;
        out->askedCount = data.asked;
        for (int i = 0; i < data.kept.count && i < Census::kAsked; ++i) {
            Met& m = out->asked[i];
            m.entry = data.kept.entry[i];
            m.flags = data.kept.flags[i];
            m.vtable = data.kept.owner[i] ? At(data.kept.owner[i]) - g_base : 0;
            m.type = data.kept.owner[i] ? TypeOfOwner(data.kept.owner[i]) : -1;
        }
    }
    // 2. What a ray that keeps everything meets, one after the other.
    float start[3] = {from[0], from[1], from[2]};
    for (int n = 0; n < Census::kCrossed; ++n) {
        const LookFilter data{ignore, true};
        const Filter filter{reinterpret_cast<uintptr_t>(&OnLookFilter),
                            reinterpret_cast<uintptr_t>(&data)};
        alignas(16) const float begin[4] = {start[0], start[1], start[2], 1.0f};
        alignas(16) const float end[4] = {to[0], to[1], to[2], 1.0f};
        alignas(16) float hit[4]{};
        alignas(16) float direction[4]{};
        void* object = nullptr;
        int part = -1;
        t_ours = true;
        const bool found = CallRay(
            reinterpret_cast<void*>(g_base + kWorld), begin, end, &filter, hit, direction,
            &object, &part, nullptr);
        const int type = found && object && surfaces
                             ? reinterpret_cast<SurfaceFn>(g_base + kSurface)(object, part, hit)
                             : -1;
        t_ours = false;
        if (!found) {
            break;
        }
        Find(data.kept, object, &out->crossed[n]);
        out->surface[n] = type;
        const float done = std::sqrt((hit[0] - from[0]) * (hit[0] - from[0]) +
                                     (hit[1] - from[1]) * (hit[1] - from[1]) +
                                     (hit[2] - from[2]) * (hit[2] - from[2]));
        out->along[n] = done;
        ++out->crossedCount;
        if (!(length - done > 1.0f)) {
            break;
        }
        for (int i = 0; i < 3; ++i) {
            start[i] = hit[i] + way[i] / length;
        }
    }
    return out->askedCount > 0 || out->crossedCount > 0;
}

namespace {

raybatch::Box<BladeHit> g_box;

uintptr_t CastPropFor(const float from[3], const float to[3], uintptr_t ignore, BladeHit* out,
                      int* type) {
    return CastProp(from, to, ignore, out, type);
}

// No locks held and no C++ objects here: a fault in a cast leaves nothing locked.
bool CastBatchGuarded(const raybatch::Ask* ask, raybatch::Answer<BladeHit>* out) {
    __try {
        raybatch::Cast(*ask, out, &CastBlade, &CastPropFor);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool AnswerItemsGuarded(uintptr_t ignore) {
    __try {
        AnswerAll(ignore);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::atomic<bool> g_deferFailed{false};

}  // namespace

// The start of the game's ray function, on whatever thread calls it. Only where the game has
// cast before (t_game: its thread's memory is in use by now), never inside the mod's own rays,
// and cheap when nothing waits.
void OnRayStart(SafetyHookContext&) {
    if (t_ours || !t_game || g_deferFailed.load(std::memory_order_relaxed)) {
        return;
    }
    g_startOnGame.fetch_add(1, std::memory_order_relaxed);
    if (g_box.Waiting()) {
        static thread_local raybatch::Ask ask;
        static thread_local raybatch::Answer<BladeHit> answer;
        while (g_box.Claim(&ask)) {
            if (!CastBatchGuarded(&ask, &answer)) {
                g_deferFailed.store(true);
                Log("ground: a deferred ray faulted on thread %lu: no more (real hits wait for "
                    "the camera's thread)", GetCurrentThreadId());
                return;
            }
            g_box.Give(answer);
            g_deferredCast.fetch_add(1, std::memory_order_relaxed);
        }
    }
    const uintptr_t ignore = g_lastIgnore.load(std::memory_order_relaxed);
    t_inStart = true;
    const bool answered = !(ignore && Waiting()) || AnswerItemsGuarded(ignore);
    t_inStart = false;
    if (!answered) {
        g_deferFailed.store(true);
        Log("ground: a dropped item's ray faulted on thread %lu", GetCurrentThreadId());
    }
}

bool CanDefer() {
    return g_ready.load(std::memory_order_relaxed) && static_cast<bool>(g_startHook) &&
           !g_deferFailed.load(std::memory_order_relaxed);
}

void PostBlade(const raybatch::Ask& ask) { g_box.Post(ask); }

bool TakeBlade(uint32_t id, raybatch::Answer<BladeHit>* out) { return g_box.Take(id, out); }

unsigned DeferredCast() { return g_deferredCast.load(std::memory_order_relaxed); }

unsigned DeferredDropped() { return g_box.dropped(); }

void Heartbeat() {
    t_camera = true;
    if (!g_ready.load(std::memory_order_relaxed)) {
        return;
    }
    static raywatch::Counts before;
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (last == 0) {
        last = now;
        return;
    }
    raywatch::Counts counts;
    counts.gameRays = g_gameRays.load(std::memory_order_relaxed);
    counts.gameThreads = g_gameThreads.load(std::memory_order_relaxed);
    counts.startOnGame = g_startOnGame.load(std::memory_order_relaxed);
    counts.cameraAnswers = g_cameraAnswers.load(std::memory_order_relaxed);
    counts.hookAnswers = g_hookAnswers.load(std::memory_order_relaxed);
    counts.refused = g_refused.load(std::memory_order_relaxed);
    const raywatch::Route route = CurrentRoute();
    counts.cameraCasts = route != raywatch::Route::None;
    counts.cameraOwn = route == raywatch::Route::OwnScratch;
    counts.cameraThread = GetCurrentThreadId();
    if (now - last < raywatch::Interval(raywatch::Judge(counts, before))) {
        return;
    }
    char text[640];
    raywatch::Text(counts, before, static_cast<double>(now - last) / 1000.0, text, sizeof(text));
    Log("ground: %s", text);
    before = counts;
    last = now;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "groundray"; }
    // Optional: without it, dropped items land at the height of Jin's feet.
    bool Install(const feature::InstallCtx& c) override {
        groundray::Install(c.base);
        return true;
    }
    void Remove() override {
        groundray::Remove();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::groundray
