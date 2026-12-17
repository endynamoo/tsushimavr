#include "game/IkazuchiGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/ArtHelp.h"
#include "game/CameraProbe.h"
#include "game/EnemyReactionGame.h"
#include "game/GroundRay.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/RealHit.h"
#include "game/TorsoGadgets.h"
#include "xr/HeadTracking.h"

namespace tsv::ikazuchi {
namespace {

constexpr int kStun = 3;                  // EnemyReaction.h: the game's Stun outcome
constexpr uint64_t kFoesEveryMs = 33;     // the aim's list of enemies, read again this often
constexpr uint64_t kLogEveryMs = 10000;
constexpr uint64_t kJumpStepMs = 70;      // II: each jump strikes this long after the last
constexpr float kRoofFromCm = 80.0f;      // the roof's ray starts this far over his chest (over his head)
constexpr float kAimNoneCm = 800.0f;      // the aim's line with no enemy chosen: this long

// ikazuchi.txt (the XR thread writes; any thread reads).
std::mutex g_settingsLock;
Config g_config;
bool g_exists = false;

std::atomic<int> g_rankOverride{0};  // the tree's (0: the file's)

Config ConfigNow(bool* exists = nullptr) {
    std::lock_guard lock(g_settingsLock);
    if (exists) *exists = g_exists;
    Config c = g_config;
    const int rank = g_rankOverride.load(std::memory_order_relaxed);
    if (rank > 0) c.rank = arthelp::ClampRank(rank);
    return c;
}

using jutsusynth::Sound;

// III (docs/JUTSU-TREE.md 4.3) comes after the beta.
void SayRank(int rank) {
    if (rank >= 3) {
        Log("%s: III \"Raiko\" (the onryo follows the bolt with the dash-cut chain) is NOT built: the bolt strikes "
            "as rank II",
            kName);
    }
}

// --- The XR thread's ----------------------------------------------------------------------------

Life g_life;
TriggerKeep g_triggers;
jutsu::CastIn g_cast;
float g_power = 1.0f;
uint64_t g_foesAt = 0;
Foe g_foes[kMostFoes];
uintptr_t g_who[kMostFoes] = {};
int g_foeCount = 0;
uintptr_t g_chosenWho = 0;
int g_chosenHand = -1;  // 0 the left, 1 the right, 2 the gaze, -1 none
float g_chosenCm = 0.0f;
float g_chosenOff = 0.0f;
int g_aimHand = 1;      // the hand the line comes from, -1 none is known
uint32_t g_askId = 0;

struct Tally {
    int casts = 0, released = 0, struck = 0, kills = 0, stunned = 0, refused = 0, lost = 0;
};
Tally g_tally;
uint64_t g_lastLog = 0;
std::atomic<uint32_t> g_scenes{0};  // the overlays' scenes with a bolt (the render thread's)

// --- The ask (the XR thread to the camera update) and its answer, under g_askLock ----------------

struct StrikeAsk {
    uint64_t at = 0;  // 0: none
    uint32_t id = 0;
    uintptr_t target = 0;
    bool handKnown = false;
    float hand[3] = {};
    float power = 1.0f;
    bool empowered = false;
    bool spend = false;
    float resolve = 0.0f;
    ki::Ability ability = ki::Ability::Count;
    jutsu::Spell spell = jutsu::Spell::Count;
    Config config;
};

struct Answer {
    bool ready = false;
    uint32_t id = 0;
    bool made = false;
    int struck = 0, kills = 0, stunned = 0;
    float at[3] = {};
    const char* why = nullptr;
};

std::mutex g_askLock;
StrikeAsk g_ask;
Answer g_answer;

// --- The look (the XR thread and the camera update write; the render thread reads) ---------------

struct Look {
    bool aiming = false;
    uint64_t aimSince = 0;
    float aimFrom[3] = {};
    float aimTo[3] = {};
    uint32_t aimSeed = 1;
    int count = 0;
    bolt::Bolt bolts[bolt::kMostBolts];
    uint64_t startMs[bolt::kMostBolts] = {};
};
std::mutex g_lookLock;
Look g_look;

void SetAim(bool aiming, uint64_t since, const float from[3], const float to[3], uint32_t seed) {
    std::lock_guard lock(g_lookLock);
    g_look.aiming = aiming;
    if (!aiming) return;
    g_look.aimSince = since;
    g_look.aimSeed = seed;
    std::memcpy(g_look.aimFrom, from, sizeof(g_look.aimFrom));
    std::memcpy(g_look.aimTo, to, sizeof(g_look.aimTo));
}

void ClearAim() {
    std::lock_guard lock(g_lookLock);
    g_look.aiming = false;
}

// The living enemies near, as the aim and the strike see them: each one's chest (world cm), whether
// he may be struck now. `who` gets the persons.
int ListFoes(float radiusCm, Foe* foes, uintptr_t* who) {
    debugtools::NearFoe listed[kMostFoes];
    const int n = debugtools::AllFoesNear(listed, kMostFoes, radiusCm, nullptr);
    int count = 0;
    for (int i = 0; i < n && count < kMostFoes; ++i) {
        float feet[3] = {};
        bool down = true;
        if (!listed[i].who || !debugtools::PersonNow(listed[i].who, feet, &down)) continue;
        Foe& f = foes[count];
        f.chest[0] = feet[0];
        f.chest[1] = feet[1];
        f.chest[2] = feet[2] + kChestCm;
        f.ok = !down && realhit::StrikableNow(listed[i].who);
        who[count++] = listed[i].who;
    }
    return count;
}

int IndexOf(uintptr_t person, const uintptr_t* who, int n) {
    for (int i = 0; person && i < n; ++i) {
        if (who[i] == person) return i;
    }
    return -1;
}

// A hand's pointing ray in the world: from its grip, along the controller's aim (the aim pose's -Z
// in the grip's axes, else the grip's own -Z), turned from the room into the game.
bool HandRay(const camera::AimFrame& frame, int side, float from[3], float dir[3]) {
    if (!frame.hand[side]) return false;
    float at[3] = {}, turn[4] = {};
    if (!xr::HandPose(side, at, turn)) return false;
    float axis[3] = {0.0f, 0.0f, -1.0f};
    xr::AimInGrip(side, axis);
    float room[3];
    Rotate(turn, axis, room);
    torsogadgets::RoomToGame(room, frame.turn, dir);
    std::memcpy(from, frame.at[side], sizeof(float) * 3);
    return Unit(dir, dir);
}

const char* ChooserName(int hand) {
    return hand == 0 ? "the left hand" : hand == 1 ? "the right hand" : hand == 2 ? "the gaze" : "nothing";
}

// One XR frame of the aim: the enemies (every kFoesEveryMs), each hand's pick and the gaze's, the
// choice (logged when it changes), and the line.
void Aim(uint64_t now, const Config& c) {
    if (now - g_foesAt >= kFoesEveryMs || g_foesAt == 0) {
        g_foesAt = now;
        g_foeCount = ListFoes(c.rangeCm + 500.0f, g_foes, g_who);
    }
    camera::AimFrame frame;
    const bool framed = camera::AimFrameNow(&frame);
    const int keep = IndexOf(g_chosenWho, g_who, g_foeCount);
    Pick hands[2];
    bool known[2] = {};
    float from[2][3] = {}, dir[2][3] = {};
    for (int side = 0; framed && side < 2; ++side) {
        known[side] = HandRay(frame, side, from[side], dir[side]);
        if (known[side]) {
            hands[side] = PickTarget(from[side], dir[side], g_foes, g_foeCount, c.rangeCm, c.coneDeg,
                                     g_chosenHand == side ? keep : -1);
        }
    }
    Pick gaze;
    if (framed) {
        gaze = PickTarget(frame.eye, frame.forward, g_foes, g_foeCount, c.rangeCm, c.gazeDeg,
                          g_chosenHand == 2 ? keep : -1);
    }
    const Choice choice = Choose(hands, known, gaze);
    const uintptr_t who = choice.index >= 0 ? g_who[choice.index] : 0;
    if (who != g_chosenWho || choice.hand != g_chosenHand) {
        if (who) {
            Log("%s: aim: %s chooses %llX, %.1f m, %.0f deg off its line (%d enemies listed; the left hand's "
                "cone %d, the right's %d, the gaze's %d)",
                kName, ChooserName(choice.hand), static_cast<unsigned long long>(who), choice.cm / 100.0f,
                choice.offDeg, g_foeCount, hands[0].inCone, hands[1].inCone, gaze.inCone);
        } else if (g_chosenWho) {
            Log("%s: aim: no enemy in either hand's cone or the gaze's (%d enemies listed, %d in range)", kName,
                g_foeCount, std::max(hands[0].inRange, hands[1].inRange));
        }
    }
    g_chosenWho = who;
    g_chosenHand = choice.hand;
    g_chosenCm = choice.cm;
    g_chosenOff = choice.offDeg;
    // The line: from the choosing hand, else the one that cast it (else the other), to his chest or
    // along the hand.
    const int first = g_cast.hand == 0 ? 0 : 1;  // the hand that cast it
    g_aimHand = choice.hand == 0 || choice.hand == 1 ? choice.hand
                : known[first]                       ? first
                : known[1 - first]                   ? 1 - first
                                                     : -1;
    if (g_aimHand < 0) {
        ClearAim();
        return;
    }
    float to[3];
    if (choice.index >= 0) {
        std::memcpy(to, g_foes[choice.index].chest, sizeof(to));
    } else {
        for (int k = 0; k < 3; ++k) to[k] = from[g_aimHand][k] + dir[g_aimHand][k] * kAimNoneCm;
    }
    // Its jag's seed with the enemy in it: another chosen is another line (BoltMath.h KeyOf).
    SetAim(true, g_life.since(), from[g_aimHand], to,
           (static_cast<uint32_t>(g_life.since()) ^ static_cast<uint32_t>(who >> 4)) | 1u);
}

void Refuse(const char* why, bool quiet) {
    jutsu::Refund(g_cast.spell, why);
    jutsusound::Cut(Sound::IkazuchiCrackle);
    if (!quiet) {
        jutsusound::Post(Sound::Fizzle);
        xr::CuePulse(0.2f, 40);
    }
    ClearAim();
    ++g_tally.refused;
}

// It falls: the ask to the camera update, or refused with no enemy chosen.
void Release(uint64_t now, const Config& c) {
    const float aimed = static_cast<float>(now - g_life.since()) / 1000.0f;
    if (!g_chosenWho) {
        g_life.Missed();
        Log("%s: REFUSED: it fell (%s, after %.2f s) with no enemy where a hand points or the eyes look; "
            "nothing paid",
            kName, WhyName(g_life.why()), aimed);
        ki::Announce("Ikazuchi: point at an enemy");
        Refuse("no enemy where a hand points or the eyes look", false);
        return;
    }
    camera::AimFrame frame;
    const bool framed = camera::AimFrameNow(&frame);
    const int hand = g_aimHand >= 0 ? g_aimHand : 1;
    {
        std::lock_guard lock(g_askLock);
        g_ask = StrikeAsk();
        g_ask.at = now;
        g_ask.id = ++g_askId;
        g_ask.target = g_chosenWho;
        g_ask.handKnown = framed && frame.hand[hand];
        if (g_ask.handKnown) std::memcpy(g_ask.hand, frame.at[hand], sizeof(g_ask.hand));
        g_ask.power = g_power;
        g_ask.empowered = g_cast.empowered;
        g_ask.spend = g_cast.pay == jutsu::Pay::Resolve;
        g_ask.resolve = g_cast.ki;
        g_ask.ability = jutsu::AbilityOf(g_cast.spell);
        g_ask.spell = g_cast.spell;
        g_ask.config = c;
        g_answer = Answer();
    }
    ++g_tally.released;
    Log("%s: RELEASED by %s after %.2f s: the bolt asked at %llX, %.1f m, chosen by %s (%.0f deg off); power "
        "x%.2f",
        kName, WhyName(g_life.why()), aimed, static_cast<unsigned long long>(g_chosenWho), g_chosenCm / 100.0f,
        ChooserName(g_chosenHand), g_chosenOff, g_power);
}

// The camera update's answer, once.
void TakeAnswer(uint64_t now, const Config& c) {
    Answer a;
    {
        std::lock_guard lock(g_askLock);
        if (!g_answer.ready || g_answer.id != g_askId) return;
        a = g_answer;
        g_answer.ready = false;
    }
    ClearAim();
    if (!a.made) {
        g_life.Answered(now, false, c);
        jutsusound::Cut(Sound::IkazuchiCrackle);
        jutsusound::Post(Sound::Fizzle);
        xr::CuePulse(0.2f, 40);
        ++g_tally.refused;
        return;  // the camera update logged it and refunded
    }
    g_life.Answered(now, true, c);
    float pan = 0.0f, gain = 1.0f;
    camera::EyePose eye{};
    if (camera::GetEyePose(&eye) && eye.valid) arthelp::PanGain(eye.position, eye.right, a.at, &pan, &gain);
    jutsusound::Cut(Sound::IkazuchiCrackle);
    jutsusound::Post(Sound::IkazuchiCrack, CrackGain(gain), pan);  // from him
    jutsusound::Post(Sound::IkazuchiThunder);                      // all round
    if (g_aimHand == 0 || g_aimHand == 1) {
        xr::PunchPulse(g_aimHand, StrikePulse(a.struck));  // a hard pulse in the pointing hand
    }
    xr::CuePulse(0.45f, 260);  // the thunder in both hands
    g_tally.struck += a.struck;
    g_tally.kills += a.kills;
    g_tally.stunned += a.stunned;
}

// Nothing more will come for the ask (cancelled or lost): it is taken back.
void DropAsk() {
    std::lock_guard lock(g_askLock);
    g_ask.at = 0;
    g_answer = Answer();
}

void Summary(uint64_t now) {
    if (!g_lastLog) g_lastLog = now;
    if (now - g_lastLog < kLogEveryMs) return;
    g_lastLog = now;
    const uint32_t scenes = g_scenes.exchange(0, std::memory_order_relaxed);
    const Tally& t = g_tally;
    if (t.casts || t.released || t.refused || t.lost || scenes) {
        Log("%s 10 s: %d cast(s), %d released, %d struck (%d killed), %d stunned, %d refused, %d lost; the bolt "
            "drawn in %u scene(s); now %s",
            kName, t.casts, t.released, t.struck, t.kills, t.stunned, t.refused, t.lost, scenes,
            PhaseName(g_life.phase()));
    }
    g_tally = Tally();
}

// --- The camera update's ------------------------------------------------------------------------

void Publish(const bolt::Bolt* bolts, const uint64_t* start, int n) {
    std::lock_guard lock(g_lookLock);
    g_look.count = n < bolt::kMostBolts ? n : bolt::kMostBolts;
    for (int i = 0; i < g_look.count; ++i) {
        g_look.bolts[i] = bolts[i];
        g_look.startMs[i] = start[i];
    }
}

void Reply(const Answer& a) {
    std::lock_guard lock(g_askLock);
    if (a.id != g_askId) return;  // the XR thread gave up on it
    g_answer = a;
    g_answer.ready = true;
}

void Fail(const StrikeAsk& ask, const char* why) {
    Log("%s: the bolt did NOT strike %llX: %s; nothing paid", kName, static_cast<unsigned long long>(ask.target),
        why);
    jutsu::Refund(ask.spell, why);
    Answer a;
    a.id = ask.id;
    a.why = why;
    Reply(a);
}

// --- The art (JutsuArts.h), the XR thread's ------------------------------------------------------

bool Cast(const jutsu::CastIn& in) {
    bool exists = false;
    const Config c = ConfigNow(&exists);
    if (!exists) {
        Log("%s: REFUSED: ikazuchi.txt is not in the game folder (nothing spent)", kName);
        jutsu::Say(in.spell, jutsu::WhyFor("says off"));
        return false;
    }
    const uint64_t now = GetTickCount64();
    float left = 0.0f;
    const Gate gate = g_life.Begin(now, c, &left);
    switch (gate) {
        case Gate::Go: {
            g_cast = in;
            g_power = PowerOf(c, in.empowered);
            g_chosenWho = 0;
            g_chosenHand = -1;
            g_foesAt = 0;
            ++g_tally.casts;
            jutsusound::Post(Sound::IkazuchiCrackle, 1.0f, jutsusynth::PanFor(in.hand));
            xr::CuePulse(0.3f, 120);
            Log("%s: CAST (%s, rank %s, damage x%.2f): a hand points for up to %.1f s; it falls on a trigger, the "
                "sign again or the aim's time; the cost (%.2f %s) only when it strikes",
                kName, in.empowered ? "two hands" : "one hand", arthelp::RankName(c.rank), g_power, c.aimS,
                in.pay == jutsu::Pay::Resolve ? in.ki : 0.0f, ki::Unit());
            SayRank(c.rank);
            return true;
        }
        case Gate::FallNow:
            Log("%s: %s", kName, GateName(gate));
            return true;
        case Gate::Cooling:
            Log("%s: REFUSED: %s (%.1f s left; nothing spent)", kName, GateName(gate), left);
            ki::Refuse("Ikazuchi", ki::Refusal::Cooldown, 0.0f, 0.0f, static_cast<uint64_t>(left * 1000.0f));
            jutsu::Say(in.spell, "");  // said: Ki's own banner
            return false;
        default:
            Log("%s: REFUSED: %s (nothing spent)", kName, GateName(gate));
            jutsu::Say(in.spell, gate == Gate::Off ? jutsu::WhyFor("says off") : "a bolt is still on its way");
            return false;
    }
}

// Aiming now: the sign again lets it fall (the gate asks no cost for it).
bool Aiming() { return g_life.phase() == Phase::Aiming; }

void FallNow(const char* why) {
    if (g_life.FallNow()) Log("%s: %s: it falls now", kName, why ? why : "asked");
}

// The camera update (jutsu::GameStep, in RealHit's): a released bolt strikes.
void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    StrikeAsk ask;
    {
        std::lock_guard lock(g_askLock);
        if (!g_ask.at) return;
        ask = g_ask;
        g_ask.at = 0;
    }
    const Config& c = ask.config;
    const uintptr_t ignore = realhit::RayIgnore();
    if (now > ask.at && now - ask.at > kAskFreshMs) return Fail(ask, "its ask went stale (the camera update did not run)");
    if (!jin || !ignore || dead) return Fail(ask, !jin || !ignore ? "the onryo is not known" : "the onryo is down");
    // What it costs is still there (the cast's check was up to `aim` s ago).
    const uintptr_t base = jutsu::Base();
    float have = 0.0f;
    const bool haveKnown = ask.spend && ki::Read(base, &have);
    if (!ki::Free() && !Affords(ask.spend, haveKnown, have, ask.resolve)) {
        return Fail(ask, "what it costs was spent while it aimed");
    }
    // Everyone near enough to be struck, jumped to or stunned.
    Foe foes[kMostFoes];
    uintptr_t who[kMostFoes] = {};
    const float reach = c.rangeCm + c.jumpCm * static_cast<float>(c.jumps) + c.splashCm + 500.0f;
    int n = ListFoes(reach, foes, who);
    int first = IndexOf(ask.target, who, n);
    if (first < 0 && n < kMostFoes) {
        float feet[3] = {};
        bool down = true;
        if (debugtools::PersonNow(ask.target, feet, &down)) {
            Foe& f = foes[n];
            f.chest[0] = feet[0];
            f.chest[1] = feet[1];
            f.chest[2] = feet[2] + kChestCm;
            f.ok = !down && realhit::StrikableNow(ask.target);
            who[n] = ask.target;
            first = n++;
        }
    }
    if (first < 0 || !foes[first].ok) return Fail(ask, "he is gone, dead or dying");
    for (int i = 0; i < n; ++i) foes[i].boss = realhit::IsBoss(who[i]);
    int order[kMostStruck] = {};
    const int chained = Chain(foes, n, first, MostStruck(c) - 1, c.jumpCm, order, MostStruck(c));
    // Where it comes from: the sky, or the hand under a roof.
    bool roof = false, rayCast = false;
    if (c.from == From::Auto && groundray::CanCast()) {
        const float* chest = foes[first].chest;
        const float up[3] = {chest[0], chest[1], chest[2] + kRoofFromCm};
        const float top[3] = {chest[0], chest[1], chest[2] + c.roofCm};
        float at[3] = {}, normal[3] = {};
        roof = groundray::CastTouch(up, top, ignore, at, normal);
        rayCast = true;
    }
    const From origin = Origin(c.from, ask.handKnown, roof);
    const uint32_t seed = static_cast<uint32_t>(now * 2654435761ull) ^ static_cast<uint32_t>(ask.target >> 4);
    // The strikes, first to last.
    Answer a;
    a.id = ask.id;
    int struckIdx[kMostStruck] = {};
    int struck = 0;
    for (int k = 0; k < chained; ++k) {
        const uintptr_t person = who[order[k]];
        const float strikes = StrikesAt(k, c.strikes, ask.power, c.falloff);
        realhit::SpellStrike r;
        realhit::SpellHit(jin, ignore, person, strikes, "ikazuchi's bolt", &r);
        if (!r.made) {
            if (k == 0) return Fail(ask, r.why ? r.why : "the hit was not made");
            Log("%s: jump %d to %llX: no hit (%s)", kName, k, static_cast<unsigned long long>(person),
                r.why ? r.why : "?");
            continue;
        }
        struckIdx[struck++] = order[k];
        a.kills += r.killed ? 1 : 0;
        bool stunned = false;
        if (Stuns(c.stun, r.boss, r.killed)) stunned = enemyreaction::OnAsked(person, jin, kStun, "ikazuchi's bolt");
        a.stunned += stunned ? 1 : 0;
        Log("%s: STRUCK %llX%s (%s, %.2f strikes: %.1f into %.1f health)%s: %s", kName,
            static_cast<unsigned long long>(person), k == 0 ? "" : " by a jump",
            k == 0 ? "the bolt" : "II Inazuma", strikes, r.amount, r.before, r.killed ? ", a kill" : "",
            !c.stun ? "no stun (stun no)"
            : r.boss ? "a boss or duelist: no stun"
            : r.killed ? "no stun (dead)"
            : stunned ? "the game's Stun"
                      : "the Stun did NOT start");
    }
    if (struck == 0) return Fail(ask, "no hit was made");
    // The splash: the game's Stun round the struck.
    int splash[kMostSplash] = {};
    const int splashed = Splash(foes, n, struckIdx, struck, c.splashCm, splash, kMostSplash);
    int splashStunned = 0;
    for (int i = 0; i < splashed; ++i) {
        if (Stuns(c.stun, foes[splash[i]].boss, false) &&
            enemyreaction::OnAsked(who[splash[i]], jin, kStun, "ikazuchi's splash")) {
            ++splashStunned;
        }
    }
    a.stunned += splashStunned;
    // The cost, once, now that it struck.
    char paid[112] = "free";
    if (const float due = Due(ask.spend, ask.resolve, struck); due > 0.0f) {
        const bool spent = ki::Pay(base, ask.ability, due);
        std::snprintf(paid, sizeof(paid), "%.2f %s%s (%.2f before)", due, ki::Unit(),
                      spent ? " spent" : " NOT spent (the spend failed)", haveKnown ? have : -1.0f);
    }
    // The look: the main bolt, II's jumps one after the other, a fork to each stunned near.
    bolt::Bolt bolts[bolt::kMostBolts];
    uint64_t start[bolt::kMostBolts] = {};
    int count = 0;
    const float light = ask.empowered ? 1.3f : 1.0f;
    {
        bolt::Bolt& b = bolts[count];
        b.kind = bolt::Kind::Main;
        if (origin == From::Hand) {
            std::memcpy(b.from, ask.hand, sizeof(b.from));
        } else {
            SkyPoint(foes[first].chest, seed, b.from);
        }
        std::memcpy(b.to, foes[first].chest, sizeof(b.to));
        b.seed = seed | 1u;
        b.power = light;
        start[count++] = now;
    }
    for (int k = 1; k < struck && count < bolt::kMostBolts; ++k) {
        bolt::Bolt& b = bolts[count];
        b.kind = bolt::Kind::Jump;
        std::memcpy(b.from, foes[struckIdx[k - 1]].chest, sizeof(b.from));
        std::memcpy(b.to, foes[struckIdx[k]].chest, sizeof(b.to));
        b.seed = (seed + 7919u * static_cast<uint32_t>(k)) | 1u;
        b.power = light;
        start[count++] = now + kJumpStepMs * static_cast<uint64_t>(k);
    }
    for (int i = 0; i < splashed && count < bolt::kMostBolts; ++i) {
        // From the struck nearest to him.
        int from = struckIdx[0];
        float best = Dist(foes[from].chest, foes[splash[i]].chest);
        for (int s = 1; s < struck; ++s) {
            const float d = Dist(foes[struckIdx[s]].chest, foes[splash[i]].chest);
            if (d < best) {
                best = d;
                from = struckIdx[s];
            }
        }
        bolt::Bolt& b = bolts[count];
        b.kind = bolt::Kind::Fork;
        std::memcpy(b.from, foes[from].chest, sizeof(b.from));
        std::memcpy(b.to, foes[splash[i]].chest, sizeof(b.to));
        b.seed = (seed + 104729u * static_cast<uint32_t>(i + 1)) | 1u;
        b.power = light;
        start[count++] = now + 20;
    }
    Publish(bolts, start, count);
    a.made = true;
    a.struck = struck;
    std::memcpy(a.at, foes[first].chest, sizeof(a.at));
    float jinAt[3] = {};
    bool jinDown = false;
    const float apart = debugtools::PersonNow(jin, jinAt, &jinDown) ? Dist(jinAt, foes[first].chest) / 100.0f : -1.0f;
    Log("%s: the bolt fell from %s%s on %d struck (%d killed) at %.1f m, %d stunned (%d of them round the struck); "
        "rank %d%s; the cost: %s",
        kName, origin == From::Hand ? "the hand" : "the sky",
        c.from != From::Auto ? " (ikazuchi.txt `from`)"
        : !rayCast           ? " (the roof's ray could not be cast here)"
        : roof               ? " (a roof over him)"
                             : "",
        struck, a.kills, apart, a.stunned, splashStunned, c.rank,
        c.rank >= 3 ? " (III NOT built: struck as II)" : "", paid);
    Reply(a);
}

[[maybe_unused]] const bool g_registered =
    jutsu::Register({.id = kName, .cast = Cast, .running = Aiming, .end = FallNow, .gameStep = GameStep});

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_settingsLock);
        g_config = c;
        g_exists = exists;
    }
    Log("%s: %s: %s", kName, exists ? "ikazuchi.txt" : "no ikazuchi.txt (the jutsu is refused)",
        Describe(c).c_str());
    if (c.badLines > 0) {
        Log("%s: %d line(s) of ikazuchi.txt not understood, the first: \"%s\"", kName, c.badLines,
            c.firstBad.c_str());
    }
    SayRank(c.rank);
}

void SetRank(int rank) {
    if (g_rankOverride.exchange(rank, std::memory_order_relaxed) != rank) SayRank(rank);
}

bool KeepsTrigger(int side, bool pulled) { return g_triggers.Keep(side, Aiming(), pulled); }

void XrTick(uint64_t now, bool paused) {
    Summary(now);
    const Phase phase = g_life.phase();
    if (phase != Phase::Aiming && phase != Phase::Striking) return;
    const Config c = ConfigNow();
    if (phase == Phase::Aiming && !paused) Aim(now, c);
    AimIn in;
    in.now = now;
    in.trigger[0] = xr::TriggerHeld(0);
    in.trigger[1] = xr::TriggerHeld(1);
    in.stop = paused || realhit::JinIsDown();
    switch (g_life.Step(in)) {
        case Act::Release:
            Release(now, c);
            break;
        case Act::Cancel:
            Log("%s: CANCELLED while aiming (%s): nothing paid", kName,
                paused ? "the game paused, a menu or a cutscene" : "the onryo is down");
            DropAsk();
            Refuse("cancelled while aiming", true);
            break;
        case Act::Lost:
            Log("%s: LOST: the camera update did not answer in %llu ms: nothing paid", kName,
                static_cast<unsigned long long>(kAnswerMs));
            DropAsk();
            Refuse("the camera update did not answer", true);
            ++g_tally.lost;
            break;
        default:
            break;
    }
    if (g_life.phase() == Phase::Striking) TakeAnswer(now, c);
}

bool BoltScene(uint64_t now, bolt::Scene* out) {
    Look look;
    {
        std::lock_guard lock(g_lookLock);
        look = g_look;
    }
    bolt::Bolt bolts[bolt::kMostBolts];
    int n = 0;
    if (look.aiming) {
        bolt::Bolt& b = bolts[n++];
        b.kind = bolt::Kind::Aim;
        std::memcpy(b.from, look.aimFrom, sizeof(b.from));
        std::memcpy(b.to, look.aimTo, sizeof(b.to));
        b.age = now >= look.aimSince ? static_cast<float>(now - look.aimSince) / 1000.0f : 0.0f;
        b.seed = look.aimSeed;
    }
    for (int i = 0; i < look.count && n < bolt::kMostBolts; ++i) {
        const float age = now >= look.startMs[i] ? static_cast<float>(now - look.startMs[i]) / 1000.0f : -1.0f;
        if (!bolt::Showing(look.bolts[i].kind, age)) continue;
        bolts[n] = look.bolts[i];
        bolts[n].age = age;
        ++n;
    }
    if (n == 0) {
        *out = bolt::Scene();
        return false;
    }
    const bool any = bolt::Build(bolts, n, now / bolt::kJitterMs, out);
    if (any) g_scenes.fetch_add(1, std::memory_order_relaxed);
    return any;
}

}  // namespace tsv::ikazuchi
