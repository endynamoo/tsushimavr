#include "game/OnibiGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/ArtFlightGame.h"
#include "game/ArtHelp.h"
#include "game/BlockHit.h"
#include "game/CameraProbe.h"
#include "game/CutsceneSkipGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/KunaiArc.h"
#include "game/RealHit.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/TorsoGadgets.h"
#include "xr/HeadTracking.h"

namespace tsv::onibi {
namespace {

using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;        // a person's feet, the world (cm)
constexpr uint64_t kStaleMs = 1500;
constexpr uint64_t kLogEveryMs = 10000;
constexpr int kMostBursts = 2;

std::mutex g_configLock;
Config g_config;
std::atomic<int> g_rankOverride{0};  // the tree's (0: the file's)

// The cast asked by the XR thread, lit by the game's thread.
struct Asked {
    jutsu::CastIn in;
    uint64_t at = 0;  // 0 none
};
std::mutex g_askLock;
Asked g_ask;
std::atomic<bool> g_busy{false};      // asked or burning: not cast again
std::atomic<uint64_t> g_handAt[2]{};  // InHand: when the game step last had it there

// The game's thread.
Hold g_hold;
Numbers g_numbers;
float g_paid = 0.0f;
uint64_t g_lastLog = 0;
uint32_t g_slowSaid = 0;

struct Ball {
    artflight::Flight fly;
    float trail[kTrailTongues][3] = {};
    int trailCount = 0;
    float trailAt = 0.0f;
    Numbers numbers;
};
Ball g_ball;

// What the overlays draw (FireScene), under g_sceneLock.
struct Burst {
    uint64_t at = 0;  // ms, 0 none
    float place[3] = {};
    float size = 1.0f;
};
struct SceneState {
    bool held = false;
    int side = 1;
    float strength = 0.0f;
    float size = 1.0f;
    float palmCm = 9.0f;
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
    if (rank > 0) c.rank = arthelp::ClampRank(rank);
    return c;
}

const char* HandName(int side) { return side == 0 ? "left" : "right"; }
const char* LoadedWord(int state) { return state > 0 ? "loaded" : state == 0 ? "NOT loaded" : "not known"; }

// The game's fire ammo to fly on, -1 the mod's own.
int CarrierNow(const Config& c) { return c.own ? -1 : Carrier(artflight::Loaded); }

// A sound's pan and gain for a world point, from the eye.
void PostAt(Sound sound, const float at[3], float level = 1.0f) {
    float pan = 0.0f, gain = 1.0f;
    camera::EyePose eye{};
    if (camera::GetEyePose(&eye) && eye.valid) arthelp::PanGain(eye.position, eye.right, at, &pan, &gain);
    jutsusound::Post(sound, level * gain, pan);
}

// Where the fire burns now (cm, the world): `palmCm` out of the open palm. Else (the hand not
// placed lately) in front of the chest.
bool BallInHand(int side, float palmCm, float out[3]) {
    if (camera::HandGripWorld(side, out, 250)) {
        float at[3], q[4], turn = 0.0f, room[3], way[3];
        if (xr::HandPose(side, at, q) && camera::RoomTurn(&turn)) {
            PalmOut(side, q, room);
            torsogadgets::RoomToGame(room, turn, way);
            for (int k = 0; k < 3; ++k) out[k] += palmCm * way[k];
        } else {
            out[2] += palmCm;
        }
        return true;
    }
    camera::EyePose eye{};
    if (!camera::GetEyePose(&eye) || !eye.valid) return false;
    const float s = eye.viewSign < 0.0f ? -1.0f : 1.0f;
    for (int k = 0; k < 3; ++k) {
        out[k] = eye.position[k] + 35.0f * s * eye.view[k] + (side == 0 ? -20.0f : 20.0f) * eye.right[k];
    }
    out[2] -= 35.0f;
    return true;
}

void Unhand() {
    g_hold.Stop();
    g_busy.store(false, std::memory_order_relaxed);
    for (auto& at : g_handAt) at.store(0, std::memory_order_relaxed);
    jutsusound::SetLoop(Sound::OnibiCrackle, 0.0f, 0.0f);
    std::lock_guard lock(g_sceneLock);
    g_scene.held = false;
}

void AddBurst(const float at[3], float size) {
    std::lock_guard lock(g_sceneLock);
    Burst* b = &g_scene.bursts[0];
    for (Burst& one : g_scene.bursts) {
        if (one.at < b->at) b = &one;  // a free one (0), else the oldest
    }
    b->at = GetTickCount64();
    std::memcpy(b->place, at, sizeof(b->place));
    b->size = size;
}

// The fire goes out in the hand (not thrown): nothing back.
void GoOut(const char* why) {
    float at[3] = {};
    if (BallInHand(g_hold.side(), 0.0f, at)) PostAt(Sound::Fizzle, at, 0.8f);
    Log("%s: went out in the %s hand after %.1f s (%s): nothing back", kName, HandName(g_hold.side()), g_hold.age(), why);
    Unhand();
}

// The cast asked: lit now (and paid).
void Light(uintptr_t jin, bool dead, const Asked& ask, uint64_t now, double t) {
    const char* no = now > ask.at && now - ask.at > kStaleMs ? "the cast went stale (the camera update did not run)"
                     : !jin                                  ? "the onryo is not found"
                     : dead                                  ? "the onryo is down"
                                                             : nullptr;
    const bool pays = ask.in.pay == jutsu::Pay::Resolve && ask.in.ki > 0.0f;
    if (!no && pays && !ki::Pay(jutsu::Base(), jutsu::AbilityOf(ask.in.spell), ask.in.ki)) no = "its Ki could not be paid";
    if (no) {
        g_busy.store(false, std::memory_order_relaxed);
        jutsusound::Post(Sound::Fizzle);
        jutsu::Refund(ask.in.spell, no);
        return;
    }
    g_paid = pays ? ask.in.ki : 0.0f;
    const Config c = CurrentConfig();
    const int side = arthelp::HandFor(ask.in.hand, camera::HandFree(1), camera::HandFree(0));
    g_numbers = NumbersFor(c, ask.in.empowered);
    g_hold.Start(side, t);
    g_slowSaid = 0;
    const int carrier = CarrierNow(c);
    jutsusound::Post(Sound::OnibiRoar, 0.7f, jutsusynth::PanFor(side));  // under the school's cast sound (the gate's)
    xr::PunchPulse(side, 0.5f);
    Log("%s: LIT (%s, rank %s): the ghost fire burns over the %s palm for %.0f s, size %.2f%s; throw it (the grip let "
        "go at %.1f m/s or more, or an open-hand flick at %.1f m/s); it will fly on %s (%d, %s); %.2f %s paid",
        kName, ask.in.empowered ? "two hands" : "one hand", arthelp::RankName(c.rank), HandName(side), c.holdS,
        g_numbers.size, g_numbers.burst ? ", its end bursts" : "", c.throwSpeed, c.flickSpeed,
        carrier >= 0 ? torsogadgets::AmmoName(carrier) : "the mod's own", carrier,
        carrier >= 0 ? LoadedWord(artflight::Loaded(carrier)) : c.own ? "carrier own" : "no fire ammo loaded", g_paid,
        ki::Unit());
    if (g_numbers.wispsAsked) Log("%s: III \"Mitsu-bi\" (three wisps) is NOT built yet: one wisp", kName);
}

// The living hostiles near `feet`: their chests.
int Chests(const float feet[3], float radius, debugtools::NearFoe* foes, float (*chests)[3], int most) {
    debugtools::FoeCount census;
    const int n = debugtools::AllFoesNear(foes, most, radius, &census);
    for (int i = 0; i < n; ++i) {
        chests[i][0] = feet[0] + foes[i].dx;
        chests[i][1] = feet[1] + foes[i].dy;
        chests[i][2] = feet[2] + foes[i].dz + kunai::kChestCm;
    }
    return n;
}

// Its end: the burst (two hands, or II), the flare, the sound.
void EndIt(uintptr_t jin, const Ball& b, const artflight::Ended& end) {
    char burst[160] = "no area burst (one hand, rank I)";
    if (b.numbers.burst) {
        float at[3];
        std::memcpy(at, end.feetKnown ? end.feet : end.place, sizeof(at));
        const Config c = CurrentConfig();
        const bool game = !c.own && artflight::Loaded(kAmmoFireBomb) != 0 &&
                          smokeatpoint::Spawn(kAmmoFireBomb, at, end.feetKnown ? smokeatpoint::kLiftDefault : 0.0f, 0.0f,
                                              "onibi's burst") != 0;
        if (game) {
            std::snprintf(burst, sizeof(burst), "the game's FireBomb set off there");
        } else {
            float feet[3] = {};
            debugtools::NearFoe foes[32];
            float chests[32][3];
            const int n = ReadValue(jin + kPlace, &feet)
                              ? Chests(feet, c.rangeCm + 600.0f, foes, chests, 32)
                              : 0;
            int hits = 0;
            for (int i = 0; i < n; ++i) {
                if ((end.hit && foes[i].who == b.fly.who) || kunai::Dist(chests[i], end.place) > kBurstReachCm ||
                    artflight::SolidBetween(end.place, chests[i])) {
                    continue;
                }
                realhit::SpellStrike strike;
                realhit::SpellHit(jin, realhit::RayIgnore(), foes[i].who, c.strikes * kBurstShare, "onibi's burst", &strike);
                hits += strike.made ? 1 : 0;
            }
            std::snprintf(burst, sizeof(burst), "the mod's own burst: %d more hit within %.1f m", hits, kBurstReachCm / 100.0f);
        }
    }
    AddBurst(end.place, b.numbers.size);
    PostAt(Sound::OnibiBurst, end.place);
    xr::CuePulse(0.2f, 60);
    Log("%s: ENDED after %.2f s (%s): %s; it came %.0f cm from its enemy's chest; steered %d times (%d refused); at (%.0f, "
        "%.0f, %.0f); %s",
        kName, b.fly.t, end.why, !b.fly.who ? "no enemy (straight)" : end.hit ? "it HIT its enemy" : "it MISSED its enemy",
        b.fly.who ? b.fly.closest : -1.0f, b.fly.steered, b.fly.refused, end.place[0], end.place[1], end.place[2], burst);
}

// The fire thrown from the hand.
void ThrowIt(uintptr_t jin, const HoldOut& o, int side) {
    const Config c = CurrentConfig();
    artflight::Ask ask;
    float feet[3] = {}, turn = 0.0f;
    const bool placed = ReadValue(jin + kPlace, &feet);
    const char* lineFrom = "the hand's own way";
    if (camera::RoomTurn(&turn)) {
        torsogadgets::RoomToGame(o.dir, turn, ask.line);
    } else {
        camera::EyePose eye{};
        if (camera::GetEyePose(&eye) && eye.valid) {
            for (int k = 0; k < 3; ++k) ask.line[k] = (eye.viewSign < 0.0f ? -1.0f : 1.0f) * eye.view[k];
        }
        lineFrom = "the view (the room's heading not known)";
    }
    const bool fromKnown = BallInHand(side, c.palmCm, ask.from);
    const float age = g_hold.age();
    Unhand();
    debugtools::NearFoe foes[32];
    float chests[32][3];
    const int n = placed ? Chests(feet, c.rangeCm + 300.0f, foes, chests, 32) : 0;
    const kunai::Pick pick = kunai::PickTarget(ask.from, ask.line, chests, n, c.rangeCm, c.coneDeg);
    if (pick.index >= 0) {
        ask.who = foes[pick.index].who;
        std::memcpy(ask.chest, chests[pick.index], sizeof(ask.chest));
    }
    ask.name = kName;
    ask.ammo = CarrierNow(c);
    ask.jin = jin;
    ask.groundZ = feet[2];
    ask.speed = c.speed;
    ask.assist = c.assist;
    ask.strikes = c.strikes;
    Ball b;
    if (!placed || !fromKnown || !artflight::Launch(ask, &b.fly)) {
        if (g_paid > 0.0f) ki::Refund(jutsu::AbilityOf(jutsu::Spell::Onibi), "onibi: no place or line to throw it from");
        jutsusound::Post(Sound::Fizzle);
        Log("%s: thrown (%s at %.1f m/s) but NOT sent: %s; its Ki given back", kName, ThrowName(o.thrown), o.speed,
            !placed ? "the onryo's place not read" : !fromKnown ? "the hand's place not known" : "no line");
        return;
    }
    b.numbers = g_numbers;
    if (g_ball.fly.used) {  // the last one still flies: it bursts where it is
        artflight::Ended cut;
        cut.why = "another was thrown";
        std::memcpy(cut.place, g_ball.fly.last, sizeof(cut.place));
        EndIt(jin, g_ball, cut);
    }
    g_ball = b;
    {
        std::lock_guard lock(g_sceneLock);
        g_scene.flying = true;
        std::memcpy(g_scene.ball, ask.from, sizeof(g_scene.ball));
        g_scene.trailCount = 0;
    }
    PostAt(Sound::OnibiWhoosh, ask.from);
    xr::PunchPulse(side, 0.6f);
    char target[128] = "none: straight along the throw";
    if (ask.who) {
        std::snprintf(target, sizeof(target), "%llX at %.1f m, %.0f deg off the throw",
                      static_cast<unsigned long long>(ask.who), pick.cm / 100.0f, pick.offDeg);
    }
    Log("%s: THROWN by %s of the %s hand at %.1f m/s after %.1f s (along %s): on %s%s; target %s (%d hostile near, %d in "
        "range, %d in the %.0f deg cone)",
        kName, ThrowName(o.thrown), HandName(side), o.speed, age, lineFrom,
        b.fly.own ? "the MOD'S OWN fire: " : "the game's ", b.fly.own ? b.fly.ownWhy : torsogadgets::AmmoName(b.fly.ammo),
        target, n, pick.inRange, pick.inCone, c.coneDeg);
}

void FlightStep(uintptr_t jin, float dt) {
    Ball& b = g_ball;
    if (!b.fly.used) return;
    const float was[3] = {b.fly.last[0], b.fly.last[1], b.fly.last[2]};
    const artflight::Ended end = artflight::Step(&b.fly, dt);
    if (end.over) EndIt(jin, b, end);
    if (b.fly.t - b.trailAt >= 0.03f) {
        for (int i = kTrailTongues - 1; i > 0; --i) std::memcpy(b.trail[i], b.trail[i - 1], sizeof(b.trail[i]));
        std::memcpy(b.trail[0], was, sizeof(was));
        if (b.trailCount < kTrailTongues) ++b.trailCount;
        b.trailAt = b.fly.t;
    }
    std::lock_guard lock(g_sceneLock);
    g_scene.flying = !end.over;
    std::memcpy(g_scene.ball, b.fly.last, sizeof(g_scene.ball));
    std::memcpy(g_scene.trail, b.trail, sizeof(g_scene.trail));
    g_scene.trailCount = b.trailCount;
}

void HoldStep(uintptr_t jin, bool dead, uint64_t now, double t, float dt) {
    if (dead || !jin || clockslot::CutsceneNow(now)) {
        GoOut(dead ? "the onryo is down" : !jin ? "the onryo is not found" : "a cutscene");
        return;
    }
    const Config c = CurrentConfig();
    const int side = g_hold.side();
    g_handAt[side].store(now, std::memory_order_relaxed);
    HoldIn in;
    in.t = t;
    in.burn = dt;
    float q[4] = {}, head[3] = {}, hq[4] = {};
    // A menu (the world stands still) or a seal being made: the hand's motion is no throw.
    in.valid = xr::HandPose(side, in.hand, q) && dt > 0.0f && !xr::HandSignsMuteFists();
    in.grip = xr::FistGripHeld(side);  // the player's own: the grip for grabs is kept off this hand
    if (xr::HeadPose(head, hq)) ForwardOf(hq, in.headForward);
    const HoldOut o = g_hold.Update(in, c);
    if (o.gripSlow && g_slowSaid++ < 3) {
        Log("%s: the grip let go at %.1f m/s (under %.1f, or thrown back): the fire stays in the hand", kName, o.slowSpeed,
            c.throwSpeed);
    }
    if (o.expired) {
        GoOut("its time, not thrown");
        return;
    }
    if (o.thrown != Throw::None) {
        ThrowIt(jin, o, side);
        return;
    }
    const float strength = HeldStrength(g_hold.age(), c.holdS);
    xr::TouchBuzz(side, 0.05f + 0.04f * static_cast<float>(std::sin(t * 23.0) * std::sin(t * 7.3)));
    jutsusound::SetLoop(Sound::OnibiCrackle, 0.8f * strength, jutsusynth::PanFor(side));
    std::lock_guard lock(g_sceneLock);
    g_scene.held = true;
    g_scene.side = side;
    g_scene.strength = strength;
    g_scene.size = g_numbers.size;
    g_scene.palmCm = c.palmCm;
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    static double last = 0.0;
    const double t = NowS();
    const float dt = last > 0.0 ? arthelp::WorldStep(static_cast<float>(t - last), blockhit::GameTimeScale()) : 0.0f;
    last = t;
    artflight::Tick(jin, now);
    Asked ask;
    {
        std::lock_guard lock(g_askLock);
        ask = g_ask;
        g_ask.at = 0;
    }
    if (ask.at) Light(jin, dead, ask, now, t);
    if (g_hold.held()) HoldStep(jin, dead, now, t, dt);
    FlightStep(jin, dt);
    if ((g_hold.held() || g_ball.fly.used) && now - g_lastLog >= kLogEveryMs) {
        g_lastLog = now;
        Log("%s 10 s: %s; %s", kName, g_hold.held() ? "burning in a hand" : "in no hand",
            g_ball.fly.used ? "a ball in flight" : "none in flight");
    }
}

// The jutsu gate's cast (the XR thread).
bool Cast(const jutsu::CastIn& in) {
    const char* no = !CurrentConfig().on ? "onibi.txt says off"
                     : g_busy.load(std::memory_order_relaxed) ? "the fire already burns: throw it first"
                                                              : nullptr;
    if (no) {
        Log("%s: REFUSED: %s (nothing spent)", kName, no);
        jutsu::Say(in.spell, CurrentConfig().on ? "the fire already burns: throw it" : jutsu::WhyFor(no));
        return false;
    }
    std::lock_guard lock(g_askLock);
    g_ask = Asked{in, GetTickCount64()};
    g_busy.store(true, std::memory_order_relaxed);
    return true;
}

[[maybe_unused]] const bool g_registered = jutsu::Register({.id = kName, .cast = Cast, .gameStep = GameStep});

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_configLock);
        g_config = c;
    }
    Log("%s: %s: %s, hold %.0f s, speed %.0f m/s, range %.0f m, cone %.0f deg, assist %.2f, throw %.1f m/s, flick %.1f "
        "m/s, size %.2f, palm %.0f cm, damage %.2f strikes, carrier %s, rank %s",
        kName, exists ? "onibi.txt" : "no onibi.txt (the defaults)", c.on ? "on" : "OFF", c.holdS, c.speed / 100.0f,
        c.rangeCm / 100.0f, c.coneDeg, c.assist, c.throwSpeed, c.flickSpeed, c.size, c.palmCm, c.strikes,
        c.own ? "own (a test)" : "auto", arthelp::RankName(c.rank));
    if (c.badLines > 0) {
        Log("%s: %d line(s) of onibi.txt not understood, the first: \"%s\"", kName, c.badLines, c.firstBad.c_str());
    }
}

void SetRank(int rank) { g_rankOverride.store(rank, std::memory_order_relaxed); }

bool InHand(int side) {
    if (side < 0 || side > 1) return false;
    const uint64_t at = g_handAt[side].load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= 300;  // the game's thread stopped: not for long
}

bool FireScene(uint64_t now, flame::Scene* out) {
    *out = flame::Scene();
    SceneState s;
    {
        std::lock_guard lock(g_sceneLock);
        for (Burst& b : g_scene.bursts) {
            if (b.at && now > b.at && now - b.at > static_cast<uint64_t>(kBurstS * 1000.0f)) b = Burst{};
        }
        s = g_scene;
    }
    int count = 0;
    const float time = flame::ShaderTime(now);
    float center[3] = {};
    const float strength = s.held ? s.strength : s.flying ? 1.0f : 0.0f;
    if (!s.held) std::memcpy(center, s.ball, sizeof(center));
    if (strength > 0.0f && (!s.held || BallInHand(s.side, s.palmCm, center))) {
        count += BallTongues(center, s.size, strength, time, out->tongue);
        out->core = true;
        for (int k = 0; k < 3; ++k) out->coreFrom[k] = out->coreTo[k] = center[k];
        out->coreFrom[2] -= 1.5f * s.size;
        out->coreTo[2] += 1.5f * s.size;
        out->coreRadius = kBallCore * s.size * strength;
        if (!s.held) count += TrailTongues(s.trail, s.trailCount, s.size, out->tongue + count);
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
