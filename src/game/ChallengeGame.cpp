#include "game/ChallengeGame.h"
#include "game/PracticeYardGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/GameWrite.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/CutsceneSkipGame.h"
#include "game/CameraProbe.h"
#include "game/FortressGame.h"
#include "game/GestureGuard.h"
#include "game/FortressReactGame.h"
#include "game/JinBuffsGame.h"
#include "game/KnockDown.h"
#include "game/KnockDownGame.h"
#include "game/OccupationGame.h"
#include "game/TerritoryGame.h"
#include "game/GameSound.h"
#include "game/IaiGame.h"
#include "game/JutsuSound.h"
#include "game/RealHit.h"
#include "game/SkillTreeGame.h"
#include "game/SneakNotice.h"
#include "xr/HeadTracking.h"

namespace tsv::challenge {
namespace {

constexpr int kMostFoes = 96;  // the survey reaches 60 m (the horde lists 96 as well)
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

// The challenge overhaul (ChallengeOverhaul.h): the war horn (the pose job's), its call and the
// Oni wave's call (the game's thread), the terror's stumbles (the game's thread).
WarHorn g_horn;                    // the pose job's
std::atomic<bool> g_hornWaiting{false};
// The game's thread's: the alarm held after a blow (HornHold), where it was blown, how often the
// game had put the alarm back.
HornHold g_hornHold;
float g_hornAt[3] = {};
int g_hornRewrites = 0;
std::atomic<bool> g_oniWaiting{false};
struct Scared {
    uintptr_t who = 0;
    float way[2] = {};
};
std::mutex g_terrorLock;
Scared g_scared[kMostFoes] = {};   // g_terrorLock
int g_scaredCount = 0;
bool g_scaredWaiting = false;
// The last challenge (the Oni wave's win comes later): its start and cuts, and whether its terror
// was made.
uint64_t g_lastStart = 0;          // the pose job's
int g_lastCuts = 0;
uint64_t g_terrorFor = 0;          // the start whose terror was made
uint64_t g_terrifyUntil = 0;       // the raised terrify stats end then (0: none raised)
constexpr const char* kTerrorWho = "the challenge's terror";

bool Fresh() {
    const uint64_t at = g_tick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStaleMs;
}

void LogSettings(const Settings& s, bool exists) {
    if (!s.on) {
        Log("%s: challenge.txt: OFF: the thumb rest on the held scabbard starts nothing", kName);
        return;
    }
    if (s.call) {
        Log("%s: challenge.txt%s: ON, mode call (2026-12-18): the left thumb on the thumb rest for a beat "
            "(the scabbard held) alerts the enemies within %.0f m, who come at the samurai, and gives one "
            "more Ki slot, filled, for the Iai Flash's chain; it goes back when the chain's slow motion is "
            "over or with no kill by a flash within %.0f s. No flashes, chain-slash or beat of its own "
            "(`mode classic`: the challenge as before)",
            kName, exists ? "" : " (none: the defaults)", s.radius / 100.0f, s.timeMs / 1000.0);
        return;
    }
    char slowText[96];
    if (s.slow < 1.0f) {
        std::snprintf(slowText, sizeof(slowText), "a cut that lands slows the time x%.2f for %.1f s",
                      s.slow, s.beatMs / 1000.0);
    } else {
        std::snprintf(slowText, sizeof(slowText), "no slow motion");
    }
    Log("%s: the start gesture: the left grip on the scabbard and the left thumb resting %.2f s "
        "(the katana in its scabbard; %s %.2f s), a lift or a lost hold up to %.2f s forgiven; "
        "a firm buzz when it begins, a short weak one when it is refused (each refusal logged)",
        kName, s.restMs / 1000.0,
        s.sheathed ? "never drawn (`sheathed`), so not" : "or drawn in the hand, resting",
        (s.restMs > kDrawnBeatMs ? s.restMs : kDrawnBeatMs) / 1000.0, s.graceMs / 1000.0);
    Log("%s: challenge.txt%s: ON: the left thumb on the thumb rest for a beat (the scabbard held, "
        "the katana in it)%s alerts the enemies within %.0f m, those in front first (their "
        "encounters' alarm, the game's own), who come at Jin and fight; until the fight is over "
        "(nobody within %.0f m for %.0f s) or %.0f s with no flash, ANY draw or pull (the "
        "katana, the tanto, an enemy's weapon, a force pull) is an Iai Flash: the own cut on the enemy in front within "
        "%.1f m (the FIRST one, until a cut lands: the nearest within %.1f m, in front first, "
        "else any way); the cuts %s; %s; the next draw or pull flashes the next enemy, up to %d. "
        "It starts with %s. No game standoff, no cameras, no kick (standoffs.txt is retired)",
        kName, exists ? "" : " (none: the defaults)",
        s.stick ? " (or the left stick touched: `stick`)" : "", s.radius / 100.0f,
        s.radius / 100.0f, kQuietMs / 1000.0, s.timeMs / 1000.0, s.reach / 100.0f,
        s.first / 100.0f, s.sure ? "kill (up to 40x the weapon's)" : "do Iai's damage (`nokill`)",
        slowText, s.chain, s.front ? "an enemy in front (`front`)" : "any enemy near");
    if (s.chainOn) {
        Log("%s: the chain-slash: ON: after a cut lands, a slash (the right wrist %.0f cm/s against "
            "Jin, a new swing) within %.1f s dashes to the next enemy within %.0f m in front "
            "(Mushin's own dash and cut, real time) and cuts him; again after each, up to %d cuts; "
            "no slash in time, or nobody to go to: the chain ends and the fight goes on",
            kName, s.slash, s.followMs / 1000.0, s.dash / 100.0f, s.chain);
    } else {
        Log("%s: the chain-slash: OFF (`chain off`): only draws and pulls flash", kName);
    }
    Log("%s: the war horn: %s; the Oni wave: %s; the terror: %s", kName,
        s.horn ? "ON: hold a free hand (not the katana's) to the lips for a second, the other hand away: "
                 "the horn sounds, and the game's alarm goes on every encounter within its reach"
               : "OFF (`horn off`)",
        s.oni ? "ON: a challenge in a fortified place calls its Oni garrison and its leader; beat "
                "them to free it"
              : "OFF (`oni off`)",
        s.terror ? "ON: a won challenge staggers those left near, and raises the game's terrify on kills"
                 : "OFF (`terror off`)");
    if (s.horn || s.oni || s.terror) {
        Log("%s: the overhaul's numbers: the horn reaches %.0f m, at most one every %.0f s; %d Oni a "
            "fortify level%s; the terror reaches %.0f m and its raised terrify lasts %.0f s",
            kName, s.hornM, s.hornEveryMs / 1000.0, s.oniPerLevel, s.leader ? " and the leader" : ", no leader",
            s.terrorCm / 100.0f, s.terrorMs / 1000.0);
    }
}

// Every living hostile person within `radius` (AllFoes.h: the census's, aware of Jin, and the
// world's list's, unaware too): the count, the count in front of the gaze, and those in front
// (for the alert). For the log: the counts by source, and the nearest within kSurveyCm.
struct Near {
    int all = 0;
    int front = 0;
    uintptr_t fronts[kMostFoes] = {};
    uintptr_t alls[kMostFoes] = {};
    int listed = 0;
    int aware = 0;      // of `all`: in the census
    int unaware = 0;    // of `all`: the world's list only
    int surveyed = 0;   // living foes within kSurveyCm
    float nearest = -1.0f;  // cm, the nearest of them (-1: none)
    debugtools::FoeCount counted;  // the sources, over kSurveyCm
};

void CountNear(float radius, Near* out) {
    static debugtools::NearFoe listed[kMostFoes];
    const float survey = radius > kSurveyCm ? radius : kSurveyCm;
    debugtools::FoeCount counted;
    const int n = debugtools::AllFoesNear(listed, kMostFoes, survey, &counted);
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    const float fx = std::cos(gaze), fy = std::sin(gaze);
    *out = Near();
    out->counted = counted;
    out->surveyed = n;
    for (int i = 0; i < n; ++i) {
        if (!listed[i].who) continue;
        const float cm = std::sqrt(listed[i].dx * listed[i].dx + listed[i].dy * listed[i].dy);
        if (out->nearest < 0.0f || cm < out->nearest) out->nearest = cm;
        if (!(cm <= radius)) continue;
        ++out->listed;
        ++(listed[i].aware ? out->aware : out->unaware);
        out->alls[out->all++] = listed[i].who;
        const bool front = !gazeKnown || cm < 1.0f ||
                           (listed[i].dx * fx + listed[i].dy * fy) / cm >= kFrontCos;
        if (front) {
            out->fronts[out->front++] = listed[i].who;
        }
    }
}

// The sources of a count, for the start's and the no-challenge's lines.
void SourcesText(const Near& n, char* out, size_t size) {
    char nearest[48] = "nobody";
    if (n.nearest >= 0.0f) {
        std::snprintf(nearest, sizeof(nearest), "%.1f m", n.nearest / 100.0f);
    }
    std::snprintf(out, size,
                  "%d in the census, %d unaware from the world's list; the census had %d, the "
                  "world's list %d characters (%s); within %.0f m: %d living foe(s), the nearest "
                  "%s",
                  n.aware, n.unaware, n.counted.roster, n.counted.world,
                  n.counted.hooked ? "its hooks ready" : "its hooks NOT ready: the census only",
                  kSurveyCm / 100.0f, n.surveyed, nearest);
}

// The flash's target, alive and up, on the flat (Challenge.h PickFlashTarget): the FIRST flash
// (no cut landed yet) the nearest within `first`, in front first, else any way; later ones in
// reach and in front, one not struck yet first. `listedOut`/`usable`: for the log.
uintptr_t PickFlash(const Settings& s, const Run& run, float* apart, float* aim, bool* attacking,
                    Pick* how, int* listedOut, int* usable) {
    static debugtools::NearFoe listed[kMostFoes];
    static Foe foes[kMostFoes];
    static bool attack[kMostFoes];
    debugtools::FoeCount counted;
    const float listRadius = s.first > allfoes::kDefaultRadius ? s.first : allfoes::kDefaultRadius;
    const int listedCount = debugtools::AllFoesNear(listed, kMostFoes, listRadius, &counted);
    *listedOut = listedCount;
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
    *usable = n;
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    const int pick = PickFlashTarget(run.First(), foes, n, gazeKnown, gaze, s, run.struck(),
                                     run.struckCount(), apart, how);
    if (pick < 0) return 0;
    *aim = iai::AimDeg(foes[pick].dx, foes[pick].dy, gazeKnown, gaze);
    *attacking = attack[pick];
    return foes[pick].who;
}

// The chain-slash's next enemy (Challenge.h PickChainTarget): alive and up, on the flat, within
// `dash`, 90 degrees either side of the gaze, not cut yet in this challenge.
uintptr_t PickLink(const Settings& s, const Run& run, float* apart, int* usable) {
    static debugtools::NearFoe listed[kMostFoes];
    static Foe foes[kMostFoes];
    const int listedCount = debugtools::AllFoesNear(listed, kMostFoes, s.dash, nullptr);
    int n = 0;
    for (int i = 0; i < listedCount; ++i) {
        if (!allfoes::Dashable(listed[i].dz)) continue;
        if (!realhit::StrikableNow(listed[i].who)) continue;
        foes[n].who = listed[i].who;
        foes[n].dx = listed[i].dx;
        foes[n].dy = listed[i].dy;
        ++n;
    }
    *usable = n;
    float gaze = 0.0f;
    const bool gazeKnown = realhit::Gaze(&gaze);
    const int pick =
        PickChainTarget(foes, n, gazeKnown, gaze, s.dash, run.struck(), run.struckCount(), apart);
    return pick < 0 ? 0 : foes[pick].who;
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

namespace {

// The thumb-rest beat itself; `fired` the gesture itself (even when refused after).
bool ThumbRestBeat(const Gesture& g, const Settings& s, bool* fired) {
    *fired = false;
    if (!s.on) {
        g_beat = RestBeat();
        return false;
    }
    RestInput rest;
    rest.now = GetTickCount64();
    rest.scabbard = g.scabbard;
    rest.stored = g.stored;
    rest.drawn = g.drawn;
    rest.gone = g.gone;
    rest.grip = g.grip;
    rest.reach = g.reach;
    rest.click = g.click;
    rest.stickOnly = s.stick;
    rest.sheathedOnly = s.sheathed;
    rest.beatMs = s.restMs;
    rest.graceMs = s.graceMs;
    xr::LeftThumbSensors(&rest.rest, &rest.stickTouch, &rest.stick);
    xr::LeftThumbSense(&rest.thumb, &rest.onStick);
    const RestOutput beat = g_beat.Update(rest);
    if (beat.refuse != Refuse::None) {
        // One line a near miss, and a short weak buzz (fix/challenge-gesture2: the refusals
        // were silent, so a gesture that did nothing told nobody why).
        xr::CuePulse(0.3f, 50);
        Log("%s: the gesture REFUSED after %.2f s of %s (%s, the left hand %.0f cm from the "
            "scabbard's hold): %s",
            kName, beat.heldMs / 1000.0, ThumbByName(beat.by), KatanaName(beat.katana), g.reach,
            RefuseName(beat.refuse));
    }
    if (!beat.fire) {
        return false;
    }
    g_beat.Spend();  // one ask a hold: the thumb is lifted before the next
    *fired = true;
    // The training yard (PracticeYardGame.h): no challenge while it runs (the dummies are held).
    if (practiceyard::Running()) {
        xr::CuePulse(0.3f, 50);
        Log("%s: the thumb-rest gesture (%s), but the training yard runs: REFUSED, no challenge "
            "there", kName, ThumbByName(beat.by));
        return false;
    }
    g_trigger = true;
    Log("%s: the thumb-rest gesture (%s, %.2f s, %s, %d short lift(s) forgiven)", kName,
        ThumbByName(beat.by), beat.heldMs / 1000.0, KatanaName(beat.katana), beat.forgiven);
    return true;
}

// The war horn (ChallengeOverhaul.h WarHorn), each image of the pose job.
// The blow: a free hand (not the drawn katana's) held at the lips, the other hand away from it
// (HornHand), for kBlowHoldMs. No raise over the head and no clap (both fired in fights: bout 377).
void HornStep(const Gesture& g, const Settings& s) {
    HornInput in;
    in.now = GetTickCount64();
    in.on = s.on && s.horn;
    in.everyMs = s.hornEveryMs;
    HornPose pose;
    float q[4] = {};
    pose.known[0] = xr::HandPose(0, pose.hand[0], q);
    pose.known[1] = xr::HandPose(1, pose.hand[1], q);
    pose.headKnown = xr::HeadPose(pose.head, pose.headQ);
    pose.katanaSide = g.drawn && (g.katanaSide == 0 || g.katanaSide == 1) ? g.katanaSide : -1;
    // Not the gourd at the mouth or the horse call's whistle (the thumb on its rest), and not while the
    // clap, a seal or the whistle has the hands (GestureGuard.h); held, it holds them off in turn.
    for (int k = 0; k < 2; ++k) {
        pose.free[k] = camera::HandFree(k);
        pose.thumbDown[k] = xr::HornThumbDown(k) == 1;
    }
    const int heldBy = xr::HornHeldOffBy();
    pose.heldOff = heldBy >= 0 && heldBy < gestureguard::kOwners;
    NoHorn why = NoHorn::None;
    in.hand = in.on ? HornHand(pose, &why, g_horn.holding()) : -1;
    in.thumb = in.hand >= 0 && pose.thumbDown[in.hand];
    xr::NoteHornHands(in.hand >= 0 ? gestureguard::HandBit(in.hand) : 0);
    // A hand at the lips kept from the horn by the gesture guard: told once a hold.
    static bool toldHeldOff = false;
    if (why == NoHorn::HeldOff) {
        if (!toldHeldOff) {
            Log("%s: the war horn held off by %s (a hand at the lips): no horn until it lets go", kName,
                gestureguard::OwnerName(static_cast<gestureguard::Owner>(heldBy)));
        }
        toldHeldOff = true;
    } else {
        toldHeldOff = false;
    }
    const HornOutput out = g_horn.Update(in);
    const char* side = out.hand == 0 ? "left" : "right";
    switch (out.event) {
        case HornEvent::Armed:
            xr::CuePulse(0.25f, 40);  // a light tick: keep it there
            Log("%s: the war horn ARMED: the %s hand at the lips%s, the other away; hold it %.1f s more "
                "to blow",
                kName, side, g.scabbard && out.hand == 0 ? " (the scabbard's)" : "",
                (kBlowHoldMs - out.heldMs) / 1000.0);
            break;
        case HornEvent::Lapsed:
            Log("%s: the war horn: the %s %s after %.2f s at the lips (%.1f s blows it): not blown", kName, side,
                out.thumb ? "thumb went down (the horse call's)" : "hand lowered", out.heldMs / 1000.0,
                kBlowHoldMs / 1000.0);
            break;
        case HornEvent::TooSoon:
            xr::CuePulse(0.3f, 50);
            Log("%s: the war horn: held to the lips (the %s hand, %.2f s), but the last horn was too recent: "
                "the next in %.0f s",
                kName, side, out.heldMs / 1000.0, out.waitMs / 1000.0);
            break;
        case HornEvent::Blown: {
            xr::CuePulse(1.0f, 400);  // long and strong, both hands: the horn
            // The horn's own sound (JutsuSynth.h Sound::WarHorn: synthesized, no recorded audio),
            // toward the hand that holds it; the jutsu sounds' voices and volume.
            jutsusound::Post(jutsusynth::Sound::WarHorn, 1.0f, jutsusynth::PanFor(out.hand));
            static debugtools::NearFoe listed[kMostFoes];
            debugtools::FoeCount counted;
            const int n = debugtools::AllFoesNear(listed, kMostFoes, s.hornM * 100.0f, &counted);
            g_hornWaiting.store(true, std::memory_order_release);
            Log("%s: the WAR HORN blown (the %s hand at the lips %.2f s; its sound posted): %d living foe(s) "
                "listed within %.0f m (the census had %d, the world's list %d); the game's alarm goes to every "
                "encounter there, and its spotting is forced for %.0f s",
                kName, side, out.heldMs / 1000.0, n, s.hornM, counted.roster, counted.world,
                kHornHearMs / 1000.0);
            break;
        }
        case HornEvent::None:
            break;
    }
}

// The terror (ChallengeOverhaul.h item 6), the pose job: those left within `terrorCm` stagger
// (the game's thread makes the Stumbles), and the game's terrify stats are raised for `terrorMs`.
void MakeTerror(const Settings& s, Win why, uint64_t fightMs, int cuts, uint64_t now) {
    if (!s.terror) {
        Log("%s: a WIN (%s): no terror (`terror off`)", kName, WinName(why));
        return;
    }
    const float strength = TerrorStrength(fightMs, cuts);
    static debugtools::NearFoe listed[kMostFoes];
    const int n = debugtools::AllFoesNear(listed, kMostFoes, s.terrorCm, nullptr);
    int staggered = 0, calm = 0;
    {
        std::lock_guard lock(g_terrorLock);
        g_scaredCount = 0;
        for (int i = 0; i < n; ++i) {
            if (!listed[i].who || !realhit::StrikableNow(listed[i].who)) continue;
            Scared sc;
            if (!Staggers(listed[i].who, now, strength) || !AwayWay(listed[i].dx, listed[i].dy, sc.way)) {
                ++calm;
                continue;
            }
            sc.who = listed[i].who;
            if (g_scaredCount < kMostFoes) g_scared[g_scaredCount++] = sc;
            ++staggered;
        }
        g_scaredWaiting = g_scaredCount > 0;
    }
    // The game's own terrify on kills (its scripts roll it): the hero's chances raised for a while.
    jinbuffs::Settings fear;
    fear.on = true;
    const int stats[3] = {kStatKillTerrifyChance, kStatShowdownTerrifyChance, kStatStandoffFearChance};
    for (const int id : stats) {
        fear.stats[fear.statCount].id = id;
        fear.stats[fear.statCount].op = '=';
        fear.stats[fear.statCount].value = TerrifyChance(strength);
        ++fear.statCount;
    }
    jinbuffs::SetExtra(fear, kTerrorWho);
    g_terrifyUntil = now + s.terrorMs;
    xr::CuePulse(0.9f, 250);
    Log("%s: a WIN (%s) in %.1f s with %d cut(s) (%.1f s a cut): TERROR %.2f: %d of %d foe(s) within "
        "%.0f m stagger away (the game's Stumble), %d hold; the game's terrify on kills (KillTerrifyChance, "
        "ShowdownTerrifyChance, StandoffFearChance) set to %.2f for %.0f s",
        kName, WinName(why), fightMs / 1000.0, cuts, cuts > 0 ? fightMs / 1000.0 / cuts : 0.0, strength,
        staggered, staggered + calm, s.terrorCm / 100.0f, calm, TerrifyChance(strength), s.terrorMs / 1000.0);
}

}  // namespace

bool ThumbRest(const Gesture& g) {
    const Settings s = Current();
    bool fired = false;
    const bool asked = ThumbRestBeat(g, s, &fired);
    HornStep(g, s);
    return asked;
}

void NoteDraw(Source source, int side) {
    if (source == Source::None) return;
    std::lock_guard lock(g_drawLock);
    g_draw = source;
    g_drawSide = side == 0 ? 0 : 1;
}

void Drive(uintptr_t base, float slashSpeed, bool blade) {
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
    // The start needs an enemy near (in front with `front`); the fight's end counts everyone near.
    in.foesNear = trigger && !run.active() && s.front ? nearby.front : nearby.all;
    in.abort = clockslot::CutsceneNow(now) || clockslot::MenuNow(now) || realhit::JinIsDead() ||
               realhit::JinIsDowned();
    in.draw = run.active() ? draw : Source::None;
    float apart = 0.0f, aim = 0.0f;
    bool attacking = false;
    Pick how = Pick::None;
    int listedCount = 0, usable = 0;
    const bool first = run.First();
    if (in.draw != Source::None && run.step() == Step::Live && run.chain() < s.chain) {
        in.targetWho = PickFlash(s, run, &apart, &aim, &attacking, &how, &listedCount, &usable);
        in.target = in.targetWho != 0;
    }
    // The chain-slash: a slash in the window (a draw on the same image is the flash instead).
    float linkApart = 0.0f;
    int linkUsable = 0;
    if (run.WatchSlash(now, slashSpeed, blade, s) && in.draw == Source::None) {
        in.slash = true;
        in.linkWho = PickLink(s, run, &linkApart, &linkUsable);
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
                g_lastStart = run.startAt();
                g_lastCuts = 0;
                if (s.oni) g_oniWaiting.store(true, std::memory_order_release);
                // Those in front are alerted; with none in front (no `front`), everyone near.
                const bool fronts = nearby.front > 0;
                const int alerted = fronts ? nearby.front : nearby.all;
                {
                    std::lock_guard lock(g_alertLock);
                    g_alertCount = alerted < kMostFoes ? alerted : kMostFoes;
                    for (int i = 0; i < g_alertCount; ++i) {
                        g_alert[i] = fronts ? nearby.fronts[i] : nearby.alls[i];
                    }
                    g_alertWaiting = true;
                }
                xr::CuePulse(0.8f, 180);  // firm, both hands: it began
                char sources[256];
                SourcesText(nearby, sources, sizeof(sources));
                Log("%s: START (%s)", kName, sources);
                sneak::ForceNoticeUntil(GetTickCount64() + 8000);  // HOTFIX 2026-12-09: loose enemies come too
                if (s.call) {
                    // 2026-12-18 `mode call`: the call and Ki's extra slot for the Iai Flash's own
                    // chain; no run of its own (Iai takes every draw and pull as it always does).
                    Log("%s: START (mode call): %d enemies within %.0f m %s (%d in front, %d near in all) "
                        "are alerted and come at the samurai; one more Ki slot, filled, for the Iai "
                        "Flash's chain (no challenge run: the draws and pulls are Iai's own)",
                        kName, alerted, s.radius / 100.0f, fronts ? "in front" : "around Jin", nearby.front,
                        nearby.all);
                    iai::ChallengeGrant(s.timeMs);
                    run = Run();
                    break;
                }
                Log("%s: START: %d enemies within %.0f m %s (%d in front, %d near in all) are "
                    "alerted and come at Jin; the FIRST draw or pull is a sure flash on the "
                    "nearest within %.0f m (any speed, any way, any weapon%s), later ones within "
                    "%.1f m in front (up to %d cuts, %.0f s with no flash ends it)",
                    kName, alerted, s.radius / 100.0f, fronts ? "in front" : "around Jin",
                    nearby.front, nearby.all, s.first / 100.0f, s.sure ? ", a kill" : "",
                    s.reach / 100.0f, s.chain, s.timeMs / 1000.0);
                break;
            }
            case Event::NoFoes: {
                xr::CuePulse(0.3f, 50);  // short and weak: refused
                char sources[256];
                SourcesText(nearby, sources, sizeof(sources));
                Log("%s: the gesture, but no enemy within %.0f m%s (%d near in all, %d in "
                    "front: %s): no challenge",
                    kName, s.radius / 100.0f, s.front ? " in front (`front`)" : "", nearby.all,
                    nearby.front, sources);
                break;
            }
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
                strike.settings.reach = first ? s.first : s.reach;
                strike.sure = s.sure;
                strike.first = first;
                {
                    // The answer of an older flash must not count for this one.
                    g_answered.store(false, std::memory_order_relaxed);
                    g_answerFor.store(out.target, std::memory_order_relaxed);
                }
                // HOTFIX 2026-12-09 (bout 266, orchestrator): the owner's first draw cut an enemy
                // 3.5 m away from where Jin stood; the first flash should fly him in like the
                // chain does. Past kFirstDashCm (and within the dash's reach) the first flash is
                // the chain's own dash and cut; closer, Iai's cut as before.
                // 2026-12-15 (fix/iai-flash): up to the dash's most (20 m), not the chain's `dash`
                // (8 m): 08:58:16 cut an Oni 17.5 m away from where Jin stood.
                constexpr float kFirstNearCm = 200.0f;
                if (first && apart > kFirstNearCm && apart <= challenge::kFirstDashCm) {
                    realhit::AskChainDash(out.target, s.sure);
                    Log("%s: the first flash: %.1f m away, so Jin dashes in (the chain's dash and cut)",
                        kName, apart / 100.0f);
                } else {
                    iai::SendChallengeStrike(strike);
                }
                xr::CuePulse(1.0f, 70u);  // sharp, both hands: the flash
                Log("%s: FLASH %d of %d by %s (the %s hand) on %llX %.1f m (%.0f deg off the "
                    "gaze%s), picked by %s (%d of %d listed usable): Iai's own cut%s, no speed or "
                    "angle asked",
                    kName, run.chain() + 1, s.chain, SourceName(draw), side == 0 ? "left" : "right",
                    static_cast<unsigned long long>(out.target), apart / 100.0f, aim,
                    attacking ? ", his attack coming" : "", PickName(how), usable, listedCount,
                    s.sure ? " to kill" : "");
                break;
            }
            case Event::NoTarget:
                Log("%s: %s, but %s: a plain draw (%s flash's gates: %d listed within %.0f m, %d "
                    "alive, up and on the flat)",
                    kName, SourceName(draw),
                    run.chain() >= s.chain ? "the chain is full"
                    : first                ? "nobody to cut within the first flash's range"
                                           : "no enemy in reach in front",
                    first ? "the first" : "a chained", listedCount,
                    (s.first > allfoes::kDefaultRadius ? s.first : allfoes::kDefaultRadius) / 100.0f,
                    usable);
                break;
            case Event::Busy:
                Log("%s: %s while the last flash's cut is still out: nothing", kName,
                    SourceName(draw));
                break;
            case Event::Landed: {
                char beat[64] = "real time";
                if (s.slow < 1.0f) {
                    gamesound::PlayFocusStart();
                    std::snprintf(beat, sizeof(beat), "time x%.2f for %.1f s", s.slow,
                                  s.beatMs / 1000.0);
                }
                char next[96] = "draw or pull again for the next enemy";
                if (run.ChainOpen(now)) {
                    std::snprintf(next, sizeof(next),
                                  "SLASH within %.1f s for the next enemy (or draw or pull)",
                                  s.followMs / 1000.0);
                }
                Log("%s: the %s LANDED%s (%d of %d): %s; %s", kName,
                    out.link ? "chain-slash's cut" : "cut",
                    g_killed.load(std::memory_order_relaxed) ? ", a kill" : "", out.chain, s.chain,
                    beat, next);
                break;
            }
            case Event::Missed:
                if (out.link) {
                    Log("%s: chain-slash: the link's cut did not land (no answer, or the hit was not "
                        "made): the chain ends after %d cut(s), the fight goes on",
                        kName, out.chain);
                } else {
                    Log("%s: the cut did not land (no answer, or the hit was not made)%s", kName,
                        run.First() ? "; the next draw or pull is still a sure first flash" : "");
                }
                break;
            case Event::Link: {
                {
                    g_answered.store(false, std::memory_order_relaxed);
                    g_answerFor.store(out.target, std::memory_order_relaxed);
                }
                realhit::AskChainDash(out.target, s.sure);
                xr::CuePulse(1.0f, 60u);
                char last[48] = "the first link";
                if (out.sinceSlash) {
                    std::snprintf(last, sizeof(last), "%.2f s since the last link's slash",
                                  out.sinceSlash / 1000.0);
                }
                Log("%s: CHAIN LINK %d of %d: a slash (%.0f cm/s) %.2f s after the last cut landed "
                    "(%s): the dash to %llX, %.1f m away (%d usable within %.0f m), Mushin's own "
                    "dash and cut%s, real time",
                    kName, run.chain() + 1, s.chain, slashSpeed, out.sinceLand / 1000.0, last,
                    static_cast<unsigned long long>(out.target), linkApart / 100.0f, linkUsable,
                    s.dash / 100.0f, s.sure ? " to kill" : "");
                break;
            }
            case Event::NoLink:
                Log("%s: chain-slash: a slash (%.0f cm/s) in the window, but nobody to go to (%d "
                    "usable within %.0f m, none in front not cut yet): the chain ends after %d "
                    "cut(s), the fight goes on",
                    kName, slashSpeed, linkUsable, s.dash / 100.0f, out.chain);
                break;
            case Event::Lapsed:
                Log("%s: chain-slash: no slash within %.1f s: the chain ends after %d cut(s), the "
                    "fight goes on",
                    kName, s.followMs / 1000.0, out.chain);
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
    if (run.active() || out.event == Event::Ended || out.second == Event::Ended) g_lastCuts = out.chain;
    // The terror (ChallengeOverhaul.h item 6): a win of this challenge, or its Oni wave beaten.
    if (out.won != Win::None) {
        g_terrorFor = g_lastStart;
        MakeTerror(s, out.won, out.fightMs, out.chain, now);
        skills::Earn(skills::Deed::StandoffWin, WinName(out.won));  // the skill tree's Tama
    }
    std::string wavePlace;
    if (fortressreact::TakeOniWaveBeaten(&wavePlace)) {
        Log("%s: the Oni wave of %s is BEATEN (the place's win is asked of fortress_react)", kName,
            wavePlace.c_str());
        if (g_lastStart) {
            g_terrorFor = g_lastStart;
            MakeTerror(s, Win::OniBeaten, now - g_lastStart, g_lastCuts > 0 ? g_lastCuts : 1, now);
        }
    }
    if (g_terrifyUntil && now >= g_terrifyUntil) {
        g_terrifyUntil = 0;
        jinbuffs::SetExtra(jinbuffs::Settings{}, kTerrorWho);
        Log("%s: the terror is over: the game's terrify chances are its own again", kName);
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

namespace {

// The onryō's place for the game's own alarm (the game's thread): his object's, else the loop's.
bool JinAt(float at[3]) {
    const uintptr_t jin = occupation::JinNow();
    return (jin && occupation::PlaceOf(jin, at)) || territory::JinPlace(at);
}

// The overhaul's game-thread work: the horn's alarm, the Oni wave's call, the terror's stumbles.
void OverhaulStep(bool inPlay) {
    const Settings s = Current();
    if (g_hornWaiting.exchange(false, std::memory_order_acq_rel)) {
        float at[3] = {};
        if (!JinAt(at)) {
            Log("%s: the war horn: the onryō's place is not known: no alarm", kName);
        } else {
            const fortress::AlarmResult r = fortress::RaiseAlarmNear(at, s.hornM * 100.0f, 3);
            sneak::ForceNoticeUntil(GetTickCount64() + kHornHearMs);
            if (!r.ready) {
                Log("%s: the war horn: the alarm NOT raised (%s); the spotting is forced for %.0f s", kName,
                    r.why, kHornHearMs / 1000.0);
            } else {
                for (int i = 0; i < 3; ++i) g_hornAt[i] = at[i];
                g_hornHold.Start(GetTickCount64(), game::Generation());
                g_hornRewrites = 0;
                Log("%s: the war horn HEARD: the game's alarm critical on %d encounter(s) within %.0f m (%d "
                    "already alarmed); their camps come at the onryō; the spotting forced and the alarm held "
                    "(written again each %.0f s) for %.0f s",
                    kName, r.raised, s.hornM, r.already, kHornHoldEveryMs / 1000.0, kHornHearMs / 1000.0);
            }
        }
    }
    // The alarm held (ChallengeOverhaul.h HornHold): the game puts back an alarm written while
    // nobody there is aware of the onryō (bout 407), so it is written again while the horn holds.
    {
        const uint64_t now = GetTickCount64();
        const HornStop stop = g_hornHold.Stops(now, inPlay, game::Generation());
        if (stop != HornStop::None) {
            sneak::EndForcedNotice();
            Log("%s: the war horn's hold ENDS early (%s): no alarm raised again, the spotting no longer forced", kName,
                stop == HornStop::World ? "a death, a load or the title" : "out of play");
        }
        if (inPlay && g_hornHold.Due(now)) {
            const fortress::AlarmResult r = fortress::RaiseAlarmNear(g_hornAt, s.hornM * 100.0f, 3);
            if (r.ready && r.raised > 0) {
                ++g_hornRewrites;
                Log("%s: the war horn: %d encounter(s) had fallen back from critical (%d still alarmed): "
                    "raised again", kName, r.raised, r.already);
            }
        }
        if (g_hornHold.End(now)) {
            Log("%s: the war horn's hold over: the alarm fell back and was raised again %d time(s) in %.0f s; "
                "the highest alarm within %.0f m now %d (3 critical, -1 none)",
                kName, g_hornRewrites, kHornHearMs / 1000.0, s.hornM,
                fortress::AlarmNear(g_hornAt, s.hornM * 100.0f));
        }
    }
    if (g_oniWaiting.exchange(false, std::memory_order_acq_rel)) {
        const fortressreact::OniCall c = fortressreact::CallOniWave(s.oniPerLevel, s.leader);
        if (c.called) {
            xr::CuePulse(0.7f, 300);
            Log("%s: the challenge CALLS THE ONI at %s (level %d): %d Oni%s as a boss wave; beat them to "
                "free it", kName, c.place.c_str(), c.level, c.oni, c.leader ? " and their leader" : "");
        } else {
            Log("%s: no Oni wave: %s%s%s", kName, c.why.c_str(), c.place.empty() ? "" : " (",
                c.place.empty() ? "" : (c.place + ", level " + std::to_string(c.level) + ")").c_str());
        }
    }
    Scared scared[kMostFoes];
    int n = 0;
    {
        std::lock_guard lock(g_terrorLock);
        if (g_scaredWaiting) {
            n = g_scaredCount;
            for (int i = 0; i < n; ++i) scared[i] = g_scared[i];
            g_scaredWaiting = false;
            g_scaredCount = 0;
        }
    }
    if (n > 0) {
        int took = 0;
        const char* lastWhy = "";
        for (int i = 0; i < n; ++i) {
            float w[4];
            knockdown::StumbleWay(scared[i].way, w);
            const char* why = knockdown::RequestStumble(scared[i].who, w);
            if (!why) {
                ++took;
            } else {
                lastWhy = why;
            }
        }
        Log("%s: the terror: the game's Stumble asked on %d foe(s), %d taken%s%s", kName, n, took,
            took < n ? "; the last refusal: " : "", took < n ? lastWhy : "");
    }
}

}  // namespace

void GameThreadStep(bool inPlay) {
    OverhaulStep(inPlay);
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

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "challenge"; }
    std::wstring_view Switch() const override { return L"challenge.txt"; }
    void OnImage(const feature::ImageCtx& c) override {
        challenge::GameThreadStep(c.gameplay);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // challenge.txt: the challenge (ChallengeGame.h, docs/CHALLENGE.md), which replaced the
        // scripted standoff (standoffs.txt, retired 2026-12-08: no longer read). Its words may be
        // on any line, so the whole small file is read.
        {
            switches::Stream file(v.Dir(), L"challenge.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            challenge::SetSettings(exists, text);
            // standoffs.txt is retired: said once if it is there, and never read.
            static bool retiredSaid = false;
            if (!retiredSaid && switches::SwitchOn(v.Dir(), L"standoffs.txt")) {
                retiredSaid = true;
                Log("challenge: standoffs.txt is retired and ignored (2026-12-08: no scripted "
                    "standoff; challenge.txt starts the challenge)");
            }
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::challenge
