#include "game/IbukiGame.h"
#include "game/TrainingYardGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/EffectCatalogue.h"
#include "game/GrassTouch.h"
#include "game/KiGame.h"
#include "game/MushinWind.h"
#include "game/PsysLookupGame.h"
#include "game/RaikenGame.h"
#include "game/SteadyRender.h"
#include "xr/HeadTracking.h"

namespace tsv::ibuki {
namespace {

// --- The game's places (build v1053.9.1110.1020) --------------------------------------------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)

struct Code {
    uintptr_t offset;
    uint8_t bytes[32];
    size_t size;
};

// The particle systems as grass touch starts them (GrassTouchGame.cpp, the same code checked by
// the same bytes; RaikenGame.cpp does the same on Jin's joints): TriggerPsys(psys, entity)
// (+0x747E30) makes the psys Jin's child and starts it; a count kept on the instance (+8,
// released by +0x7E0560 at 0) lets it be stopped (StopPsys +0x74DC30); the instance (vtable
// +0x1148088) is a transform node whose joint (+0xF0, -1: Jin's own frame, on the ground, Z up,
// his heading), attached flag (+0xF4), turn (+0x110) and place (+0x120) set where it is, and its
// vtable +0x160 (+0x93FD30) tells the running system it moved. Ibuki moves each of its ring's
// displacement emitters outward that way, every frame of the pulse.
constexpr Code kPsysTrigger{0x747E30,
                            {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C,
                             0x8B, 0xC2, 0x45, 0x33, 0xC9, 0x48, 0x8B, 0x52},
                            19};
constexpr Code kPsysKindCheck{0x58DA86, {0x8B, 0x50, 0x10, 0x81, 0xC2, 0x38, 0xFC, 0xFF, 0xFF}, 9};
constexpr Code kPsysStop{0x74DC30,
                         {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC,
                          0x40, 0x48, 0x8B, 0x01},
                         16};
constexpr Code kRelease{0x7E0560,
                        {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00, 0x00,
                         0x00, 0x48, 0xFF, 0x60},
                        16};
constexpr Code kPsysVtableStore{0x73D053, {0x48, 0x8D, 0x05, 0x2E, 0xB0, 0xA0, 0x00, 0x48, 0x89, 0x07},
                                10};
constexpr uintptr_t kPsysVtable = 0x1148088;
constexpr Code kWorldRead{0x93FEDB,
                          {0x48, 0x8B, 0x4B, 0x38, 0x48, 0x85, 0xC9, 0x74, 0x5D, 0x80, 0xBB,
                           0xF4, 0x00, 0x00, 0x00, 0x00, 0x74, 0x54, 0x0F, 0x10, 0x8B, 0x20,
                           0x01, 0x00, 0x00, 0x48, 0x63, 0x83, 0xF0, 0x00, 0x00, 0x00},
                          32};
constexpr Code kNotify{0x93FD30,
                       {0xF6, 0x81, 0xE2, 0x00, 0x00, 0x00, 0x04, 0x74, 0x0A, 0x48, 0x8B, 0x01, 0x48,
                        0xFF, 0xA0, 0x58, 0x01, 0x00, 0x00, 0xC3},
                       20};
constexpr uintptr_t kVtNotify = 0x160;
constexpr uintptr_t kNodeJoint = 0xF0, kNodeAttached = 0xF4, kNodeRotation = 0x110, kNodePlace = 0x120;
constexpr uintptr_t kHandleRefs = 0x8;
constexpr uintptr_t kPsysRunning = 0x150;  // the running system; 0 once it is over
constexpr int32_t kJinFrame = -1;

using PsysTriggerFn = uintptr_t (*)(uintptr_t psys, uintptr_t entity);
using PsysStopFn = void (*)(uintptr_t psys, int32_t mode, float fade);
using ReleaseFn = void (*)(uintptr_t handle);
using WeakFn = bool (*)(uintptr_t object);
using NotifyFn = void (*)(uintptr_t object);

constexpr uint64_t kStepMs = 15;        // the ring moved at most this often
constexpr uint64_t kBreathFreshMs = 500;  // a breath older than this when the game's thread sees it: dropped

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
    return Read(base + code.offset, got, code.size) && std::memcmp(got, code.bytes, code.size) == 0;
}

uintptr_t CallTrigger(uintptr_t base, uintptr_t psys, uintptr_t entity, bool* kept) {
    *kept = false;
    __try {
        const uintptr_t object = reinterpret_cast<PsysTriggerFn>(base + kPsysTrigger.offset)(psys, entity);
        if (!object) return 0;
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(object);
        const WeakFn weak = *reinterpret_cast<const WeakFn*>(vt + 0x28);
        if (!weak(object)) {
            ++*reinterpret_cast<volatile int32_t*>(object + kHandleRefs);
            *kept = true;
        }
        return object;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool Place(uintptr_t base, uintptr_t object, int32_t joint, const float place[4]) {
    __try {
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(object);
        if (vt != base + kPsysVtable) return false;
        *reinterpret_cast<int32_t*>(object + kNodeJoint) = joint;
        *reinterpret_cast<uint8_t*>(object + kNodeAttached) = 1;
        float* rot = reinterpret_cast<float*>(object + kNodeRotation);
        rot[0] = 0.0f;
        rot[1] = 0.0f;
        rot[2] = 0.0f;
        rot[3] = 1.0f;
        std::memcpy(reinterpret_cast<void*>(object + kNodePlace), place, sizeof(float) * 4);
        const uintptr_t notify = *reinterpret_cast<const uintptr_t*>(vt + kVtNotify);
        if (notify == base + kNotify.offset) reinterpret_cast<NotifyFn>(notify)(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LetPsys(uintptr_t base, uintptr_t object, bool stop) {
    if (!object) return false;
    __try {
        if (stop) reinterpret_cast<PsysStopFn>(base + kPsysStop.offset)(object, 0, 0.0f);
        volatile int32_t* refs = reinterpret_cast<volatile int32_t*>(object + kHandleRefs);
        if (--*refs == 0) reinterpret_cast<ReleaseFn>(base + kRelease.offset)(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void StopNow(uintptr_t base, uintptr_t object) {
    __try {
        reinterpret_cast<PsysStopFn>(base + kPsysStop.offset)(object, 0, 0.0f);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool PsysRuns(uintptr_t object) {
    uintptr_t running = 0;
    return ReadValue(object + kPsysRunning, &running) && running != 0;
}

// --- State ----------------------------------------------------------------------------------------

std::atomic<uintptr_t> g_base{0};
std::atomic<int> g_ready{-1};  // -1 not checked, 0 other bytes, 1 found

std::mutex g_lock;
Settings g_settings;
std::atomic<bool> g_on{false};

std::atomic<uint64_t> g_breathAt{0};  // the XR thread: the last breath, when (0: none)

// The game's thread only.
struct Emitter {
    uintptr_t object = 0;  // counted
    uint64_t lastStart = 0;
};
Emitter g_ring[kMostPoints];
int g_ringCount = 0;
uintptr_t g_ringPsys = 0;
uintptr_t g_ringJin = 0;
uint64_t g_ringFor = 0;   // the breath the ring belongs to
uint64_t g_windFor = 0;   // ... and the wind
float g_windFrom = 0.0f;  // the game's own wind's way as the gust began
uint64_t g_lastStep = 0;
bool g_windLogged = false;

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return base && ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

bool Ours(uintptr_t object) {
    for (int i = 0; i < g_ringCount; ++i) {
        if (g_ring[i].object == object) return true;
    }
    return false;
}

void StopRing(uintptr_t base, const char* why) {
    int stopped = 0;
    for (int i = 0; i < g_ringCount; ++i) {
        if (g_ring[i].object && LetPsys(base, g_ring[i].object, true)) ++stopped;
        g_ring[i] = Emitter{};
    }
    if (g_ringCount) Log("%s: the ring let go: %d emitter(s) (%s)", kName, stopped, why);
    g_ringCount = 0;
    g_ringJin = 0;
}

// One emitter started at `place` (Jin's frame). False: not started (or no count: stopped).
bool StartOne(uintptr_t base, uintptr_t jin, Emitter& e, const float place[4], uint64_t now) {
    bool kept = false;
    e.object = 0;
    e.lastStart = now;
    const uintptr_t object = CallTrigger(base, g_ringPsys, jin, &kept);
    if (!object) return false;
    alignas(16) float at[4];
    std::memcpy(at, place, sizeof(at));
    if (!Place(base, object, kJinFrame, at)) {
        if (kept) LetPsys(base, object, true);
        else StopNow(base, object);
        return false;
    }
    if (!kept) {
        StopNow(base, object);  // no count: it could not be moved or stopped later
        return false;
    }
    e.object = object;
    return true;
}

const char* EffectName(uint64_t hash) {
    for (const char* n : grasstouch::kDefaultNames) {
        if (fxcat::NameHash(n) == hash) return n;
    }
    return "ibuki.txt's effect";
}

// The displacement psys: ibuki.txt's `effect`s, then grass touch's names. 0: none found.
uintptr_t FindPsys(uintptr_t jin, const Settings& s) {
    const int tries = s.effects + grasstouch::kDefaultNameCount;
    for (int k = 0; k < tries; ++k) {
        const uint64_t hash = k < s.effects ? s.effect[k] : fxcat::NameHash(grasstouch::kDefaultNames[k - s.effects]);
        psyslookup::Found f;
        const uintptr_t res = psyslookup::Find(jin, 0, false, hash, &f, &Ours);
        if (res || s.probe) {
            char where[192] = {};
            psyslookup::Describe(f, where, sizeof(where));
            Log("%s: displacement psys %016llX (%s): %s%s", kName, static_cast<unsigned long long>(hash),
                EffectName(hash), res ? "found in " : "not found: ", where);
        }
        if (res) return res;
    }
    Log("%s: no displacement psys found among %d name(s): the breath's ring is not drawn (the wind "
        "still is); name one in ibuki.txt with `effect <name|hex>` (`probe` logs the search)",
        kName, tries);
    return 0;
}

void BeginRing(uintptr_t base, uintptr_t jin, const Settings& s, uint64_t now) {
    if (g_ringCount) StopRing(base, "a new breath");
    if (!s.ring) return;
    if (!jin) {
        Log("%s: the ring not drawn: Jin not there", kName);
        return;
    }
    if (g_ready.load(std::memory_order_relaxed) != 1) {
        Log("%s: the ring not drawn: the game's particle code was not found", kName);
        return;
    }
    if (!g_ringPsys || jin != g_ringJin) g_ringPsys = FindPsys(jin, s);
    if (!g_ringPsys) return;
    g_ringJin = jin;
    int started = 0;
    const int n = s.points < kMostPoints ? s.points : kMostPoints;
    for (int k = 0; k < n; ++k) {
        float place[4];
        RingPlace(k, n, kRingStart, place);
        if (StartOne(base, jin, g_ring[k], place, now)) ++started;
    }
    g_ringCount = n;
    Log("%s: the ring: %d of %d displacement emitter(s) started round Jin, out to %.1f m in %.2f s",
        kName, started, n, s.radius / 100.0f, s.timeMs / 1000.0);
}

void StepRing(uintptr_t base, const Settings& s, uint64_t ms, uint64_t now) {
    if (!g_ringCount) return;
    const uintptr_t jin = Jin(base);
    const float r = RingRadius(ms, s);
    if (r < 0.0f || jin != g_ringJin) {
        StopRing(base, r < 0.0f ? "the pulse is over" : "Jin changed");
        return;
    }
    for (int k = 0; k < g_ringCount; ++k) {
        Emitter& e = g_ring[k];
        float place[4];
        RingPlace(k, g_ringCount, r, place);
        if (e.object && PsysRuns(e.object)) {
            alignas(16) float at[4];
            std::memcpy(at, place, sizeof(at));
            if (Place(base, e.object, kJinFrame, at)) continue;
        }
        // A one-shot that ended (or would not move): let go and started again where the ring is.
        if (e.object) LetPsys(base, e.object, false);
        e.object = 0;
        if (now - e.lastStart >= 30) StartOne(base, jin, e, place, now);
    }
}

// The world's wind: one gust that turns once round Jin (MushinWind.h PushSwirl), over `windMs`.
void ApplyWind(uint8_t* set, const Settings& s, uint64_t at, uint64_t ms) {
    if (!set || !s.wind || at == 0 || ms >= s.windMs) return;
    if (!steady::EntryIs(set, mushinwind::kWindDirection, steady::Vector) ||
        !steady::EntryIs(set, mushinwind::kWindSpeed, steady::Float) ||
        !steady::EntryIs(set, mushinwind::kGustAmplitude, steady::Float)) {
        return;
    }
    uint8_t* dirAt = set + mushinwind::kWindDirection * steady::kEntry;
    uint8_t* speedAt = set + mushinwind::kWindSpeed * steady::kEntry;
    uint8_t* gustAt = set + mushinwind::kGustAmplitude * steady::kEntry;
    mushinwind::Wind game;
    std::memcpy(game.dir, dirAt, sizeof(game.dir));
    std::memcpy(&game.speed, speedAt, 4);
    std::memcpy(&game.gust, gustAt, 4);
    if (!mushinwind::Sane(game)) return;
    if (g_windFor != at) {
        g_windFor = at;
        g_windLogged = false;
        const float len = std::sqrt(game.dir[0] * game.dir[0] + game.dir[1] * game.dir[1]);
        g_windFrom = len > 1.0e-4f ? std::atan2(game.dir[1], game.dir[0]) : 0.0f;
    }
    mushinwind::Settings push;
    push.speed = kWindSpeed;
    push.least = kWindLeast;
    push.gust = kWindGust;
    const mushinwind::Wind out =
        mushinwind::PushSwirl(game, WindWay(ms, s, g_windFrom), WindWeight(ms, s), 1.0f, push);
    std::memcpy(dirAt, out.dir, sizeof(out.dir));
    std::memcpy(speedAt, &out.speed, 4);
    std::memcpy(gustAt, &out.gust, 4);
    if (!g_windLogged) {
        g_windLogged = true;
        Log("%s: the wind: the game's (speed %.2f, gusts %.2f) gusts to x%.0f (at least %.0f) and "
            "turns once round Jin in %.1f s",
            kName, game.speed, game.gust, kWindSpeed, kWindLeast, s.windMs / 1000.0);
    }
}

void BlendTick(const feature::BlendCtx& c) {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base) return;
    const uint64_t now = GetTickCount64();
    const uint64_t at = g_breathAt.load(std::memory_order_relaxed);
    const Settings s = Current();
    if (at && at != g_ringFor) {
        g_ringFor = at;
        if (now - at <= kBreathFreshMs) BeginRing(base, Jin(base), s, now);
    }
    const uint64_t ms = at && now >= at ? now - at : ~0ull;
    if (at) ApplyWind(c.set, s, at, ms);
    if (g_ringCount && now - g_lastStep >= kStepMs) {
        g_lastStep = now;
        StepRing(base, s, ms, now);
    }
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    static bool told = false;
    static std::string last;
    const std::string key = std::string(exists ? "1" : "0") + text;
    {
        std::lock_guard lock(g_lock);
        if (told && key == last) return;
        g_settings = s;
    }
    last = key;
    told = true;
    g_on.store(s.on, std::memory_order_relaxed);
    Log("%s: ibuki.txt %s: %s; Raiken's rib chamber with the thumbs OFF the rests, both hands free "
        "fists, held still %.2f s (each fist within %.0f cm); no thumb-rest sensor: %s; the ring "
        "%s (out to %.1f m in %.2f s, %d emitters, %d named); the wind %s (%.1f s)%s",
        kName, exists ? "there" : "not there (off)", s.on ? "ON" : "OFF", s.holdMs / 1000.0, s.drift,
        s.noSensor ? "fires (nosensor)" : "not offered (Raiken keeps the chamber)", s.ring ? "ON" : "OFF",
        s.radius / 100.0f, s.timeMs / 1000.0, s.points, s.effects, s.wind ? "ON" : "OFF",
        s.windMs / 1000.0, s.probe ? "; PROBE" : "");
    if (s.badLines) {
        Log("%s: ibuki.txt: %d line(s) not understood, the first: \"%s\"", kName, s.badLines,
            s.firstBad.c_str());
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

void UpdatePose(raiken::PoseInput in) {
    static Pose pose;
    static bool toldNoSensor = false;
    const Settings s = Current();
    if (!s.on) {
        pose.Update(s, raiken::Current(), in);
        return;
    }
    in.scale = raiken::Scale();
    const PoseOut out = pose.Update(s, raiken::Current(), in);
    if (out.miss == Miss::NoSensor && !toldNoSensor) {
        toldNoSensor = true;
        Log("%s: this controller has no thumb-rest sensor: Ibuki is not offered (the fists at the "
            "ribs are Raiken's stance); ibuki.txt `nosensor` lets it fire here too",
            kName);
    }
    if (out.began) {
        training::Note(training::Skill::Ibuki);
        Log("%s: the pose TAKEN (left fist %.0f ahead, %.0f out, %.0f below; right %.0f, %.0f, %.0f "
            "cm; thumbs off the rests): held still %.2f s to breathe",
            kName, out.place[0].forward, out.place[0].side, out.place[0].below, out.place[1].forward,
            out.place[1].side, out.place[1].below, s.holdMs / 1000.0);
    }
    if (!out.fire) return;
    const bool kiOn = ki::On();
    const float have = kiOn ? ki::The().Have() : 0.0f;
    const float most = kiOn ? ki::The().Most() : 0.0f;
    switch (Decide(kiOn, have, most)) {
        case Breath::Fill: {
            ki::Fill(ki::Source::Ibuki, "the breath");
            xr::CuePulse(1.0f, 220);  // one strong pulse, both hands
            ki::Announce("Ibuki: Ki full");
            g_breathAt.store(in.now ? in.now : 1, std::memory_order_relaxed);
            Log("%s: BREATH after %.2f s still: Ki %.2f -> %.2f, the wind pulse from Jin", kName,
                out.heldMs / 1000.0, have, most);
            break;
        }
        case Breath::Full:
            xr::CuePulse(0.2f, 40);  // a light buzz
            ki::Announce("Ibuki: Ki is full");
            Log("%s: the breath REFUSED: Ki is full (%.2f of %.0f)", kName, have, most);
            break;
        case Breath::KiOff:
            xr::CuePulse(0.2f, 40);
            ki::Announce("Ibuki: ki.txt says off");
            Log("%s: the breath REFUSED: ki.txt is off (the game's Resolve is not filled)", kName);
            break;
    }
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "ibuki"; }
    // The wind pulse: the ring of displacement and the world's wind (the game's thread).
    void OnBlend(const feature::BlendCtx& c) override { BlendTick(c); }
    bool Install(const feature::InstallCtx& c) override {
        g_base.store(c.base, std::memory_order_relaxed);
        const bool ready = Same(c.base, kPsysTrigger) && Same(c.base, kPsysKindCheck) &&
                           Same(c.base, kPsysStop) && Same(c.base, kRelease) &&
                           Same(c.base, kPsysVtableStore) && Same(c.base, kWorldRead) &&
                           Same(c.base, kNotify);
        g_ready.store(ready ? 1 : 0);
        Log("%s: the game's particle code %s", kName,
            ready ? "found: the breath's ring can push the grass" : "NOT found (another build?): the wind only");
        return true;
    }
    void Remove() override {
        const uintptr_t base = g_base.load(std::memory_order_relaxed);
        if (base && g_ringCount) StopRing(base, "the mod unloads");
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        // ibuki.txt: Ibuki (Ibuki.h, docs/IBUKI.md); there by default (shipped), `off` in it too.
        switches::Stream file(v.Dir(), L"ibuki.txt");
        const bool exists = static_cast<bool>(file);
        std::string text;
        if (exists) {
            text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            if (text.size() > 4096) text.resize(4096);
        }
        SetSettings(exists, text);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::ibuki
