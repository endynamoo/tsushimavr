#include "game/MushinGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/CutsceneSkipGame.h"
#include "game/DirectBlock.h"
#include "game/CameraProbe.h"
#include "game/GameSound.h"
#include "game/InfiniteResolveGame.h"
#include "game/KiGame.h"
#include "game/ResolveHud.h"
#include "game/Mushin.h"
#include "game/MushinHilt.h"
#include "game/MushinLayers.h"
#include "game/MushinLoco.h"
#include "game/MushinLocoGame.h"
#include "game/MushinStormGame.h"
#include "game/MushinWind.h"
#include "game/MoveSolve.h"
#include "game/MoveSolveGame.h"
#include "game/RaikenGame.h"
#include "game/RealHit.h"
#include "game/ChallengeGame.h"
#include "game/SteadyRender.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::mushin {
namespace {

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
// Flags older than this are not believed: the pose job stopped calling Drive.
constexpr uint64_t kStaleMs = 200;
constexpr int kMostFoes = 48;
// The Resolve probe: Jin's first bytes, before a heal (D-pad down) and this long after. Past
// +0x43A4, where the static search found Resolve (docs/RE-NOTES.md "Jin's Resolve").
constexpr size_t kProbeBytes = 0x4800;
constexpr uint64_t kProbeAfterMs = 1500;

std::mutex g_settingsLock;
Settings g_settings;
std::atomic<bool> g_guardCut{true};
std::atomic<bool> g_active{false};
std::atomic<bool> g_armed{false};
std::atomic<float> g_damage{kDamageDefault};
std::atomic<uint64_t> g_tag{0};
std::atomic<bool> g_dash{true};
std::atomic<bool> g_push{false};
std::atomic<bool> g_kickCounts{false};
// The XR thread: Mushin's stance (MushinStance.h) held its time, when (Drive takes it).
std::atomic<uint64_t> g_stanceAt{0};
constexpr uint64_t kStanceFreshMs = 500;  // an older toggle is dropped (as Raiken's)
std::atomic<uint64_t> g_tick{0};
std::atomic<bool> g_struck{false};       // NoteStrike, for the next Drive
std::atomic<uintptr_t> g_dashTarget{0};  // TakeDashTarget
std::atomic<float> g_dashStop{0.0f};      // DashStopShort: the first dash stops this short (cm)
bool g_firstDashDone = false;             // the pose job's: this focus has dashed once
std::atomic<bool> g_dive{false};         // "strike dive"
std::atomic<int> g_strikeMove{static_cast<int>(StrikeMove::Own)};  // "strike own|dive|x"
std::atomic<uint64_t> g_diveKey{kDiveAsk};
std::atomic<float> g_stretch{1.0f};      // MoveStretchNow
// His footing in the focus (mushin.txt "grip", "turn", "stop", "top"; MushinGrip.h).
std::atomic<float> g_moveGrip{mushingrip::kGripDefault};
std::atomic<float> g_moveTurn{mushingrip::kTurnDefault};
std::atomic<float> g_moveStop{mushingrip::kStopDefault};
std::atomic<float> g_moveTop{mushingrip::kTopDefault};
std::atomic<bool> g_raiken{false};  // the focus is Raiken's (RaikenOn)
std::atomic<bool> g_hiltEscape{false};  // mushin.txt "hilt escape" (MushinHilt.h)
std::atomic<float> g_speed{mushinspeed::kSpeedDefault};  // mushin.txt "speed" (MushinSpeed.h)
float g_spent = 0.0f;            // Resolve spent in this focus (Drive's thread only)
float g_resolveAtStart = 0.0f;   // Resolve as it began (Drive's thread only)
std::mutex g_struckLock;
StruckList g_struckList;                 // this focus's killed (or meant to be) targets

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

bool ReadBytes(uintptr_t address, void* out, size_t size) {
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

bool Fresh() {
    const uint64_t at = g_tick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStaleMs;
}

Settings Current() {
    std::lock_guard lock(g_settingsLock);
    return g_settings;
}

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

// --- Jin at real speed: the game's time dilation per character (docs/MUSHIN.md) ------------
//
// [static, build v1053.9.1110.1020] The game keeps a list of time dilations at +0x34ED968. An
// entry is {entity, start (the real-time clock +0x149EE14, 1/1440 s), id, factor, ramp in,
// hold, ramp out (s)}. +0x9A9080(list, entity, params) adds one to the entity's own chain
// ([entity+0x2F8]+0x6F8, next at +0x20, id at +0xC) and returns its id; +0x9A9580(list, id)
// takes it away (no-op for an unknown id). +0x9A92B0 multiplies an entity's chain, and the
// animation's time step (+0x9BBAC4, +0x9C02B1) and three motion paths (+0x9E8453, +0x9E8BD3,
// +0x9EED61) are multiplied by it. The game's own hit-stop (+0x85AD89, +0x85ADA5) puts
// {0.2, 1/30, 1/30, 1/15} on both fighters of a hit. +0x9A9320 clears the whole list (a load).
constexpr uintptr_t kDilationList = 0x34ED968;
constexpr uintptr_t kAddDilation = 0x9A9080;
constexpr uintptr_t kRemoveDilation = 0x9A9580;
constexpr uintptr_t kHitStopListRef = 0x85AD82;  // lea rcx, [list] in the game's hit-stop
constexpr uintptr_t kEntityTime = 0x2F8;
constexpr uintptr_t kTimeChain = 0x6F8;
constexpr uintptr_t kEntryNext = 0x20;
constexpr uintptr_t kEntryId = 0xC;
constexpr uint8_t kAddBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C};
constexpr uint8_t kRemoveBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B,
                                    0x05, 0x73, 0x44, 0xB4, 0x02, 0x4C, 0x8D, 0x41};
constexpr uint8_t kListRefBytes[] = {0x48, 0x8D, 0x0D, 0xDF, 0x2B, 0xC9, 0x02};
// The mod's dilation lasts this long unless renewed (the game expires it by itself if the
// game's thread stops calling), and is renewed this often.
constexpr float kJinHoldSeconds = 2.0f;
constexpr uint64_t kJinRenewMs = 1000;

using AddDilationFn = int(__fastcall*)(void* list, uintptr_t entity, const float* params);
using RemoveDilationFn = void(__fastcall*)(void* list, int id);

// -1 not checked, 0 not this game's code, 1 ready.
std::atomic<int> g_dilationCode{-1};
std::atomic<float> g_jinShare{kJinShareDefault};

bool DilationCode(uintptr_t base) {
    int state = g_dilationCode.load(std::memory_order_relaxed);
    if (state >= 0) return state == 1;
    uint8_t add[sizeof(kAddBytes)] = {}, remove[sizeof(kRemoveBytes)] = {},
            ref[sizeof(kListRefBytes)] = {};
    const bool same =
        ReadBytes(base + kAddDilation, add, sizeof(add)) &&
        ReadBytes(base + kRemoveDilation, remove, sizeof(remove)) &&
        ReadBytes(base + kHitStopListRef, ref, sizeof(ref)) &&
        std::memcmp(add, kAddBytes, sizeof(add)) == 0 &&
        std::memcmp(remove, kRemoveBytes, sizeof(remove)) == 0 &&
        std::memcmp(ref, kListRefBytes, sizeof(ref)) == 0;
    g_dilationCode.store(same ? 1 : 0, std::memory_order_relaxed);
    Log(same ? "%s: the game's time dilation per character found (+0x%X, +0x%X): Jin keeps his "
               "real speed in the focus"
             : "%s: NOT the game's time dilation at +0x%X / +0x%X (another build?): Jin is "
               "slowed with the world in the focus",
        kName, static_cast<unsigned>(kAddDilation), static_cast<unsigned>(kRemoveDilation));
    return same;
}

// No C++ objects in the functions with __try: they must not need unwinding.
// Whether `id` is in Jin's own chain of dilations (false if it cannot be read).
bool DilationPresent(uintptr_t jin, int id) {
    __try {
        const uintptr_t time = *reinterpret_cast<const uintptr_t*>(jin + kEntityTime);
        if (time < 0x10000) return false;
        uintptr_t entry = *reinterpret_cast<const uintptr_t*>(time + kTimeChain);
        for (int i = 0; i < 64 && entry >= 0x10000; ++i) {
            if (*reinterpret_cast<const int32_t*>(entry + kEntryId) == id) return true;
            entry = *reinterpret_cast<const uintptr_t*>(entry + kEntryNext);
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Adds {factor, 0, hold, 0} on `entity`; the id, or -1.
int AddDilationHeld(uintptr_t base, uintptr_t entity, float factor, float hold) {
    __try {
        if (*reinterpret_cast<const uintptr_t*>(entity + kEntityTime) < 0x10000) return -1;
        const float params[4] = {factor, 0.0f, hold, 0.0f};
        const auto add = reinterpret_cast<AddDilationFn>(base + kAddDilation);
        return add(reinterpret_cast<void*>(base + kDilationList), entity, params);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Adds {factor, 0, hold, 0} on Jin; the id, or -1.
int AddDilation(uintptr_t base, uintptr_t jin, float factor) {
    __try {
        if (*reinterpret_cast<const uintptr_t*>(jin + kEntityTime) < 0x10000) return -1;
        const float params[4] = {factor, 0.0f, kJinHoldSeconds, 0.0f};
        const auto add = reinterpret_cast<AddDilationFn>(base + kAddDilation);
        return add(reinterpret_cast<void*>(base + kDilationList), jin, params);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool RemoveDilation(uintptr_t base, int id) {
    __try {
        const auto remove = reinterpret_cast<RemoveDilationFn>(base + kRemoveDilation);
        remove(reinterpret_cast<void*>(base + kDilationList), id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- The effects (docs/MUSHIN.md "The effects") ---------------------------------------------
std::atomic<float> g_wind{kWindDefault};
std::atomic<float> g_windTrail{kWindTrailDefault};
std::atomic<float> g_lightning{kLightningDefault};
std::atomic<int> g_lightningEvery{kLightningEveryDefault};
std::atomic<int> g_dashStrikes{0};

// --- The wind (mushin_wind.txt, MushinWind.h, docs/MUSHIN.md "The wind") ---------------------
std::mutex g_windLock;
mushinwind::Settings g_windSettings;
std::atomic<uint64_t> g_gustStart{0};  // GetTickCount64 as the gust began; 0: none
std::atomic<float> g_gustHeading{0.0f};
std::atomic<float> g_gustStrength{0.0f};
std::atomic<bool> g_breathPending{false};
std::atomic<uint64_t> g_lastBlend{0};  // the environment's blend last seen (the steady hook)
// The game's thread only (ApplyWind): the last moment of this gust the focus was seen on (ms
// after the gust began; the hold lasts that long), and the leaves' ring.
uint64_t g_gustFocusMs = 0;
uint64_t g_gustFor = 0;  // the gust these belong to (its start)
uint64_t g_lastLeavesMs = 0;
uint32_t g_leafSpawns = 0;
// The wake (MushinWind.h TrailBlend), the game's thread only: Jin's travel from his position
// (+0x120) over real time, smoothed, so the speed is his true one whatever the clocks do.
struct Wake {
    float pos[3] = {};
    float vel[2] = {};  // cm/s, smoothed
    uint64_t atMs = 0;  // 0: no position yet
    float heading = 0.0f;  // behind the travel, the last known
    bool headingKnown = false;
    float blend = 0.0f;    // smoothed toward the target
    uint64_t loggedMs = 0;
};
Wake g_wake;

mushinwind::Settings WindSettings() {
    std::lock_guard lock(g_windLock);
    return g_windSettings;
}

// The level gaze: the head's (realhit), else the eye pose's; false if neither is fresh.
bool GustHeading(float* heading) {
    if (realhit::Gaze(heading)) return true;
    camera::EyePose eye{};
    if (camera::GetEyePose(&eye) && GetTickCount64() - eye.tickMs < 1000 &&
        (eye.view[0] != 0.0f || eye.view[1] != 0.0f)) {
        *heading = std::atan2(eye.view[1] * eye.viewSign, eye.view[0] * eye.viewSign);
        return true;
    }
    return false;
}

// The game's one-shot particle spawn (MushinWind.h kTriggerAt). -1 not checked, 0 other
// bytes, 1 ready.
std::atomic<int> g_triggerCode{-1};
struct BreathTag {
    int32_t ref;  // 0: static, the game never counts or frees it
    char text[28];
};
alignas(8) BreathTag g_breathTag = {0, "tsushimavr: Mushin's breath"};
const void* g_breathTagSlot = &g_breathTag;

using TriggerAtFn = void(__fastcall*)(uintptr_t owner, const void* const* tag, uint64_t effect,
                                      const float* position);

bool TriggerCode(uintptr_t base) {
    int state = g_triggerCode.load(std::memory_order_relaxed);
    if (state >= 0) return state == 1;
    uint8_t got[sizeof(mushinwind::kTriggerAtBytes)] = {};
    const bool same = ReadBytes(base + mushinwind::kTriggerAt, got, sizeof(got)) &&
                      std::memcmp(got, mushinwind::kTriggerAtBytes, sizeof(got)) == 0;
    g_triggerCode.store(same ? 1 : 0, std::memory_order_relaxed);
    Log(same ? "%s: the game's particle spawn found (+0x%X): the breath can be played"
             : "%s: NOT the game's particle spawn at +0x%X (another build?): no breath",
        kName, static_cast<unsigned>(mushinwind::kTriggerAt));
    return same;
}

// No C++ objects here (__try).
bool CallTriggerAt(uintptr_t base, uintptr_t owner, uint64_t effect, const float* position) {
    __try {
        const auto trigger = reinterpret_cast<TriggerAtFn>(base + mushinwind::kTriggerAt);
        trigger(owner, &g_breathTagSlot, effect, position);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's thread: the breath at Jin's mouth, once a gust.
void Breathe(uintptr_t base, const mushinwind::Settings& s, float heading) {
    if (!s.breath) {
        static bool told = false;
        if (!told) {
            told = true;
            Log("%s: wind: no breath (its effect's ID is not known yet: \"breath <hex>\" in "
                "mushin_wind.txt plays one, docs/MUSHIN.md)",
                kName);
        }
        return;
    }
    const uintptr_t jin = Jin(base);
    camera::EyePose eye{};
    if (!jin || !camera::GetEyePose(&eye) || GetTickCount64() - eye.tickMs >= 1000 ||
        !TriggerCode(base)) {
        Log("%s: wind: the breath not played (%s)", kName,
            !jin ? "no Jin" : g_triggerCode.load() == 0 ? "the spawn's bytes differ" : "no eye pose");
        return;
    }
    alignas(16) float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    mushinwind::Mouth(eye.position, heading, s, at);
    const bool ok = CallTriggerAt(base, jin, s.breath, at);
    Log("%s: wind: the breath %llX %s at (%.0f, %.0f, %.0f), %.0f cm in front of the eyes", kName,
        static_cast<unsigned long long>(s.breath), ok ? "played" : "FAILED (an exception)", at[0],
        at[1], at[2], s.mouthForward);
}

// The game's thread: the leaves' ring (mushin_wind.txt "leaves <hex>"), every `leaves every`
// while the gust is strong: kRingPoints of the game's effects round Jin, `radius` away, at the
// swirl's angle, so the ring turns with the wind.
void Leaves(uintptr_t base, const mushinwind::Settings& s, float angle, float weight,
            uint64_t since) {
    if (s.leafCount <= 0 || weight < 0.5f) return;
    if (g_lastLeavesMs && since - g_lastLeavesMs < s.leavesEveryMs) return;
    g_lastLeavesMs = since ? since : 1;
    const uintptr_t jin = Jin(base);
    camera::EyePose eye{};
    if (!jin || !camera::GetEyePose(&eye) || GetTickCount64() - eye.tickMs >= 1000 ||
        !TriggerCode(base)) {
        return;
    }
    int played = 0;
    for (int k = 0; k < mushinwind::kRingPoints; ++k) {
        alignas(16) float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        mushinwind::RingPoint(eye.position, angle, k, s, at);
        const uint64_t id = s.leaves[(g_leafSpawns + k) % s.leafCount];
        if (CallTriggerAt(base, jin, id, at)) ++played;
    }
    if (g_leafSpawns == 0) {
        Log("%s: wind: the leaves' ring: %d of %d effects played %.1f m round Jin (first ID %llX), "
            "every %.2f s while the gust is strong",
            kName, played, mushinwind::kRingPoints, s.radius / 100.0f,
            static_cast<unsigned long long>(s.leaves[0]), s.leavesEveryMs / 1000.0);
    }
    g_leafSpawns += mushinwind::kRingPoints;
}

// The focus's start: the haptic burst, and the gust along the gaze for the game's thread.
void WindBurst(float strength) {
    if (!(strength > 0.0f)) return;
    // A long, strong pulse in both hands.
    xr::CuePulse(strength, static_cast<unsigned>(250.0f + 450.0f * strength));
    const mushinwind::Settings s = WindSettings();
    if (!s.on) {
        Log("%s: effect: wind burst %.2f: the pulse only (mushin_wind.txt \"off\")", kName,
            strength);
        return;
    }
    float heading = 0.0f;
    if (!GustHeading(&heading)) {
        Log("%s: effect: wind burst %.2f: the pulse only (the gaze is not known)", kName, strength);
        return;
    }
    const uint64_t now = GetTickCount64();
    const uint64_t blend = g_lastBlend.load(std::memory_order_relaxed);
    g_gustHeading.store(heading, std::memory_order_relaxed);
    g_gustStrength.store(strength, std::memory_order_relaxed);
    g_breathPending.store(true, std::memory_order_relaxed);
    g_gustStart.store(now, std::memory_order_relaxed);
    Log("%s: effect: WIND from Jin along his gaze (%.0f deg), strength %.2f: the world's wind "
        "speed x%.1f (at least %.1f), gusts x%.1f, up in %.1f s, held %.1f s%s, back to the "
        "game's in %.1f s, %s%s",
        kName, heading * 180.0f / mushinwind::kPi, strength, s.speed, s.least, s.gust,
        s.riseMs / 1000.0, s.holdMs / 1000.0, s.holdWhileOn ? " or while the focus is on" : "",
        s.easeMs / 1000.0, s.swirlMs ? "swirling round Jin" : "no swirl",
        blend && now - blend < 1000 ? ""
                                    : " (the environment's blend not seen: is the steady hook "
                                      "in? Without it the game's wind is not changed)");
}

// Resolve at Jin + `at` (the game's place, or mushin.txt "resolve at"), a float or an int32.
// False if not known: the game's place only when its code matched at the start.
bool ReadResolve(uintptr_t jin, const Settings& s, float* value) {
    if (!jin || !s.resolveAt || (!s.resolveAtGiven && !infiniteresolve::PlaceKnown())) {
        return false;
    }
    if (s.resolveInt) {
        int32_t v = 0;
        if (!ReadValue(jin + s.resolveAt, &v) || v < 0 || v > 1000) return false;
        *value = static_cast<float>(v);
        return true;
    }
    float v = 0.0f;
    if (!ReadValue(jin + s.resolveAt, &v) || !std::isfinite(v) || v < 0.0f || v > 10000.0f) {
        return false;
    }
    *value = v;
    return true;
}

// Written straight to Jin: the game's HUD and the save's copy follow at the game's next change
// of Resolve (its setter, +0x8FB680, is the game thread's; docs/MUSHIN.md "Resolve").
bool SpendResolve(uintptr_t jin, const Settings& s, float amount) {
    float have = 0.0f;
    if (!(amount > 0.0f) || !ReadResolve(jin, s, &have)) {
        return false;
    }
    const float left = have - amount < 0.0f ? 0.0f : have - amount;
    __try {
        if (s.resolveInt) {
            *reinterpret_cast<int32_t*>(jin + s.resolveAt) = static_cast<int32_t>(left + 0.5f);
        } else {
            *reinterpret_cast<float*>(jin + s.resolveAt) = left;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// mushin.txt "resolve probe": what a heal (D-pad down: it spends Resolve) changed in Jin's first
// 0x4000 bytes, kProbeAfterMs later. Floats that fell by 0.5 to 3.5 (a unit or a few) or by 50
// to 300 (a unit in hundredths), and int32s that fell by 1 to 3, are the candidates.
void ProbeResolve(uintptr_t jin, uint64_t now) {
    static uint8_t before[kProbeBytes];
    static uint8_t after[kProbeBytes];
    static uint64_t pressSeen = 0;
    static uint64_t takenAt = 0;
    static uintptr_t takenFrom = 0;
    const uint64_t press = input::LastDpadDownPress();
    if (press && press != pressSeen && jin) {
        // The snapshot from just before the press is gone: the one taken now is the nearest
        // (the heal's spend comes with its animation, a moment after the press).
        pressSeen = press;
        if (ReadBytes(jin, before, sizeof(before))) {
            takenAt = now;
            takenFrom = jin;
            Log("%s: resolve probe: D-pad down (the heal): Jin's 0x%zX bytes kept, compared in "
                "%llu ms", kName, sizeof(before), static_cast<unsigned long long>(kProbeAfterMs));
        }
        return;
    }
    if (!takenAt || now - takenAt < kProbeAfterMs) {
        return;
    }
    takenAt = 0;
    if (jin != takenFrom || !ReadBytes(jin, after, sizeof(after))) {
        Log("%s: resolve probe: Jin changed or could not be read: nothing compared", kName);
        return;
    }
    int found = 0;
    for (size_t at = 0; at + 4 <= sizeof(before) && found < 24; at += 4) {
        float f0 = 0.0f, f1 = 0.0f;
        int32_t i0 = 0, i1 = 0;
        std::memcpy(&f0, before + at, 4);
        std::memcpy(&f1, after + at, 4);
        std::memcpy(&i0, before + at, 4);
        std::memcpy(&i1, after + at, 4);
        const float fell = f0 - f1;
        const bool asFloat = std::isfinite(f0) && std::isfinite(f1) && f0 > 0.0f && f0 < 10000.0f &&
                             ((fell >= 0.5f && fell <= 3.5f) || (fell >= 50.0f && fell <= 300.0f));
        const bool asInt = i0 > 0 && i0 <= 100 && i0 - i1 >= 1 && i0 - i1 <= 3 && i1 >= 0;
        if (asFloat || asInt) {
            ++found;
            Log("%s: resolve probe: Jin +0x%zX fell: float %.3f -> %.3f, int %d -> %d (try "
                "\"resolve at %zX%s\" in mushin.txt)",
                kName, at, f0, f1, i0, i1, at, asInt && !asFloat ? " resolve int" : "");
        }
    }
    Log("%s: resolve probe: %d candidate(s) in Jin's first 0x%zX bytes after the heal", kName,
        found, sizeof(before));
}

}  // namespace

void SkillGust(float strength) { WindBurst(strength); }

std::atomic<bool> g_unlocked{false};

void SetUnlocked(bool unlocked) { g_unlocked.store(unlocked, std::memory_order_relaxed); }

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        // Resolve shown in real time (ResolveHud.h): `resolve_hud on|off|game|pips`.
        bool bad = false;
        const resolvehud::Mode mode = resolvehud::ParseMode(text, &bad);
        infiniteresolve::SetHudMode(static_cast<uint8_t>(mode), bad);
    }
    Settings was;
    {
        std::lock_guard lock(g_settingsLock);
        was = g_settings;
        g_settings = s;
    }
    g_damage.store(s.damage, std::memory_order_relaxed);
    g_tag.store(s.tag, std::memory_order_relaxed);
    g_dash.store(s.dash, std::memory_order_relaxed);
    g_dive.store(s.strike == StrikeMove::Dive, std::memory_order_relaxed);
    g_strikeMove.store(static_cast<int>(s.strike), std::memory_order_relaxed);
    g_diveKey.store(s.diveKey, std::memory_order_relaxed);
    g_jinShare.store(s.on ? s.jin : 0.0f, std::memory_order_relaxed);
    g_wind.store(s.wind, std::memory_order_relaxed);
    g_windTrail.store(s.windTrail, std::memory_order_relaxed);
    g_lightning.store(s.lightning, std::memory_order_relaxed);
    g_lightningEvery.store(s.lightningEvery, std::memory_order_relaxed);
    g_moveGrip.store(s.move.grip, std::memory_order_relaxed);
    g_moveTurn.store(s.move.turn, std::memory_order_relaxed);
    g_moveStop.store(s.move.stop, std::memory_order_relaxed);
    g_moveTop.store(s.move.top, std::memory_order_relaxed);
    g_speed.store(s.speed, std::memory_order_relaxed);
    if (s.on && (was.on != s.on || was.drain != s.drain || was.swing != s.swing ||
                 was.swingRate != s.swingRate || was.resolve != s.resolve)) {
        if (s.drain > 0.0f) {
            char rate[80] = "";
            if (s.swingRate > 0.0f) {
                std::snprintf(rate, sizeof(rate),
                              ", and each draw-cut drains %.1f%% faster (swing_rate)", s.swingRate);
            }
            Log("%s: mushin.txt: Resolve: %.1f needed to begin, then 1 drained per %.1f real s "
                "(drain) and %.2f more per draw-cut (swing)%s; it ends when Resolve runs out "
                "(nothing is spent with infinite_resolve.txt)",
                kName, s.resolve, s.drain, s.swing, rate);
        } else {
            Log("%s: mushin.txt: Resolve: %.1f at the start (drain 0: no drain), %.2f more per "
                "draw-cut (swing)",
                kName, s.resolve, s.swing);
        }
    }
    if (s.on && (was.on != s.on || was.speed != s.speed)) {
        Log("%s: mushin.txt: speed x%.2f: %s", kName, s.speed,
            s.speed > mushinspeed::kSpeedLeast
                ? "in the focus his ground run is this times the game's sprint (a run lifted to "
                  "the sprint first); jumps, dodges, rolls, falls, climbs, pairs, the game's moves "
                  "and the strike dash left as they are; back at once as it ends"
                : "off (his run as the game makes it)");
    }
    mushinloco::SetWanted(s.on && s.loco == mushinloco::Mode::Native);
    if (s.on && (was.on != s.on || was.loco != s.loco)) {
        Log("%s: mushin.txt: locomotion %s: %s", kName, mushinloco::ModeName(s.loco),
            s.loco == mushinloco::Mode::Native
                ? "in the focus Jin's whole walk/run runs on his own clock (the walk/run skill's "
                  "steer, clip and input dt reads and the move solve), as a normal-speed Jin; the "
                  "grip, turn, stop, top and momentum are not used; the combat pace as outside "
                  "the focus (\"locomotion layered\" brings the old path back)"
                : "the move solve on his clock with the grip, turn, stop, top and momentum on "
                  "top (\"locomotion native\" puts his whole walk/run on his clock instead)");
    }
    if (g_hiltEscape.exchange(s.hiltEscape, std::memory_order_relaxed) != s.hiltEscape ||
        was.on != s.on) {
        Log("%s: mushin.txt: the hilt: %s", kName,
            s.hiltEscape ? "both hands on it for a second draw it (hilt escape)"
                         : "a hand may rest on it as long as the player likes; only a pull "
                           "draws (\"hilt escape\" brings the one-second escape draw back)");
    }
    if (s.on && (was.on != s.on || was.settleMs != s.settleMs || was.move.grip != s.move.grip || was.move.turn != s.move.turn ||
                 was.move.stop != s.move.stop || was.move.top != s.move.top)) {
        Log("%s: mushin.txt: the chain: after each strike %.1f s of settle (settle), then a new "
            "slice dashes to the one he looks at (%.0f deg, %.1f m)",
            kName, s.settleMs / 1000.0, kGazeConeDeg, s.reach / 100.0f);
        Log("%s: mushin.txt: footing in the focus: grip x%.1f (the walk/run's acceleration "
            "limit), turns x%.1f, the stop %.2f s once the stick is let go (0: the game's "
            "slide), top speed %.0f cm/s (grip, turn, stop, top)",
            kName, s.move.grip, s.move.turn, s.move.stop, s.move.top);
    }
    if (was.on != s.on || was.jin != s.jin || was.wind != s.wind || was.windTrail != s.windTrail ||
        was.lightning != s.lightning || was.lightningEvery != s.lightningEvery ||
        (s.on && (was.slow != s.slow || was.timeMs != s.timeMs || was.cooldownMs != s.cooldownMs ||
                  was.damage != s.damage || was.resolve != s.resolve ||
                  was.resolveAt != s.resolveAt || was.resolveAtGiven != s.resolveAtGiven ||
                  was.resolveInt != s.resolveInt ||
                  was.resolveProbe != s.resolveProbe || was.reach != s.reach ||
                  was.reachFirst != s.reachFirst ||
                  was.dash != s.dash || was.tag != s.tag || was.strike != s.strike ||
                  was.diveKey != s.diveKey))) {
        char resolve[96];
        if (s.resolveAt && (s.resolveAtGiven || infiniteresolve::PlaceKnown())) {
            std::snprintf(resolve, sizeof(resolve), "%.1f Resolve (Jin +0x%X, %s%s)", s.resolve,
                          s.resolveAt, s.resolveInt ? "int" : "float",
                          s.resolveAtGiven ? ", mushin.txt's" : "");
        } else {
            std::snprintf(resolve, sizeof(resolve),
                          "free (Resolve not known on this build: \"resolve at <hex>\" sets it)");
        }
        char toggleText[64];
        if (s.toggle) {
            std::snprintf(toggleText, sizeof(toggleText), "until the stance again (a toggle)");
        } else {
            std::snprintf(toggleText, sizeof(toggleText), "for %.1f s (timer)", s.timeMs / 1000.0);
        }
        Log("%s: mushin.txt: %s; the stance (a weapon held, the other hand a fist or on the "
            "handle, both at the ribs, the thumbs on the rests) slows the world x%.2f %s, cooldown %.1f s, costs %s; the strike "
            "%s, %.1f times the weapon's, reach %.1f m (the first dash %.1f m)%s%s; Jin escapes %.0f%% of the slowdown "
            "(jin); wind burst %.2f, trailing behind him %.2f; lightning %.2f on every %d. dash strike",
            kName, s.on ? "ON" : "off", s.slow, toggleText, s.cooldownMs / 1000.0, resolve,
            s.dash ? "dashes to the nearest enemy in front" : "is the player's own hit (nodash)",
            s.damage, s.reach / 100.0f, s.reachFirst / 100.0f, s.tag ? ", an extra tag on its hit" : "",
            s.resolveProbe ? "; the Resolve probe logs each heal (D-pad down)" : "",
            s.jin * 100.0f, s.wind, s.windTrail, s.lightning, s.lightningEvery);
        if (s.on && s.strike == StrikeMove::Own) {
            Log("%s: mushin.txt: the strike is %s: %s; no game animation takes Jin's body in the "
                "focus (no game move, finisher or paired reaction; strike dive|x brings the "
                "game's move back)",
                kName, StrikeMoveName(s.strike),
                s.dash ? "the mod pulls Jin to him and hits as he arrives"
                       : "the blade's own hit (nodash)");
        } else if (s.on && s.dash) {
            Log("%s: mushin.txt: the strike's move is %s%s (strike own|dive|x; the dive asks "
                "%016llX, reason %d (by its key) then %d (the perfect dodge's), and Jin's move "
                "%016llX should start; X if the game does not start it)",
                kName, StrikeMoveName(s.strike), s.diveKey != kDiveAsk ? ", its key from dive key" : "",
                static_cast<unsigned long long>(s.diveKey), kDiveReason, kDiveReasonDodge,
                static_cast<unsigned long long>(kDiveMove));
        }
    }
}

void SetWindSettings(bool exists, const std::string& text) {
    const mushinwind::Settings s = mushinwind::Parse(exists, text);
    mushinwind::Settings was;
    static bool logged = false;
    {
        std::lock_guard lock(g_windLock);
        was = g_windSettings;
        g_windSettings = s;
    }
    if (logged && mushinwind::Same(was, s)) {
        return;
    }
    logged = true;
    if (!s.on) {
        Log("%s: mushin_wind.txt: off: the focus's start does not change the game's wind", kName);
        return;
    }
    Log("%s: mushin_wind.txt%s: the focus's start blows the world's wind along Jin's gaze: speed "
        "x%.1f (at least %.1f), gusts x%.1f, up %.1f s, held %.1f s%s, eased back %.1f s; breath "
        "%s",
        kName, exists ? "" : " (none: the defaults)", s.speed, s.least, s.gust, s.riseMs / 1000.0,
        s.holdMs / 1000.0, s.holdWhileOn ? " or while the focus is on" : "",
        s.easeMs / 1000.0, s.breath ? "an effect ID is set" : "none (no ID)");
    Log("%s: mushin_wind.txt: the swirl %s; the leaves' ring %s (%d IDs), %.1f m round Jin, %.1f "
        "m below the eyes, every %.2f s",
        kName, s.swirlMs ? "on" : "off (\"swirl 0\")",
        s.leafCount ? "on" : "off (no \"leaves <hex>\")", s.leafCount, s.radius / 100.0f,
        s.ringDown / 100.0f, s.leavesEveryMs / 1000.0);
    if (s.swirlMs) {
        Log("%s: mushin_wind.txt: the wind turns round Jin once every %.2f s", kName,
            s.swirlMs / 1000.0);
    }
}

// The game's thread (ApplyWind): the wake's blend this frame, from Jin's travel; 0 outside the
// focus or standing. Eased over kTrailSmoothMs both ways, so the wind never jumps.
float WakeBlend(uintptr_t base, uint64_t now) {
    Wake& w = g_wake;
    const uintptr_t jin = base ? Jin(base) : 0;
    float pos[3] = {};
    const bool have = jin && ReadBytes(jin + movesolve::kPos, pos, sizeof(pos)) &&
                      std::isfinite(pos[0]) && std::isfinite(pos[1]) && std::isfinite(pos[2]);
    float a = 1.0f;  // this frame's share of the smoothing
    if (!have) {
        w.atMs = 0;
        w.vel[0] = w.vel[1] = 0.0f;
    } else {
        const uint64_t dtMs = w.atMs && now > w.atMs ? now - w.atMs : 0;
        if (w.atMs && dtMs == 0) {
            a = 0.0f;  // the same tick: nothing new
        } else if (dtMs > 0 && dtMs < 500) {
            const float dt = dtMs / 1000.0f;
            const float vx = (pos[0] - w.pos[0]) / dt, vy = (pos[1] - w.pos[1]) / dt;
            a = std::fmin(1.0f, dtMs / mushinwind::kTrailSmoothMs);
            if (vx * vx + vy * vy < 3000.0f * 3000.0f) {  // faster is a teleport or a load
                w.vel[0] += (vx - w.vel[0]) * a;
                w.vel[1] += (vy - w.vel[1]) * a;
            }
            std::memcpy(w.pos, pos, sizeof(pos));
            w.atMs = now;
        } else {
            std::memcpy(w.pos, pos, sizeof(pos));
            w.atMs = now;
            w.vel[0] = w.vel[1] = 0.0f;
            a = 0.0f;
        }
    }
    float behind = 0.0f;
    if (mushinwind::TrailHeading(w.vel, &behind)) {
        w.heading = behind;
        w.headingKnown = true;
    }
    const float speed = std::sqrt(w.vel[0] * w.vel[0] + w.vel[1] * w.vel[1]);
    const float target = Active() && w.headingKnown
                             ? mushinwind::TrailBlend(speed,
                                                      g_windTrail.load(std::memory_order_relaxed))
                             : 0.0f;
    w.blend += (target - w.blend) * a;
    if (w.blend < 1.0e-3f && target == 0.0f) w.blend = 0.0f;
    if (w.blend > 0.05f && (!w.loggedMs || now - w.loggedMs >= 2000)) {
        w.loggedMs = now;
        Log("%s: wind: trailing behind Jin at %.0f cm/s (blend %.2f, toward %.0f deg)", kName,
            speed, w.blend, w.heading * 180.0f / mushinwind::kPi);
    }
    return w.blend;
}

void ApplyWind(uint8_t* set) {
    const uint64_t now = GetTickCount64();
    if (g_lastBlend.exchange(now, std::memory_order_relaxed) == 0) {
        Log("%s: wind: the environment's blend is seen (the set at %p): the world's wind can be "
            "pushed",
            kName, static_cast<void*>(set));
    }
    const uint64_t start = g_gustStart.load(std::memory_order_relaxed);
    if (!start || !set) return;
    const mushinwind::Settings s = WindSettings();
    const float heading = g_gustHeading.load(std::memory_order_relaxed);
    const uint64_t since = now >= start ? now - start : 0;
    if (g_gustFor != start) {
        g_gustFor = start;
        g_gustFocusMs = 0;
        g_lastLeavesMs = 0;
        g_leafSpawns = 0;
    }
    // The hold lasts while the focus is on (a toggled Mushin has no timer): real time, as all
    // of the gust's timing (GetTickCount64), never the game's slowed clock.
    if (s.holdWhileOn && Active()) g_gustFocusMs = since;
    if (!s.on || mushinwind::Over(since, s, g_gustFocusMs)) {
        // Only the starter of this gust clears it (a new focus may have begun meanwhile).
        uint64_t expected = start;
        if (g_gustStart.compare_exchange_strong(expected, 0, std::memory_order_relaxed)) {
            Log("%s: wind: back to the game's own after %.1f s (held %.1f s; the focus was on "
                "until %.1f s; %u leaves spawned)",
                kName, since / 1000.0, mushinwind::HoldMs(s, g_gustFocusMs) / 1000.0,
                g_gustFocusMs / 1000.0, g_leafSpawns);
        }
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (g_breathPending.exchange(false, std::memory_order_relaxed)) {
        Breathe(base, s, heading);
    }
    static uint64_t loggedFor = 0;
    if (!steady::EntryIs(set, mushinwind::kWindDirection, steady::Vector) ||
        !steady::EntryIs(set, mushinwind::kWindSpeed, steady::Float) ||
        !steady::EntryIs(set, mushinwind::kGustAmplitude, steady::Float)) {
        if (loggedFor != start) {
            loggedFor = start;
            Log("%s: wind: the set's wind entries are not as expected (108 a Vector, 109 and 111 "
                "Floats): the game's wind is left alone",
                kName);
        }
        return;
    }
    uint8_t* dirAt = set + mushinwind::kWindDirection * steady::kEntry;
    uint8_t* speedAt = set + mushinwind::kWindSpeed * steady::kEntry;
    uint8_t* gustAt = set + mushinwind::kGustAmplitude * steady::kEntry;
    mushinwind::Wind game;
    std::memcpy(game.dir, dirAt, sizeof(game.dir));
    std::memcpy(&game.speed, speedAt, 4);
    std::memcpy(&game.gust, gustAt, 4);
    if (!mushinwind::Sane(game)) {
        if (loggedFor != start) {
            loggedFor = start;
            Log("%s: wind: the game's wind does not look like one (speed %g, gusts %g): left alone",
                kName, game.speed, game.gust);
        }
        return;
    }
    const float weight = mushinwind::Envelope(since, s, g_gustFocusMs);
    // The swirl: the world's one wind direction turns round Jin from his gaze.
    const float swirlWay = heading + mushinwind::SwirlAngle(since, s);
    // The wake: as he moves in the focus, the way eases to behind his travel.
    const float trailBlend = WakeBlend(base, now);
    const float way = mushinwind::BlendWay(swirlWay, g_wake.heading, trailBlend);
    const float strength = g_gustStrength.load(std::memory_order_relaxed);
    const mushinwind::Wind pushed = s.swirlMs
                                        ? mushinwind::PushSwirl(game, way, weight, strength, s)
                                        : mushinwind::Push(game, way, weight, strength, s);
    const mushinwind::Wind out = mushinwind::Trailed(game, pushed, trailBlend);
    std::memcpy(dirAt, out.dir, sizeof(out.dir));
    std::memcpy(speedAt, &out.speed, 4);
    std::memcpy(gustAt, &out.gust, 4);
    static uint64_t loggedPeak = 0;
    if (loggedFor != start) {
        loggedFor = start;
        Log("%s: wind: the game's wind (%.2f, %.2f, %.2f), speed %.2f, gusts %.2f: pushed toward "
            "%.0f deg",
            kName, game.dir[0], game.dir[1], game.dir[2], game.speed, game.gust,
            heading * 180.0f / mushinwind::kPi);
    }
    if (weight >= 1.0f && loggedPeak != start) {
        loggedPeak = start;
        Log("%s: wind: full: (%.2f, %.2f), speed %.2f, gusts %.2f, %s", kName, out.dir[0],
            out.dir[1], out.speed, out.gust,
            s.swirlMs ? "swirling round Jin" : "no swirl (mushin_wind.txt \"swirl 0\")");
    }
    Leaves(base, s, way, weight, since);
}

void SetGuardCut(bool on) {
    if (g_guardCut.exchange(on, std::memory_order_relaxed) != on) {
        Log("guard cut: real hits %s enemies' guards%s", on ? "CUT THROUGH" : "are stopped by",
            on ? " (no_guard_cut.txt turns it off)" : " (no_guard_cut.txt; still cut in Mushin)");
    }
}

bool GuardCutOn() { return g_guardCut.load(std::memory_order_relaxed); }

void Drive(uintptr_t base, const Hands& hands) {
    static Focus focus;
    static uint64_t loggedNoTarget = 0;
    const uint64_t now = GetTickCount64();
    g_tick.store(now, std::memory_order_relaxed);
    Settings s = Current();
    // Ki (KiGame.h): while on, Mushin's cost to begin and its drain are ki.txt's (keys).
    ki::MushinCosts(&s.resolve, &s.drain, &s.swing);
    const uintptr_t jin = base ? Jin(base) : 0;
    // What Mushin spends: Ki while on (the start a Pay, the drain a Spend), else Resolve.
    // Raiken's focus (Raiken.h) pays its own Ki row.
    const auto take = [&](float amount, bool start, bool raiken) {
        const ki::Ability who = raiken ? ki::Ability::Raiken : ki::Ability::Mushin;
        if (!ki::On()) return SpendResolve(jin, s, amount);
        return start ? ki::Pay(base, who, amount) : ki::Spend(base, who, amount);
    };

    if (s.resolveProbe) {
        ProbeResolve(jin, now);
    }

    // A challenge (ChallengeGame.h, which replaced the scripted standoff) owns the focus slot for
    // its slow beats: no focus of Mushin's while it runs.
    const bool standoff = challenge::Active();

    // Without the hands (the game has his arms: PoseJinArms), L3 keeps its last state, so the
    // hands' return makes no kick edge of a click held through it.
    static bool lastClick = false;
    static float lastStick = 0.0f;
    if (hands.known) {
        lastClick = hands.click;
        lastStick = hands.stickUp;
    }

    FocusInput in;
    in.now = now;
    in.on = s.on && base != 0;
    in.scabbard = hands.scabbard && hands.known;
    in.stored = hands.known && hands.stored;
    in.held = hands.known && hands.held;
    in.bladeInHand = hands.bladeInHand;
    // The draw-cut's speed: the wrist against his body, not in the world, where his running
    // counted (bout 226: "a draw-cut at 594 cm/s" with the hand still, Jin at 618 cm/s).
    in.handSpeed = hands.known ? hands.bodySpeed : 0.0f;
    {
        // A hand resting on the hilt of the sword in its scabbard: said, never a draw.
        static mushinhilt::HiltRest rest;
        const mushinhilt::RestSaid said =
            rest.Update(hands.known && hands.handle && hands.stored, hands.drawing,
                        hands.bodySpeed, now);
        if (said.say && s.on) {
            Log("%s: hilt held %.1f s, no draw (relative speed %.0f cm/s at most)%s", kName,
                said.heldMs / 1000.0, said.most, said.letGo ? ": let go, nothing happens" : "");
        }
    }
    // L3 is the game's sprint (and the koiguchi's, Koiguchi.h), not Mushin's kick (2026-12-18, the
    // owner: "that way sprint gets a dedicated button"): only "kick l3" in mushin.txt asks it.
    in.click = s.l3Kick && lastClick;
    in.stickUp = s.l3Kick ? lastStick : 0.0f;
    // The stance (MushinStance.h): a weapon held, the hands at the ribs, held its time.
    in.stance = TakeStance();
    in.strikeBusy = realhit::MushinStrikeBusy();
    in.cutscene = clockslot::CutsceneNow(now);
    in.menu = clockslot::MenuNow(now);
    in.dead = realhit::JinIsDead() || realhit::JinIsDowned();
    in.standoff = standoff;
    float resolve = 0.0f;
    // In a standoff the kick is free (its own path); elsewhere it costs Ki (KiGame.h; nothing
    // with ki.txt `free`), or with ki.txt `off` Resolve when known, and nothing while
    // infinite_resolve.txt keeps Resolve full.
    const bool infinite = ki::Free();
    in.resolveKnown = !standoff && !infinite &&
                      (ki::On() ? ki::Read(base, &resolve) : ReadResolve(jin, s, &resolve));
    in.unlocked = g_unlocked.load(std::memory_order_relaxed);
    in.resolve = resolve;
    in.struck = g_struck.exchange(false, std::memory_order_relaxed);
    // Raiken (Raiken.h, RaikenGame.h): the fists' stance begins the same focus, and ends it.
    in.raikenOn = raiken::On() && base != 0;
    in.raikenKick = raiken::TakeStance();
    in.raikenCost = raiken::Cost();
    in.weaponInHand = hands.known && (hands.held || hands.bladeInHand);
    g_kickCounts.store(s.l3Kick && focus.kickWouldCount(in), std::memory_order_relaxed);
    const FocusOutput out = focus.Update(in, s);
    const char* const name = out.raiken ? raiken::kName : kName;
    if (out.raikenBusy) {
        xr::CuePulse(0.25f, 60);  // a light buzz: Mushin's own focus runs
        Log("%s: the stance while %s's own focus runs: nothing (kick it off first)", raiken::kName,
            kName);
    }

    if (out.started && out.raiken) {
        {
            std::lock_guard lock(g_struckLock);
            g_struckList.Clear();
        }
        g_firstDashDone = false;
        const bool spent = out.spend > 0.0f && take(out.spend, true, true);
        g_spent = spent ? out.spend : 0.0f;
        g_resolveAtStart = resolve;
        g_raiken.store(true, std::memory_order_relaxed);
        raiken::NoteBegin();
        xr::CuePulse(1.0f, 220);  // deep, both hands
        char cost[80] = "free (Ki not known)";
        if (infinite) {
            std::snprintf(cost, sizeof(cost), "free (%s)", ki::On() ? "ki.txt free" : "infinite_resolve.txt");
        } else if (spent) {
            std::snprintf(cost, sizeof(cost), "%.1f %s spent (%.1f -> %.1f)", out.spend, ki::Unit(),
                          resolve, resolve - out.spend < 0.0f ? 0.0f : resolve - out.spend);
        } else if (out.spend > 0.0f) {
            std::snprintf(cost, sizeof(cost), "spending %.1f %s FAILED", out.spend, ki::Unit());
        }
        Log("%s: BEGINS by the stance (both fists at the ribs): %s's focus, the world x%.2f, %s; no "
            "draw-cut and no one-hit kill: the fists' own hits, every punch at an enemy dashes Jin "
            "into him. \"%s\"",
            raiken::kName, kName, s.slow, cost, raiken::kLore);
        gamesound::PlayFocusStart();
        if (s.strike == StrikeMove::Own) {
            if (const unsigned long long held = input::LeftShoulderHoldLeft(); held > 0) {
                directblock::Held().End();
                input::ReleaseThenHoldLeftShoulder(40, 0, false, input::PressWho::Mushin);
                Log("%s: the mod's LB for the game let go (%llu ms of its hold were left)", raiken::kName, held);
            }
        }
        WindBurst(g_wind.load(std::memory_order_relaxed));
        StormBegin();
    }
    if (out.started && !out.raiken) {
        g_raiken.store(false, std::memory_order_relaxed);
        {
            std::lock_guard lock(g_struckLock);
            g_struckList.Clear();  // a new focus: anyone may be struck
        }
        g_firstDashDone = false;  // its first dash closes the distance (reach first)
        // The kick pushes the hilt up (the koiguchi); the stance holds the weapon already.
        if (!out.byStance) g_push.store(true, std::memory_order_relaxed);
        const bool spent = out.spend > 0.0f && take(out.spend, true, false);
        g_spent = spent ? out.spend : 0.0f;
        g_resolveAtStart = resolve;
        xr::CuePulse(1.0f, 220);  // deep, both hands
        char cost[80] = "free (Resolve not known)";
        if (standoff) {
            std::snprintf(cost, sizeof(cost), "free (a standoff)");
        } else if (infinite) {
            std::snprintf(cost, sizeof(cost), "free (%s)",
                          ki::On() ? "ki.txt free" : "infinite_resolve.txt");
        } else if (spent) {
            std::snprintf(cost, sizeof(cost), "%.1f %s spent (%.1f -> %.1f)", out.spend,
                          ki::Unit(), resolve,
                          resolve - out.spend < 0.0f ? 0.0f : resolve - out.spend);
        } else if (in.resolveKnown && s.drain > 0.0f) {
            std::snprintf(cost, sizeof(cost),
                          "%s %.1f draining (1 per %.1f s, %.2f per draw-cut)", ki::Unit(),
                          resolve, s.drain, s.swing);
        } else if (out.spend > 0.0f) {
            std::snprintf(cost, sizeof(cost), "spending %.1f Resolve FAILED", out.spend);
        } else if (!(s.resolve > 0.0f)) {
            std::snprintf(cost, sizeof(cost), "free (resolve 0)");
        } else if (s.resolveAt) {
            std::snprintf(cost, sizeof(cost), "free (Resolve %.1f could not be read)", resolve);
        }
        Log("%s: BEGINS by %s: the world x%.2f for %.1f s (the focus slot), %s; draw and cut: "
            "the strike%s",
            kName,
            out.byStance ? "the stance (a weapon held, the hands at the ribs)"
                         : (out.byStick ? "the left stick pushed up" : "L3 (kick l3)"),
            s.slow, s.timeMs / 1000.0,
            cost, s.dash ? " dashes to the nearest enemy in front" : "");
        gamesound::PlayFocusStart();  // the perfect parry's slowed sound (GameSound.h)
        // No game animation in the focus (Mushin.h, the owner after bout 220): a block of the
        // mod's that still holds LB for the game (BlockHit.cpp Press, 1.6 s) would make an
        // enemy's attack the game's block, its paired reaction on Jin. Let go of it now; in the
        // focus the blade's blocks are the mod's own (no LB).
        if (s.strike == StrikeMove::Own) {
            if (const unsigned long long held = input::LeftShoulderHoldLeft(); held > 0) {
                // The pad's LB, and a guard the mod asked by key (DirectBlock.h): both let go,
                // so the game sees LB up.
                const bool asked = directblock::Held().Holding(GetTickCount64());
                directblock::Held().End();
                input::ReleaseThenHoldLeftShoulder(40, 0, false, input::PressWho::Mushin);
                Log("%s: the mod's %s for the game let go (%llu ms of its hold were left): no "
                    "game block (a paired animation) takes Jin's body in the focus",
                    kName, asked ? "guard asked by key" : "LB", held);
            }
        }
        WindBurst(g_wind.load(std::memory_order_relaxed));  // the effects' start
        StormBegin();  // the sky closes (MushinStorm.h, the owner 2026-12-06)
    }
    // The drain (Mushin.h ResolveDrain): taken as the focus runs, in kSpendStep steps.
    if (!out.started && out.spend > 0.0f) {
        if (take(out.spend, false, false)) {
            g_spent += out.spend;
        } else {
            static uint64_t loggedFail = 0;
            if (now - loggedFail >= 1000) {
                loggedFail = now;
                Log("%s: the drain: spending %.1f Resolve FAILED (Resolve %.1f)", kName,
                    out.spend, resolve);
            }
        }
    }
    if (out.refused != Refuse::None) {
        // Never silent (Ki.h): a cost or a cooldown has its own feel and the banner.
        const ki::Ability who = out.raiken ? ki::Ability::Raiken : ki::Ability::Mushin;
        const float need = out.raiken ? in.raikenCost : s.resolve;
        if (out.refused == Refuse::Resolve) {
            ki::Refuse(who, ki::Refusal::NotEnough, resolve, need);
        } else if (out.refused == Refuse::Cooldown) {
            ki::Refuse(who, ki::Refusal::Cooldown, resolve, need, out.cooldownLeft);
        } else {
            xr::CuePulse(0.25f, 60);  // a light buzz: not now
        }
        if (out.refused == Refuse::Cooldown) {
            Log("%s: the %s refused: %s (%.1f s left)", name,
                out.raiken || out.byStance ? "stance" : "kick",
                RefuseName(out.refused), out.cooldownLeft / 1000.0);
        } else {
            Log("%s: the %s refused: %s (%.1f of %.1f, Jin +0x%X)", name,
                out.raiken || out.byStance ? "stance" : "kick", RefuseName(out.refused), resolve, need,
                s.resolveAt);
        }
    }
    if (out.settleRefused && s.dash) {
        // The settle (Mushin.h kSettleDefaultMs): said at most twice a second.
        static uint64_t loggedSettle = 0;
        if (now - loggedSettle >= 500) {
            loggedSettle = now;
            if (out.followThrough) {
                Log("%s: settle: dash refused (the last swing's follow-through: the hand at %.0f "
                    "cm/s has not come to rest under %.0f yet)",
                    kName, hands.bodySpeed, kRestHand);
            } else {
                Log("%s: settle: dash refused (%llu ms left; the hand at %.0f cm/s: the blade's "
                    "own hit only)",
                    kName, static_cast<unsigned long long>(out.settleLeft), hands.bodySpeed);
            }
        }
    }
    if (out.drawCut && s.dash && !realhit::Finishing()) {
        // The draw-cut: the nearest enemy in front within reach is the dash's target. The camera
        // update takes it (realhit), aims X at him and hands Jin to the game's move.
        // Every enemy near, aware of Jin or not (debugtools::AllFoesNear, AllFoes.h): bout 156's
        // archers and brute were not in the census, and every draw-cut found nobody.
        static debugtools::NearFoe listed[kMostFoes];
        static Foe foes[kMostFoes];
        static uintptr_t who[kMostFoes];
        debugtools::FoeCount counted;
        // The first dash of a focus closes the distance (reach first, 20 m); later ones `reach`.
        const bool first = !g_firstDashDone;
        const float longest = first && s.reachFirst > s.reach ? s.reachFirst : s.reach;
        const int listedCount = debugtools::AllFoesNear(
            listed, kMostFoes, std::fmax(allfoes::kDefaultRadius, longest + mushin::kGroupCm),
            &counted);
        int n = 0, gone = 0;
        for (int i = 0; i < listedCount; ++i) {
            if (!allfoes::Dashable(listed[i].dz)) continue;  // a tower's archer: no dash on the flat
            // Never a dead or dying one (bout 212: the chain dashed to a dead enemy): alive and
            // up as he is read now, not as the world's list had him.
            if (!realhit::StrikableNow(listed[i].who)) {
                ++gone;
                continue;
            }
            foes[n].dx = listed[i].dx;
            foes[n].dy = listed[i].dy;
            who[n++] = listed[i].who;
        }
        float gaze = 0.0f;
        const bool gazeKnown = realhit::Gaze(&gaze);
        float apart = 0.0f;
        int skipped = 0;
        DashPlan plan;
        {
            std::lock_guard lock(g_struckLock);
            plan = PlanDash(foes, who, n, g_struckList, gazeKnown, gaze, s.reach, s.reachFirst,
                            first, &skipped);
        }
        const int pick = plan.pick;
        apart = plan.apart;
        if (pick >= 0 && who[pick]) {
            if (g_dashTarget.load(std::memory_order_relaxed) == 0) {
                g_dashStop.store(plan.kind == DashKind::Short ? plan.stopAt : 0.0f,
                                 std::memory_order_relaxed);
                g_dashTarget.store(who[pick], std::memory_order_relaxed);
                g_firstDashDone = true;
                if (first) {
                    Log("%s: the first dash (reach first %.1f m, later %.1f m): %s, %.1f m away; "
                        "%d other(s) within %.1f m of him%s",
                        kName, s.reachFirst / 100.0f, s.reach / 100.0f, DashKindName(plan.kind),
                        apart / 100.0f, plan.crowd, kGroupCm / 100.0f,
                        plan.kind == DashKind::Edge
                            ? " (the nearest in front was further, past him)"
                            : plan.kind == DashKind::Short ? ": he is beyond reach in a group"
                                                           : "");
                } else if (plan.byGaze) {
                    Log("%s: next target by gaze (%.0f deg off, %.1f m)", kName, plan.gazeOff,
                        apart / 100.0f);
                } else {
                    Log("%s: next target: fallback nearest in front (no one within %.0f deg of the "
                        "gaze and %.1f m), %.1f m",
                        kName, kGazeConeDeg, s.reach / 100.0f, apart / 100.0f);
                }
                Log("%s: DRAW-CUT at %.0f cm/s against his body (%.0f in the world): the dash "
                    "strike on %llX, %.1f m away (%d near, %d "
                    "for a dash: %d aware, %d unaware; %d in the world; %d dead or down, %d "
                    "struck already: left out; %s)",
                    kName, hands.bodySpeed, hands.handSpeed,
                    static_cast<unsigned long long>(who[pick]),
                    apart / 100.0f, counted.listed, n, counted.aware, counted.unaware,
                    counted.world, gone, skipped,
                    gazeKnown ? "in front of the head" : "the gaze not known");
            }
        } else if (now - loggedNoTarget >= 1000) {
            loggedNoTarget = now;
            Log("%s: a draw-cut at %.0f cm/s against his body (%.0f in the world), but no enemy "
                "within %.1f m in front (%d near, %d "
                "for a dash: %d aware, %d unaware; %d in the world, %d in the census; %d dead or "
                "down, %d struck already%s): the blade's own hit is the strike when it lands",
                kName, hands.bodySpeed, hands.handSpeed, longest / 100.0f, counted.listed, n,
                counted.aware,
                counted.unaware, counted.world, counted.roster, gone, skipped,
                counted.hooked ? "" : "; the world's hooks are not in");
        }
    }
    if (out.rearmed) {
        Log("%s: the strike is ready again (the chain): the next draw-cut dashes to the next enemy", kName);
        xr::TickPulse(0.2f);
    }
    if (out.ended != End::None) {
        xr::TickPulse(0.35f);  // a light tick
        gamesound::PlayFocusEnd();
        g_dashTarget.store(0, std::memory_order_relaxed);
        // The game's weather back: at once when the world is taken away (MushinStormGame.h).
        StormEnd(out.ended == End::Cutscene || out.ended == End::Menu ||
                 out.ended == End::Death || out.ended == End::Off || out.ended == End::Standoff);
        if (out.raiken) {
            g_raiken.store(false, std::memory_order_relaxed);
            raiken::NoteEnd();
        }
        Log("%s: ENDS (%s) after %.1f s: time restored; next in %.1f s", name,
            EndName(out.ended), (now - focus.startedAt()) / 1000.0, s.cooldownMs / 1000.0);
        const ResolveDrain& d = focus.drain();
        const double total = d.byTime() + d.bySwings();
        char paid[96];
        if (g_spent > 0.0f && in.resolveKnown) {
            std::snprintf(paid, sizeof(paid), "%.1f spent (Resolve %.1f -> %.1f)", g_spent,
                          g_resolveAtStart, resolve - out.spend < 0.0f ? 0.0f : resolve - out.spend);
        } else if (g_spent > 0.0f) {
            std::snprintf(paid, sizeof(paid), "%.1f spent (Resolve %.1f at the start)", g_spent,
                          g_resolveAtStart);
        } else if (infinite) {
            std::snprintf(paid, sizeof(paid), "nothing spent (%s)",
                          ki::On() ? "ki.txt free" : "infinite_resolve.txt");
        } else if (standoff) {
            std::snprintf(paid, sizeof(paid), "nothing spent (a standoff)");
        } else {
            std::snprintf(paid, sizeof(paid), "nothing spent (Resolve not known)");
        }
        Log("%s: Resolve: %.1f s and %d draw-cut(s): %.2f by time (1 per %.1f s%s) + %.2f by "
            "draw-cuts (%.2f each) = %.2f; %s",
            kName, d.timeMs() / 1000.0, d.swings(), d.byTime(), s.drain,
            s.swingRate > 0.0f ? ", faster per draw-cut" : "", d.bySwings(), s.swing, total,
            paid);
    }
    g_active.store(focus.active(), std::memory_order_relaxed);
    g_armed.store(focus.strikeArmed(), std::memory_order_relaxed);
    {
        // Jin's moves in the focus: at his own speed while the game's dilation keeps him there
        // ("jin" in mushin.txt, the jin layer), else slowed with the world.
        const bool dilated = g_dilationCode.load(std::memory_order_relaxed) == 1 &&
                             LayerReal(mushinlayers::kJin);
        g_stretch.store(focus.active() ? MoveStretch(s.slow, dilated ? s.jin : 0.0f) : 1.0f,
                        std::memory_order_relaxed);
    }
    clockslot::WantFocus(Owner::Mushin, out.scale);
}

bool ReadJinResolve(uintptr_t base, float* value) {
    const uintptr_t jin = base ? Jin(base) : 0;
    return ReadResolve(jin, Current(), value);
}

bool SpendJinResolve(uintptr_t base, float amount) {
    const uintptr_t jin = base ? Jin(base) : 0;
    return SpendResolve(jin, Current(), amount);
}

bool TakeKickPush() { return g_push.exchange(false, std::memory_order_relaxed); }

bool UpdateStance(mushinstance::PoseInput in, bool* heldOff) {
    static mushinstance::Stance stance;
    static mushinstance::Settings told;
    static bool toldL3 = false, toldOnce = false;
    const Settings s = Current();
    mushinstance::Settings st = s.stance;
    st.on = st.on && s.on;
    if (!toldOnce || st != told || s.l3Kick != toldL3) {
        toldOnce = true;
        told = st;
        toldL3 = s.l3Kick;
        Log("%s: the stance %s: a weapon held, the other hand a closed fist (or on the handle, or a "
            "second weapon), both at the ribs (raiken.txt's ranges), the thumbs on the rests; held "
            "%.1f s to begin, %.1f s to end; upright %s%.0f deg; the L3 kick %s",
            kName, st.on ? "ON" : "OFF (mushin.txt)", st.holdMs / 1000.0, st.endMs / 1000.0,
            st.upright > 0.0f ? "within " : "not asked, ", st.upright,
            s.l3Kick ? "ON too (kick l3)" : "OFF: L3 is the sprint's and the koiguchi's");
    }
    const raiken::Settings r = raiken::Current();
    in.forward = r.forward;
    in.side = r.side;
    in.below = r.below;
    in.scale = raiken::Scale();
    in.active = Active() && !g_raiken.load(std::memory_order_relaxed);
    const mushinstance::StanceOut out = stance.Update(st, in);
    const mushinstance::Result& res = out.result;
    if (heldOff) *heldOff = res.miss == mushinstance::Miss::Guard;
    const auto places = [&](char* text, size_t size) {
        std::snprintf(text, size,
                      "left %.0f ahead, %.0f out, %.0f below; right %.0f, %.0f, %.0f cm; %.0f cm "
                      "apart; the weapon hand (%s) %.0f deg from upright; thumb rests %d/%d; grips "
                      "%.2f/%.2f, triggers %.2f/%.2f; x%.2f for the height",
                      res.place[0].forward, res.place[0].side, res.place[0].below,
                      res.place[1].forward, res.place[1].side, res.place[1].below, res.apart,
                      res.main == 0 ? "left" : "right", res.tilt, in.rest[0], in.rest[1],
                      in.grip[0], in.grip[1], in.trigger[0], in.trigger[1], in.scale);
    };
    char text[320];
    if (out.began) {
        places(text, sizeof(text));
        Log("%s: the stance TAKEN (%s; %s): holding %.1f s %s", kName,
            mushinstance::FormName(res.form), text, (in.active ? st.endMs : st.holdMs) / 1000.0,
            in.active ? "to end Mushin" : "to begin");
    } else if (out.dropped && out.heldMs >= 100) {
        Log("%s: the stance let go after %.2f s (%s): nothing", kName, out.heldMs / 1000.0,
            mushinstance::MissName(res.miss));
    }
    if (out.tryLog) {
        places(text, sizeof(text));
        Log("%s: the stance tried, not taken: %s (%s; %s)", kName, mushinstance::MissName(res.miss),
            mushinstance::FormName(res.form), text);
    }
    if (out.fire) {
        g_stanceAt.store(in.now ? in.now : 1, std::memory_order_relaxed);
        Log("%s: the stance HELD %.2f s: %s", kName, out.heldMs / 1000.0,
            in.active ? "Mushin ends" : "Mushin begins (its cost)");
    }
    return out.holding;
}

bool TakeStance() {
    const uint64_t at = g_stanceAt.exchange(0, std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStanceFreshMs;
}

bool KickTakesL3() { return g_kickCounts.load(std::memory_order_relaxed) && Fresh(); }

bool Active() { return g_active.load(std::memory_order_relaxed) && Fresh(); }

bool RaikenOn() { return Active() && g_raiken.load(std::memory_order_relaxed); }

float Damage() { return g_damage.load(std::memory_order_relaxed); }

uint64_t StrikeTag() { return g_tag.load(std::memory_order_relaxed); }

bool DashOn() { return g_dash.load(std::memory_order_relaxed); }

bool StrikeArmed() { return g_armed.load(std::memory_order_relaxed) && Fresh(); }

StrikeMove StrikeMoveNow() {
    return static_cast<StrikeMove>(g_strikeMove.load(std::memory_order_relaxed));
}

void NoteStrike(uintptr_t target, bool toGame) {
    g_armed.store(false, std::memory_order_relaxed);
    g_struck.store(true, std::memory_order_relaxed);
    g_dashTarget.store(0, std::memory_order_relaxed);
    Log("%s: the strike %s on %llX: time stays slowed until it is over", kName,
        toGame ? "goes to the game" : "is the mod's own", static_cast<unsigned long long>(target));
}

bool DiveOn() { return g_dive.load(std::memory_order_relaxed); }

uint64_t DiveKey() { return g_diveKey.load(std::memory_order_relaxed); }

float MoveStretchNow() { return Active() ? g_stretch.load(std::memory_order_relaxed) : 1.0f; }

bool HiltEscapeDraw() { return g_hiltEscape.load(std::memory_order_relaxed); }

float SpeedNow() { return Active() ? g_speed.load(std::memory_order_relaxed) : 1.0f; }

mushingrip::Tuning MoveTuningNow() {
    mushingrip::Tuning t;
    // Native locomotion (MushinLoco.h): none of the layers; the game's own footing on his clock.
    if (mushinloco::Native()) {
        const mushinloco::Layers n = mushinloco::Effective(true, mushinloco::Layers{});
        t.grip = n.grip;
        t.turn = n.turn;
        t.stop = n.stop;
        t.top = n.top;
        return t;
    }
    t.grip = g_moveGrip.load(std::memory_order_relaxed);
    t.turn = g_moveTurn.load(std::memory_order_relaxed);
    t.stop = g_moveStop.load(std::memory_order_relaxed);
    t.top = g_moveTop.load(std::memory_order_relaxed);
    return t;
}

void FootingStep(float step[2], float dt, float stick, bool on, bool footing) {
    static mushingrip::Brake brake;
    // Once a second while he moves in the focus (the move hook's thread only).
    static uint64_t lastLog = 0;
    static uint32_t updates = 0, held = 0, stops0 = 0, braked0 = 0, solves0 = 0, turns0 = 0;
    static float distance = 0.0f, time = 0.0f, most = 0.0f;
    const uint64_t now = GetTickCount64();
    if (!on) {
        brake.Reset();
        updates = held = 0;
        distance = time = most = 0.0f;
        lastLog = 0;
        return;
    }
    const mushingrip::Tuning t = MoveTuningNow();
    const mushingrip::StepDone d = mushingrip::Step(&brake, step, dt, stick, footing, t);
    if (lastLog == 0) {
        float a = 0.0f, b = 0.0f;
        movesolve::GripSeen(&a, &b, &solves0, &turns0);
        stops0 = brake.stops();
        braked0 = brake.braked();
        lastLog = now;
    }
    ++updates;
    held += d.top < 1.0f ? 1 : 0;
    if (dt > 0.0f && dt <= 0.25f && std::isfinite(d.speed)) {
        distance += d.speed * dt;
        time += dt;
        most = std::fmax(most, d.speed);
    }
    if (now - lastLog < 1000) return;
    float accelGame = 0.0f, accelMade = 0.0f;
    uint32_t solves = 0, turns = 0;
    movesolve::GripSeen(&accelGame, &accelMade, &solves, &turns);
    const uint32_t stops = brake.stops() - stops0, braked = brake.braked() - braked0;
    const float average = time > 0.0f ? distance / time : 0.0f;
    if (average >= mushingrip::kStoppedUnder || stops > 0 || braked > 0) {
        char grip[160];
        if (solves != solves0) {
            std::snprintf(grip, sizeof(grip),
                          "the walk/run's acceleration limit %.0f -> %.0f cm/s^2 in %u solves",
                          accelGame, accelMade, solves - solves0);
        } else {
            std::snprintf(grip, sizeof(grip), "no walk/run solve on his clock (the solve off?)");
        }
        Log("%s: move: %.0f cm/s (most %.0f; top %.0f: held in %u of %u updates); stops %u "
            "(braked %u updates, stop %.2f s); grip x%.1f: %s; turns x%.1f in %u",
            kName, average, most, t.top, held, updates, stops, braked, t.stop, t.grip, grip,
            t.turn, turns - turns0);
    }
    updates = held = 0;
    distance = time = most = 0.0f;
    stops0 = brake.stops();
    braked0 = brake.braked();
    solves0 = solves;
    turns0 = turns;
    lastLog = now;
}

void NoteStruck(uintptr_t target, bool kills) {
    if (!kills || !target) return;
    std::lock_guard lock(g_struckLock);
    g_struckList.Add(target);
}

float DashStopShort() { return g_dashStop.load(std::memory_order_relaxed); }

uintptr_t TakeDashTarget() {
    if (!StrikeArmed()) {
        g_dashTarget.store(0, std::memory_order_relaxed);
        return 0;
    }
    return g_dashTarget.exchange(0, std::memory_order_relaxed);
}

void JinTime(float focusScale) {
    static bool held = false;
    static uintptr_t heldJin = 0;
    static int heldId = -1;
    static float heldFactor = 1.0f;
    static uint64_t heldAt = 0;
    static uint64_t loggedFail = 0;
    // The other layers (the wind, ...) take their factor from the same scale, on this thread.
    LayersTime(focusScale);
    // mushin_layers.txt "jin slow": Jin is slowed with the world (no dilation on him).
    const float share =
        LayerReal(mushinlayers::kJin) ? g_jinShare.load(std::memory_order_relaxed) : 0.0f;
    // The momentum (mushin_layers.txt "momentum"): the longer he advances, the faster, his
    // animation with his steps (RoomMove.cpp); in steps of 0.1, as each change re-adds it.
    const float base1 = JinFactor(focusScale, share);
    // Native locomotion (MushinLoco.h): his clock is his real time exactly, no momentum on it.
    const float momentum = base1 > 1.0f && !mushinloco::Native()
                               ? mushinlayers::MomentumStep(JinMomentum())
                               : 1.0f;
    // The move solve (MoveSolveGame.h): his clock, the dilation held on him as this image ends
    // (his real time x the momentum; 1 when none), on every way out of here.
    struct Publish {
        float scale;
        float real;
        ~Publish() {
            movesolve::SetClock(scale, real, held ? heldFactor : 1.0f);
            // Native locomotion's state machine, the same image, the same clock (his real time).
            mushinloco::Frame(scale > 0.0f && scale < 1.0f, real);
        }
    } publish{focusScale, base1};
    float want = base1 * momentum;
    if (want > kJinMostFactor * mushinlayers::kMomentumCapMost) {
        want = kJinMostFactor * mushinlayers::kMomentumCapMost;
    }
    if (!held && !(want > 1.0f)) {
        return;  // the usual frame: nothing slowed, nothing on him
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!DilationCode(base)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    const uintptr_t jin = Jin(base);
    const bool present = held && heldJin == jin && DilationPresent(jin, heldId);
    const JinStep step =
        PlanJin(want, jin, held, heldJin, present, heldFactor, now - heldAt >= kJinRenewMs);
    if (step.forget) {
        Log("%s: Jin's time dilation %d is gone (%s): forgotten", kName, heldId,
            heldJin != jin ? "another Jin: a load" : "the game cleared it");
        held = false;
    }
    const bool wasHeld = held;
    if (step.remove) {
        // Re-added at once (a renewal, or the momentum's step): no "back to x1".
        const bool renewing = step.add;
        if (RemoveDilation(base, heldId) && !renewing) {
            Log("%s: Jin's time back to x1 (the game's dilation %d taken away)", kName, heldId);
        }
        held = false;
    }
    if (step.add) {
        const bool renewing = step.remove && SameFactor(want, heldFactor);
        const float wasFactor = heldFactor;
        const int id = AddDilation(base, jin, want);
        if (id >= 0 && DilationPresent(jin, id)) {
            if (!wasHeld || !step.remove) {
                Log("%s: Jin at real speed: his own time x%.2f against the world's x%.2f (the "
                    "game's time dilation %d on Jin %llX)",
                    kName, want, focusScale, id, static_cast<unsigned long long>(jin));
            } else if (!renewing) {
                Log("%s: Jin's time x%.2f -> x%.2f (momentum x%.1f)", kName, wasFactor, want,
                    momentum);
            }
            held = true;
            heldJin = jin;
            heldId = id;
            heldFactor = want;
            heldAt = now;
        } else if (now - loggedFail >= 2000) {
            loggedFail = now;
            Log("%s: Jin's time dilation could not be added (id %d on Jin %llX): he is slowed "
                "with the world",
                kName, id, static_cast<unsigned long long>(jin));
        }
    }
}

bool TimeDilationReady() {
    return DilationCode(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
}

int HoldTime(uintptr_t person, float factor, float holdS) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!person || !DilationCode(base)) return -1;
    const int id = AddDilationHeld(base, person, factor, holdS);
    return id >= 0 && DilationPresent(person, id) ? id : -1;
}

bool TimeHeld(uintptr_t person, int id) { return person && id >= 0 && DilationPresent(person, id); }

void ReleaseTime(int id) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (id >= 0 && DilationCode(base)) RemoveDilation(base, id);
}

void NoteDashStrike(uintptr_t target, const char* what) {
    const int n = g_dashStrikes.fetch_add(1, std::memory_order_relaxed) + 1;
    const int every = g_lightningEvery.load(std::memory_order_relaxed);
    const float chance = g_lightning.load(std::memory_order_relaxed);
    if (every <= 0 || n % every != 0) {
        return;
    }
    static std::atomic<uint32_t> seed{0};
    uint32_t x = seed.load(std::memory_order_relaxed);
    if (x == 0) x = static_cast<uint32_t>(GetTickCount64()) | 1u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    seed.store(x, std::memory_order_relaxed);
    const float roll = static_cast<float>(x % 10000u) / 10000.0f;
    if (!LightningRoll(n, every, roll, chance)) {
        Log("%s: effect: dash strike %d (%s) on %llX: lightning rolled %.2f, not under %.2f", kName,
            n, what, static_cast<unsigned long long>(target), roll, chance);
        return;
    }
    // Placeholder: the game's lightning (its weather's LightningStrikeChance) cannot be called
    // on a place yet. A sharp double tick and the log line.
    xr::TickPulse(1.0f);
    xr::CuePulse(0.8f, 90);
    Log("%s: effect: LIGHTNING on %llX (dash strike %d, %s: rolled %.2f under %.2f): a "
        "placeholder, a sharp pulse (the game's lightning is not reachable yet: docs/MUSHIN.md)",
        kName, static_cast<unsigned long long>(target), n, what, roll, chance);
}

// The feature table's row (docs/FEATURE-BASE.md P4): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "mushin"; }
    // Mushin's gust (mushin_wind.txt, MushinWind.h): the world's wind, while one runs; then
    // the storm (mushin.txt's storm and bolts words, MushinStorm.h): the sky, the flashes.
    void OnBlend(const feature::BlendCtx& c) override {
        mushin::ApplyWind(c.set);
        mushin::ApplyStorm(c.set);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        switch (v.Point()) {
            case feature::SwitchPoint::AfterChallenge: {
                // mushin.txt: Mushin, the focus (MushinGame.h, docs/MUSHIN.md); its words on any line.
                {
                    switches::Stream file(v.Dir(), L"mushin.txt");
                    const bool exists = static_cast<bool>(file);
                    std::string text;
                    if (exists) {
                        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                        if (text.size() > 4096) {
                            text.resize(4096);
                        }
                    }
                    mushin::SetSettings(exists, text);
                    mushin::SetStormSettings(exists, text);  // its "storm" and "bolts" words
                }
                break;
            }
            case feature::SwitchPoint::AfterFightBlur: {
                // mushin_wind.txt: the focus's gust of the game's wind and the breath (MushinWind.h);
                // on without it, "off" or its words on any line.
                {
                    switches::Stream file(v.Dir(), L"mushin_wind.txt");
                    const bool exists = static_cast<bool>(file);
                    std::string text;
                    if (exists) {
                        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                        if (text.size() > 4096) {
                            text.resize(4096);
                        }
                    }
                    mushin::SetWindSettings(exists, text);
                }
                // mushin_layers.txt: which systems keep real time in Mushin's focus (MushinLayers.h);
                // the defaults without it (Jin, the wind and the leaves real, the rest slowed).
                {
                    switches::Stream file(v.Dir(), L"mushin_layers.txt");
                    const bool exists = static_cast<bool>(file);
                    std::string text;
                    if (exists) {
                        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                        if (text.size() > 4096) {
                            text.resize(4096);
                        }
                    }
                    mushin::SetLayers(exists, text);
                }
                break;
            }
            case feature::SwitchPoint::AfterMushinLock: {
                // no_guard_cut.txt: real hits no longer cut through enemies' guards (still in Mushin).
                mushin::SetGuardCut(!switches::SwitchOn(v.Dir(), L"no_guard_cut.txt"));
                break;
            }
            default:
                break;
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::mushin
