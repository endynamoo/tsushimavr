#include "game/OnibiGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/CameraProbe.h"
#include "game/CutsceneSkipGame.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/KunaiArc.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/TorsoGadgets.h"
#include "xr/HeadTracking.h"

namespace tsv::onibi {
namespace {

using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;        // a person's feet, the world (cm)
constexpr float kFlightMostS = 2.5f;       // a flight is steered at most this long
constexpr float kGripUpCm = 3.0f;          // the ball sits a little above the grip
constexpr uint64_t kLogEveryMs = 10000;
constexpr int kMostBursts = 2;

std::mutex g_configLock;
Config g_config;
std::atomic<int> g_rankOverride{0};  // the tree's (0: the file's)

// The cast asked by the XR thread, lit by the game's thread.
std::mutex g_askLock;
bool g_asked = false;
CastAsk g_ask;
uint64_t g_askAt = 0;
std::atomic<bool> g_busy{false};

// The game's thread.
Hold g_hold;
Numbers g_numbers;
ki::Ability g_paidAs = ki::Ability::Count;
float g_paid = 0.0f;
uint64_t g_litAt = 0;
uint64_t g_lastLog = 0;
uint32_t g_slowSaid = 0;

struct Flight {
    bool used = false;
    uintptr_t object = 0;
    uintptr_t vtable = 0;
    uintptr_t who = 0;
    int ammo = -1;
    kunai::Arc arc;
    double t0 = 0.0;
    double lastT = 0.0;
    float closest = 1.0e9f;
    float last[3] = {};
    float trail[kTrailTongues][3] = {};
    int trailCount = 0;
    double trailAt = 0.0;
    int steered = 0, refused = 0;
    Numbers numbers;
};
Flight g_flight;

// What the overlays draw (FireScene), under g_sceneLock.
struct Burst {
    uint64_t at = 0;  // ms, 0 none
    float place[3] = {};
    float size = 1.0f;
};
struct SceneState {
    bool held = false;
    int side = 1;
    uint64_t litAt = 0;
    float holdS = 10.0f;
    float size = 1.0f;
    bool flying = false;
    float ball[3] = {};
    float trail[kTrailTongues][3] = {};
    int trailCount = 0;
    Burst bursts[kMostBursts];
};
std::mutex g_sceneLock;
SceneState g_scene;

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

double NowS() {
    LARGE_INTEGER qpc{}, frequency{};
    QueryPerformanceCounter(&qpc);
    QueryPerformanceFrequency(&frequency);
    return frequency.QuadPart ? static_cast<double>(qpc.QuadPart) / static_cast<double>(frequency.QuadPart) : 0.0;
}

Config CurrentConfig() {
    std::lock_guard lock(g_configLock);
    Config c = g_config;
    const int rank = g_rankOverride.load(std::memory_order_relaxed);
    if (rank > 0) c.rank = jutsuarts::ClampRank(rank);
    return c;
}

const char* HandName(int side) { return side == 0 ? "left" : "right"; }

int LoadedState(int ammo) { return smokeatpoint::TemplateLoaded(ammo); }
const char* LoadedWord(int state) { return state > 0 ? "loaded" : state == 0 ? "NOT loaded" : "not known"; }

// A sound's pan and gain for a world point, from the eye.
void PanGainAt(const float at[3], float* pan, float* gain) {
    camera::EyePose eye{};
    if (!camera::GetEyePose(&eye) || !eye.valid) {
        *pan = 0.0f;
        *gain = 1.0f;
        return;
    }
    jutsuarts::PanGain(eye.position, eye.right, at, pan, gain);
}

// Where the fire is in the hand now (cm, the world): the grip, a little up. Else the chest in
// front of the eyes (the hand's grip not placed lately).
bool BallInHand(int side, float out[3]) {
    if (camera::HandGripWorld(side, out, 250)) {
        out[2] += kGripUpCm;
        return true;
    }
    camera::EyePose eye{};
    if (camera::GetEyePose(&eye) && eye.valid) {
        const float s = eye.viewSign < 0.0f ? -1.0f : 1.0f;
        for (int k = 0; k < 3; ++k) out[k] = eye.position[k] + 35.0f * s * eye.view[k] + 20.0f * eye.right[k];
        out[2] -= 35.0f;
        return true;
    }
    return false;
}

void Unpublish() {
    std::lock_guard lock(g_sceneLock);
    g_scene.held = false;
    g_scene.flying = false;
}

void AddBurst(const float at[3], float size) {
    std::lock_guard lock(g_sceneLock);
    int slot = 0;
    for (int i = 0; i < kMostBursts; ++i) {
        if (g_scene.bursts[i].at == 0) {
            slot = i;
            break;
        }
        if (g_scene.bursts[i].at < g_scene.bursts[slot].at) slot = i;
    }
    Burst& b = g_scene.bursts[slot];
    b.at = GetTickCount64();
    std::memcpy(b.place, at, sizeof(b.place));
    b.size = size;
}

// The fire goes out in the hand (not thrown): nothing back.
void GoOut(const char* why, double t) {
    g_hold.Stop();
    g_busy.store(false, std::memory_order_relaxed);
    jutsusound::SetLoop(Sound::OnibiCrackle, 0.0f, 0.0f);
    float at[3] = {}, pan = 0.0f, gain = 1.0f;
    if (BallInHand(g_hold.side(), at)) PanGainAt(at, &pan, &gain);
    jutsusound::Queue(Sound::Fizzle, pan, 0.8f * gain, "onibi goes out");
    Unpublish();
    Log("%s: went out in the %s hand after %.1f s (%s): nothing back", kName, HandName(g_hold.side()),
        t - g_hold.start(), why);
}

// The cast asked: lit now (and paid).
void Light(uintptr_t jin, bool dead, const CastAsk& ask, uint64_t askAt, uint64_t now, double t) {
    if (now > askAt && now - askAt > 1500) {
        g_busy.store(false, std::memory_order_relaxed);
        Log("%s: the cast went stale (the camera update did not run for %.1f s): nothing lit, nothing spent", kName,
            (now - askAt) / 1000.0);
        return;
    }
    if (!jin || dead) {
        g_busy.store(false, std::memory_order_relaxed);
        Log("%s: REFUSED at the light: %s: nothing spent", kName, !jin ? "the onryo is not found" : "the onryo is down");
        return;
    }
    const Config c = CurrentConfig();
    const int side = jutsuarts::HandFor(ask.hand, camera::HandFree(1), camera::HandFree(0));
    char paid[96] = "free";
    g_paidAs = ask.payAs;
    g_paid = 0.0f;
    if (ask.payKi > 0.0f && ask.payAs != ki::Ability::Count) {
        if (!ki::Pay(jutsu::Base(), ask.payAs, ask.payKi)) {
            g_busy.store(false, std::memory_order_relaxed);
            Log("%s: REFUSED at the spend: %.2f %s could not be paid: nothing lit", kName, ask.payKi, ki::Unit());
            return;
        }
        g_paid = ask.payKi;
        std::snprintf(paid, sizeof(paid), "%.2f %s paid", ask.payKi, ki::Unit());
    }
    g_numbers = NumbersFor(c, ask.empowered);
    g_hold.Start(side, t);
    g_litAt = now ? now : 1;
    g_slowSaid = 0;
    const int carrier = Carrier(LoadedState);
    {
        std::lock_guard lock(g_sceneLock);
        g_scene.held = true;
        g_scene.side = side;
        g_scene.litAt = g_litAt;
        g_scene.holdS = c.holdS;
        g_scene.size = g_numbers.size;
        g_scene.flying = false;
    }
    jutsusound::Queue(Sound::OnibiRoar, jutsusynth::PanFor(side), 1.0f, "onibi's roar");
    jutsusound::SetLoop(Sound::OnibiCrackle, 0.8f, jutsusynth::PanFor(side));
    xr::PunchPulse(side, 0.5f);
    Log("%s: CAST (%s, x%.2f, rank %s): the ghost fire burns in the %s hand for %.0f s, size %.2f%s; throw it "
        "(the grip let go at %.1f m/s or more, or an open-hand flick at %.1f m/s); its carrier %s (%d) %s; %s",
        kName, ask.empowered ? "two hands" : "one hand", ask.power, jutsuarts::RankName(c.rank), HandName(side), c.holdS,
        g_numbers.size, g_numbers.burst ? ", its end bursts (the game's FireBomb)" : "", c.throwSpeed, c.flickSpeed,
        carrier >= 0 ? torsogadgets::AmmoName(carrier) : "NONE", carrier, carrier >= 0 ? LoadedWord(LoadedState(carrier)) : "",
        paid);
    if (g_numbers.wispsAsked) {
        Log("%s: III \"Mitsu-bi\" (three wisps in a fan) is a hook, NOT built yet: one wisp", kName);
    }
}

// The fire thrown from the hand: the game's fire ammo made there and launched along the throw.
void Launch(uintptr_t jin, const HoldOut& o, int side, double t) {
    const Config c = CurrentConfig();
    float feet[3] = {};
    const bool placed = jin && ReadValue(jin + kPlace, &feet);
    float turn = 0.0f;
    float line[3] = {};
    const char* lineFrom = "the hand's throw";
    if (camera::RoomTurn(&turn)) {
        torsogadgets::RoomToGame(o.dir, turn, line);
    } else {
        camera::EyePose eye{};
        if (camera::GetEyePose(&eye) && eye.valid) {
            const float s = eye.viewSign < 0.0f ? -1.0f : 1.0f;
            for (int k = 0; k < 3; ++k) line[k] = s * eye.view[k];
            lineFrom = "the view (the room's heading not known)";
        }
    }
    float from[3] = {};
    const bool fromKnown = BallInHand(side, from);
    jutsusound::SetLoop(Sound::OnibiCrackle, 0.0f, 0.0f);
    g_busy.store(false, std::memory_order_relaxed);
    if (!placed || !fromKnown || !(kunai::Len(line) > 0.5f)) {
        Unpublish();
        if (g_paid > 0.0f) ki::Refund(g_paidAs, "onibi: not thrown");
        Log("%s: thrown (%s at %.1f m/s) but NOT made: %s; %s", kName, ThrowName(o.thrown), o.speed,
            !placed ? "the onryo's place not read" : !fromKnown ? "the hand's place not known" : "no line",
            g_paid > 0.0f ? "its Ki refunded" : "nothing was spent");
        return;
    }
    // Its enemy: the nearest living hostile in the cone of the throw (KunaiArc.h).
    debugtools::NearFoe foes[32];
    debugtools::FoeCount census;
    const int n = debugtools::AllFoesNear(foes, 32, c.rangeCm + 300.0f, &census);
    float chests[32][3];
    for (int i = 0; i < n; ++i) {
        chests[i][0] = feet[0] + foes[i].dx;
        chests[i][1] = feet[1] + foes[i].dy;
        chests[i][2] = feet[2] + foes[i].dz + kunai::kChestCm;
    }
    const kunai::Pick pick = kunai::PickTarget(from, line, chests, n, c.rangeCm, c.coneDeg);
    const uintptr_t who = pick.index >= 0 ? foes[pick.index].who : 0;
    const int carrier = Carrier(LoadedState);
    smokeatpoint::ThrowMade made;
    if (carrier < 0) {
        made.fail = "no fire ammo of the game's is loaded here (ThrowingDaggerFire, FireArrow, FireBomb)";
    } else {
        smokeatpoint::ThrowAsk ask;
        ask.ammo = carrier;
        std::memcpy(ask.place, from, sizeof(ask.place));
        std::memcpy(ask.line, line, sizeof(ask.line));
        ask.exactSpeed = c.speed;
        ask.least = c.speed;
        ask.groundZ = feet[2];
        ask.thrower = jin;
        ask.label = "onibi";
        made = smokeatpoint::Throw(ask);
    }
    float pan = 0.0f, gain = 1.0f;
    PanGainAt(from, &pan, &gain);
    if (!made.object) {
        Unpublish();
        if (g_paid > 0.0f) ki::Refund(g_paidAs, "onibi: the game made nothing");
        jutsusound::Queue(Sound::Fizzle, pan, 0.8f, "onibi: not made");
        Log("%s: thrown by %s of the %s hand at %.1f m/s, but the game made NO carrier: %s; %s", kName,
            ThrowName(o.thrown), HandName(side), o.speed, made.fail, g_paid > 0.0f ? "its Ki refunded" : "nothing was spent");
        return;
    }
    Flight f;
    f.used = true;
    f.object = made.object;
    ReadValue(made.object, &f.vtable);
    f.who = who;
    f.ammo = carrier;
    f.t0 = f.lastT = t;
    f.trailAt = t;
    std::memcpy(f.last, from, sizeof(f.last));
    f.numbers = g_numbers;
    const bool arc = kunai::MakeArc(from, line, who ? chests[pick.index] : nullptr, made.speed, c.assist, &f.arc);
    if (!arc) f.arc.aimed = false;
    g_flight = f;
    {
        std::lock_guard lock(g_sceneLock);
        g_scene.held = false;
        g_scene.flying = true;
        std::memcpy(g_scene.ball, from, sizeof(g_scene.ball));
        g_scene.trailCount = 0;
    }
    jutsusound::Queue(Sound::OnibiWhoosh, pan, gain, "onibi's whoosh");
    xr::PunchPulse(side, 0.6f);
    char target[128] = "none: straight along the throw";
    if (who) {
        std::snprintf(target, sizeof(target), "%llX at %.1f m, %.0f deg off the throw",
                      static_cast<unsigned long long>(who), pick.cm / 100.0f, pick.offDeg);
    }
    Log("%s: THROWN by %s of the %s hand at %.1f m/s after %.1f s (along %s): %s %llX at %.0f m/s from (%.0f, %.0f, "
        "%.0f); target %s (%d hostile within %.0f m, %d in range, %d in the %.0f deg cone); arc %s, assist %.2f",
        kName, ThrowName(o.thrown), HandName(side), o.speed, t - g_hold.start(), lineFrom,
        torsogadgets::AmmoName(carrier), static_cast<unsigned long long>(made.object), made.speed / 100.0f, from[0],
        from[1], from[2], target, n, (c.rangeCm + 300.0f) / 100.0f, pick.inRange, pick.inCone, c.coneDeg,
        arc ? (f.arc.aimed ? "bends into it" : "straight") : "NOT made (not steered)", c.assist);
}

// The flight: steered along its arc; its end (a hit, a miss) and its burst.
void FlightStep(uintptr_t jin, double t) {
    Flight& f = g_flight;
    if (!f.used) return;
    const float since = static_cast<float>(t - f.t0);
    float dt = static_cast<float>(t - f.lastT);
    if (!(dt > 1.0e-4f) || dt > 0.1f) dt = 1.0f / 90.0f;
    f.lastT = t;
    uintptr_t vtable = 0;
    int32_t slot = -1;
    float at[3] = {}, v[3] = {};
    const bool alive = ReadValue(f.object, &vtable) && vtable == f.vtable &&
                       ReadValue(f.object + smokeatpoint::kListSlotAt, &slot) && slot != -1 &&
                       ReadValue(f.object + smokeatpoint::kPlaceAt, &at) && std::isfinite(at[0] + at[1] + at[2]);
    float chest[3] = {};
    bool down = false;
    const bool enemy = f.who && debugtools::PersonNow(f.who, chest, &down);
    chest[2] += kunai::kChestCm;
    const char* end = nullptr;
    if (!alive) {
        end = "it left the game's update list (it hit something)";
    } else {
        if (t - f.trailAt >= 0.03) {
            for (int i = kTrailTongues - 1; i > 0; --i) std::memcpy(f.trail[i], f.trail[i - 1], sizeof(f.trail[i]));
            std::memcpy(f.trail[0], f.last, sizeof(f.trail[0]));
            f.trailCount = f.trailCount < kTrailTongues ? f.trailCount + 1 : kTrailTongues;
            f.trailAt = t;
        }
        std::memcpy(f.last, at, sizeof(f.last));
        ReadValue(f.object + smokeatpoint::kVelocityAt, &v);
        float d = -1.0f;
        if (enemy) {
            d = kunai::Dist(at, chest);
            if (d < f.closest) f.closest = d;
        }
        if (since > kFlightMostS) {
            end = "followed for its most time";
        } else if (d >= 0.0f && f.closest < 60.0f && d > f.closest + 150.0f) {
            end = "it passed through its enemy";
        } else if (since > 0.1f && kunai::Len(v) < 50.0f) {
            end = "it stopped";
        } else {
            float want[3];
            kunai::Steer(f.arc, enemy && f.arc.aimed ? chest : nullptr, since, dt, at, want);
            if (smokeatpoint::SetVelocity(f.object, want)) {
                ++f.steered;
            } else {
                ++f.refused;
            }
        }
    }
    if (!end) {
        std::lock_guard lock(g_sceneLock);
        std::memcpy(g_scene.ball, f.last, sizeof(g_scene.ball));
        std::memcpy(g_scene.trail, f.trail, sizeof(g_scene.trail));
        g_scene.trailCount = f.trailCount;
        return;
    }
    const bool hit = f.who && f.closest <= kunai::kHitCm;
    float place[3] = {f.last[0], f.last[1], f.last[2]};
    float feet[3] = {};
    bool feetKnown = false;
    if (hit && enemy) {
        std::memcpy(place, chest, sizeof(place));
        feet[0] = chest[0], feet[1] = chest[1], feet[2] = chest[2] - kunai::kChestCm;
        feetKnown = true;
    }
    // The burst (two hands, or II): the game's FireBomb where it ended (at the enemy's feet on a hit).
    char burst[160] = "no burst (one hand, rank I)";
    if (f.numbers.burst) {
        float bombAt[3] = {place[0], place[1], place[2]};
        if (feetKnown) std::memcpy(bombAt, feet, sizeof(bombAt));
        const int loaded = LoadedState(kAmmoFireBomb);
        const uintptr_t bomb =
            loaded != 0 ? smokeatpoint::Spawn(kAmmoFireBomb, bombAt, feetKnown ? smokeatpoint::kLiftDefault : 0.0f, 0.0f,
                                              "onibi's burst")
                        : 0;
        std::snprintf(burst, sizeof(burst), "the game's FireBomb %s at (%.0f, %.0f, %.0f)%s",
                      bomb ? "MADE" : "NOT made", bombAt[0], bombAt[1], bombAt[2],
                      loaded == 0 ? " (its template not loaded here)" : "");
    }
    AddBurst(place, f.numbers.size);
    float pan = 0.0f, gain = 1.0f;
    PanGainAt(place, &pan, &gain);
    jutsusound::Queue(Sound::OnibiBurst, pan, gain, "onibi's burst");
    xr::CuePulse(0.25f * gain, 60);
    {
        std::lock_guard lock(g_sceneLock);
        g_scene.flying = false;
    }
    Log("%s: the flight ended after %.2f s (%s): %s; it came %.0f cm from its enemy's chest at the nearest; steered %d "
        "frames (%d refused); at (%.0f, %.0f, %.0f); %s",
        kName, since, end,
        !f.who ? "no enemy (straight)" : hit ? "it HIT its enemy (the game's fire takes him)" : "it MISSED its enemy",
        f.who ? f.closest : -1.0f, f.steered, f.refused, place[0], place[1], place[2], burst);
    f = Flight{};
    (void)jin;
}

}  // namespace

bool Cast(const CastAsk& ask, const char** why) {
    const Config c = CurrentConfig();
    const char* no = !c.on ? "onibi.txt says off" : g_busy.load(std::memory_order_relaxed) ? "the fire already burns (throw it first)" : nullptr;
    if (why) *why = no;
    if (no) return false;
    std::lock_guard lock(g_askLock);
    g_ask = ask;
    g_asked = true;
    g_askAt = GetTickCount64();
    g_busy.store(true, std::memory_order_relaxed);
    return true;
}

bool Busy() { return g_busy.load(std::memory_order_relaxed); }

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_configLock);
        g_config = c;
    }
    Log("%s: %s: %s, cost %.2f Ki, hold %.0f s, speed %.0f m/s, range %.0f m, cone %.0f deg, assist %.2f, throw %.1f "
        "m/s, flick %.1f m/s, size %.2f, rank %s",
        kName, exists ? "onibi.txt" : "no onibi.txt (the defaults)", c.on ? "on" : "OFF", c.cost, c.holdS,
        c.speed / 100.0f, c.rangeCm / 100.0f, c.coneDeg, c.assist, c.throwSpeed, c.flickSpeed, c.size,
        jutsuarts::RankName(c.rank));
    if (c.badLines > 0) {
        Log("%s: %d line(s) of onibi.txt not understood, the first: \"%s\"", kName, c.badLines, c.firstBad.c_str());
    }
}

Config Settings() { return CurrentConfig(); }

void SetRank(int rank) {
    const int was = g_rankOverride.exchange(rank, std::memory_order_relaxed);
    if (was != rank) Log("%s: the tree sets its rank %s", kName, jutsuarts::RankName(rank));
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    const double t = NowS();
    CastAsk ask;
    uint64_t askAt = 0;
    bool asked = false;
    {
        std::lock_guard lock(g_askLock);
        if (g_asked) {
            asked = true;
            ask = g_ask;
            askAt = g_askAt;
            g_asked = false;
        }
    }
    if (asked) Light(jin, dead, ask, askAt, now, t);
    if (g_hold.held()) {
        const bool cut = clockslot::CutsceneNow(now) || clockslot::MenuNow(now);
        if (dead || !jin || cut) {
            GoOut(dead ? "the onryo is down" : !jin ? "the onryo is not found" : "a cutscene or a menu", t);
        } else {
            const Config c = CurrentConfig();
            const int side = g_hold.side();
            HoldIn in;
            in.t = t;
            float q[4] = {};
            in.valid = xr::HandPose(side, in.hand, q);
            in.grip = xr::GripHeld(side);
            float head[3] = {}, hq[4] = {};
            if (xr::HeadPose(head, hq)) ForwardOf(hq, in.headForward);
            const HoldOut o = g_hold.Update(in, c);
            if (o.gripSlow && g_slowSaid++ < 3) {
                Log("%s: the grip let go at %.1f m/s (under %.1f): the fire stays in the hand", kName, o.slowSpeed,
                    c.throwSpeed);
            }
            if (o.expired) {
                GoOut("its time, not thrown", t);
            } else if (o.thrown != Throw::None) {
                Launch(jin, o, side, t);
            } else {
                // A faint flicker in the hand while it burns.
                const float flicker = 0.05f + 0.04f * static_cast<float>(std::sin(t * 23.0) * std::sin(t * 7.3));
                xr::TouchBuzz(side, flicker);
                const float strength = HeldStrength(static_cast<float>(t - g_hold.start()), c.holdS);
                jutsusound::SetLoop(Sound::OnibiCrackle, 0.8f * strength, jutsusynth::PanFor(side));
            }
        }
    }
    FlightStep(jin, t);
    if ((g_hold.held() || g_flight.used) && now - g_lastLog >= kLogEveryMs) {
        g_lastLog = now;
        Log("%s 10 s: %s; %s", kName,
            g_hold.held() ? (g_hold.side() == 0 ? "burning in the left hand" : "burning in the right hand") : "not in a hand",
            g_flight.used ? "a ball in flight" : "none in flight");
    }
}

bool FireScene(uint64_t now, flame::Scene* out) {
    *out = flame::Scene();
    SceneState s;
    {
        std::lock_guard lock(g_sceneLock);
        s = g_scene;
        for (Burst& b : g_scene.bursts) {
            if (b.at && now > b.at && now - b.at > static_cast<uint64_t>(kBurstS * 1000.0f)) b = Burst{};
        }
    }
    int count = 0;
    const float time = flame::ShaderTime(now);
    float center[3] = {};
    bool ball = false;
    float strength = 0.0f;
    float size = s.size;
    if (s.held) {
        strength = HeldStrength(static_cast<float>(now - s.litAt) / 1000.0f, s.holdS);
        ball = strength > 0.0f && BallInHand(s.side, center);
    } else if (s.flying) {
        strength = 1.0f;
        std::memcpy(center, s.ball, sizeof(center));
        ball = true;
    }
    if (ball) {
        count += BallTongues(center, size, strength, time, out->tongue + count);
        out->core = true;
        for (int k = 0; k < 3; ++k) out->coreFrom[k] = out->coreTo[k] = center[k];
        out->coreFrom[2] -= 1.5f * size;
        out->coreTo[2] += 1.5f * size;
        out->coreRadius = kBallCore * size * strength;
        if (s.flying && s.trailCount > 0) {
            count += TrailTongues(s.trail, s.trailCount, size, out->tongue + count);
        }
    }
    for (const Burst& b : s.bursts) {
        if (!b.at || now < b.at) continue;
        flame::Tongue burst[kBurstTongues];
        const int n = BurstTongues(b.place, static_cast<float>(now - b.at) / 1000.0f, b.size, burst);
        for (int i = 0; i < n && count < flame::kTongues; ++i) out->tongue[count++] = burst[i];
    }
    if (count == 0 && !out->core) return false;
    out->count = count;
    out->strength = 1.0f;
    out->intensity = 1.0f;
    std::memcpy(out->color, kRamp, sizeof(out->color));
    return true;
}

}  // namespace tsv::onibi
