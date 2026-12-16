#include "game/TsukumoGame.h"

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

namespace tsv::tsukumo {
namespace {

using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;   // a person's feet, the world (cm)
constexpr float kFlightMostS = 2.0f;
constexpr double kFoesEveryS = 0.1;   // the enemies near read this often
constexpr uint64_t kLogEveryMs = 10000;
constexpr float kChestFromFeetCm = 120.0f;  // the ring's height above the onryō's feet without the eyes
constexpr int kMostFlashes = 4;
constexpr float kHumLevel = 0.7f;

std::mutex g_configLock;
Config g_config;
std::atomic<int> g_rankOverride{0};

std::mutex g_askLock;
bool g_asked = false;
CastAsk g_ask;
uint64_t g_askAt = 0;
std::atomic<bool> g_up{false};

// The game's thread.
Ring g_ring;
double g_startS = 0.0;
uint64_t g_lastLog = 0;
uint64_t g_failSaid = 0;
float g_center[3] = {};
bool g_centerKnown = false;
debugtools::NearFoe g_near[32];
Foe g_foes[32];
int g_foeCount = 0;
double g_foesAt = -1.0;
int g_carrier = -1;

struct Flight {
    bool used = false;
    int index = -1;       // its place in the ring
    int number = 0;       // which strike of the cast
    uintptr_t object = 0;
    uintptr_t vtable = 0;
    uintptr_t who = 0;
    float cm = 0.0f;      // to its enemy at the launch
    kunai::Arc arc;
    double t0 = 0.0, lastT = 0.0;
    float closest = 1.0e9f;
    float last[3] = {};
    float dir[3] = {1.0f, 0.0f, 0.0f};
    int steered = 0, refused = 0;
};
Flight g_flights[kMostKunai];

// What the overlays draw (Placed, SpiritScene), under g_shownLock.
struct Flash {
    uint64_t at = 0;
    float place[3] = {};
    int seed = 0;
};
struct ShownState {
    bool up = false;
    int count = 0;
    double startS = 0.0;
    float radius = 60.0f;
    float height = 45.0f;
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
    const int rank = g_rankOverride.load(std::memory_order_relaxed);
    if (rank > 0) c.rank = jutsuarts::ClampRank(rank);
    return c;
}

int LoadedState(int ammo) { return smokeatpoint::TemplateLoaded(ammo); }
const char* LoadedWord(int state) { return state > 0 ? "loaded" : state == 0 ? "NOT loaded" : "not known"; }

// The ring's middle (cm, the world): `height` below the eyes, else above the onryō's feet.
bool RingCenter(uintptr_t jin, float height, float out[3]) {
    camera::EyePose eye{};
    if (camera::GetEyePose(&eye) && eye.valid && std::isfinite(eye.position[0] + eye.position[1] + eye.position[2])) {
        out[0] = eye.position[0];
        out[1] = eye.position[1];
        out[2] = eye.position[2] - height;
        return true;
    }
    float feet[3] = {};
    if (jin && ReadValue(jin + kPlace, &feet)) {
        out[0] = feet[0];
        out[1] = feet[1];
        out[2] = feet[2] + kChestFromFeetCm;
        return true;
    }
    return false;
}

void PanGainAt(const float at[3], float* pan, float* gain) {
    camera::EyePose eye{};
    if (!camera::GetEyePose(&eye) || !eye.valid) {
        *pan = 0.0f;
        *gain = 1.0f;
        return;
    }
    jutsuarts::PanGain(eye.position, eye.right, at, pan, gain);
}

void AddFlash(const float at[3], int seed) {
    std::lock_guard lock(g_shownLock);
    int slot = 0;
    for (int i = 0; i < kMostFlashes; ++i) {
        if (g_shown.flashes[i].at == 0) {
            slot = i;
            break;
        }
        if (g_shown.flashes[i].at < g_shown.flashes[slot].at) slot = i;
    }
    Flash& f = g_shown.flashes[slot];
    f.at = GetTickCount64();
    std::memcpy(f.place, at, sizeof(f.place));
    f.seed = seed;
}

void Ended(End why, double t) {
    g_up.store(false, std::memory_order_relaxed);
    jutsusound::SetLoop(Sound::TsukumoHum, 0.0f, 0.0f);
    Log("%s: ENDS (%s) after %.1f s: %d strikes made, %d hits; %d still flying", kName, EndName(why), t - g_startS,
        g_ring.made(), g_ring.hits(), g_ring.Flying());
}

// The cast asked: the ring formed now (and paid).
void Form(uintptr_t jin, bool dead, const CastAsk& ask, uint64_t askAt, uint64_t now, double t) {
    if (now > askAt && now - askAt > 1500) {
        Log("%s: the cast went stale (the camera update did not run for %.1f s): nothing formed, nothing spent", kName,
            (now - askAt) / 1000.0);
        g_up.store(g_ring.up(), std::memory_order_relaxed);
        return;
    }
    if (!jin || dead) {
        Log("%s: REFUSED at the forming: %s: nothing spent", kName, !jin ? "the onryo is not found" : "the onryo is down");
        g_up.store(g_ring.up(), std::memory_order_relaxed);
        return;
    }
    const Config c = CurrentConfig();
    char paid[96] = "free";
    if (ask.payKi > 0.0f && ask.payAs != ki::Ability::Count) {
        if (!ki::Pay(jutsu::Base(), ask.payAs, ask.payKi)) {
            Log("%s: REFUSED at the spend: %.2f %s could not be paid: nothing formed", kName, ask.payKi, ki::Unit());
            g_up.store(g_ring.up(), std::memory_order_relaxed);
            return;
        }
        std::snprintf(paid, sizeof(paid), "%.2f %s paid", ask.payKi, ki::Unit());
    }
    const bool renewed = g_ring.up();
    const Numbers n = NumbersFor(c, ask.empowered);
    g_ring.Start(n, t);
    g_startS = t;
    g_up.store(true, std::memory_order_relaxed);
    g_carrier = Carrier(LoadedState);
    g_centerKnown = RingCenter(jin, c.heightCm, g_center);
    float pan = 0.0f, gain = 1.0f;
    jutsusound::Queue(Sound::TsukumoSummon, pan, gain, "tsukumo's summons");
    jutsusound::SetLoop(Sound::TsukumoHum, kHumLevel, 0.0f);
    xr::CuePulse(0.35f, 120);
    Log("%s: UP%s (%s, x%.2f, rank %s): %d spirit kunai circle the onryo %.0f cm out, %.0f cm below the eyes, for %.0f s "
        "or %d strikes; every %.1f s one flies at the nearest enemy %swithin %.0f m at %.0f m/s; its carrier %s (%d) %s; %s",
        kName, renewed ? " (renewed)" : "", ask.empowered ? "two hands" : "one hand", ask.power,
        jutsuarts::RankName(c.rank), n.kunai, c.radiusCm, c.heightCm, n.lifeS, n.strikes, n.everyS,
        n.unaware ? "(aware or not) " : "in the fight ", c.rangeCm / 100.0f, c.speed / 100.0f,
        g_carrier >= 0 ? torsogadgets::AmmoName(g_carrier) : "NONE", g_carrier,
        g_carrier >= 0 ? LoadedWord(LoadedState(g_carrier)) : "", paid);
    if (n.unawareAsked) {
        Log("%s: III \"Kakure-tsukumo\" (silent strikes at the heads of the unaware, an assassination's Ki) is a hook, "
            "NOT built yet", kName);
    }
}

// The enemies near (read at most every kFoesEveryS): their chests, and who is in the fight.
void ReadFoes(uintptr_t jin, double t, float range) {
    if (g_foesAt >= 0.0 && t - g_foesAt < kFoesEveryS) return;
    g_foesAt = t;
    float feet[3] = {};
    g_foeCount = 0;
    if (!jin || !ReadValue(jin + kPlace, &feet)) return;
    debugtools::FoeCount census;
    const int n = debugtools::AllFoesNear(g_near, 32, range + 300.0f, &census);
    for (int i = 0; i < n; ++i) {
        Foe& f = g_foes[g_foeCount++];
        f.who = g_near[i].who;
        f.chest[0] = feet[0] + g_near[i].dx;
        f.chest[1] = feet[1] + g_near[i].dy;
        f.chest[2] = feet[2] + g_near[i].dz + kunai::kChestCm;
        f.aware = g_near[i].aware;
        f.down = false;
    }
}

// Kunai `index` sent at foe `pick` from its place in the ring.
void Send(uintptr_t jin, int index, const Pick& pick, const Config& c, double t, uint64_t now) {
    const Foe& foe = g_foes[pick.index];
    float from[3], tangent[3];
    OrbitPlace(index, g_ring.count(), static_cast<float>(t - g_startS), g_center, c.radiusCm, from, tangent);
    const float line[3] = {foe.chest[0] - from[0], foe.chest[1] - from[1], foe.chest[2] - from[2]};
    float feet[3] = {};
    const bool placed = ReadValue(jin + kPlace, &feet);
    g_carrier = Carrier(LoadedState);
    smokeatpoint::ThrowMade made;
    if (g_carrier < 0) {
        made.fail = "no kunai of the game's is loaded here (ThrowingDaggerSpirit, ThrowingDagger)";
    } else if (!placed) {
        made.fail = "the onryo's place not read";
    } else {
        smokeatpoint::ThrowAsk ask;
        ask.ammo = g_carrier;
        std::memcpy(ask.place, from, sizeof(ask.place));
        std::memcpy(ask.line, line, sizeof(ask.line));
        ask.exactSpeed = c.speed;
        ask.least = c.speed;
        ask.groundZ = feet[2];
        ask.thrower = jin;
        ask.label = "tsukumo";
        made = smokeatpoint::Throw(ask);
    }
    if (!made.object) {
        g_ring.Failed(t);
        if (now - g_failSaid >= 5000) {
            g_failSaid = now;
            Log("%s: a strike at %llX (%.1f m) NOT made: %s (no strike spent; tried again in %.1f s)", kName,
                static_cast<unsigned long long>(foe.who), pick.cm / 100.0f, made.fail, g_ring.numbers().everyS);
        }
        return;
    }
    g_ring.Launched(index, t);
    int slot = -1;
    for (int i = 0; i < kMostKunai; ++i) {
        if (!g_flights[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) slot = 0;  // never: at most kMostKunai fly
    Flight& f = g_flights[slot];
    f = Flight{};
    f.used = true;
    f.index = index;
    f.number = g_ring.made();
    f.object = made.object;
    ReadValue(made.object, &f.vtable);
    f.who = foe.who;
    f.cm = pick.cm;
    f.t0 = f.lastT = t;
    std::memcpy(f.last, from, sizeof(f.last));
    kunai::Unit(line, f.dir);
    if (!kunai::MakeArc(from, line, foe.chest, made.speed, 1.0f, &f.arc)) f.arc.aimed = false;
    float pan = 0.0f, gain = 1.0f;
    PanGainAt(from, &pan, &gain);
    jutsusound::Queue(Sound::TsukumoLaunch, pan, gain, nullptr);
    Log("%s: kunai %d of %d at %llX (%.1f m%s): sent from the ring (place %d) on %s %llX at %.0f m/s; %d in reach, %d "
        "left in the ring",
        kName, f.number, g_ring.numbers().strikes, static_cast<unsigned long long>(foe.who), pick.cm / 100.0f,
        foe.aware ? "" : ", unaware", index + 1, torsogadgets::AmmoName(g_carrier),
        static_cast<unsigned long long>(made.object), made.speed / 100.0f, pick.inReach, g_ring.InRing());
}

void FlightsStep(double t) {
    for (Flight& f : g_flights) {
        if (!f.used) continue;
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
            std::memcpy(f.last, at, sizeof(f.last));
            ReadValue(f.object + smokeatpoint::kVelocityAt, &v);
            if (kunai::Len(v) > 1.0f) kunai::Unit(v, f.dir);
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
            } else if (f.arc.aimed && enemy) {
                float want[3];
                kunai::Steer(f.arc, chest, since, dt, at, want);
                if (smokeatpoint::SetVelocity(f.object, want)) {
                    ++f.steered;
                } else {
                    ++f.refused;
                }
            }
        }
        if (!end) continue;
        const bool hit = f.closest <= kunai::kHitCm;
        g_ring.Landed(f.index, t, hit);
        float place[3] = {f.last[0], f.last[1], f.last[2]};
        if (hit && enemy) std::memcpy(place, chest, sizeof(place));
        if (hit) {
            float pan = 0.0f, gain = 1.0f;
            PanGainAt(place, &pan, &gain);
            jutsusound::Queue(Sound::TsukumoHit, pan, gain, nullptr);
            AddFlash(place, f.number);
        }
        Log("%s: kunai %d of %d at %llX (%.1f m): %s after %.2f s (%s; it came %.0f cm from the chest at the nearest; "
            "steered %d frames, %d refused)%s",
            kName, f.number, g_ring.numbers().strikes, static_cast<unsigned long long>(f.who), f.cm / 100.0f,
            hit ? "HIT" : "MISSED", since, end, f.closest, f.steered, f.refused,
            g_ring.up() ? "; it reforms in the ring" : "");
        f = Flight{};
    }
}

void Publish(const Config& c, double t) {
    std::lock_guard lock(g_shownLock);
    g_shown.up = g_ring.up();
    g_shown.count = g_ring.count();
    g_shown.startS = g_startS;
    g_shown.radius = c.radiusCm;
    g_shown.height = c.heightCm;
    for (int i = 0; i < kMostKunai; ++i) {
        g_shown.alpha[i] = g_ring.up() ? g_ring.Shown(i, t) : 0.0f;
        g_shown.flying[i] = false;
    }
    for (const Flight& f : g_flights) {
        if (!f.used || f.index < 0 || f.index >= kMostKunai) continue;
        g_shown.flying[f.index] = true;
        std::memcpy(g_shown.flyAt[f.index], f.last, sizeof(f.last));
        std::memcpy(g_shown.flyDir[f.index], f.dir, sizeof(f.dir));
    }
}

}  // namespace

bool Cast(const CastAsk& ask, const char** why) {
    const Config c = CurrentConfig();
    if (!c.on) {
        if (why) *why = "tsukumo.txt says off";
        return false;
    }
    if (why) *why = nullptr;
    std::lock_guard lock(g_askLock);
    g_ask = ask;
    g_asked = true;
    g_askAt = GetTickCount64();
    return true;
}

bool Up() { return g_up.load(std::memory_order_relaxed); }

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_configLock);
        g_config = c;
    }
    Log("%s: %s: %s, cost %.2f Ki, %d kunai, life %.0f s, %d strikes, every %.1f s, range %.0f m, radius %.0f cm, "
        "%.0f cm below the eyes, speed %.0f m/s, rank %s%s",
        kName, exists ? "tsukumo.txt" : "no tsukumo.txt (the defaults)", c.on ? "on" : "OFF", c.cost, c.kunai, c.lifeS,
        c.strikes, c.everyS, c.rangeCm / 100.0f, c.radiusCm, c.heightCm, c.speed / 100.0f, jutsuarts::RankName(c.rank),
        c.unaware ? ", UNAWARE enemies too (a test of III)" : "");
    if (c.badLines > 0) {
        Log("%s: %d line(s) of tsukumo.txt not understood, the first: \"%s\"", kName, c.badLines, c.firstBad.c_str());
    }
}

Config Settings() { return CurrentConfig(); }

void SetRank(int rank) {
    const int was = g_rankOverride.exchange(rank, std::memory_order_relaxed);
    if (was != rank) Log("%s: the tree sets its rank %s", kName, jutsuarts::RankName(rank));
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    const double t = NowS();
    const Config c = CurrentConfig();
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
    if (asked) Form(jin, dead, ask, askAt, now, t);
    if (g_ring.up()) {
        const bool cut = clockslot::CutsceneNow(now) || clockslot::MenuNow(now);
        if (dead || !jin || cut) {
            g_ring.Stop();
            Ended(End::Stopped, t);
            Log("%s: stopped: %s", kName, dead ? "the onryo is down" : !jin ? "the onryo is not found" : "a cutscene or a menu");
        } else {
            g_centerKnown = RingCenter(jin, c.heightCm, g_center) || g_centerKnown;
            ReadFoes(jin, t, c.rangeCm);
            uintptr_t taken[kMostKunai];
            int takenCount = 0;
            for (const Flight& f : g_flights) {
                if (f.used) taken[takenCount++] = f.who;
            }
            const Pick pick = g_centerKnown ? PickTarget(g_foes, g_foeCount, g_center, c.rangeCm,
                                                         g_ring.numbers().unaware, taken, takenCount)
                                            : Pick{};
            const RingStep step = g_ring.Update(t, pick.index >= 0);
            if (step.ended != End::None) {
                Ended(step.ended, t);
            } else if (step.launch && pick.index >= 0) {
                Send(jin, step.index, pick, c, t, now);
            }
            if (g_ring.up() && now - g_lastLog >= kLogEveryMs) {
                g_lastLog = now;
                int aware = 0;
                for (int i = 0; i < g_foeCount; ++i) aware += g_foes[i].aware ? 1 : 0;
                Log("%s 10 s: up, %d in the ring, %d flying, %d reforming; %d strikes left, %.1f s left; %d enemies "
                    "near (%d in the fight), %d in reach, the nearest %.1f m",
                    kName, g_ring.InRing(), g_ring.Flying(), g_ring.Reforming(), g_ring.strikesLeft(), g_ring.leftS(t),
                    g_foeCount, aware, pick.inReach, pick.index >= 0 ? pick.cm / 100.0f : -1.0f);
            }
        }
    }
    FlightsStep(t);
    Publish(c, t);
}

int Placed(uint64_t now, gadgetmesh::Placed* out, int most) {
    (void)now;
    ShownState s;
    {
        std::lock_guard lock(g_shownLock);
        s = g_shown;
    }
    int count = 0;
    const double t = NowS();
    float center[3] = {};
    const bool centerKnown = s.up && RingCenter(0, s.height, center);
    for (int i = 0; i < kMostKunai && count < most; ++i) {
        float at[3], dir[3];
        float scale = 1.0f;
        if (s.flying[i]) {
            std::memcpy(at, s.flyAt[i], sizeof(at));
            std::memcpy(dir, s.flyDir[i], sizeof(dir));
        } else if (centerKnown && i < s.count && s.alpha[i] > 0.02f) {
            OrbitPlace(i, s.count, static_cast<float>(t - s.startS), center, s.radius, at, dir);
            scale = 0.3f + 0.7f * s.alpha[i];
        } else {
            continue;
        }
        gadgetmesh::Placed& p = out[count];
        p = gadgetmesh::Placed();
        p.shape = gadgetmesh::kKunai;
        if (!KunaiFrame(dir, s.flying[i] ? 0.0f : kTipDownDeg, p.x, p.y, p.z)) continue;
        for (int k = 0; k < 3; ++k) {
            p.x[k] *= scale;
            p.y[k] *= scale;
            p.z[k] *= scale;
            p.origin[k] = at[k];
            p.tint[k] = kTint[k];
        }
        ++count;
    }
    return count;
}

bool SpiritScene(uint64_t now, flame::Scene* out) {
    *out = flame::Scene();
    ShownState s;
    {
        std::lock_guard lock(g_shownLock);
        s = g_shown;
        for (Flash& f : g_shown.flashes) {
            if (f.at && now > f.at && now - f.at > static_cast<uint64_t>(kSparkS * 1000.0f)) f = Flash{};
        }
    }
    int count = 0;
    const double t = NowS();
    float center[3] = {};
    const bool centerKnown = s.up && RingCenter(0, s.height, center);
    for (int i = 0; i < kMostKunai && count < flame::kTongues; ++i) {
        float at[3], dir[3];
        float shown = 1.0f;
        if (s.flying[i]) {
            std::memcpy(at, s.flyAt[i], sizeof(at));
        } else if (centerKnown && i < s.count && s.alpha[i] > 0.02f) {
            OrbitPlace(i, s.count, static_cast<float>(t - s.startS), center, s.radius, at, dir);
            shown = s.alpha[i];
        } else {
            continue;
        }
        Wisp(at, shown, i, &out->tongue[count++]);
    }
    for (const Flash& f : s.flashes) {
        if (!f.at || now < f.at) continue;
        flame::Tongue flash[4];
        const int n = HitFlash(f.place, static_cast<float>(now - f.at) / 1000.0f, f.seed, flash);
        for (int i = 0; i < n && count < flame::kTongues; ++i) out->tongue[count++] = flash[i];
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
