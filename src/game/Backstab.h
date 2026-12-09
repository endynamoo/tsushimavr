#pragma once

// The tanto's backstab (tanto.txt `backstab`). The owner, bout 234 (2026-12-08): "I practiced
// assassinations. They don't trigger right now: I tried it on the brute a few times. If you get a
// backstab on an enemy, you should just stab them in the neck as an assassination, even if they
// notice you."
//
// Bout 234's log: every tanto stab on the brute (OniBrute, was HeavyShieldman) was standing and in
// a fight, so the neck touch (Tanto.h AssassinGate: crouched, an UNAWARE neck) never even cast its
// rays, and the tanto's hit path makes no game moves (Tanto.h AllowsGameMove). The stabs were
// plain tanto hits of 1 to 3 health on 200.
//
// So a stab with the tanto in the hand (a thrust, or a short hard cut) whose meeting point is
// within `reach` of his neck, with Jin within `cone` degrees of the middle of his back, is a
// backstab, aware or not:
//   1. a normal enemy or an elite: the game's own assassination is asked straight at him (the
//      type-5 thing's stealth kill by key, reason 123, as Mushin's dive is asked), with the
//      game's stealth check told to skip its awareness test for him alone, for that ask alone
//      (FakeAttack.cpp AllowStealthKill). The game plays its paired kill if it agrees;
//   2. the game refuses: he dies by the mod's killing hit (his health and one more, through his
//      guard), whatever his rank.
//   3. bosses too. The owner, 2026-12-08: "Backstabs work if you can get them on a boss. We'll
//      just make the boss a beast." (The HEAVY backstab below is kept but no longer chosen.)
// The neck is his own joint where his rig names Jin's neck joint (DismemberGame.cpp NeckPoint),
// else kNeckAbove over his feet. No game or Windows code here (backstab_selftest).

#include <cmath>
#include <cstdint>

namespace tsv::backstab {

inline constexpr float kConeDefault = 70.0f;    // degrees either side of the middle of his back
inline constexpr float kReachDefault = 25.0f;   // cm from his neck to where the blade met him
inline constexpr float kCutDefault = 450.0f;    // cm/s: a short cut at least this hard counts
inline constexpr float kHeavyDefault = 0.4f;    // of an elite's or a boss's most health
inline constexpr float kShortCut = 60.0f;       // cm swept, at most, for a "short" cut
inline constexpr float kNeckAbove = 150.0f;     // cm over his feet when his neck joint is unknown
inline constexpr float kTooClose = 5.0f;        // cm on the flat: no side can be told
inline constexpr uint64_t kHeavyQuietMs = 3000; // one heavy backstab a person this often at most

// tanto.txt's `backstab` words (Tanto.h Parse):
//   backstab on|off       on by default (with tanto.txt)
//   backstab cone <deg>   how far round from the middle of his back Jin may be (10 to 180; 70)
//   backstab reach <cm>   how near his neck the blade must meet him (5 to 60; 25)
//   backstab cut <cm/s>   the least speed of a short cut that counts (150 to 3000; 450); a thrust
//                         counts at any speed the tanto's stab needs
//   backstab heavy <x>    the heavy backstab's damage, of his most health (0.05 to 1; 0.4)
struct Config {
    bool on = true;
    float cone = kConeDefault;
    float reach = kReachDefault;
    float cut = kCutDefault;
    float heavy = kHeavyDefault;
};

// The angle (degrees, 0 to 180) between the middle of his back and the way from him to Jin, on
// the flat. 0: Jin straight behind him; 180: straight in front. NaN when it cannot be told (his
// facing not read, or Jin on top of him).
inline float BackAngle(const float forward[3], const float him[3], const float jin[3]) {
    const float fx = forward[0], fy = forward[1];
    const float tx = jin[0] - him[0], ty = jin[1] - him[1];
    const float f = std::sqrt(fx * fx + fy * fy);
    const float t = std::sqrt(tx * tx + ty * ty);
    if (!std::isfinite(f) || !std::isfinite(t) || f < 1e-3f || t < kTooClose) {
        return NAN;
    }
    // His back is -forward.
    float c = -(fx * tx + fy * ty) / (f * t);
    c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
    return std::acos(c) * 57.29578f;
}

// A direction on the flat, made one long, for the log: false (and 0, 0) when it has none.
// Bout 237 (2026-12-08): three stabs at a brute's neck read 164, 162 and 178 degrees from his
// back. His front is his matrix's first row (+0x150, EnemyGuard.h: it points at Jin in a fight
// 76% of the time within 30 degrees), and the same brute "saw" Jin by it for 26 of his
// sidesteps that bout and had him behind 3 times; the stabs were from his front. The log now
// gives both directions, so a wrong front would show.
inline bool FlatUnit(float x, float y, float out[2]) {
    const float n = std::sqrt(x * x + y * y);
    if (!std::isfinite(n) || n < 1e-6f) {
        out[0] = out[1] = 0.0f;
        return false;
    }
    out[0] = x / n;
    out[1] = y / n;
    return true;
}

// The back-cone gate: Jin within `cone` degrees of the middle of his back.
inline bool InBackCone(float angle, float cone) { return std::isfinite(angle) && angle <= cone; }

// His neck by height alone: kNeckAbove over his feet.
inline void NeckByHeight(const float feet[3], float out[3]) {
    out[0] = feet[0];
    out[1] = feet[1];
    out[2] = feet[2] + kNeckAbove;
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// The neck-reach gate: the blade met him within `reach` cm of his neck.
inline bool NearNeck(float distance, float reach) {
    return std::isfinite(distance) && distance <= reach;
}

// The stroke: a thrust (Swing.h Judge's), or a short hard cut (`swept` cm at most kShortCut, at
// `cut` cm/s or more).
inline bool Stab(bool thrust, float speed, float swept, float cut) {
    if (thrust) return true;
    return std::isfinite(speed) && std::isfinite(swept) && speed >= cut && swept <= kShortCut;
}

enum class Why : uint8_t {
    Yes,
    Off,        // tanto.txt `backstab off`, or no tanto.txt
    NotTanto,   // the blade is not the tanto (or it is the second hand's)
    NotStab,    // a long or slow cut
    NotBehind,  // Jin is not in his back cone
    NotNeck,    // the blade met him too far from his neck
    Unknown,    // his facing or place could not be read
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Yes: return "a backstab";
        case Why::Off: return "backstabs are off";
        case Why::NotTanto: return "not the tanto";
        case Why::NotStab: return "not a stab (a long or slow cut)";
        case Why::NotBehind: return "Jin is not behind him";
        case Why::NotNeck: return "not at his neck";
        case Why::Unknown: return "his facing is not known";
    }
    return "?";
}

struct Input {
    bool tanto = false;     // the followed blade is the tanto in the hand (not the second hand's)
    bool thrust = false;
    float speed = 0.0f;     // cm/s where it met him
    float swept = 0.0f;     // cm the swing swept
    float backAngle = NAN;  // BackAngle
    float neck = NAN;       // cm from the meeting point to his neck
};

// The whole gate, in this order (the first that fails is the reason).
inline Why Judge(const Config& c, const Input& in) {
    if (!c.on) return Why::Off;
    if (!in.tanto) return Why::NotTanto;
    if (!Stab(in.thrust, in.speed, in.swept, c.cut)) return Why::NotStab;
    if (!std::isfinite(in.backAngle)) return Why::Unknown;
    if (!InBackCone(in.backAngle, c.cone)) return Why::NotBehind;
    if (!NearNeck(in.neck, c.reach)) return Why::NotNeck;
    return Why::Yes;
}

// --- What the backstab does --------------------------------------------------------------------
enum class Rank : uint8_t { Normal, Elite, Boss };  // EliteBoss.h's, kept apart to test alone
inline const char* RankName(Rank r) {
    return r == Rank::Boss ? "boss" : r == Rank::Elite ? "elite" : "normal";
}

// Whether the game's paired kill is asked at all: of everyone, bosses too (2026-12-08).
inline bool AskPairedKill(Rank) { return true; }

enum class Outcome : uint8_t {
    PairedKill,   // the game said yes: its assassination plays
    KillingHit,   // a normal enemy the game refused: the mod's killing hit
    Heavy,        // an elite the game refused, or a boss: heavy damage and a stagger
    Plain,        // a heavy backstab on him just now (kHeavyQuietMs): the tanto's own hit
};

inline const char* OutcomeText(Outcome o) {
    switch (o) {
        case Outcome::PairedKill: return "the game's PAIRED KILL";
        case Outcome::KillingHit: return "the mod's KILLING HIT";
        case Outcome::Heavy: return "a HEAVY backstab (big damage and a stagger)";
        case Outcome::Plain: return "the tanto's own hit (a heavy backstab on him just now)";
    }
    return "?";
}

// `gameYes`: the game agreed to its assassination (false when not asked). `quiet`: a heavy
// backstab on him is allowed now (HeavyQuiet).
inline Outcome Decide(Rank r, bool gameYes, bool /*quiet*/) {
    if (gameYes && AskPairedKill(r)) return Outcome::PairedKill;
    return Outcome::KillingHit;  // any rank: a backstab that lands kills (2026-12-08)
}

// The killing hit: his health and one more, never less than the stab's own.
inline float KillAmount(float hit, float health) {
    const float kill = std::isfinite(health) ? health + 1.0f : hit;
    return std::fmax(hit, kill);
}

// The heavy backstab: `share` of his most health (or four of the stab's own if that is not
// read), never less than the stab's own.
inline float HeavyAmount(float hit, float most, float share) {
    const float big = std::isfinite(most) && most > 0.0f && std::isfinite(share) && share > 0.0f
                          ? most * share
                          : hit * 4.0f;
    return std::fmax(hit, big);
}

// One heavy backstab a person every kHeavyQuietMs (a few people remembered).
class HeavyQuiet {
public:
    bool Take(uint64_t person, uint64_t now, uint64_t quietMs = kHeavyQuietMs) {
        int oldest = 0;
        for (int i = 0; i < kSlots; ++i) {
            if (who_[i] == person) {
                if (now - at_[i] < quietMs) return false;
                at_[i] = now;
                return true;
            }
            if (at_[i] < at_[oldest]) oldest = i;
        }
        who_[oldest] = person;
        at_[oldest] = now;
        return true;
    }
    bool Allows(uint64_t person, uint64_t now, uint64_t quietMs = kHeavyQuietMs) const {
        for (int i = 0; i < kSlots; ++i) {
            if (who_[i] == person) return now - at_[i] >= quietMs;
        }
        return true;
    }

private:
    static constexpr int kSlots = 8;
    uint64_t who_[kSlots] = {};
    uint64_t at_[kSlots] = {};
};

}  // namespace tsv::backstab
