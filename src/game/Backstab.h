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
//
// The lethal tanto (2026-12-10). The owner, after front stabs at the neck never triggered: "We can
// make the tanto a lot more deadly, but lock you in animations more as a trade-off ... if you hit
// them in the head or anything like that, let's just do an animation, because I mean, you're not
// gonna survive a stab to the head." And: "if you want to do an assassination with the Tanto, you
// have to be holding the right trigger ... now it's more of a decision thing of like, do I stab
// him or do I assassinate real quick?" The live tune of 14:30 (`backstab cone 180`, `backstab
// reach 35`) had the game's assassination play from the FRONT (Skirmisher, Brute, both aware),
// so those are the defaults now, and:
//   - where the stab met him (PartOf): his NECK (within `reach` of his neck joint, from within
//     `cone`: any side), his HEAD (PunchHead.h's neck-joint test: within its reach of the joint,
//     or above it within kOverFlat on the flat), or his BACK from behind (Kage-Kubi's own smoke
//     judging, KageKubi.h JudgeSmoke: within kBackCone of the middle of his back, at torso height);
//   - the decision (Choose): the assassination TRIGGER held (TriggerHand: the tanto's own hand's
//     trigger; pinched beside the katana, the OTHER hand's, as that hand's trigger holds the
//     pinch) asks the game's assassination for a neck, head or back stab (Jin locked in its
//     animation, the trade-off), the mod's killing hit if it refuses. Without the trigger a neck
//     or head stab is still lethal but plays no animation: a normal enemy dies, an elite or a
//     boss takes `lethal_damage` of his most health (one a person each kHeavyQuietMs, else the
//     plain stab); a back or body stab is the tanto's own hit;
//   - the weapons through the game's move (Hold, Restored): both blades stay in the same hands,
//     grips and pinch, and are put back so if the move changed them.

#include <cmath>
#include <cstdint>
#include <cstdio>

#include "game/KageKubi.h"
#include "game/PunchHead.h"

namespace tsv::backstab {

// Any side (the live tune of 2026-12-10 14:30: the game's assassination plays from the front).
inline constexpr float kConeDefault = 180.0f;   // degrees either side of the middle of his back
inline constexpr float kReachDefault = 35.0f;   // cm from his neck to where the blade met him
inline constexpr float kBackCone = 70.0f;       // a stab into his back: from behind only
inline constexpr float kLethalDefault = 0.5f;   // a lethal stab without the trigger: of an
                                                // elite's or a boss's most health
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
// And the lethal tanto's (2026-12-10):
//   assassinate trigger|always|off   the game's assassination only with the trigger held (the
//                         default), at every lethal stab, or never (the lethal hit alone)
//   lethal head|neck|both  which stabs are lethal (both)
//   lethal_damage <x>     a lethal stab without the trigger on an elite or a boss, of his most
//                         health (0.05 to 1; 0.5); a normal enemy dies
//   body_assassinate on|off  a thrust from the neck down asks the game's assassination without
//                         the trigger (on); off: only with the trigger
enum class Trigger : uint8_t { Held, Always, Off };
enum class Lethal : uint8_t { Head, Neck, Both };

inline const char* TriggerName(Trigger t) {
    return t == Trigger::Always ? "always" : t == Trigger::Off ? "off" : "trigger";
}
inline const char* LethalName(Lethal l) {
    return l == Lethal::Head ? "head" : l == Lethal::Neck ? "neck" : "both";
}

struct Config {
    bool on = true;
    float cone = kConeDefault;
    float reach = kReachDefault;
    float cut = kCutDefault;
    float heavy = kHeavyDefault;
    Trigger trigger = Trigger::Held;
    Lethal lethal = Lethal::Both;
    float lethalDamage = kLethalDefault;
    // `body_assassinate on|off` (on): a THRUST from the neck down (chest, belly, back, below his
    // neck joint), from any side, asks the game's assassination without the trigger (the owner,
    // 2026-12-10, after the test: "when it's a stab in the chest or something from the front, do
    // an animation. Anything from the neck down, it can just do an animation").
    bool bodyAssassinate = true;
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

// --- The lethal tanto (2026-12-10) -------------------------------------------------------------

// The hand whose trigger asks the game's assassination (0 left, 1 right; -1 none): the tanto's
// own hand, or with the tanto PINCHED beside the katana in one fist (DualWield.h: that hand's
// trigger holds the pinch) the other hand's. `tantoHand` -1: the tanto is not in a hand.
inline int TriggerHand(int tantoHand, bool pinched) {
    if (tantoHand < 0 || tantoHand > 1) return -1;
    return pinched ? 1 - tantoHand : tantoHand;
}

// Whether this stab asks for the game's assassination: `held` that trigger is down.
inline bool WantsAssassination(Trigger mode, bool held) {
    return mode == Trigger::Always || (mode == Trigger::Held && held);
}

enum class Part : uint8_t { None, Neck, Head, Back, Body };
inline const char* PartName(Part p) {
    switch (p) {
        case Part::None: return "the body";
        case Part::Neck: return "the NECK";
        case Part::Head: return "the HEAD";
        case Part::Back: return "the BACK";
        case Part::Body: return "the BODY (from the neck down)";
    }
    return "?";
}

// Where the stab met him, for PartOf.
struct Place {
    bool stab = false;      // a thrust or a short hard cut (Stab)
    float neck = NAN;       // cm from the meeting point to his neck (joint or by height)
    float backAngle = NAN;  // BackAngle
    float height = NAN;     // cm over his feet where it met him
    float at[3] = {NAN, NAN, NAN};    // the meeting point (world)
    float neckAt[3] = {NAN, NAN, NAN};  // his neck joint (world)
    bool neckJoint = false;  // the neck is his own joint (not by height)
};

// The neck and the head from within `cone` (180: any side; an unknown side counts only then).
inline bool FromCone(float angle, float cone) {
    return cone >= 180.0f || InBackCone(angle, cone);
}

// Where the stab met him is from his neck down: below his neck joint, else below kNeckAbove
// over his feet; never above his head (unknown: not).
inline bool BelowNeck(const Place& p) {
    if (p.neckJoint && std::isfinite(p.at[2]) && std::isfinite(p.neckAt[2])) {
        return p.at[2] < p.neckAt[2];
    }
    return std::isfinite(p.height) && p.height < kNeckAbove;
}

// Which lethal part the stab met: the neck first, then the head, then the back (Kage-Kubi's
// smoke judging for the neck and the back, KageKubi.h JudgeSmoke; PunchHead.h's for the head).
inline Part PartOf(const Config& c, const Place& p) {
    if (!c.on || !p.stab) return Part::None;
    kagekubi::Settings s;
    s.on = true;
    s.smokeKill = kagekubi::SmokeKill::Both;
    s.smokeKatana = false;
    s.smokeNeck = c.reach;
    s.smokeCone = kBackCone;
    kagekubi::SmokeHit h;
    h.inSmoke = true;  // not the smoke's: the same rule everywhere
    h.blade = kagekubi::Blade::Tanto;
    h.stab = true;
    h.neck = p.neck;
    h.backAngle = p.backAngle;
    h.height = p.height;
    kagekubi::SmokePart part = kagekubi::SmokePart::None;
    kagekubi::JudgeSmoke(s, h, &part);
    const bool neckOk = c.lethal != Lethal::Head;
    const bool headOk = c.lethal != Lethal::Neck;
    const bool cone = FromCone(p.backAngle, c.cone);
    if (neckOk && cone && NearNeck(p.neck, c.reach)) return Part::Neck;
    if (headOk && cone) {
        punchhead::Settings head;
        const punchhead::Where w = punchhead::Decide(head, p.height, p.at, p.neckAt, p.neckJoint);
        if (w.part == damage::Part::Head) return Part::Head;
    }
    // The back: from behind, at torso height (a neck the switch left out is not the back).
    if (part == kagekubi::SmokePart::Back) return Part::Back;
    // From the neck down, any side: below his neck joint (or his neck by height).
    if (BelowNeck(p)) return Part::Body;
    return Part::None;
}

enum class Act : uint8_t {
    None,     // the tanto's own hit (a body slice, or a back stab without the trigger)
    AskGame,  // the game's assassination (refused: the mod's killing hit)
    Kill,     // lethal, no animation: the mod's killing hit
    Heavy,    // lethal on an elite or a boss, no animation: lethal_damage of his most health
    Plain,    // that, but a heavy one on him just now (kHeavyQuietMs): the tanto's own hit
};

inline const char* ActText(Act a) {
    switch (a) {
        case Act::None: return "the tanto's own hit";
        case Act::AskGame: return "the game's ASSASSINATION asked";
        case Act::Kill: return "LETHAL: the mod's killing hit, no animation";
        case Act::Heavy: return "LETHAL on an elite or a boss: heavy damage, no animation";
        case Act::Plain: return "the tanto's own hit (a heavy lethal stab on him just now)";
    }
    return "?";
}

// The decision: `wants` WantsAssassination, `quiet` a heavy one on him is allowed now.
// `thrust`: the stroke was a thrust (a short hard cut is not, for body_assassinate).
inline Act Choose(const Config& c, Part part, bool wants, Rank rank, bool quiet,
                  bool thrust = true) {
    if (!c.on || part == Part::None) return Act::None;
    if (wants) return Act::AskGame;  // the trigger: the assassination for any part
    if (part == Part::Back || part == Part::Body) {
        // From the neck down without the trigger: a thrust asks the assassination
        // (body_assassinate), else the tanto's own hit.
        return c.bodyAssassinate && thrust ? Act::AskGame : Act::None;
    }
    if (rank == Rank::Normal) return Act::Kill;
    return quiet ? Act::Heavy : Act::Plain;
}

// --- The weapons through the game's assassination ---------------------------------------------
// Which hand holds each blade (-1 none), its grip (DualWield.h Grip's number), and the pinch.
struct Hold {
    int katanaHand = -1;
    int katanaGrip = 0;
    int tantoHand = -1;
    int tantoGrip = 0;
    bool pinch = false;
};

inline bool SameHold(const Hold& a, const Hold& b) {
    return a.katanaHand == b.katanaHand && a.katanaGrip == b.katanaGrip &&
           a.tantoHand == b.tantoHand && a.tantoGrip == b.tantoGrip && a.pinch == b.pinch;
}

inline bool DualWielding(const Hold& h) { return h.katanaHand >= 0 && h.tantoHand >= 0; }

// What to put back after the move: each blade still in a hand goes back to the hand and grip it
// had before; the pinch as it was if both are in that one fist. Never two blades in one hand
// without the pinch (then nothing is changed).
inline Hold Restored(const Hold& before, const Hold& now) {
    Hold r = now;
    if (now.katanaHand >= 0 && before.katanaHand >= 0) {
        r.katanaHand = before.katanaHand;
        r.katanaGrip = before.katanaGrip;
    }
    if (now.tantoHand >= 0 && before.tantoHand >= 0) {
        r.tantoHand = before.tantoHand;
        r.tantoGrip = before.tantoGrip;
    }
    r.pinch = before.pinch && r.katanaHand >= 0 && r.katanaHand == r.tantoHand;
    if (!r.pinch && r.katanaHand >= 0 && r.katanaHand == r.tantoHand) {
        return now;
    }
    return r;
}

// For the log: "katana right/forward, tanto left/reverse, no pinch".
inline void HoldText(const Hold& h, char* out, size_t size) {
    const auto hand = [](int x) { return x == 0 ? "left" : x == 1 ? "right" : "none"; };
    const auto grip = [](int g) { return g == 1 ? "reverse" : "forward"; };
    std::snprintf(out, size, "katana %s%s%s, tanto %s%s%s, %s", hand(h.katanaHand),
                  h.katanaHand >= 0 ? "/" : "", h.katanaHand >= 0 ? grip(h.katanaGrip) : "",
                  hand(h.tantoHand), h.tantoHand >= 0 ? "/" : "",
                  h.tantoHand >= 0 ? grip(h.tantoGrip) : "", h.pinch ? "PINCHED" : "no pinch");
}

// The blades stay in the hands through the game's assassination (the tanto impale's way): while
// it runs, and for kKeepAfterMs after while the game still has Jin's body.
inline constexpr uint64_t kKeepAfterMs = 1500;
inline bool KeepThroughMove(bool running, bool gameHasBody, uint64_t sinceEndMs) {
    return running || (gameHasBody && sinceEndMs <= kKeepAfterMs);
}

// --- Putting them back after the move (live, 2026-12-10 16:51:49 to 16:51:52) -------------------
// A left-hand tanto assassination beside the katana in the right hand: before "katana
// right/forward, tanto left/reverse", after "katana none, tanto none". Two causes: (1) the game
// put its sword away in its move, and the mod's sword gave it up at once, the held left trigger
// (the assassination's) read as the bow up (CameraProbe.cpp DriveDraw `busy`); (2) the hands are
// not posed while the game has Jin's body, so the first image after it read the player's
// relaxed left grip as a let-go, and the tanto fell (DROPPED at 0 cm/s, at the move's END).
// Now, for kRestoreMs after the move, each blade is put back in the hand and grip it had (the
// katana drawn again and held, NativeDraw.h Input::restore; the tanto snatched from its sheath
// or picked up), and a hand that held a blade keeps it whatever its grip (Sticky) until that
// grip is down again: then it is the grip's, as always.
inline constexpr uint64_t kRestoreMs = 3000;

// The left trigger is no bow while it is the lethal tanto's assassination trigger, or while the
// blades are put back after the move.
inline bool TriggerIsBow(bool leftTrigger, bool wipes, int triggerHand, bool restoring) {
    return leftTrigger && !wipes && triggerHand != 0 && !restoring;
}

// Each hand that held a blade before the move keeps it until its grip is down again.
class Sticky {
public:
    // At the move's end: `before` the hold, `grip` each hand's grip now.
    void Start(const Hold& before, const bool grip[2]) {
        for (int h = 0; h < 2; ++h) {
            on_[h] = (before.katanaHand == h || before.tantoHand == h) && !grip[h];
        }
    }
    // Each image: the grip down ends it for that hand. True while it holds.
    bool Step(int hand, bool grip) {
        if (hand < 0 || hand > 1) return false;
        if (grip) on_[hand] = false;
        return on_[hand];
    }
    bool On(int hand) const { return hand >= 0 && hand <= 1 && on_[hand]; }
    void Clear() { on_[0] = on_[1] = false; }

private:
    bool on_[2] = {};
};

// What the tanto needs to be back in `before`'s hand: nothing (it is there), a snatch from its
// sheath, a pick-up from where it fell, or only its slot moved (held in the other hand).
enum class Retake : uint8_t { None, Snatch, PickUp, Slot };
inline Retake TantoRetake(int beforeHand, int nowHand, bool stored, bool dropped) {
    if (beforeHand < 0 || nowHand == beforeHand) return Retake::None;
    if (nowHand >= 0) return Retake::Slot;
    if (stored) return Retake::Snatch;
    if (dropped) return Retake::PickUp;
    return Retake::None;  // on its way (sliding, going in): left alone
}

// Whether the game's assassination can hold `him` in its pair, by his melee component (+0x9C8):
// its move state (+0x500, -1: in no attack of his own) and pair state (+0x10B0, -1: in no
// reaction). nullptr: ask. 2026-12-16 12:16:29 (owner: "some assassinations dropped or didn't
// hold the enemy"): the tanto asked it of an aware enemy mid-attack ("sidestep: ... he is
// attacking", "cues: TARGETED ... in the game's ring of attacks"); the game said yes and played
// Jin's half, but his attack went on (it hit Jin 186 ms later, 98.2 -> 64.4), he never entered the
// pair ("it did not land"), and he died 3.1 m away by the mod's late hit. The four that landed
// today were aware too, but not in an attack. A reaction (pair state) is not refused: a staggered
// enemy is asked on purpose (StabAnim.h), and none dropped. Unread (kStateUnread): asked.
inline constexpr int kStateUnread = -9;
inline const char* PairRefusal(int moveState, int pairState) {
    (void)pairState;
    if (moveState != -1 && moveState != kStateUnread) return "he is in an attack of his own";
    return nullptr;
}

inline const char* RetakeName(Retake r) {
    switch (r) {
        case Retake::None: return "nothing";
        case Retake::Snatch: return "snatched from its sheath";
        case Retake::PickUp: return "picked up from where it fell";
        case Retake::Slot: return "moved back to its hand";
    }
    return "?";
}

}  // namespace tsv::backstab
