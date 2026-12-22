#pragma once

// The challenge overhaul (owner picked 2026-12-14; BETA-WEEK-PLAN.md "The challenge overhaul",
// items 1, 5 and 6). Pure logic, no game or Windows code: tested in tests/challenge_selftest.cpp.
// ChallengeGame.cpp ties it to the game, FortressReactGame.cpp makes the Oni wave, and
// docs/CHALLENGE.md is the player's page.
//
//   1. The war horn: put the horn to your lips: a free hand (not the katana's) held at the mouth
//      for a second, the other hand away (no microphone, owner rule). It sounds (JutsuSynth.h
//      Sound::WarHorn). Every enemy within `horn` m hears it: the game's own alarm on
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
// The blow (2026-12-21, fix/war-horn; it replaced the raise over the head and the clap, which fired
// by accident in fights: bout 377 13:08:12 and 13:13:42, a high swing armed it and the hands
// meeting on a two-handed grip blew it; bout 405: armed 11 times, blown 4).
// A horn is blown by putting it to the lips: a FREE hand (not the one holding the drawn katana)
// held at the mouth, the other hand away from it (not a two-handed grip), for kBlowHoldMs. The hand
// is at the mouth when, in the headset's own frame (OpenXR: x right, y up, -z forward; the head's
// point is between the eyes), it is kLipsDownLeastCm..kLipsDownMostCm under the eyes,
// kLipsForwardLeastCm..kLipsForwardMostCm in front of them and within kLipsSideCm of the middle:
// in front of the chin, under the headset's front (a hand on the headset is at the eyes' height:
// not counted). Held kLipsSettleMs it is ARMED (a light tick: keep it there); held kBlowHoldMs it
// is BLOWN. Lowered before that: lapsed. Once blown (or too soon), the hand must leave the mouth
// before the next.
inline constexpr float kLipsDownLeastCm = 4.0f;
inline constexpr float kLipsDownMostCm = 22.0f;
inline constexpr float kLipsForwardLeastCm = 3.0f;
inline constexpr float kLipsForwardMostCm = 25.0f;
inline constexpr float kLipsSideCm = 12.0f;
inline constexpr float kApartCm = 30.0f;        // the other hand at least this far: no two-handed grip
inline constexpr uint64_t kLipsSettleMs = 200;  // a swing passes the mouth in well under this
inline constexpr uint64_t kBlowHoldMs = 1000;   // at the mouth this long (from the first image): blown
// The holding hand's thumb brushing its rest or stick: shorter than this the horn stays (it neither arms
// nor blows meanwhile); longer, it is the horse call's whistle and the horn ends. Two slow images under
// the whistle's own dwell (HorseCall.h kDwellMs), so a touch long enough to call the horse always ends
// the horn first and one gesture never does both.
inline constexpr uint64_t kThumbTouchMs = 75;

// Where a hand is against the head, in the head's frame (cm): x right, y up, z forward.
// `hand` and `head` stage metres (y up), `q` the head's orientation (x, y, z, w; OpenXR).
inline void InHeadFrame(const float hand[3], const float head[3], const float q[4], float out[3]) {
    const float v[3] = {hand[0] - head[0], hand[1] - head[1], hand[2] - head[2]};
    // The inverse rotation: the conjugate (-x, -y, -z, w) of a unit quaternion.
    float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(len > 1e-6f)) len = 1.0f;
    const float x = -q[0] / len, y = -q[1] / len, z = -q[2] / len, w = q[3] / len;
    // v' = v + w t + (q x t), t = 2 (q x v)
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]), 2.0f * (x * v[1] - y * v[0])};
    const float r[3] = {v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
                        v[2] + w * t[2] + (x * t[1] - y * t[0])};
    out[0] = r[0] * 100.0f;
    out[1] = r[1] * 100.0f;
    out[2] = -r[2] * 100.0f;  // OpenXR's forward is -z
}

// The hand at the mouth (see the blow above).
inline bool AtLips(const float hand[3], const float head[3], const float q[4]) {
    float p[3];
    InHeadFrame(hand, head, q, p);
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    const float down = -p[1];
    return down >= kLipsDownLeastCm && down <= kLipsDownMostCm && p[2] >= kLipsForwardLeastCm &&
           p[2] <= kLipsForwardMostCm && std::fabs(p[0]) <= kLipsSideCm;
}

// The poses of one image, for HornHand.
struct HornPose {
    bool headKnown = false;
    float head[3] = {};
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bool known[2] = {false, false};
    float hand[2][3] = {};
    int katanaSide = -1;  // the hand holding the drawn katana (0 left, 1 right), -1 none
    // 2026-12-21 (the coordinator's review: the horse call's whistle and the gourd's drink are at the
    // mouth too): the hand must hold nothing (CameraProbe.h HandFree: no weapon, scabbard, gadget,
    // pull or rein; a gourd held to drink is not a horn) and its thumb must be OFF its rest or stick
    // (the whistle is the thumb on it at the mouth). `heldOff`: the gesture guard (GestureGuard.h
    // Gesture::Horn) says the clap, a seal or the whistle has the hands.
    bool free[2] = {true, true};
    bool thumbDown[2] = {false, false};
    bool heldOff = false;
};

// Why no hand blows the horn on this image (for the log and the tests).
enum class NoHorn : uint8_t { None, NotTracked, NotAtLips, KatanaHand, HandsTogether, Holding, ThumbDown, HeldOff };

inline const char* NoHornName(NoHorn n) {
    switch (n) {
        case NoHorn::None: return "a free hand at the mouth";
        case NoHorn::NotTracked: return "the head or a hand not tracked";
        case NoHorn::NotAtLips: return "no hand at the mouth";
        case NoHorn::KatanaHand: return "only the katana's hand at the mouth";
        case NoHorn::HandsTogether: return "the hands together (a two-handed grip)";
        case NoHorn::Holding: return "the hand at the mouth holds something (a gadget, the gourd, a weapon)";
        case NoHorn::ThumbDown: return "the thumb on its rest (the horse call's whistle)";
        case NoHorn::HeldOff: return "the gesture guard: the clap, a seal or the whistle has the hands";
    }
    return "?";
}

// The hand that holds the horn to the lips on this image (0 left, 1 right), or -1 and why not:
// both hands and the head tracked, a hand at the mouth that is not the katana's, holds nothing and
// has its thumb off the rest, the other hand kApartCm away or more, and the gesture guard not
// holding it off. `holding`: the hand already holding the horn (WarHorn::holding()): the guard
// never takes it away (whichever began first keeps the hands), and its thumb going down is
// WarHorn's to judge (HornInput::thumb).
inline int HornHand(const HornPose& p, NoHorn* why = nullptr, int holding = -1) {
    NoHorn no = NoHorn::NotAtLips;
    int hand = -1;
    if (!p.headKnown || !p.known[0] || !p.known[1]) {
        no = NoHorn::NotTracked;
    } else {
        const float d[3] = {p.hand[0][0] - p.hand[1][0], p.hand[0][1] - p.hand[1][1], p.hand[0][2] - p.hand[1][2]};
        const float apart = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * 100.0f;
        for (int k = 0; k < 2 && hand < 0; ++k) {
            if (!AtLips(p.hand[k], p.head, p.headQ)) continue;
            if (k == p.katanaSide) {
                if (no == NoHorn::NotAtLips) no = NoHorn::KatanaHand;  // a grip's reason comes first
            } else if (!(apart >= kApartCm)) {
                no = NoHorn::HandsTogether;
            } else if (!p.free[k]) {
                no = NoHorn::Holding;
            } else if (p.thumbDown[k] && k != holding) {  // held already: WarHorn's to judge (kThumbTouchMs)
                no = NoHorn::ThumbDown;
            } else if (p.heldOff && k != holding) {
                no = NoHorn::HeldOff;
            } else {
                hand = k;
                no = NoHorn::None;
            }
        }
    }
    if (why) *why = no;
    return hand;
}

struct HornInput {
    uint64_t now = 0;      // ms
    bool on = true;        // `horn` not off
    uint64_t everyMs = kHornEveryDefaultMs;
    int hand = -1;         // HornHand's: the hand at the lips this image, -1 none
    bool thumb = false;    // that hand's thumb is down (its rest or its stick)
};

enum class HornEvent : uint8_t { None, Armed, Blown, TooSoon, Lapsed };

inline const char* HornEventName(HornEvent e) {
    switch (e) {
        case HornEvent::None: return "none";
        case HornEvent::Armed: return "armed";
        case HornEvent::Blown: return "BLOWN";
        case HornEvent::TooSoon: return "too soon";
        case HornEvent::Lapsed: return "lowered too soon";
    }
    return "?";
}

struct HornOutput {
    HornEvent event = HornEvent::None;
    int hand = -1;         // the hand at the lips
    uint64_t heldMs = 0;   // how long it was held there
    uint64_t waitMs = 0;   // with TooSoon: how long until the next horn
    bool thumb = false;    // with Lapsed: the thumb went down (the horse call), not the hand
};

class WarHorn {
public:
    HornOutput Update(const HornInput& in) {
        HornOutput out;
        if (!in.on) {
            *this = WarHorn();
            return out;
        }
        const bool at = in.hand == 0 || in.hand == 1;
        const bool same = at && lipsAt_ && in.hand == hand_;
        // The thumb down: a brush leaves the horn as it is (not armed, not blown on these images); a
        // touch that stays is the horse call's, and the horn ends.
        if (!same || !in.thumb) {
            thumbAt_ = 0;
        } else if (!thumbAt_) {
            thumbAt_ = in.now ? in.now : 1;
        }
        const bool whistle = thumbAt_ && in.now - thumbAt_ >= kThumbTouchMs;
        if (!at || whistle || (lipsAt_ && in.hand != hand_)) {
            // Lowered (or the other hand now): a hold armed and not blown lapses.
            if (armed_ && !spent_) {
                out.event = HornEvent::Lapsed;
                out.hand = hand_;
                out.heldMs = lastAt_ - lipsAt_;
                out.thumb = whistle;
            }
            lipsAt_ = 0;
            thumbAt_ = 0;
            armed_ = spent_ = false;
            hand_ = -1;
            if (!at || whistle) return out;
        }
        if (!lipsAt_) {
            lipsAt_ = in.now ? in.now : 1;
            hand_ = in.hand;
        }
        lastAt_ = in.now;
        if (spent_ || thumbAt_) return out;
        const uint64_t held = in.now - lipsAt_;
        if (!armed_ && held >= kLipsSettleMs) {
            armed_ = true;
            out.event = HornEvent::Armed;
            out.hand = hand_;
            out.heldMs = held;
            return out;
        }
        if (armed_ && held >= kBlowHoldMs) {
            spent_ = true;
            out.hand = hand_;
            out.heldMs = held;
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
    bool armed() const { return armed_ && !spent_; }
    // The hand at the lips now (from the first image there, armed or not), -1 none.
    int holding() const { return lipsAt_ ? hand_ : -1; }

private:
    uint64_t lipsAt_ = 0;
    uint64_t lastAt_ = 0;
    uint64_t blownAt_ = 0;
    uint64_t thumbAt_ = 0;  // the holding hand's thumb down since, 0 up
    int hand_ = -1;
    bool armed_ = false;
    bool spent_ = false;
};

// The alarm held (2026-12-21): the game puts back an alarm the mod writes while nobody in the camp
// is aware of the onryō (bout 407: a stronghold's alarm read 1 -> 2, then 2 -> 1 half a second
// later). So after a blow the horn writes it again every kHornHoldEveryMs for kHornHearMs (as long
// as the forced spotting), and says how often it had fallen back. The game's thread asks Due each
// image; End is true once, on the first image after the hold.
//
// The hold is the fight's it was blown in (2026-12-22): Stops ends it when the world changes (a death,
// the respawn, a load, the title: core/GameWrite.h's world generation) or play is left (a cutscene, a
// menu) for kHornAwayMs, so nothing is alarmed at the respawn or in the next save. Under that nothing
// is written either: a finisher's camera is out of play for a moment and must not end it.
inline constexpr uint64_t kHornHoldEveryMs = 1000;
inline constexpr uint64_t kHornAwayMs = 1500;
enum class HornStop : uint8_t { None, World, Away };

class HornHold {
public:
    void Start(uint64_t now, uint32_t world = 0) {
        startAt_ = now ? now : 1;
        lastAt_ = startAt_;
        playAt_ = startAt_;
        world_ = world;
        ended_ = false;
    }
    // Each image, before Due and End: whether the hold ends now (told once), and why. `inPlay`: a play
    // image; `world`: the world's generation now.
    HornStop Stops(uint64_t now, bool inPlay, uint32_t world) {
        if (!startAt_ || ended_) return HornStop::None;
        const bool away = now - playAt_ >= kHornAwayMs;  // a gap in the images counts too
        if (inPlay) playAt_ = now;
        const HornStop why = world != world_ ? HornStop::World : away ? HornStop::Away : HornStop::None;
        if (why != HornStop::None) ended_ = true;
        return why;
    }
    bool Holding(uint64_t now) const { return startAt_ && !ended_ && now - startAt_ <= kHornHearMs; }
    // A write is due on this image.
    bool Due(uint64_t now) {
        if (!Holding(now) || now - lastAt_ < kHornHoldEveryMs) return false;
        lastAt_ = now;
        return true;
    }
    // The hold just ended (true once).
    bool End(uint64_t now) {
        if (!startAt_ || ended_ || now - startAt_ <= kHornHearMs) return false;
        ended_ = true;
        return true;
    }

private:
    uint64_t startAt_ = 0;
    uint64_t lastAt_ = 0;
    uint64_t playAt_ = 0;  // the last play image
    uint32_t world_ = 0;   // the world it was blown in
    bool ended_ = false;
};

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
