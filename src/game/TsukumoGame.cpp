#include "game/TsukumoGame.h"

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
#include "game/TorsoGadgets.h"
#include "xr/HeadTracking.h"

namespace tsv::tsukumo {
namespace {

using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;   // a person's feet, the world (cm)
constexpr double kFoesEveryS = 0.1;   // the enemies near read this often
constexpr uint64_t kStaleMs = 1500;
constexpr uint64_t kLogEveryMs = 10000;
constexpr int kMostFlashes = 4;
constexpr float kHumLevel = 0.35f;    // a bed, under the fight

std::mutex g_configLock;
Config g_config;

struct Asked {
    jutsu::CastIn in;
    uint64_t at = 0;  // 0 none
};
std::mutex g_askLock;
Asked g_ask;

// The game's thread. The ring's clock is the world's (ArtHelp.h WorldStep).
Ring g_ring;
double g_clock = 0.0;
double g_startAt = 0.0;
uint64_t g_lastLog = 0;
float g_feet[3] = {};
Foe g_foes[32];
int g_foeCount = 0;
double g_foesAt = -1.0;
uint32_t g_wallsSaid = 0;

struct Strike {
    artflight::Flight fly;
    int index = -1;   // its place in the ring; -1: the ring was renewed meanwhile
    int number = 0;   // which strike of the cast
    int of = 0;
    float cm = 0.0f;  // to its enemy at the launch
};
Strike g_strikes[kMostKunai];

// What the overlays draw (Placed, SpiritScene), under g_shownLock.
struct Flash {
    uint64_t at = 0;
    float place[3] = {};
    int seed = 0;
};
struct ShownState {
    bool up = false;
    int count = 0;
    double clock = 0.0;      // the ring's own time at `atS`
    double atS = 0.0;
    float scale = 1.0f;      // how fast it runs
    float radius = 60.0f, height = 45.0f, clear = 1.0f;
    float alpha[kMostKunai] = {};
    bool flying[kMostKunai] = {};
    float flyAt[kMostKunai][3] = {};
    float flyDir[kMostKunai][3] = {};
    Flash flashes[kMostFlashes];
};
std::mutex g_shownLock;
ShownState g_shown;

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
    c.rank = jutsu::RankNow(jutsu::Spell::Tsukumo, c.rank);
    return c;
}

int CarrierNow(const Config& c) { return c.own ? -1 : Carrier(artflight::Loaded); }

// The player's eyes (cm, the world) and the way they look.
bool Eyes(float at[3], float view[3]) {
    camera::EyePose eye{};
    if (!camera::GetEyePose(&eye) || !eye.valid || !std::isfinite(eye.position[0] + eye.position[1] + eye.position[2])) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        at[k] = eye.position[k];
        view[k] = (eye.viewSign < 0.0f ? -1.0f : 1.0f) * eye.view[k];
    }
    return true;
}

void PostAt(Sound sound, const float at[3]) {
    float pan = 0.0f, gain = 1.0f;
    camera::EyePose eye{};
    if (camera::GetEyePose(&eye) && eye.valid) arthelp::PanGain(eye.position, eye.right, at, &pan, &gain);
    jutsusound::Post(sound, gain, pan);
}

void AddFlash(const float at[3], int seed) {
    std::lock_guard lock(g_shownLock);
    Flash* f = &g_shown.flashes[0];
    for (Flash& one : g_shown.flashes) {
        if (one.at < f->at) f = &one;  // a free one (0), else the oldest
    }
    f->at = GetTickCount64();
    std::memcpy(f->place, at, sizeof(f->place));
    f->seed = seed;
}

void SayEnd(const char* why) {
    jutsusound::SetLoop(Sound::TsukumoHum, 0.0f, 0.0f);
    Log("%s: ENDS (%s) after %.1f s: %d strikes sent, %d hits; %d still flying", kName, why, g_clock - g_startAt,
        g_ring.made(), g_ring.hits(), g_ring.Flying());
}

// The cast asked: the ring formed now (and paid). A ring already up is renewed.
void Form(uintptr_t jin, bool dead, const Asked& ask, uint64_t now) {
    const char* no = now > ask.at && now - ask.at > kStaleMs ? "the cast went stale (the camera update did not run)"
                     : !jin                                  ? "the onryo is not found"
                     : dead                                  ? "the onryo is down"
                                                             : nullptr;
    const bool pays = ask.in.pay == jutsu::Pay::Resolve && ask.in.ki > 0.0f;
    if (!no && pays && !ki::Pay(jutsu::Base(), jutsu::AbilityOf(ask.in.spell), ask.in.ki)) no = "its Ki could not be paid";
    if (no) {
        jutsusound::Post(Sound::Fizzle);
        jutsu::Refund(ask.in.spell, no);
        return;
    }
    const Config c = CurrentConfig();
    const bool renewed = g_ring.up();
    for (Strike& s : g_strikes) s.index = -1;  // the ones in the air are no longer the ring's
    Numbers n = NumbersFor(c, ask.in.empowered);
    if (ask.in.classPower != 1.0f) {  // the class's school (Classes.h): more kunai, out longer
        n.kunai = Scaled(n.kunai, ask.in.classPower, kMostKunai);
        n.lifeS *= ask.in.classPower;
    }
    g_ring.Start(n, g_clock);
    g_startAt = g_clock;
    g_wallsSaid = 0;
    const int carrier = CarrierNow(c);
    jutsusound::Post(Sound::TsukumoSummon, 0.7f);  // under the school's cast sound (the gate's)
    jutsusound::SetLoop(Sound::TsukumoHum, kHumLevel, 0.0f);
    xr::CuePulse(0.35f, 120);
    Log("%s: UP%s (%s, rank %s): %d spirit kunai circle the onryo %.0f cm out, %.0f cm below the eyes, for %.0f s or %d "
        "strikes; every %.1f s one flies at the enemy looked at (within %.0f deg), else the nearest, %swithin %.0f m; they "
        "fly on %s (%d); %.2f %s paid",
        kName, renewed ? " (renewed)" : "", ask.in.empowered ? "two hands" : "one hand", arthelp::RankName(c.rank), n.kunai,
        c.radiusCm, c.heightCm, n.lifeS, n.strikes, n.everyS, c.gazeDeg, n.unaware ? "aware or not, " : "in the fight, ",
        c.rangeCm / 100.0f, carrier >= 0 ? torsogadgets::AmmoName(carrier) : "the mod's own", carrier,
        pays ? ask.in.ki : 0.0f, ki::Unit());
    if (n.unawareAsked) Log("%s: III \"Kakure-tsukumo\" (silent strikes at the unaware) is NOT built yet", kName);
}

// The enemies near (read at most every kFoesEveryS): their chests, and who is in the fight.
void ReadFoes(double t, float range) {
    if (g_foesAt >= 0.0 && t - g_foesAt < kFoesEveryS) return;
    g_foesAt = t;
    static debugtools::NearFoe list[32];
    debugtools::FoeCount census;
    g_foeCount = debugtools::AllFoesNear(list, 32, range + 300.0f, &census);
    for (int i = 0; i < g_foeCount; ++i) {
        Foe f;
        f.who = list[i].who;
        f.chest[0] = g_feet[0] + list[i].dx;
        f.chest[1] = g_feet[1] + list[i].dy;
        f.chest[2] = g_feet[2] + list[i].dz + kunai::kChestCm;
        f.aware = list[i].aware;
        g_foes[i] = f;
    }
}

// Kunai `index` sent at the picked foe from its place in the ring; not when a wall is between (the
// foe is left out until the enemies are read again, so the next frame picks another).
void Send(uintptr_t jin, int index, const Pick& pick, const Config& c, const float center[3]) {
    Foe& foe = g_foes[pick.index];
    artflight::Ask ask;
    float tangent[3];
    OrbitPlace(index, g_ring.count(), static_cast<float>(g_clock - g_startAt), center, c.radiusCm, ask.from, tangent);
    // From the body to the ring too: the ring itself may reach through a wall beside you.
    float wall[3] = {};
    if (artflight::SolidBetween(center, ask.from) || artflight::SolidBetween(ask.from, foe.chest, wall)) {
        foe.blocked = true;
        if (g_wallsSaid++ < 5) {
            Log("%s: %llX at %.1f m has something solid between (at (%.0f, %.0f, %.0f)): not struck", kName,
                static_cast<unsigned long long>(foe.who), pick.cm / 100.0f, wall[0], wall[1], wall[2]);
        }
        return;
    }
    for (int k = 0; k < 3; ++k) ask.line[k] = foe.chest[k] - ask.from[k];
    ask.name = kName;
    ask.ammo = CarrierNow(c);
    ask.jin = jin;
    ask.groundZ = g_feet[2];
    ask.who = foe.who;
    std::memcpy(ask.chest, foe.chest, sizeof(ask.chest));
    ask.speed = c.speed;
    ask.strikes = c.damage;
    Strike* s = nullptr;
    for (Strike& one : g_strikes) {
        if (!one.fly.used) s = &one;
    }
    Strike sent;
    if (!s || !artflight::Launch(ask, &sent.fly)) {
        g_ring.Failed(g_clock);
        return;
    }
    g_ring.Launched(index, g_clock);
    sent.index = index;
    sent.number = g_ring.made();
    sent.of = g_ring.numbers().strikes;
    sent.cm = pick.cm;
    *s = sent;
    PostAt(Sound::TsukumoLaunch, ask.from);
    Log("%s: kunai %d of %d at %llX (%.1f m, %s%s): sent on %s%s; %d in reach, %d behind a wall, %d left in the ring", kName,
        sent.number, sent.of, static_cast<unsigned long long>(foe.who), pick.cm / 100.0f,
        pick.looked ? "looked at" : "the nearest", foe.aware ? "" : ", unaware",
        sent.fly.own ? "the MOD'S OWN: " : "the game's ", sent.fly.own ? sent.fly.ownWhy : torsogadgets::AmmoName(sent.fly.ammo),
        pick.inReach, pick.blocked, g_ring.InRing());
}

void StrikesStep(float dt) {
    for (Strike& s : g_strikes) {
        if (!s.fly.used) continue;
        const artflight::Ended end = artflight::Step(&s.fly, dt);
        if (!end.over) continue;
        g_ring.Landed(s.index, g_clock, end.hit);
        if (end.hit) {
            PostAt(Sound::TsukumoHit, end.place);
            AddFlash(end.place, s.number);
        }
        Log("%s: kunai %d of %d at %llX (%.1f m): %s after %.2f s (%s; it came %.0f cm from the chest; steered %d times, %d "
            "refused)%s",
            kName, s.number, s.of, static_cast<unsigned long long>(s.fly.who), s.cm / 100.0f, end.hit ? "HIT" : "MISSED",
            s.fly.t, end.why, s.fly.closest, s.fly.steered, s.fly.refused,
            g_ring.up() && s.index >= 0 ? "; it reforms in the ring" : "");
        s = Strike{};
    }
}

void Publish(const Config& c, double nowS, float scale) {
    std::lock_guard lock(g_shownLock);
    ShownState& s = g_shown;
    s.up = g_ring.up();
    s.count = g_ring.count();
    s.clock = g_clock - g_startAt;
    s.atS = nowS;
    s.scale = scale;
    s.radius = c.radiusCm;
    s.height = c.heightCm;
    s.clear = c.clear;
    for (int i = 0; i < kMostKunai; ++i) {
        s.alpha[i] = s.up ? g_ring.Shown(i, g_clock) : 0.0f;
        s.flying[i] = false;
    }
    for (const Strike& one : g_strikes) {
        if (!one.fly.used || one.index < 0) continue;
        s.flying[one.index] = true;
        std::memcpy(s.flyAt[one.index], one.fly.last, sizeof(one.fly.last));
        std::memcpy(s.flyDir[one.index], one.fly.dir, sizeof(one.fly.dir));
    }
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    static double last = 0.0;
    const double t = NowS();
    const float real = last > 0.0 ? static_cast<float>(t - last) : 0.0f;
    const float dt = arthelp::WorldStep(real, blockhit::GameTimeScale());
    last = t;
    g_clock += dt;
    Asked ask;
    {
        std::lock_guard lock(g_askLock);
        ask = g_ask;
        g_ask.at = 0;
    }
    if (ask.at) Form(jin, dead, ask, now);
    bool flying = false;
    for (const Strike& s : g_strikes) flying = flying || s.fly.used;
    if (!g_ring.up() && !flying) return;  // its last step published nothing shown
    const Config c = CurrentConfig();
    if (g_ring.up()) {
        float eye[3] = {}, view[3] = {};
        if (dead || !jin || clockslot::CutsceneNow(now)) {
            g_ring.Stop();
            SayEnd(dead ? "the onryo is down" : !jin ? "the onryo is not found" : "a cutscene");
        } else if (dt > 0.0f) {
            const bool placed = ReadValue(jin + kPlace, &g_feet) && Eyes(eye, view);
            Pick pick;
            if (placed) {
                ReadFoes(t, c.rangeCm);
                uintptr_t taken[kMostKunai];
                int takenCount = 0;
                for (const Strike& s : g_strikes) {
                    if (s.fly.used) taken[takenCount++] = s.fly.who;
                }
                const float center[3] = {eye[0], eye[1], eye[2] - c.heightCm};
                pick = PickTarget(g_foes, g_foeCount, center, c.rangeCm, g_ring.numbers().unaware, taken, takenCount, eye,
                                  view, c.gazeDeg);
                const RingStep step = g_ring.Update(g_clock, pick.index >= 0);
                if (step.launch) Send(jin, step.index, pick, c, center);
                if (step.ended != End::None) SayEnd(EndName(step.ended));
            } else if (const RingStep step = g_ring.Update(g_clock, false); step.ended != End::None) {
                SayEnd(EndName(step.ended));
            }
            if (g_ring.up() && now - g_lastLog >= kLogEveryMs) {
                g_lastLog = now;
                int aware = 0;
                for (int i = 0; i < g_foeCount; ++i) aware += g_foes[i].aware ? 1 : 0;
                Log("%s 10 s: up, %d in the ring, %d flying, %d reforming; %d strikes left, %.1f s left; %d enemies near (%d "
                    "in the fight), %d in reach, %d behind a wall",
                    kName, g_ring.InRing(), g_ring.Flying(), g_ring.Reforming(), g_ring.strikesLeft(), g_ring.leftS(g_clock),
                    g_foeCount, aware, pick.inReach, pick.blocked);
            }
        }
    }
    StrikesStep(dt);
    Publish(c, t, real > 1.0e-4f ? dt / real : 1.0f);
}

// The jutsu gate's cast (the XR thread).
bool Cast(const jutsu::CastIn& in) {
    if (!CurrentConfig().on) {
        Log("%s: REFUSED: tsukumo.txt says off (nothing spent)", kName);
        jutsu::Say(in.spell, jutsu::WhyFor("says off"));
        return false;
    }
    std::lock_guard lock(g_askLock);
    g_ask = Asked{in, GetTickCount64()};
    return true;
}

[[maybe_unused]] const bool g_registered = jutsu::Register({.id = kName, .cast = Cast, .gameStep = GameStep});

// Each shown kunai now: its place, its way, how much of it shows.
struct At {
    int index = 0;
    bool flying = false;
    float at[3] = {}, dir[3] = {};
    float shown = 1.0f;
};
int Now(const ShownState& s, At* out) {
    float eye[3] = {}, view[3] = {}, hands[2][3] = {};
    const bool eyes = s.up && Eyes(eye, view);
    const bool known[2] = {camera::HandGripWorld(0, hands[0], 250), camera::HandGripWorld(1, hands[1], 250)};
    const float center[3] = {eye[0], eye[1], eye[2] - s.height};
    double since = NowS() - s.atS;
    since = since < 0.0 ? 0.0 : since > 0.1 ? 0.1 : since;
    const float clock = static_cast<float>(s.clock + since * s.scale);
    int count = 0;
    for (int i = 0; i < kMostKunai; ++i) {
        At a;
        a.index = i;
        if (s.flying[i]) {
            a.flying = true;
            std::memcpy(a.at, s.flyAt[i], sizeof(a.at));
            std::memcpy(a.dir, s.flyDir[i], sizeof(a.dir));
        } else if (eyes && i < s.count && s.alpha[i] > 0.02f) {
            OrbitPlace(i, s.count, clock, center, s.radius, a.at, a.dir);
            a.shown = s.alpha[i] * Clear(a.at, eye, view, hands, known, s.clear);
            if (a.shown < 0.05f) continue;
        } else {
            continue;
        }
        out[count++] = a;
    }
    return count;
}

ShownState Shown() {
    std::lock_guard lock(g_shownLock);
    const uint64_t now = GetTickCount64();
    for (Flash& f : g_shown.flashes) {
        if (f.at && now > f.at && now - f.at > static_cast<uint64_t>(kSparkS * 1000.0f)) f = Flash{};
    }
    return g_shown;
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_configLock);
        g_config = c;
    }
    Log("%s: %s: %s, %d kunai, life %.0f s, %d strikes, every %.1f s, range %.0f m, gaze %.0f deg, radius %.0f cm, %.0f cm "
        "below the eyes, clear %.2f, speed %.0f m/s, damage %.2f strikes, carrier %s, rank %s%s",
        kName, exists ? "tsukumo.txt" : "no tsukumo.txt (the defaults)", c.on ? "on" : "OFF", c.kunai, c.lifeS, c.strikes,
        c.everyS, c.rangeCm / 100.0f, c.gazeDeg, c.radiusCm, c.heightCm, c.clear, c.speed / 100.0f, c.damage,
        c.own ? "own (a test)" : "auto", arthelp::RankName(c.rank), c.unaware ? ", UNAWARE enemies too (a test of III)" : "");
    if (c.badLines > 0) {
        Log("%s: %d line(s) of tsukumo.txt not understood, the first: \"%s\"", kName, c.badLines, c.firstBad.c_str());
    }
}

int Placed(gadgetmesh::Placed* out, int most) {
    At at[kMostKunai];
    const int n = Now(Shown(), at);
    int count = 0;
    for (int i = 0; i < n && count < most; ++i) {
        gadgetmesh::Placed p;
        p.shape = gadgetmesh::kKunai;
        if (!KunaiFrame(at[i].dir, at[i].flying ? 0.0f : kTipDownDeg, p.x, p.y, p.z)) continue;
        for (int k = 0; k < 3; ++k) {
            p.x[k] *= at[i].shown;
            p.y[k] *= at[i].shown;
            p.z[k] *= at[i].shown;
            p.origin[k] = at[i].at[k];
            p.tint[k] = kTint[k];
        }
        out[count++] = p;
    }
    return count;
}

bool SpiritScene(uint64_t now, flame::Scene* out) {
    *out = flame::Scene();
    const ShownState s = Shown();
    At at[kMostKunai];
    const int n = Now(s, at);
    int count = 0;
    for (int i = 0; i < n && count < flame::kTongues; ++i) Wisp(at[i].at, at[i].shown, at[i].index, &out->tongue[count++]);
    for (const Flash& f : s.flashes) {
        if (!f.at || now < f.at) continue;
        flame::Tongue flash[4];
        const int m = HitFlash(f.place, static_cast<float>(now - f.at) / 1000.0f, f.seed, flash);
        for (int i = 0; i < m && count < flame::kTongues; ++i) out->tongue[count++] = flash[i];
    }
    if (count == 0) return false;
    out->count = count;
    out->strength = 1.0f;
    out->intensity = 1.0f;
    const int ramp = flame::RampIndex("spirit");
    const flame::Ramp& r = flame::kRamps[ramp >= 0 ? ramp : 0];
    std::memcpy(out->color, r.color, sizeof(out->color));
    out->dark = r.dark;
    out->rim = r.rim;
    return true;
}

}  // namespace tsv::tsukumo
