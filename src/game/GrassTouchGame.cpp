#include "game/GrassTouchGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"

namespace tsv::grasstouch {
namespace {

// --- The game's places (build v1053.9.1110.1020) --------------------------------------------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kPalette = 0x278;        // world joints: joint i at entry i + 1 (DeathProbe.h)
constexpr uintptr_t kPaletteStride = 0x40;

// The particle code, as Chi-Homura calls it (ChiHomuraGame.cpp, its bytes checked the same way).
struct Code {
    uintptr_t offset;
    uint8_t bytes[16];
};
// Spawn(out, owner, tag, effect, entity, joint, float4* pos): attached when an entity is given
// (`*pos` its local offset in the joint's frame), the handle (counted) in `out`.
constexpr Code kSpawn{0x5B4600, {0x40, 0x55, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x33, 0xFF,
                                 0x49, 0x8B, 0xE9, 0x89, 0x7C}};
// Stop(handle, float fade).
constexpr Code kStop{0x5B9530, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                0x48, 0x83, 0xEC, 0x30, 0x48}};
// Release(handle), once its count (+8) is 0.
constexpr Code kRelease{0x7E0560, {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00,
                                   0x00, 0x00, 0x48, 0xFF, 0x60}};
constexpr uintptr_t kHandleRefs = 0x8, kHandleState = 0x28, kStateLoops = 0x78;

using SpawnFn = void** (*)(uintptr_t* out, uintptr_t owner, const void* const* tag, uint64_t effect,
                           uintptr_t entity, int32_t joint, const float* pos);
using StopFn = void (*)(uintptr_t handle, float fade);
using ReleaseFn = void (*)(uintptr_t handle);

// The tag the game keeps with a spawn: a counted string; count 0 is static, never freed.
struct Tag {
    int32_t ref;
    char text[28];
};
alignas(8) Tag g_tag = {0, "tsushimavr: grass touch"};
const void* g_tagSlot = &g_tag;

constexpr uint64_t kTickMs = 100;         // the game's thread looks this often
constexpr uint64_t kOneShotMs = 150;      // a one-shot effect again this often
constexpr uint64_t kArmsRetryMs = 1000;   // the arms not read: tried again
constexpr uint64_t kProbeMs = 5000;       // `probe`: the shapes logged this often
constexpr float kFade = 0.2f;             // s, the effects' fade when stopped
constexpr int kMostSpawned = kMostEmitters;

// --- Guarded reads and calls (no C++ objects in the functions with __try) -------------------------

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
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool Same(uintptr_t base, const Code& code) {
    uint8_t got[sizeof(code.bytes)] = {};
    return Read(base + code.offset, got, sizeof(got)) &&
           std::memcmp(got, code.bytes, sizeof(got)) == 0;
}

uintptr_t CallSpawn(uintptr_t base, uintptr_t jin, uint64_t effect, int32_t joint, const float* pos) {
    __try {
        uintptr_t out = 0;
        reinterpret_cast<SpawnFn>(base + kSpawn.offset)(&out, jin, &g_tagSlot, effect, jin, joint,
                                                        pos);
        return out;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool Loops(uintptr_t handle) {
    uintptr_t state = 0;
    uint8_t loops = 0;
    return ReadValue(handle + kHandleState, &state) && ReadValue(state + kStateLoops, &loops) &&
           loops != 0;
}

// The handle given back as the game does, stopped first when `stop`.
bool Let(uintptr_t base, uintptr_t handle, bool stop, float fade) {
    if (!handle) return false;
    __try {
        if (stop) reinterpret_cast<StopFn>(base + kStop.offset)(handle, fade);
        volatile int32_t* refs = reinterpret_cast<volatile int32_t*>(handle + kHandleRefs);
        if (--*refs == 0) reinterpret_cast<ReleaseFn>(base + kRelease.offset)(handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- State ----------------------------------------------------------------------------------------

std::atomic<uintptr_t> g_base{0};
std::atomic<int> g_ready{-1};  // -1 not checked, 0 other bytes, 1 found

std::mutex g_lock;
Settings g_settings;
uint64_t g_settingsRev = 0;  // bumped by SetSettings

// The game's thread only.
struct Spawned {
    uint64_t effect = 0;
    int32_t joint = kRootJoint;
    float pos[4] = {};
    int part = kBody;
    uintptr_t kept = 0;  // a looping effect's handle; 0 for a one-shot
    bool oneShot = false;
};
Spawned g_spawned[kMostSpawned];
int g_spawnedCount = 0;
uintptr_t g_spawnedJin = 0;
uint64_t g_spawnedRev = ~0ull;
bool g_spawnedArms = false;  // the arms were placed (else tried again)
uint64_t g_lastTick = 0, g_lastOneShot = 0, g_lastArms = 0, g_lastProbe = 0;
bool g_toldNoEffect = false;

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return base && ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

bool JointMatrix(uintptr_t palette, int32_t joint, float m[16]) {
    if (joint < 0 || joint > kMostJoint) return false;
    if (!Read(palette + static_cast<uintptr_t>(joint + 1) * kPaletteStride, m, sizeof(float) * 16)) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    return true;
}

V3 Translation(const float m[16]) { return {m[12], m[13], m[14]}; }

// The arms' joints from the palette; the fingertip 2 cm past the middle finger's last joint,
// along the hand (FingerPose.h's own X is not needed for a point this close).
ArmJoints ReadArms(uintptr_t jin, uintptr_t* paletteOut) {
    ArmJoints j;
    uintptr_t palette = 0;
    if (!ReadValue(jin + kPalette, &palette) || palette < 0x10000) return j;
    *paletteOut = palette;
    for (int side = 0; side < 2; ++side) {
        float e[16], w[16], t[16];
        if (!JointMatrix(palette, kForearm[side], e) || !JointMatrix(palette, kWrist[side], w) ||
            !JointMatrix(palette, kMiddleTip[side], t)) {
            continue;
        }
        j.elbow[side] = Translation(e);
        j.wrist[side] = Translation(w);
        const V3 last = Translation(t);
        const V3 along = Sub(last, j.wrist[side]);
        const float len = Length(along);
        j.tip[side] = len > 1e-3f ? Add(last, Mul(along, kTipBeyond / len)) : last;
        j.known[side] = true;
    }
    return j;
}

// The emitters of the shapes the settings ask for. The arms' points get their place in the
// frame of the joint they hang on. Returns the count; `capsules` and `arms` for the log.
int BuildEmitters(const Settings& s, uintptr_t jin, Emitter* out, int room, int* capsules,
                  bool* arms, Capsule* shapes, int* shapeCount) {
    int n = 0;
    *capsules = 0;
    *arms = false;
    *shapeCount = 0;
    if (s.body) {
        const Capsule body = BodyCapsule(s.bodyRadius);
        shapes[(*shapeCount)++] = body;
        n = PlaceCapsule(body, s.strength, out, n, room);
        ++*capsules;
    }
    if (s.hands) {
        uintptr_t palette = 0;
        const ArmJoints j = ReadArms(jin, &palette);
        Capsule caps[4];
        const int count = ArmCapsules(j, s.handRadius, caps, 4);
        for (int c = 0; c < count; ++c) {
            float m[16];
            if (!JointMatrix(palette, caps[c].joint, m)) continue;
            const int from = n;
            n = PlaceCapsule(caps[c], s.strength, out, n, room);
            bool good = true;
            for (int i = from; i < n; ++i) good = good && WorldToLocal(m, out[i].at, &out[i].local);
            if (!good) {
                n = from;  // a joint's frame not usable: that capsule left out
                continue;
            }
            shapes[(*shapeCount)++] = caps[c];
            ++*capsules;
        }
        *arms = count > 0;
    }
    return n;
}

void StopAll(uintptr_t base, const char* why) {
    int stopped = 0;
    for (int i = 0; i < g_spawnedCount; ++i) {
        if (g_spawned[i].kept && Let(base, g_spawned[i].kept, true, kFade)) ++stopped;
        g_spawned[i].kept = 0;
    }
    if (g_spawnedCount) {
        Log("%s: %d effect(s) stopped (%s)", kName, stopped, why);
    }
    g_spawnedCount = 0;
    g_spawnedJin = 0;
    g_spawnedArms = false;
}

void LogShapes(const Settings& s, const Emitter* e, int n, const Capsule* shapes, int shapeCount,
               const char* why) {
    const Counts c = Count(e, n, shapeCount);
    Log("%s: %s: %d collider(s) as %d point(s): body %d (cylinder %.0f-%.0f cm up, radius %.0f), "
        "left forearm %d, left hand %d, right forearm %d, right hand %d (radius %.0f); strength %.2f",
        kName, why, c.capsules, c.total, c.part[kBody], kBodyBottom, kBodyTop, s.bodyRadius,
        c.part[kLeftForearm], c.part[kLeftHand], c.part[kRightForearm], c.part[kRightHand],
        s.handRadius, s.strength);
    for (int i = 0; i < shapeCount; ++i) {
        const Capsule& k = shapes[i];
        Log("%s:   %s on joint %d: (%.1f, %.1f, %.1f) -> (%.1f, %.1f, %.1f), %.1f cm long", kName,
            PartName(k.part), static_cast<int>(k.joint), k.a.x, k.a.y, k.a.z, k.b.x, k.b.y, k.b.z,
            Length(Sub(k.b, k.a)));
    }
}

void SpawnAll(uintptr_t base, uintptr_t jin, const Settings& s, uint64_t rev, uint64_t now) {
    Emitter e[kMostEmitters];
    Capsule shapes[kPartCount];
    int capsules = 0, shapeCount = 0;
    bool arms = false;
    const int room = s.effects > 0 ? kMostSpawned / s.effects : kMostSpawned;
    const int n = BuildEmitters(s, jin, e, room, &capsules, &arms, shapes, &shapeCount);
    g_spawnedCount = 0;
    int looping = 0, oneShot = 0, failed = 0;
    for (int k = 0; k < s.effects; ++k) {
        for (int i = 0; i < n && g_spawnedCount < kMostSpawned; ++i) {
            Spawned& sp = g_spawned[g_spawnedCount];
            sp = Spawned{};
            sp.effect = s.effect[k];
            sp.joint = e[i].joint;
            sp.part = e[i].part;
            Pack(e[i], sp.pos);
            alignas(16) float pos[4];
            std::memcpy(pos, sp.pos, sizeof(pos));
            const uintptr_t handle = CallSpawn(base, jin, sp.effect, sp.joint, pos);
            if (!handle) {
                ++failed;
                continue;
            }
            if (Loops(handle)) {
                sp.kept = handle;
                ++looping;
            } else {
                Let(base, handle, false, 0.0f);
                sp.oneShot = true;
                ++oneShot;
            }
            ++g_spawnedCount;
        }
    }
    g_spawnedJin = jin;
    g_spawnedRev = rev;
    g_spawnedArms = !s.hands || arms;
    g_lastArms = now;
    g_lastOneShot = now;
    LogShapes(s, e, n, shapes, shapeCount, "fed");
    char ids[kMostEffects * 20 + 4] = {};
    int at = 0;
    for (int k = 0; k < s.effects && at < static_cast<int>(sizeof(ids)) - 20; ++k) {
        at += std::snprintf(ids + at, sizeof(ids) - static_cast<size_t>(at), "%s%016llX",
                            k ? ", " : "", static_cast<unsigned long long>(s.effect[k]));
    }
    Log("%s: %d emitter(s) of %d effect(s) [%s] on Jin: %d looping (kept), %d one-shot (again "
        "every %.2f s), %d not spawned; %s; no pipelines touched (the game's displacement map: "
        "the grass kinds and the InteractiveDeformation meshes read it)",
        kName, g_spawnedCount, s.effects, ids, looping, oneShot, kOneShotMs / 1000.0, failed,
        s.hands && !arms ? "the arms NOT read yet (tried again each second)" : "arms placed");
}

}  // namespace

void Install(uintptr_t base) {
    g_base.store(base, std::memory_order_relaxed);
    const bool spawn = Same(base, kSpawn), stop = Same(base, kStop), release = Same(base, kRelease);
    const bool ready = spawn && stop && release;
    g_ready.store(ready ? 1 : 0);
    Log("%s: the game's particle code %s (spawn +0x%llX %s, stop +0x%llX %s, release +0x%llX %s)",
        kName, ready ? "found: displacement effects can be fed" : "NOT found (another build?): off",
        static_cast<unsigned long long>(kSpawn.offset), spawn ? "found" : "NOT found",
        static_cast<unsigned long long>(kStop.offset), stop ? "found" : "NOT found",
        static_cast<unsigned long long>(kRelease.offset), release ? "found" : "NOT found");
}

void Remove() {
    std::lock_guard lock(g_lock);
    g_settings.on = false;
    ++g_settingsRev;
}

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(text, exists);
    bool changed = false;
    static bool told = false;
    {
        std::lock_guard lock(g_lock);
        changed = !SameShapes(g_settings, s) || g_settings.file != s.file;
        if (changed) {
            g_settings = s;
            ++g_settingsRev;
        }
    }
    if (told && !changed) return;
    told = true;
    Log("%s: grass_touch.txt %s: %s%s; body %s (radius %.0f cm), hands and forearms %s (radius "
        "%.0f cm), strength %.2f, %d displacement effect(s) named%s",
        kName, exists ? "there" : "not there (on by default)", s.on ? "ON" : "off",
        s.probe ? " (PROBE: the shapes logged, nothing spawned)" : "", s.body ? "on" : "off",
        s.bodyRadius, s.hands ? "on" : "off", s.handRadius, s.strength, s.effects,
        s.effects ? "" : " (none: nothing is fed until `effect <hex>` names the game's)");
    g_toldNoEffect = false;
}

void GameTick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || g_ready.load(std::memory_order_relaxed) != 1) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastTick < kTickMs) return;
    g_lastTick = now;
    Settings s;
    uint64_t rev = 0;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
        rev = g_settingsRev;
    }
    const uintptr_t jin = Jin(base);
    if (s.on && s.probe && jin && now - g_lastProbe >= kProbeMs) {
        g_lastProbe = now;
        Emitter e[kMostEmitters];
        Capsule shapes[kPartCount];
        int capsules = 0, shapeCount = 0;
        bool arms = false;
        const int n = BuildEmitters(s, jin, e, kMostEmitters, &capsules, &arms, shapes, &shapeCount);
        LogShapes(s, e, n, shapes, shapeCount, "probe (nothing spawned)");
    }
    const bool want = s.on && !s.probe && s.effects > 0 && jin != 0;
    if (s.on && !s.probe && s.effects == 0 && !g_toldNoEffect) {
        g_toldNoEffect = true;
        Log("%s: on, but no displacement effect named: nothing fed (0 colliders, 0 pipelines). "
            "Find it with chi_homura.txt's `probe` while Jin walks through tall grass, then "
            "`effect <hex>` here (docs/GRASS-TOUCH.md)",
            kName);
    }
    if (!want) {
        if (g_spawnedCount) StopAll(base, !s.on ? "off" : s.probe ? "probe" : "Jin not there");
        return;
    }
    const bool armsAgain = !g_spawnedArms && now - g_lastArms >= kArmsRetryMs;
    if (jin != g_spawnedJin || rev != g_spawnedRev || armsAgain) {
        if (g_spawnedCount) {
            StopAll(base, jin != g_spawnedJin ? "Jin changed"
                          : rev != g_spawnedRev ? "grass_touch.txt changed"
                                                : "the arms read at last");
        }
        SpawnAll(base, jin, s, rev, now);
        return;
    }
    // The one-shots, again.
    if (now - g_lastOneShot >= kOneShotMs) {
        g_lastOneShot = now;
        for (int i = 0; i < g_spawnedCount; ++i) {
            Spawned& sp = g_spawned[i];
            if (!sp.oneShot) continue;
            alignas(16) float pos[4];
            std::memcpy(pos, sp.pos, sizeof(pos));
            const uintptr_t handle = CallSpawn(base, jin, sp.effect, sp.joint, pos);
            if (handle) Let(base, handle, Loops(handle), 0.0f);
        }
    }
}

}  // namespace tsv::grasstouch
