#pragma once

// The challenge overhaul (owner picked 2026-12-14; BETA-WEEK-PLAN.md "The challenge overhaul",
// items 1, 5 and 6). Pure logic, no game or Windows code: tested in tests/challenge_selftest.cpp.
// ChallengeGame.cpp ties it to the game, FortressReactGame.cpp makes the Oni wave, and
// docs/CHALLENGE.md is the player's page.
//
//   1. The war horn: raise the scabbard or the sword over your head, or rest the thumb on the
//      thumb rest (the challenge's own gesture), then CLAP (the two controllers meet fast; no
//      microphone, owner rule). Every enemy within `horn` m hears it: the game's own alarm on
//      every encounter there (its setter, as ENSURE_ALARMED calls it) and the game's own spotting
//      for a while, so the camps near come at you.
//   5. The challenge calls the Oni: a challenge started inside a fortified place (fortress_react
//      level 1 or more) summons its Oni garrison and its leader as a boss wave. Beat the wave and
//      the place is freed through fortress_react's own won path (a camp: the game is asked to
//      complete its liberation first, and the book follows only if the game takes it).
//   6. Terror: when a challenge is won, the enemies left near stagger (the game's own Stumble,
//      away from you), and for a while the game's own terrify on kills is raised through the
//      hero's stats (KillTerrifyChance, StandoffFearChance, ShowdownTerrifyChance): the game's
//      own scripts then make them run, cower or drop their weapons. All scaled by how fast you
//      killed.

#include <cmath>
#include <cstdint>

namespace tsv::challenge {

// --- 1. The war horn -------------------------------------------------------------------------------

inline constexpr float kHornDefault = 200.0f;  // m: who hears it (the owner: 150-200 m)
inline constexpr float kHornLeast = 50.0f;
inline constexpr float kHornMost = 300.0f;
inline constexpr uint64_t kHornEveryDefaultMs = 30000;  // one horn this often at most
inline constexpr uint64_t kHornEveryLeastMs = 5000;
inline constexpr uint64_t kHornEveryMostMs = 600000;
inline constexpr uint64_t kHornHearMs = 20000;  // the game's spotting forced this long after
// The raise: the hand that holds the scabbard or the katana this far over the head (cm), held
// this long. The arming (a raise or the thumb rest) waits this long for the clap.
inline constexpr float kRaiseOverHeadCm = 5.0f;
inline constexpr uint64_t kRaiseHoldMs = 250;
inline constexpr uint64_t kArmMs = 4000;
// The clap: the two controllers (their grip poses, which stop some 10 cm apart when the palms
// meet) come within kClapCm, closing at kClapSpeed cm/s at least in the last kClapLookMs, after
// they were kApartCm apart or more within the last second. Both triggers held is the VR menu's
// clap (VrMenu.h), never the horn's.
inline constexpr float kClapCm = 18.0f;
inline constexpr float kApartCm = 30.0f;
inline constexpr float kClapSpeed = 120.0f;
inline constexpr uint64_t kClapLookMs = 200;
inline constexpr uint64_t kApartLookMs = 1000;

enum class Armed : uint8_t { None, Raise, ThumbRest };

inline const char* ArmedName(Armed a) {
    switch (a) {
        case Armed::None: return "nothing";
        case Armed::Raise: return "the scabbard or the sword raised over the head";
        case Armed::ThumbRest: return "the thumb on the thumb rest";
    }
    return "?";
}

struct HornInput {
    uint64_t now = 0;        // ms
    bool on = true;          // `horn` not off
    uint64_t everyMs = kHornEveryDefaultMs;
    bool handsKnown = false; // both controllers tracked
    float apartCm = 0.0f;    // the controllers' distance, cm
    bool raised = false;     // a hand holding the scabbard or the katana over the head
    bool thumbRest = false;  // the challenge's thumb-rest gesture fired on this image
    bool bothTriggers = false;  // the VR menu's clap (both triggers held): not the horn's
};

enum class HornEvent : uint8_t { None, Armed, Blown, TooSoon, Lapsed };

inline const char* HornEventName(HornEvent e) {
    switch (e) {
        case HornEvent::None: return "none";
        case HornEvent::Armed: return "armed";
        case HornEvent::Blown: return "BLOWN";
        case HornEvent::TooSoon: return "too soon";
        case HornEvent::Lapsed: return "no clap in time";
    }
    return "?";
}

struct HornOutput {
    HornEvent event = HornEvent::None;
    Armed by = Armed::None;
    float closing = 0.0f;  // cm/s, with Blown or TooSoon: the clap's fastest closing
    uint64_t waitMs = 0;   // with TooSoon: how long until the next horn
};

class WarHorn {
public:
    HornOutput Update(const HornInput& in) {
        HornOutput out;
        if (!in.on) {
            *this = WarHorn();
            return out;
        }
        // The raise, held a beat.
        if (in.raised) {
            if (!raisedAt_) raisedAt_ = in.now ? in.now : 1;
        } else {
            raisedAt_ = 0;
        }
        const bool raiseHeld = raisedAt_ && in.now - raisedAt_ >= kRaiseHoldMs;
        const Armed now = in.thumbRest ? Armed::ThumbRest : raiseHeld ? Armed::Raise : Armed::None;
        if (now != Armed::None) {
            if (by_ == Armed::None) {
                out.event = HornEvent::Armed;
                out.by = now;
            }
            by_ = now;
            armedAt_ = in.now;  // re-armed while it is held
        }
        // The hands: the closing speed and when they were last apart.
        float closing = 0.0f;
        if (in.handsKnown && std::isfinite(in.apartCm)) {
            if (lastKnown_ && in.now > lastAt_) {
                closing = (lastCm_ - in.apartCm) * 1000.0f / static_cast<float>(in.now - lastAt_);
            }
            if (closing > peak_ || in.now - peakAt_ > kClapLookMs) {
                peak_ = closing > 0.0f ? closing : 0.0f;
                peakAt_ = in.now;
            }
            if (in.apartCm >= kApartCm) apartAt_ = in.now ? in.now : 1;
            lastCm_ = in.apartCm;
            lastAt_ = in.now;
            lastKnown_ = true;
        } else {
            lastKnown_ = false;
            peak_ = 0.0f;
        }
        if (by_ == Armed::None) return out;
        if (in.now - armedAt_ > kArmMs) {
            out.event = HornEvent::Lapsed;
            out.by = by_;
            by_ = Armed::None;
            return out;
        }
        const bool met = in.handsKnown && in.apartCm <= kClapCm;
        const bool wasApart = apartAt_ && in.now - apartAt_ <= kApartLookMs;
        const bool fast = peak_ >= kClapSpeed && in.now - peakAt_ <= kClapLookMs;
        if (met && wasApart && fast && !in.bothTriggers) {
            out.by = by_;
            out.closing = peak_;
            by_ = Armed::None;
            apartAt_ = 0;
            peak_ = 0.0f;
            if (blownAt_ && in.now - blownAt_ < in.everyMs) {
                out.event = HornEvent::TooSoon;
                out.waitMs = in.everyMs - (in.now - blownAt_);
                return out;
            }
            blownAt_ = in.now ? in.now : 1;
            out.event = HornEvent::Blown;
        }
        return out;
    }
    Armed armed() const { return by_; }

private:
    Armed by_ = Armed::None;
    uint64_t armedAt_ = 0;
    uint64_t raisedAt_ = 0;
    uint64_t apartAt_ = 0;
    uint64_t blownAt_ = 0;
    float lastCm_ = 0.0f;
    uint64_t lastAt_ = 0;
    bool lastKnown_ = false;
    float peak_ = 0.0f;
    uint64_t peakAt_ = 0;
};

// The raise: `hand` (the controller, stage metres, y up) over `head` (the headset) by
// kRaiseOverHeadCm or more.
inline bool RaisedOverHead(const float hand[3], const float head[3]) {
    const float over = (hand[1] - head[1]) * 100.0f;
    return std::isfinite(over) && over >= kRaiseOverHeadCm;
}

// --- 5. The Oni wave ------------------------------------------------------------------------------

inline constexpr int kOniPerLevelDefault = 1;
inline constexpr int kOniPerLevelMost = 3;
inline constexpr int kOniWaveMost = 8;  // an Oni group's most (OniGroups.h kMostSize)

// The wave's Oni (not the leader) for a place's fortify level (0..3): `perLevel` a level, at
// least 1 at a fortified place, never more than kOniWaveMost less the leader.
inline int OniWaveSize(int level, int perLevel, bool leader) {
    if (level <= 0) return 0;
    if (level > 3) level = 3;
    if (perLevel < 1) perLevel = 1;
    int n = level * perLevel;
    const int most = kOniWaveMost - (leader ? 1 : 0);
    return n > most ? most : n;
}

// The wave's life, read four times a second: `made` members asked so far (the leader counted),
// `living` of them still in the spawn system's registry (a dead one leaves it), `seen` whether any
// of them ever stood alive.
enum class WaveState : uint8_t { Filling, Fighting, Beaten, NeverCame, Abandoned };

inline const char* WaveStateName(WaveState s) {
    switch (s) {
        case WaveState::Filling: return "filling";
        case WaveState::Fighting: return "fighting";
        case WaveState::Beaten: return "BEATEN";
        case WaveState::NeverCame: return "never came";
        case WaveState::Abandoned: return "abandoned";
    }
    return "?";
}

inline constexpr uint64_t kWaveFillMs = 30000;    // the members are asked for this long at most
inline constexpr uint64_t kWaveMostMs = 900000;   // a wave not beaten in 15 min is dropped
inline constexpr float kWaveLeaveM = 400.0f;      // the onryō this far from the place: abandoned

inline WaveState WaveStep(int want, int made, int living, bool seen, bool jinDead, float distM,
                          uint64_t sinceStartMs) {
    if (jinDead || distM > kWaveLeaveM || sinceStartMs > kWaveMostMs) return WaveState::Abandoned;
    const bool filling = made < want && sinceStartMs < kWaveFillMs;
    if (made > 0 && living <= 0 && !filling) return seen ? WaveState::Beaten : WaveState::NeverCame;
    if (made <= 0 && !filling) return WaveState::NeverCame;
    return filling || !seen ? WaveState::Filling : WaveState::Fighting;
}

// --- 6. Terror ------------------------------------------------------------------------------------

inline constexpr float kTerrorDefault = 1500.0f;  // cm: who is terrified
inline constexpr float kTerrorLeast = 300.0f;
inline constexpr float kTerrorMost = 6000.0f;
inline constexpr uint64_t kTerrorTimeDefaultMs = 20000;  // the raised terrify stats last this long
inline constexpr uint64_t kTerrorTimeLeastMs = 3000;
inline constexpr uint64_t kTerrorTimeMostMs = 120000;
// The pace: seconds a cut, from the challenge's start to the win. This fast or faster is the most
// terror, this slow or slower the least.
inline constexpr float kFastPaceS = 2.0f;
inline constexpr float kSlowPaceS = 8.0f;
inline constexpr float kTerrorFloor = 0.25f;  // any win terrifies this much at least
// A challenge that ends (not aborted) with this many cuts landed is a win too.
inline constexpr int kWinCuts = 3;

// 0..1 from the pace: kTerrorFloor at kSlowPaceS or slower, 1 at kFastPaceS or faster.
inline float TerrorStrength(uint64_t fightMs, int cuts) {
    if (cuts <= 0) return 0.0f;
    const float pace = static_cast<float>(fightMs) / 1000.0f / static_cast<float>(cuts);
    if (!std::isfinite(pace)) return kTerrorFloor;
    float t = (kSlowPaceS - pace) / (kSlowPaceS - kFastPaceS);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return kTerrorFloor + (1.0f - kTerrorFloor) * t;
}

// The share of those near who stagger at once, and the terrify chance the game's own kills get.
inline float StaggerShare(float strength) { return 0.4f + 0.6f * strength; }
inline float TerrifyChance(float strength) { return strength; }

// A person's roll, 0..1, from who he is and the win's moment (the same person and moment: the
// same roll; no random source).
inline float TerrorRoll(uintptr_t who, uint64_t at) {
    uint64_t h = (static_cast<uint64_t>(who) ^ (at * 0x9E3779B97F4A7C15ull)) + 0x632BE59BD9B4E019ull;
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return static_cast<float>(h >> 40) / static_cast<float>(1ull << 24);
}

inline bool Staggers(uintptr_t who, uint64_t at, float strength) {
    return TerrorRoll(who, at) < StaggerShare(strength);
}

// The way a staggered man goes: away from the onryō (unit, on the flat), from `dx`, `dy` (cm, him
// from the onryō). False when he stands on the onryō.
inline bool AwayWay(float dx, float dy, float way[2]) {
    const float cm = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(cm) || cm < 1.0f) return false;
    way[0] = dx / cm;
    way[1] = dy / cm;
    return true;
}

// The game's terrify stats raised for the terror (the hero's stat indices, the names at
// .data +0x17C57A0 of build v1053.9.1110.1020; JinBuffs.h's stat getter hook gives them).
inline constexpr int kStatKillTerrifyChance = 0x68;
inline constexpr int kStatShowdownTerrifyChance = 0xAB;
inline constexpr int kStatStandoffFearChance = 0xB1;

// Why the challenge counts as won (for the terror), or None.
enum class Win : uint8_t { None, ChainFull, OniBeaten, EndedWithCuts };

inline const char* WinName(Win w) {
    switch (w) {
        case Win::None: return "none";
        case Win::ChainFull: return "every cut of the chain landed";
        case Win::OniBeaten: return "the Oni wave beaten";
        case Win::EndedWithCuts: return "the challenge ended with cuts landed";
    }
    return "?";
}

}  // namespace tsv::challenge
