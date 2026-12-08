#include "game/ChallengeGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>

#include "common/Log.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "game/CutsceneSkipGame.h"
#include "game/FortressGame.h"
#include "game/GameSound.h"
#include "game/IaiGame.h"
#include "game/RealHit.h"
#include "xr/HeadTracking.h"

namespace tsv::challenge {
namespace {

constexpr int kMostFoes = 48;
// The foes near are counted this often (the roster is not free).
constexpr uint64_t kCountEveryMs = 100;
// Flags older than this are not believed: the pose job stopped calling Drive (a load, a menu).
constexpr uint64_t kStaleMs = 500;
// The front for the start and the alert: 90 degrees either side of the gaze.
constexpr float kFrontCos = 0.0f;

std::mutex g_lock;
Settings g_settings;  // under g_lock
bool g_logged = false;

std::atomic<uint64_t> g_tick{0};
std::atomic<bool> g_active{false};
std::atomic<bool> g_slowed{false};
std::atomic<bool> g_everStarted{false};

// The pose job's own (ThumbRest and Drive, both in DriveDraw).
RestBeat g_beat;
bool g_trigger = false;

// NoteDraw, any thread.
std::mutex g_drawLock;
Source g_draw = Source::None;
int g_drawSide = 1;

// CutOver, the game's thread.
std::atomic<bool> g_answered{false};
std::atomic<bool> g_landed{false};
std::atomic<bool> g_killed{false};
std::atomic<uintptr_t> g_answerFor{0};

// The alert, for the game's thread.
std::mutex g_alertLock;
uintptr_t g_alert[kMostFoes] = {};
int g_alertCount = 0;
bool g_alertWaiting = false;

bool Fresh() {
    const uint64_t at = g_tick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStaleMs;
}

void LogSettings(const Settings& s, bool exists) {
    if (!s.on) {
        Log("%s: challenge.txt: OFF: the thumb rest on the held scabbard starts nothing", kName);
        return;
    }
    Log("%s: challenge.txt%s: ON: the left thumb on the thumb rest for a beat (the scabbard held, "
        "the katana in it)%s alerts the enemies within %.0f m in front (their encounters' alarm, "
        "the game's own), who come at Jin and fight; until the fight is over (nobody within %.0f "
        "m for %.0f s) or %.0f s with no flash, ANY draw or pull (the katana, the tanto, an "
        "enemy's weapon, a force pull) is an Iai Flash: the own cut on the enemy in front within "
        "%.1f m; a cut that lands slows the time x%.2f for %.1f s, and the next draw or pull "
        "flashes the next enemy, up to %d. No game standoff, no cameras, no kick (standoffs.txt "
        "is retired)",
        kName, exists ? "" : " (none: the defaults)",
        s.stick ? " (or the left stick touched: `stick`)" : "", s.radius / 100.0f,
        s.radius / 100.0f, kQuietMs / 1000.0, s.timeMs / 1000.0, s.reach / 100.0f, s.slow,
        s.windowMs / 1000.0, s.chain);
}

// Every living hostile person within `radius` (AllFoes.h): the count, the count in front of the
// gaze, and those in front (for the alert).
struct Near {
    int all = 0;
    int front = 0;
    uintptr_t fronts[kMostFoes] = {};
    int listed = 0;
};

void CountNear(float radius, Near* out) {
    static debugtools::NearFoe listed[kMostFoes];
    debugtools::FoeCount counted;
    const int n = debugtools::AllFoesNear(listed, kMostFoes, radius, &counted);
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    const float fx = std::cos(gaze), fy = std::sin(gaze);
    *out = Near();
    out->listed = n;
    for (int i = 0; i < n; ++i) {
        if (!listed[i].who) continue;
        ++out->all;
        const float cm = std::sqrt(listed[i].dx * listed[i].dx + listed[i].dy * listed[i].dy);
        const bool front = !gazeKnown || cm < 1.0f ||
                           (listed[i].dx * fx + listed[i].dy * fy) / cm >= kFrontCos;
        if (front) {
            out->fronts[out->front++] = listed[i].who;
        }
    }
}

// The flash's target: in reach and in front, one not struck yet first (Challenge.h PickTarget),
// alive and up, on the flat.
uintptr_t PickFlash(const Settings& s, const Run& run, float* apart, float* aim, bool* attacking) {
    static debugtools::NearFoe listed[kMostFoes];
    static Foe foes[kMostFoes];
    static bool attack[kMostFoes];
    debugtools::FoeCount counted;
    const int listedCount = debugtools::AllFoesNear(listed, kMostFoes, allfoes::kDefaultRadius, &counted);
    int n = 0;
    for (int i = 0; i < listedCount; ++i) {
        if (!allfoes::Dashable(listed[i].dz)) continue;  // a tower's archer: not on the flat
        if (!realhit::StrikableNow(listed[i].who)) continue;
        foes[n].who = listed[i].who;
        foes[n].dx = listed[i].dx;
        foes[n].dy = listed[i].dy;
        attack[n] = listed[i].attacking;
        ++n;
    }
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    const int pick = PickTarget(foes, n, gazeKnown, gaze, s.reach, run.struck(), run.struckCount(), apart);
    if (pick < 0) return 0;
    *aim = iai::AimDeg(foes[pick].dx, foes[pick].dy, gazeKnown, gaze);
    *attacking = attack[pick];
    return foes[pick].who;
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    bool changed = false;
    {
        std::lock_guard lock(g_lock);
        changed = !g_logged || !(g_settings == s);
        g_settings = s;
        g_logged = true;
    }
    if (changed) {
        LogSettings(s, exists);
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

bool ThumbRest(bool scabbard, bool stored, bool click) {
    const Settings s = Current();
    if (!s.on) {
        g_beat = RestBeat();
        return false;
    }
    RestInput rest;
    rest.now = GetTickCount64();
    rest.scabbard = scabbard;
    rest.stored = stored;
    rest.click = click;
    rest.stickOnly = s.stick;
    xr::LeftThumbSensors(&rest.rest, &rest.stickTouch, &rest.stick);
    const RestOutput beat = g_beat.Update(rest);
    if (!beat.fire) {
        return false;
    }
    g_beat.Spend();  // one ask a hold: the thumb is lifted before the next
    g_trigger = true;
    Log("%s: the thumb-rest gesture (%s)", kName, ThumbByName(beat.by));
    return true;
}

void NoteDraw(Source source, int side) {
    if (source == Source::None) return;
    std::lock_guard lock(g_drawLock);
    g_draw = source;
    g_drawSide = side == 0 ? 0 : 1;
}

void Drive(uintptr_t base) {
    (void)base;
    static Run run;
    static Near nearby;
    static uint64_t countedAt = 0;
    const uint64_t now = GetTickCount64();
    g_tick.store(now, std::memory_order_relaxed);
    const Settings s = Current();

    Source draw = Source::None;
    int side = 1;
    {
        std::lock_guard lock(g_drawLock);
        draw = g_draw;
        side = g_drawSide;
        g_draw = Source::None;
    }
    const bool trigger = g_trigger;
    g_trigger = false;

    Input in;
    in.now = now;
    in.trigger = trigger;
    if (trigger || (run.active() && now - countedAt >= kCountEveryMs)) {
        countedAt = now;
        CountNear(s.radius, &nearby);
    }
    // The start needs an enemy in front; the fight's end counts everyone near.
    in.foesNear = trigger && !run.active() ? nearby.front : nearby.all;
    in.abort = clockslot::CutsceneNow(now) || clockslot::MenuNow(now) || realhit::JinIsDead() ||
               realhit::JinIsDowned();
    in.draw = run.active() ? draw : Source::None;
    float apart = 0.0f, aim = 0.0f;
    bool attacking = false;
    if (in.draw != Source::None && run.step() == Step::Live && run.chain() < s.chain) {
        in.targetWho = PickFlash(s, run, &apart, &aim, &attacking);
        in.target = in.targetWho != 0;
    }
    if (g_answered.exchange(false, std::memory_order_relaxed)) {
        in.answered = true;
        in.landed = g_landed.load(std::memory_order_relaxed);
    }
    const Output out = run.Update(in, s);

    for (const Event e : {out.event, out.second}) {
        switch (e) {
            case Event::Started: {
                g_everStarted.store(true, std::memory_order_relaxed);
                {
                    std::lock_guard lock(g_alertLock);
                    g_alertCount = nearby.front < kMostFoes ? nearby.front : kMostFoes;
                    for (int i = 0; i < g_alertCount; ++i) g_alert[i] = nearby.fronts[i];
                    g_alertWaiting = true;
                }
                xr::CuePulse(0.6f, 120);
                Log("%s: START: %d enemies within %.0f m in front (%d near in all) are alerted and "
                    "come at Jin; any draw or pull is a flash now (up to %d cuts, %.0f s with no "
                    "flash ends it)",
                    kName, nearby.front, s.radius / 100.0f, nearby.all, s.chain, s.timeMs / 1000.0);
                break;
            }
            case Event::NoFoes:
                xr::CuePulse(0.25f, 400);  // a long, weak buzz: no challenge
                Log("%s: the gesture, but no enemy within %.0f m in front (%d near in all): no "
                    "challenge",
                    kName, s.radius / 100.0f, nearby.all);
                break;
            case Event::Again:
                Log("%s: the gesture while a challenge runs (%d cut(s) so far): nothing", kName,
                    run.chain());
                break;
            case Event::Flash: {
                iai::Strike strike;
                strike.target = out.target;
                strike.at = now;
                strike.side = side;
                strike.attacking = attacking;
                strike.speed = 600.0f;  // no exit speed is asked: a plausible cut's for the effects
                strike.aim = aim;
                strike.apart = apart;
                strike.settings = iai::Current();
                strike.settings.on = true;
                strike.settings.strike = iai::StrikeKind::Own;
                strike.settings.reach = s.reach;
                {
                    // The answer of an older flash must not count for this one.
                    g_answered.store(false, std::memory_order_relaxed);
                    g_answerFor.store(out.target, std::memory_order_relaxed);
                }
                iai::SendChallengeStrike(strike);
                xr::CuePulse(1.0f, 70u);  // sharp, both hands: the flash
                Log("%s: FLASH %d of %d by %s (the %s hand) on %llX %.1f m (%.0f deg off the "
                    "gaze%s): Iai's own cut",
                    kName, run.chain() + 1, s.chain, SourceName(draw), side == 0 ? "left" : "right",
                    static_cast<unsigned long long>(out.target), apart / 100.0f, aim,
                    attacking ? ", his attack coming" : "");
                break;
            }
            case Event::NoTarget:
                Log("%s: %s, but %s: a plain draw", kName, SourceName(draw),
                    run.chain() >= s.chain ? "the chain is full"
                                           : "no enemy in reach in front");
                break;
            case Event::Busy:
                Log("%s: %s while the last flash's cut is still out: nothing", kName,
                    SourceName(draw));
                break;
            case Event::Landed:
                gamesound::PlayFocusStart();
                Log("%s: the cut LANDED%s (%d of %d): time x%.2f for %.1f s; draw or pull again for "
                    "the next enemy",
                    kName, g_killed.load(std::memory_order_relaxed) ? ", a kill" : "", out.chain,
                    s.chain, s.slow, s.windowMs / 1000.0);
                break;
            case Event::Missed:
                Log("%s: the cut did not land (no answer, or the hit was not made): no slow beat",
                    kName);
                break;
            case Event::BeatOver:
                gamesound::PlayFocusEnd();
                Log("%s: the slow beat is over: the time back to normal", kName);
                break;
            case Event::Ended:
                Log("%s: END after %.1f s and %d cut(s): %s", kName,
                    (now - run.startAt()) / 1000.0, out.chain, EndName(out.end));
                break;
            case Event::None:
                break;
        }
    }
    clockslot::WantStandoff(out.scale);
    g_active.store(run.active(), std::memory_order_relaxed);
    g_slowed.store(run.Slowed(now), std::memory_order_relaxed);
}

bool Active() { return g_active.load(std::memory_order_relaxed) && Fresh(); }

bool Slowed() { return g_slowed.load(std::memory_order_relaxed) && Fresh(); }

bool EverStarted() { return g_everStarted.load(std::memory_order_relaxed); }

void CutOver(uintptr_t target, bool landed, bool killed) {
    if (target != g_answerFor.load(std::memory_order_relaxed)) {
        return;  // an older flash's
    }
    g_landed.store(landed, std::memory_order_relaxed);
    g_killed.store(killed, std::memory_order_relaxed);
    g_answered.store(true, std::memory_order_release);
}

void GameThreadStep() {
    uintptr_t people[kMostFoes];
    int n = 0;
    {
        std::lock_guard lock(g_alertLock);
        if (!g_alertWaiting) return;
        g_alertWaiting = false;
        n = g_alertCount;
        for (int i = 0; i < n; ++i) people[i] = g_alert[i];
    }
    const fortress::AlarmResult r = fortress::RaiseAlarmFor(people, n);
    if (!r.ready) {
        Log("%s: the alert: NOT made (%s): the enemies come only as they would", kName, r.why);
        return;
    }
    Log("%s: the alert: %d of %d enemies found in an encounter; the alarm raised on %d "
        "encounter(s) (%d already alarmed)%s",
        kName, r.found, n, r.raised, r.already,
        r.found < n ? "; the others are in no encounter the mod reads: they come as they would" : "");
}

}  // namespace tsv::challenge
