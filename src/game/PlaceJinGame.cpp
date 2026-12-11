#include "game/PlaceJinGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"  // kHeroVtable
#include "game/GamePiecesGame.h"
#include "game/GroundRay.h"
#include "game/IntroHorde.h"  // kLocalHero
#include "game/PlaceJin.h"
#include "game/StoryProbeGame.h"
#include "platform/CrashGuard.h"

// The game's code it calls, all byte-checked at the first use (PlaceJin.h kPieces, the same as
// src/core/Signatures.h): SetWorldMatrix 0x93F2E0, TransformChanged 0x5930B0 (vtable +0x160),
// the velocity setter 0x591F50 (+0x178), the spin setter 0x591F80 (+0x180) and CHero's reset
// after a warp 0x8F05E0 (+0x168): the calls the warp's SetTransforms (+0x916BC0) makes.

namespace tsv::placejin {
namespace {

constexpr const char* kTag = "place jin";

// --- What the threads share -----------------------------------------------------------------------

struct Pending {
    bool set = false;
    Spot spot;
    std::string who;
};

std::mutex g_mutex;
Pending g_pending;               // g_mutex
std::vector<std::string> g_lines;  // g_mutex: for the log, written by the control thread
std::atomic<bool> g_busy{false};
std::atomic<bool> g_safe{false};
std::atomic<bool> g_withMount{true};  // the request's: the horse he rides moved with him
Outcome g_outcome;               // g_mutex: the last finished request (LastOutcome)

// A request ended (any thread): for LastOutcome.
void Finished(bool done, bool ground, float x, float y, float z) {
    std::lock_guard lock(g_mutex);
    ++g_outcome.serial;
    g_outcome.done = done;
    g_outcome.ground = ground;
    g_outcome.at[0] = x;
    g_outcome.at[1] = y;
    g_outcome.at[2] = z;
}

void Say(std::string line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 2000) g_lines.push_back(std::move(line));
}

void Sayf(const char* format, ...) {
    char b[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(b, sizeof(b), format, args);
    va_end(args);
    Say(b);
}

// --- The game's code ------------------------------------------------------------------------------

pieces::Found g_found[kPieceCount];
int g_ready = -1;  // game thread: -1 not looked for, 0 missing, 1 found
uintptr_t g_base = 0;

bool FindCode() {
    if (g_ready >= 0) return g_ready == 1;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const bool all = pieces::FindAll(kTag, kPieces, kPieceCount, g_found);
    g_ready = all ? 1 : 0;
    Sayf("%s: the game's code: %s", kTag,
         all ? "SetWorldMatrix, TransformChanged, the velocity and spin setters and CHero's reset "
               "found"
             : "a piece is NOT found (another game build?): Jin is never moved");
    return all;
}

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t from, T fallback = T{}) {
    T v{};
    return Copy(from, &v, sizeof(v)) ? v : fallback;
}

uintptr_t At(int piece) { return g_base + g_found[piece].at; }

// Jin as the warp would take him: CHero (its vtable, and its class id getter `mov eax, 0Fh;
// ret`), the four slots the warp calls are the pieces found, in the world, not under a parent.
// `why` says what is not so.
uintptr_t ReadyJin(const char** why) {
    *why = nullptr;
    const uintptr_t jin = Get<uintptr_t>(g_base + horde::kLocalHero);
    if (jin < 0x10000 || (jin & 7)) {
        *why = "no Jin";
        return 0;
    }
    const uintptr_t vtable = Get<uintptr_t>(jin);
    if (vtable != g_base + animal::kHeroVtable) {
        *why = "Jin's vtable is not CHero's";
        return 0;
    }
    const uintptr_t classId = Get<uintptr_t>(vtable + kSlotClassId);
    uint8_t code[6] = {};
    static constexpr uint8_t kHeroId[6] = {0xB8, 0x0F, 0x00, 0x00, 0x00, 0xC3};
    if (!Copy(classId, code, sizeof(code)) || std::memcmp(code, kHeroId, sizeof(code)) != 0) {
        *why = "Jin's class id getter is not CHero's";
        return 0;
    }
    if (Get<uintptr_t>(vtable + kSlotTransformChanged) != At(kTransformChanged) ||
        Get<uintptr_t>(vtable + kSlotReset) != At(kHeroReset) ||
        Get<uintptr_t>(vtable + kSlotVelocity) != At(kSetVelocity) ||
        Get<uintptr_t>(vtable + kSlotSpin) != At(kSetSpin)) {
        *why = "a slot of Jin's vtable is not the one the warp calls";
        return 0;
    }
    if (!(Get<uint8_t>(jin + kWorldFlags) & kInWorld)) {
        *why = "Jin is not in the world";
        return 0;
    }
    if (Get<uintptr_t>(jin + kParent) && Get<uint8_t>(jin + kAttached)) {
        *why = "Jin is attached to something (riding?): get down first";
        return 0;
    }
    return jin;
}

using SetMatrixFn = void(__fastcall*)(uintptr_t entity, const float* matrix);
using SetVectorFn = void(__fastcall*)(uintptr_t entity, const float* vector);
using ResetFn = void(__fastcall*)(uintptr_t entity);

// The warp's SetTransforms, for Jin alone: SetWorldMatrix, no velocity, no spin, and (if asked)
// CHero's reset after a warp. No C++ objects: SEH only.
bool CallPlace(uintptr_t jin, const float* matrix, bool reset, uintptr_t setMatrix,
               uintptr_t setVelocity, uintptr_t setSpin, uintptr_t resetFn) {
    alignas(16) const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    __try {
        reinterpret_cast<SetMatrixFn>(setMatrix)(jin, matrix);
        reinterpret_cast<SetVectorFn>(setVelocity)(jin, zero);
        reinterpret_cast<SetVectorFn>(setSpin)(jin, zero);
        if (reset && (*reinterpret_cast<const uint8_t*>(jin + kWorldFlags) & kInWorld)) {
            reinterpret_cast<ResetFn>(resetFn)(jin);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The horse he rides, moved to the spot with him (bout 256: placed while in the saddle, Jin was
// back on his horse, 257 m away, 1.5 s later). The warp's own SetTransforms places the horse
// beside him (PLACE-JIN.md step 5); the mod puts it at his spot, facing as it does: the same
// SetWorldMatrix, and no velocity or spin when its vtable's slots are the entity's own setters.
// SEH only. 0: no horse; 1: moved; -1: a call faulted.
int CallPlaceMount(uintptr_t horse, const float* matrix, uintptr_t setMatrix, uintptr_t setVelocity,
                   uintptr_t setSpin) {
    alignas(16) const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    __try {
        const uintptr_t vtable = *reinterpret_cast<const uintptr_t*>(horse);
        reinterpret_cast<SetMatrixFn>(setMatrix)(horse, matrix);
        if (*reinterpret_cast<const uintptr_t*>(vtable + kSlotVelocity) == setVelocity) {
            reinterpret_cast<SetVectorFn>(setVelocity)(horse, zero);
        }
        if (*reinterpret_cast<const uintptr_t*>(vtable + kSlotSpin) == setSpin) {
            reinterpret_cast<SetVectorFn>(setSpin)(horse, zero);
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// --- The game's thread ----------------------------------------------------------------------------

Placer g_placer;
uintptr_t g_jin = 0;          // the Jin the hold began with
uint64_t g_lastWhyAt = 0;
std::string g_lastWhy;
int g_holds = 0;              // images held, for the log
bool g_failedPlace = false;

void Place(uintptr_t jin, const Act& a) {
    alignas(16) float current[16] = {};
    const bool haveCurrent = Copy(jin + kWorldMatrix, current, sizeof(current));
    const Spot& s = g_placer.spot();
    const float p[3] = {s.x, s.y, a.z};
    alignas(16) float m[16];
    PlaceMatrix(s, haveCurrent ? current : nullptr, p, m);
    const bool ok = CallPlace(jin, m, a.reset, At(kSetWorldMatrix), At(kSetVelocity), At(kSetSpin),
                              At(kHeroReset));
    if (!ok && !g_failedPlace) {
        g_failedPlace = true;
        Sayf("%s: a call into the game's code FAULTED: the request is dropped", kTag);
        g_placer.Cancel();
        g_busy.store(false, std::memory_order_relaxed);
        return;
    }
    // His horse, when he rides it: with him at the last place (he is let go there); not when the
    // request says so (the spirit start: he was taken off it first).
    const uintptr_t horse = Get<uintptr_t>(jin + animal::kMount);
    if (a.reset && g_placer.phase() == Phase::Done && horse >= 0x10000 && !(horse & 7) &&
        !g_withMount.load(std::memory_order_relaxed)) {
        Sayf("%s: he still rides horse %llX: the horse NOT moved (the request leaves it)", kTag,
             static_cast<unsigned long long>(horse));
    }
    if (a.reset && g_placer.phase() == Phase::Done && horse >= 0x10000 && !(horse & 7) &&
        g_withMount.load(std::memory_order_relaxed)) {
        alignas(16) float horseNow[16] = {};
        const bool haveHorse = Copy(horse + kWorldMatrix, horseNow, sizeof(horseNow));
        alignas(16) float hm[16];
        Spot hs = s;
        hs.hasYaw = false;
        PlaceMatrix(hs, haveHorse ? horseNow : nullptr, p, hm);
        const int moved = CallPlaceMount(horse, hm, At(kSetWorldMatrix), At(kSetVelocity), At(kSetSpin));
        alignas(16) float horseAfter[16] = {};
        Copy(horse + kWorldMatrix, horseAfter, sizeof(horseAfter));
        Sayf("%s: he rides: his horse %s (it was at (%.0f, %.0f, %.0f); it reads (%.0f, %.0f, %.0f) now)",
             kTag, moved > 0 ? "moved to the spot with him" : "could NOT be moved (a call faulted)",
             horseNow[12], horseNow[13], horseNow[14], horseAfter[12], horseAfter[13], horseAfter[14]);
    }
    if (a.reset) {
        alignas(16) float after[16] = {};
        Copy(jin + kWorldMatrix, after, sizeof(after));
        Sayf("%s: placed at (%.0f, %.0f, %.0f) facing %.0f deg (was at (%.0f, %.0f, %.0f), %.0f m "
             "away); he reads (%.0f, %.0f, %.0f) now",
             kTag, p[0], p[1], p[2], YawOf(m), current[12], current[13], current[14],
             std::sqrt((p[0] - current[12]) * (p[0] - current[12]) +
                       (p[1] - current[13]) * (p[1] - current[13]) +
                       (p[2] - current[14]) * (p[2] - current[14])) /
                 100.0f,
             after[12], after[13], after[14]);
    }
}

}  // namespace

void Request(float x, float y, float z, float yaw, bool hasYaw, const char* who, bool withMount) {
    g_withMount.store(withMount, std::memory_order_relaxed);
    Spot s;
    s.x = x;
    s.y = y;
    s.z = z;
    s.yaw = yaw;
    s.hasYaw = hasYaw;
    std::string why;
    if (!Sane(s, &why)) {
        Sayf("%s: %s asked for (%.0f, %.0f, %.0f): NOT moved: %s", kTag, who ? who : "?", x, y, z,
             why.c_str());
        Finished(false, false, x, y, z);
        return;
    }
    std::lock_guard lock(g_mutex);
    g_pending.set = true;
    g_pending.spot = s;
    g_pending.who = who ? who : "?";
    g_busy.store(true, std::memory_order_relaxed);
}

bool Busy() { return g_busy.load(std::memory_order_relaxed); }

bool PlaceNow(uintptr_t person, const float at[3], float yaw, char* said, size_t saidSize) {
    auto say = [&](const char* text) {
        if (said && saidSize) std::snprintf(said, saidSize, "%s", text);
        return false;
    };
    if (g_safe.load(std::memory_order_relaxed)) return say("safe mode");
    if (!FindCode()) return say("the game's placing code is not found");
    if (person < 0x10000 || (person & 7)) return say("no one to place");
    Spot s;
    s.x = at[0];
    s.y = at[1];
    s.z = at[2];
    s.yaw = yaw;
    s.hasYaw = true;
    std::string why;
    if (!Sane(s, &why)) return say(why.c_str());
    const char* notReady = nullptr;
    const uintptr_t jin = ReadyJin(&notReady);
    const bool isJin = person == Get<uintptr_t>(g_base + horde::kLocalHero);
    if (isJin && jin != person) return say(notReady ? notReady : "Jin is not ready");
    // The ground under the spot, by the game's own ray (Jin left out), when it can be cast now.
    float z = s.z;
    bool ground = false;
    if (jin && groundray::CanCast()) {
        const uintptr_t body = Get<uintptr_t>(jin + kBody);
        const uintptr_t ignore = body ? Get<uintptr_t>(body + kBodyIgnore) : 0;
        const float from[3] = {s.x, s.y, s.z + kRayAbove};
        const float to[3] = {s.x, s.y, s.z - kRayAbove};
        float hit[3] = {}, normal[3] = {};
        int surface = -1;
        if (ignore && groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, hit, normal,
                                           &surface) &&
            std::isfinite(hit[2])) {
            z = hit[2] + kStandAbove;
            ground = true;
        }
    }
    const float p[3] = {s.x, s.y, z};
    alignas(16) float m[16];
    YawMatrix(yaw, p, m);
    bool ok = false;
    if (isJin) {
        ok = CallPlace(person, m, true, At(kSetWorldMatrix), At(kSetVelocity), At(kSetSpin),
                       At(kHeroReset));
    } else {
        ok = CallPlaceMount(person, m, At(kSetWorldMatrix), At(kSetVelocity), At(kSetSpin)) > 0;
    }
    if (said && saidSize) {
        std::snprintf(said, saidSize, "%s at (%.0f, %.0f, %.0f) facing %.0f deg%s", ok ? "placed" : "a call FAULTED",
                      p[0], p[1], p[2], yaw, ground ? ", on the ground the ray found" : ", no ground ray");
    }
    return ok;
}

Outcome LastOutcome() {
    std::lock_guard lock(g_mutex);
    return g_outcome;
}

void NoteImage(bool inPlay) {
    const uint64_t now = GetTickCount64();
    Pending p;
    {
        std::lock_guard lock(g_mutex);
        if (g_pending.set) {
            p = g_pending;
            g_pending.set = false;
            if (g_lines.size() < 2000) {
                char b[256];
                std::snprintf(b, sizeof(b), "%s: %s asks for (%.0f, %.0f, %.0f)%s", kTag,
                              p.who.c_str(), p.spot.x, p.spot.y, p.spot.z,
                              p.spot.hasYaw ? "" : ", facing as he does");
                g_lines.push_back(b);
            }
        }
    }
    if (p.set) {
        if (g_safe.load(std::memory_order_relaxed)) {
            Sayf("%s: safe mode: NOT moved", kTag);
            g_busy.store(false, std::memory_order_relaxed);
            Finished(false, false, p.spot.x, p.spot.y, p.spot.z);
            return;
        }
        if (!FindCode()) {
            g_busy.store(false, std::memory_order_relaxed);
            Finished(false, false, p.spot.x, p.spot.y, p.spot.z);
            return;
        }
        g_placer.Request(p.spot, now);
        g_jin = 0;
        g_holds = 0;
        g_lastWhy.clear();
        g_failedPlace = false;
        Sayf("%s: waiting for Jin to be ready and in play for %.0f s", kTag, kSteadyMs / 1000.0);
    }
    if (!g_placer.busy()) return;

    Seen seen;
    seen.now = now;
    const char* why = nullptr;
    const uintptr_t jin = ReadyJin(&why);
    const bool title = storyprobe::InTitleWorld();
    seen.ready = jin != 0 && !title;
    seen.inPlay = inPlay && !title;
    if (!why && title) why = "the title's world";
    if (!why && !inPlay) why = "not the gameplay camera (a cutscene or a menu)";
    if (why && (g_lastWhy != why || now - g_lastWhyAt > 10000)) {
        g_lastWhy = why;
        g_lastWhyAt = now;
        Sayf("%s: %s: %s", kTag, PhaseName(g_placer.phase()), why);
    }
    if (g_placer.phase() == Phase::Holding) {
        seen.sameJin = jin == 0 || jin == g_jin;
        if (jin && jin == g_jin && groundray::CanCast()) {
            const uintptr_t body = Get<uintptr_t>(jin + kBody);
            const uintptr_t ignore = body ? Get<uintptr_t>(body + kBodyIgnore) : 0;
            const Spot& s = g_placer.spot();
            const float from[3] = {s.x, s.y, s.z + kRayAbove};
            const float to[3] = {s.x, s.y, s.z - kRayBelow};
            float at[3] = {}, normal[3] = {};
            int surface = -1;
            if (ignore) {
                seen.rayCast = true;
                seen.rayHit = groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, at,
                                                   normal, &surface);
                seen.groundZ = at[2];
            }
        }
    }

    const Phase before = g_placer.phase();
    const Act a = g_placer.Step(seen);
    if (a.log) {
        Sayf("%s: %s (%d images held%s)", kTag, a.why, g_holds,
             seen.rayCast ? (seen.rayHit ? "; the ray finds ground" : "; the ray finds nothing")
                          : "; no ray");
    }
    if (a.place && jin) {
        if (before == Phase::Waiting) g_jin = jin;
        if (!a.reset) ++g_holds;
        Place(jin, a);
    }
    if (!g_placer.busy()) {
        g_busy.store(false, std::memory_order_relaxed);
        const bool done = g_placer.phase() == Phase::Done;
        Finished(done, done && g_placer.groundFound(), g_placer.spot().x, g_placer.spot().y,
                 done ? g_placer.finalZ() : g_placer.spot().z);
        if (done) {
            Sayf("%s: done: Jin stands at (%.0f, %.0f, %.0f)", kTag, g_placer.spot().x,
                 g_placer.spot().y, g_placer.finalZ());
        }
    }
}

void ReadSwitch(const std::wstring& dir) {
    g_safe.store(crash::SafeMode(), std::memory_order_relaxed);
    static FileWatch watch;
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"place.txt", &present);
    const bool first = !watch.seen;
    if (watch.Changed(present, text)) {
        Spot s;
        std::string why;
        if (ParseSpot(text, &s, &why)) {
            Log("%s: place.txt changed: moving Jin to (%.0f, %.0f, %.0f)%s", kTag, s.x, s.y, s.z,
                s.hasYaw ? "" : " (no yaw: as he faces)");
            Request(s.x, s.y, s.z, s.yaw, s.hasYaw, "place.txt");
        } else {
            Log("%s: place.txt changed but is NOT a spot (%s): nothing moved", kTag, why.c_str());
        }
    } else if (first && present && !text.empty()) {
        Log("%s: place.txt is there at launch: it moves Jin only when its text changes (edit it "
            "in the game)", kTag);
    }

    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "placejin"; }
    std::wstring_view Switch() const override { return L"place.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        placejin::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        placejin::NoteImage(c.gameplay);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::placejin
