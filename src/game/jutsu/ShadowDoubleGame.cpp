#include "game/jutsu/ShadowDoubleGame.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/EnemyReactionGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/RealHit.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::shadowdouble {
namespace {

using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;  // a person's feet, the world (cm)
constexpr int kStun = 3;             // EnemyReactionGame.h: the game's Stun reaction
constexpr uint64_t kBannerMs = 1800;
constexpr uint64_t kSummaryMs = 10000;
constexpr int kMostFoes = 32;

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

// ghost_host.txt (the switch reads write, any thread reads).
std::mutex g_settingsLock;
Settings g_settings;

Settings SettingsNow() {
    std::lock_guard lock(g_settingsLock);
    return g_settings;
}

// The double (the XR thread calls it, the camera update runs it, the render thread copies it).
std::mutex g_lock;
Double g_double;
float g_home[3] = {};       // where it stands beside the onryō (the camera update keeps it)
float g_heading = 0.0f;     // the onryō's gaze (rad)
bool g_homeKnown = false;
uintptr_t g_jin = 0;        // the onryō it was called by (a load makes a new one: it ends)
uint64_t g_lastStep = 0;
uint64_t g_lastSummary = 0;
float g_aimedM = 0.0f;      // the aimed echo's enemy, from the onryō (m), for its log line
int g_kept = 0;             // strikes whose echo was kept (no other enemy, or no hit)

// --- The art (JutsuArts.h), the XR thread's ---------------------------------------------------------

bool Cast(const jutsu::CastIn& in) {
    const Settings s = SettingsNow();
    if (!s.on) {
        Log("%s: NOT cast: ghost_host.txt says off (nothing spent)", kName);
        jutsu::Say(in.spell, jutsu::WhyFor("says off"));
        return false;
    }
    if (realhit::JinIsDead() || realhit::JinIsDowned()) {
        Log("%s: NOT cast: the onryō is down (nothing spent)", kName);
        jutsu::Say(in.spell, jutsu::WhyFor("down"));
        return false;
    }
    const int rank = jutsu::RankNow(jutsu::Spell::GhostHost, s.rank);
    const Plan plan = PlanFor(s, rank, in.power * in.classPower);  // x the class's school (Classes.h)
    const uint64_t now = GetTickCount64();
    int left = 0;
    bool already = false;
    {
        std::lock_guard lock(g_lock);
        if (g_double.up()) {
            already = true;
            left = g_double.left();
        } else {
            g_double.Begin(now, plan);
            g_homeKnown = false;
            g_jin = 0;
            g_kept = 0;
            g_lastSummary = now;
        }
    }
    if (already) {
        Log("%s: REFUSED: the double is already out (%d echo(es) left): nothing spent", kName, left);
        jutsu::Say(in.spell, jutsu::WhyFor("already out"));
        return false;
    }
    char paid[64] = "free";
    if (in.pay == jutsu::Pay::Resolve) {
        const bool spent = ki::Pay(jutsu::Base(), ki::Ability::GhostHost, in.ki);
        std::snprintf(paid, sizeof(paid), "%.2f %s%s", in.ki, ki::Unit(), spent ? " spent" : " NOT spent");
    }
    xr::CuePulse(0.4f, 120);
    char banner[64];
    std::snprintf(banner, sizeof(banner), "%s: %d echoes, %.0f s", kName, plan.echoes, plan.seconds);
    xr::debugpanellayer::ShowBanner(banner, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    Log("%s: CAST: the double steps out (rank %s%s): the next %d strike(s) that land echo on the nearest other "
        "enemy within %.1f m (%.2f strike(s) of his floor each%s), for %.0f s; paid %s",
        kName, RankName(plan.rank), in.empowered ? ", two hands: one echo more" : "", plan.echoes,
        plan.reachCm / 100.0f, plan.strikes, plan.stagger ? ", and a stun but on a boss" : "", plan.seconds, paid);
    return true;
}

// --- The camera update ------------------------------------------------------------------------------

// The pending echo's enemy: the nearest other within reach, else the echo is kept.
void AimEcho(uintptr_t jin, const Plan& plan, uint64_t now) {
    Pending p;
    float home[3] = {};
    {
        std::lock_guard lock(g_lock);
        if (!g_double.NeedsAim()) return;
        p = g_double.pending();
        std::memcpy(home, g_home, sizeof(home));
    }
    float jinAt[3] = {};
    static debugtools::NearFoe around[kMostFoes];  // the camera update only
    Foe foes[kMostFoes];
    int n = 0;
    if (ReadValue(jin + kPlace, &jinAt)) {
        n = debugtools::AllFoesNear(around, kMostFoes, plan.reachCm + 100.0f, nullptr);
        n = n < 0 ? 0 : n > kMostFoes ? kMostFoes : n;
        for (int i = 0; i < n; ++i) {
            foes[i].who = realhit::StrikableNow(around[i].who) ? around[i].who : 0;  // up, on foot, no ally
            foes[i].dx = around[i].dx;
            foes[i].dy = around[i].dy;
        }
    }
    const int pick = PickOther(foes, n, p.struck, p.struckCount, plan.reachCm);
    float feet[3] = {};
    bool down = true;
    if (pick < 0 || !debugtools::PersonNow(foes[pick].who, feet, &down) || down) {
        {
            std::lock_guard lock(g_lock);
            g_double.Resolve(false, now);
            ++g_kept;
        }
        Log("%s: a strike of %s on %llX: no other enemy within %.1f m of the onryō (%d listed): the echo is KEPT "
            "for the next strike",
            kName, KindName(p.kind), static_cast<unsigned long long>(p.struck[0]), plan.reachCm / 100.0f, n);
        return;
    }
    float to[3] = {}, hit[3] = {};
    StrikePoints(home, feet, to, hit);
    {
        std::lock_guard lock(g_lock);
        g_double.Aim(foes[pick].who, to, hit);
        g_aimedM = std::sqrt(foes[pick].dx * foes[pick].dx + foes[pick].dy * foes[pick].dy) / 100.0f;
    }
}

// The aimed echo lands: the game's hit on him, and III's stun.
void LandEcho(uintptr_t jin, const Plan& plan, uint64_t now) {
    Pending p;
    int used = 0;
    float meters = 0.0f;
    {
        std::lock_guard lock(g_lock);
        if (!g_double.Due(now)) return;
        p = g_double.pending();
        used = g_double.used();
        meters = g_aimedM;
    }
    realhit::SpellStrike r;
    float feet[3] = {};
    bool down = true;
    const bool there = debugtools::PersonNow(p.target, feet, &down) && !down;
    const bool made = there && realhit::SpellHit(jin, realhit::RayIgnore(), p.target, plan.strikes, "Bunshin's echo", &r);
    {
        std::lock_guard lock(g_lock);
        g_double.Resolve(made, now);
        if (!made) ++g_kept;
    }
    if (!made) {
        Log("%s: the echo of %s's strike (on %llX) at %llX, %.1f m away: NO hit (%s): the echo is KEPT", kName,
            KindName(p.kind), static_cast<unsigned long long>(p.struck[0]), static_cast<unsigned long long>(p.target),
            meters, !there ? "he is down or gone" : r.why ? r.why : "?");
        return;
    }
    jutsusound::Post(Sound::BunshinEcho, 0.9f);
    xr::CuePulse(0.35f, 70);
    const char* stun = "no stun (rank I or II)";
    if (plan.stagger) {
        if (r.killed) {
            stun = "no stun (it killed him)";
        } else if (r.boss || realhit::IsBoss(p.target)) {
            stun = "no stun (a boss or a duelist)";
        } else {
            stun = enemyreaction::OnAsked(p.target, jin, kStun, "Bunshin's echo")
                       ? "STUNNED (III Kage-uchi)"
                       : "the game's stun did NOT start (the `reaction:` line says why)";
        }
    }
    Log("%s: ECHO %d of %d: %s's strike on %llX echoed on %llX, %.1f m from the onryō: %s, %.1f into %.1f health "
        "(%s); %s",
        kName, used + 1, plan.echoes, KindName(p.kind), static_cast<unsigned long long>(p.struck[0]),
        static_cast<unsigned long long>(p.target), meters, r.killed ? "KILLS" : "lands", r.amount, r.before,
        r.floored ? "his floor" : "the weapon's amount", stun);
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    bool up = false;
    Plan plan;
    {
        std::lock_guard lock(g_lock);
        up = g_double.up();
        plan = g_double.plan();
        if (up && !g_jin) g_jin = jin;
    }
    if (!up) {
        g_lastStep = now;
        return;
    }
    const Settings s = SettingsNow();
    const float dt = g_lastStep && now > g_lastStep ? static_cast<float>(now - g_lastStep) / 1000.0f : 0.0f;
    g_lastStep = now;
    // Where it stands: beside the onryō, following its gaze.
    float feet[3] = {};
    if (jin && ReadValue(jin + kPlace, &feet) && std::isfinite(feet[0] + feet[1] + feet[2])) {
        float heading = 0.0f;
        std::lock_guard lock(g_lock);
        if (realhit::Gaze(&heading)) g_heading = heading;
        float want[3] = {};
        HomeOf(feet, g_heading, want);
        if (!g_homeKnown) {
            std::memcpy(g_home, want, sizeof(g_home));
            g_homeKnown = true;
        } else {
            Follow(g_home, want, dt);
        }
    }
    if (jin && !dead) {
        AimEcho(jin, plan, now);
        LandEcho(jin, plan, now);
    }
    End why = End::None;
    int used = 0, kept = 0;
    uint64_t begun = 0;
    {
        std::lock_guard lock(g_lock);
        const bool load = jin && g_jin && jin != g_jin;
        why = g_double.EndNow(now, dead || realhit::JinIsDowned(), load, !s.on);
        if (why != End::None) {
            used = g_double.used();
            kept = g_kept;
            begun = g_double.begun();
            g_double.Finish(now);
        }
    }
    if (why != End::None) {
        jutsusound::Post(Sound::BunshinFade, 0.8f);
        Log("%s: the double FADES (%s) after %.1f s: %d of %d echo(es) made, %d strike(s) kept for want of another "
            "enemy or a hit",
            kName, EndName(why), static_cast<double>(now - begun) / 1000.0, used, plan.echoes, kept);
        return;
    }
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        int left = 0;
        {
            std::lock_guard lock(g_lock);
            left = g_double.left();
        }
        Log("%s 10 s: the double is out; %d of %d echo(es) left", kName, left, plan.echoes);
    }
}

// Its row of Jutsu.h's kSpellTable has the name, signs, cost and power; its cast sound is its own (the
// double's whoosh). No `running`: a cast while it is out is refused (nothing spent), never an end.
const bool g_registered = jutsu::Register({.id = "ghost_host", .cast = &Cast, .gameStep = &GameStep,
                                           .sound = Sound::BunshinAppear, .what = "the shadow double"});

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    Settings was;
    {
        std::lock_guard lock(g_settingsLock);
        was = g_settings;
        g_settings = s;
    }
    static bool told = false;
    if (told && was == s) return;
    told = true;
    const Plan one = PlanFor(s, 1, 1.0f), two = PlanFor(s, 2, 1.0f);
    if (!s.on) {
        Log("%s: ghost_host.txt says off: the double is not called", kName);
    } else {
        Log("%s: ghost_host.txt %s: I %d echoes for %.0f s, II %d for %.0f s, III staggers too; within %.1f m, %.2f "
            "strike(s) each; test rank %d",
            kName, exists ? "there" : "not there (the defaults)", one.echoes, one.seconds, two.echoes, two.seconds,
            s.reachCm / 100.0f, s.strikes, s.rank);
    }
    if (s.oldWords > 0) {
        Log("%s: %d of Ghost Host's old word(s) in ghost_host.txt ignored (the spell is the shadow double now)", kName,
            s.oldWords);
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of ghost_host.txt not understood, the first: \"%s\"", kName, s.badLines, s.firstBad.c_str());
    }
}

void NoteStrike(uintptr_t target, bool fist, uint32_t swing) {
    if (!target) return;
    const uint64_t now = GetTickCount64();
    const Kind kind = fist ? Kind::Fist : Kind::Blade;
    Noted noted = Noted::NotUp;
    int left = 0;
    {
        std::lock_guard lock(g_lock);
        if (!g_double.up()) return;
        noted = g_double.Strike(target, kind, swing, now);
        left = g_double.left();
    }
    if (noted == Noted::Counted) {
        Log("%s: %s's strike on %llX (swing %u) lands: the double goes for the nearest other enemy (%d echo(es) left)",
            kName, KindName(kind), static_cast<unsigned long long>(target), swing, left);
    } else if (noted == Noted::Busy) {
        Log("%s: %s's strike on %llX (swing %u) NOT echoed: %s", kName, KindName(kind),
            static_cast<unsigned long long>(target), swing, NotedName(noted));
    }
}

bool AddToScene(uint64_t now, flame::Scene* scene) {
    if (!scene) return false;
    Double d;
    float home[3] = {};
    float heading = 0.0f;
    {
        std::lock_guard lock(g_lock);
        if (!g_homeKnown || !g_double.begun()) return false;
        d = g_double;
        std::memcpy(home, g_home, sizeof(home));
        heading = g_heading;
    }
    flame::Tongue tongues[kFigureTongues + kFlashTongues * Double::kFlashes];
    int n = 0;
    float at[3] = {};
    const float shown = d.Shown(now);
    if (shown > 0.0f && d.Place(now, home, at)) n += Figure(at, heading, shown, tongues);
    for (int i = 0; i < Double::kFlashes; ++i) {
        const Double::Flash& f = d.flash(i);
        if (!f.at || now < f.at) continue;
        n += EchoFlash(f.where, static_cast<float>(now - f.at), tongues + n);
    }
    if (n == 0) return false;
    if (scene->count <= 0) {
        *scene = flame::Scene();
        scene->strength = 1.0f;
        scene->intensity = 1.0f;
        const int ramp = flame::RampIndex("spirit");
        const flame::Ramp& r = flame::kRamps[ramp >= 0 ? ramp : 0];
        std::memcpy(scene->color, r.color, sizeof(scene->color));
        scene->dark = r.dark;
        scene->rim = r.rim;
        scene->count = 0;
    }
    int added = 0;
    for (int i = 0; i < n && scene->count < flame::kTongues; ++i) {
        scene->tongue[scene->count++] = tongues[i];
        ++added;
    }
    return added > 0;
}

}  // namespace tsv::shadowdouble
