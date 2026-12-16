#pragma once

// When the drawn blade is swung, and who that swing may still hit. No game code here, so it
// can be tested on its own (swing_selftest).
//
// Speeds are in Jin's own space: running, riding or turning with the blade held still is not
// a swing.

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tsv::swing {

inline constexpr int kPoints = 9;         // along the blade, the tip last
inline constexpr float kStart = 300.0f;   // cm/s at the tip: a swing starts
inline constexpr float kEnd = 120.0f;     // and ends, so that the next one can hit again
inline constexpr float kTouch = 250.0f;   // cm/s where it meets something: less is no hit
// A cut needs more: slow moves of the blade were hits the player did not mean, such as a
// long swing slowing through a second enemy, or raising the blade to guard (2026-12-02:
// 372 to 945 cm/s, while meant cuts were 1,034 to 5,220). Thrusts keep kTouch.
inline constexpr float kCutTouch = 550.0f;  // was 850: real swings were missed (bout 14)
// Just after a guard (LB or B) the blade is often still on its way: a cut then must be
// clearly meant.
inline constexpr float kGuardedTouch = 1000.0f;
inline constexpr unsigned long long kAfterGuardMs = 700;
// The first part of it is no hit at all: the parry's own motion (a parry and a cut at once
// killed enemies in the middle of the game's parry, 2026-12-02). Bout 81: a blanket 700 ms
// dropped 7 hard cuts (up to 5,430 cm/s) just after the mod's own guards; "a followup
// always hits".
inline constexpr unsigned long long kNoHitAfterGuardMs = 250;

// A shorter blade's thresholds (bout 237, the tanto): a tip 26 cm from the guard sweeps and
// moves about a third of a katana's for the same arm, so katana-sized gates refused its cuts as
// flicks (44 cm swept with 29 by the hand, 71 needed) and every counter after a guard
// (kGuardedTouch 1,000 cm/s; its stabs met at 528 to 846). The sweep a cut needs and the speed
// of a clearly meant one after a guard are scaled by the blade's length from kFullBlade down,
// never below kLeastBladeScale. A katana (about 75 cm) and anything longer than kFullBlade
// keep the full gates.
inline constexpr float kFullBlade = 60.0f;  // cm, hilt to tip
inline constexpr float kLeastBladeScale = 0.5f;
inline float BladeScale(float length) {
    if (!std::isfinite(length) || !(length > 0.0f)) return 1.0f;
    const float s = length / kFullBlade;
    return s >= 1.0f ? 1.0f : (s < kLeastBladeScale ? kLeastBladeScale : s);
}
inline float GuardedTouch(float scale) {
    return kGuardedTouch * (std::isfinite(scale) && scale > 0.0f && scale < 1.0f ? scale : 1.0f);
}

// Whom that guard was for, as far as the mod knows (GuardFoes below).
enum class GuardFor : uint8_t {
    Unknown,  // the player's own LB or B, or LB for an arrow: it could be anyone
    This,     // the attack of the one the blade meets now
    Another,  // another enemy's attack, and not his
};

// Whether a blade meeting a target this fast is a hit the player meant. `sinceGuard`: ms
// since LB or B went down, or a big number. `counter`: in the game's own slow motion.
// `guardFor`: whom that guard was for.
inline bool Meant(float speed, bool thrust, unsigned long long sinceGuard, bool counter,
                  GuardFor guardFor = GuardFor::Unknown, float scale = 1.0f) {
    if (!std::isfinite(speed)) {
        return false;
    }
    // None at all right after a guard, unless it is the game's counter; then until
    // kAfterGuardMs only a clearly meant one. The parry's own motion swings the blade into
    // the one it is for, so a guard for another enemy's attack does not keep a clearly
    // meant cut off this one (bout 96: LB for one enemy, and a cut at 4,430 cm/s into a
    // second 141 ms later was dropped).
    if (!counter && sinceGuard < kNoHitAfterGuardMs && guardFor != GuardFor::Another) {
        return false;
    }
    if (!counter && sinceGuard < kAfterGuardMs) {
        return speed >= GuardedTouch(scale);
    }
    if (thrust) {
        return speed >= kTouch;
    }
    return speed >= kCutTouch;
}

// Whom a guard was for. The mod presses LB for an enemy's attack (BlockHit.cpp Press,
// game_parry.txt), and the pad sends it a frame or two later, or kGapMs (40 ms) later when
// a block becomes a parry: a press noted this long before LB went down is what put it
// down. A press for another attack while LB is still down sends nothing new, but the
// game's guard is then for him too.
inline constexpr unsigned long long kPressToPadMs = 100;
inline constexpr int kGuardFoes = 8;

class GuardFoes {
public:
    // The mod pressed LB for `foe`'s attack at `tick` (ms), before the pad can send it.
    // `block`: the press was for a plain block (blade::Guard::Block), not a parry.
    void Note(uintptr_t foe, unsigned long long tick, bool block = false) {
        if (!foe) {
            return;
        }
        noted_[next_] = {foe, tick, block};
        next_ = (next_ + 1) % kGuardFoes;
    }

    // Whether LB going down at `press` was only the mod's own presses for plain blocks: the
    // player who guards with the blade alone (the owner, 2026-12-04) pressed nothing, and the
    // mod's press for a block (often 600 ms before the attack lands, bout 160 19:55:02.216)
    // has no parry motion in it, so it is no guard of the player's for Meant.
    bool OnlyBlocks(unsigned long long press) const {
        bool any = false;
        for (const Noted& noted : noted_) {
            if (!noted.foe || !press || noted.tick > press || noted.tick + kPressToPadMs < press) {
                continue;
            }
            if (!noted.block) {
                return false;
            }
            any = true;
        }
        return any;
    }

    // Whom LB or B going down at `press` (ms) was for, when the blade meets `target`.
    // Unknown when the mod did not put it down. `foe`, if not null: the attacker that it
    // was for (`target` when it was for him), or 0 when that is not known.
    GuardFor For(uintptr_t target, unsigned long long press, uintptr_t* foe = nullptr) const {
        bool known = false, same = false;
        uintptr_t first = 0;
        unsigned long long firstTick = 0;
        for (const Noted& noted : noted_) {
            // Before kPressToPadMs: an earlier guard's.
            if (!noted.foe || !press || noted.tick + kPressToPadMs < press) {
                continue;
            }
            if (noted.tick <= press && (!first || noted.tick < firstTick)) {
                first = noted.foe;
                firstTick = noted.tick;
            }
            known = known || noted.tick <= press;
            same = same || (target && noted.foe == target);
        }
        const GuardFor result = !known || !target ? GuardFor::Unknown
                                : same            ? GuardFor::This
                                                  : GuardFor::Another;
        if (foe) {
            *foe = result == GuardFor::This ? target : result == GuardFor::Another ? first : 0;
        }
        return result;
    }

private:
    struct Noted {
        uintptr_t foe = 0;
        unsigned long long tick = 0;
        bool block = false;
    };
    Noted noted_[kGuardFoes];
    int next_ = 0;
};

// Jin's own guard (BlockHit.cpp): for kGuardingMs after the mod's soft or perfect parry, an
// attack that the blade met itself, or the hit window opening of an attack the mod pressed
// LB for, his blade hit nobody, so that a parry did not also cut the enemy down. That is now
// only for the one it was against, or when that is not known; another enemy is hit only by
// a clearly meant cut, as just after LB (Meant), and the game's counter does not lower the
// bar: it is for the one parried.
inline constexpr unsigned long long kGuardingMs = 600;
static_assert(kGuardingMs <= kAfterGuardMs, "another enemy needs kGuardedTouch all through");

enum class GuardingWhy : uint8_t {
    Parry,   // the mod pressed LB for a soft or perfect parry
    Met,     // the blade met the attack, and the mod blocked it itself (no LB)
    Landed,  // the hit window of an attack the mod pressed LB for opened: the game's guard
};
inline const char* Name(GuardingWhy why) {
    switch (why) {
    case GuardingWhy::Parry:
        return "a parry";
    case GuardingWhy::Met:
        return "the blade met it";
    case GuardingWhy::Landed:
        return "its window opened after LB";
    }
    return "?";
}

// Whether Jin still guards, and whom against, when the blade meets someone.
struct Guarding {
    unsigned long long since = ~0ULL;  // ms since he guarded, or a big number
    GuardFor guardFor = GuardFor::Unknown;
    uintptr_t foe = 0;  // the attacker it was against, or 0 if not known
    GuardingWhy why = GuardingWhy::Parry;
    bool on() const { return since < kGuardingMs; }
};

class GuardingFoes {
public:
    // Jin guarded against `foe`'s attack (0: nobody known) at `tick` (ms).
    void Start(GuardingWhy why, uintptr_t foe, unsigned long long tick) {
        started_[next_] = {foe, tick, why, true};
        next_ = (next_ + 1) % kGuardFoes;
    }

    // At `now` (ms), when the blade meets `target`: This if a guard that goes on was
    // against him, Unknown if one was against nobody known, Another if all were against
    // others; with the newest such guard.
    Guarding For(uintptr_t target, unsigned long long now) const {
        const Started* mine = nullptr;
        const Started* unknown = nullptr;
        const Started* newest = nullptr;
        for (const Started& started : started_) {
            if (!started.used || Since(started, now) >= kGuardingMs) {
                continue;
            }
            if (target && started.foe == target && (!mine || started.tick > mine->tick)) {
                mine = &started;
            }
            if (!started.foe && (!unknown || started.tick > unknown->tick)) {
                unknown = &started;
            }
            if (!newest || started.tick > newest->tick) {
                newest = &started;
            }
        }
        Guarding guarding;
        const Started* use = mine ? mine : unknown ? unknown : newest;
        if (!use) {
            return guarding;
        }
        guarding.since = Since(*use, now);
        guarding.guardFor = mine                ? GuardFor::This
                            : unknown || !target ? GuardFor::Unknown
                                                 : GuardFor::Another;
        guarding.foe = use->foe;
        guarding.why = use->why;
        return guarding;
    }

private:
    struct Started {
        uintptr_t foe = 0;
        unsigned long long tick = 0;
        GuardingWhy why = GuardingWhy::Parry;
        bool used = false;
    };
    static unsigned long long Since(const Started& started, unsigned long long now) {
        return now > started.tick ? now - started.tick : 0;
    }
    Started started_[kGuardFoes];
    int next_ = 0;
};

// Whether a hit may land while Jin still guards: never on the one it was against or when
// that is not known, and on another enemy only a clearly meant one, whatever the counter.
// A guard with the blade (Met: the blade met the attack; Landed: the window of an attack the
// mod pressed LB for opened) has no parry motion that swings the blade on into him: after
// kPhysicalNoHitMs, a clearly meant cut (kGuardedTouch) at the one it was against is a hit.
// Bout 160, 19:55:02: a block by the blade at .089, then the counter-cut met him at .29 to .44
// (1,029 and 1,066 cm/s) and all 7 images were refused "Jin guarded just now, against him".
// A parry (the mod's LB for a soft or perfect parry) kept the whole kGuardingMs until bout 237,
// where 28 lines "Jin guarded just now, against him" refused the player's ripostes; now no hit
// in its first kParryNoHitMs (the parry's own motion, as kNoHitAfterGuardMs after LB), then a
// clearly meant one lands as after a guard with the blade.
inline constexpr unsigned long long kPhysicalNoHitMs = 150;
inline constexpr unsigned long long kParryNoHitMs = 300;

// Whether Jin's guard keeps this blade off him now (This or Unknown; Another is judged by
// MayHitWhileGuarding's Meant). `speed`: where the blade meets him, cm/s.
// `scale`: BladeScale of the blade that meets him.
inline bool GuardKeepsOff(const Guarding& guarding, float speed, float scale = 1.0f) {
    if (!guarding.on() || guarding.guardFor == GuardFor::Another) {
        return false;
    }
    const unsigned long long none =
        guarding.why == GuardingWhy::Parry ? kParryNoHitMs : kPhysicalNoHitMs;
    return guarding.since < none || !(speed >= GuardedTouch(scale));
}

inline bool MayHitWhileGuarding(float speed, bool thrust, const Guarding& guarding,
                                float scale = 1.0f) {
    if (!guarding.on()) {
        return true;
    }
    if (guarding.guardFor != GuardFor::Another) {
        return !GuardKeepsOff(guarding, speed, scale);
    }
    return Meant(speed, thrust, guarding.since, false, GuardFor::Another, scale);
}

// The tip moves at most 45 degrees from where the blade points, or from the way back: a
// thrust, and not a cut. It only counts after this much forward (an arm that reaches out,
// not a wrist), with the hand that far too, and with the drawn tip near enough to him.
// Measured in Jin's space, so walking into someone with the blade held out is not one.
inline constexpr float kAlong = 0.7071f;
inline constexpr float kThrust = 15.0f;  // cm
// The hand goes this far since the stroke began, or since the thrust did. A thrust that
// starts slowly starts its stroke late, at kStart (bouts 84 and 98: 24 and 17 cm forward,
// the tip in the enemy, and only 10 and 8 cm by the hand since the stroke began: no hit).
inline constexpr float kThrustHand = 11.0f;  // cm
inline constexpr float kPullBack = 1.5f;   // cm back in one image: the thrust is over
inline constexpr float kWobble = 0.3f;     // of a move along the blade: a thrust still
// A thrust lands with the drawn tip this far short of where the blade's line meets him. A
// cut reaches 90 cm past the tip (BladeReach.h kLonger): in bouts 80 to 104, 88 of the 170
// cut hits were made with the drawn tip short of him, 61 of them by more than 30 cm, while a
// thrust had to be kDeep in him, and only 2 landed.
inline constexpr float kThrustReach = 30.0f;  // cm
// A thrust that went in this deep is still the thrust in an image where the tip goes
// sideways, as a hand wobbles in him (bouts 84 and 98: 24 and 17 cm forward, 61 and 49 cm
// deep, judged as cuts of 25 and 27 cm, and so only flicks). Before 2026-12-03 every thrust
// had to be this deep.
inline constexpr float kDeep = 7.0f;  // cm of the drawn blade past where it goes in
// A cut counts once the tip is this far from where the stroke started, and the hand too.
// In a straight line, so shaking does not add up, and nor does turning only the wrist.
inline constexpr float kCut = 85.0f;  // cm (bout 171: one-handed cuts swept 75 to 90 and were refused at 120)
// Running, his own move carries the blade into the enemy: the sweep against his body may
// be shorter (2026-12-02, bout 18: a cut while sprinting at 550 cm/s swept 111 cm and was
// called a flick). Less kRunShare cm for each cm/s he runs, down to kCutRunning.
inline constexpr float kRunShare = 0.06f;
inline constexpr float kCutRunning = 60.0f;
inline float CutNeeded(float run) {
    const float r = std::isfinite(run) ? std::fmax(0.0f, run) : 0.0f;
    return std::fmax(kCutRunning, kCut - kRunShare * r);
}
inline constexpr float kHand = 20.0f;  // cm
// Running, the hand may move less too, for a sweep at least a standing cut's (kCut): the
// bandits, 2026-12-11 16:09: cuts of 139, 102, 90 and 145 cm at 719, 397, 344 and 131 cm/s
// were called flicks with 6, 8, 18 and 18 cm by the hand, while the sweep was enough. Less
// kHandRunShare cm for each cm/s he runs, down to kHandRunning. A shake of the wrist (under
// kCut each way) and a wrist turn standing still still need kHand.
inline constexpr float kHandRunShare = 0.035f;
inline constexpr float kHandRunning = 5.0f;
inline float HandNeeded(float run, float swept, float scale = 1.0f) {
    const float r = std::isfinite(run) ? std::fmax(0.0f, run) : 0.0f;
    const float sc = std::isfinite(scale) && scale > 0.0f && scale < 1.0f ? scale : 1.0f;
    if (!(swept >= kCut * sc)) {
        return kHand;
    }
    return std::fmax(kHandRunning, kHand - kHandRunShare * r);
}
inline constexpr double kAgain = 0.4;  // s before the same target can be hit again
inline constexpr int kLately = 16;     // targets that this is kept for
inline constexpr float kStill = 0.05f;    // s without a new place: it does not move
inline constexpr float kGap = 0.25f;      // s without any update: start again
inline constexpr float kFastest = 6000.0f;  // cm/s: more is a jump, and not a swing
inline constexpr float kFarthest = 120.0f;  // cm from one place to the next: also a jump
inline constexpr int kMostTargets = 8;    // for each swing

// What a meeting of the blade with someone may be (Swing::Judge).
enum class Stroke : uint8_t {
    None,    // a flick, a poke, or pulling it back out
    Cut,
    Thrust,
};

// The verdict, and for a thrust what let it land that would not have before 2026-12-03, for
// the log.
struct Judged {
    Stroke stroke = Stroke::None;
    bool reach = false;     // the drawn tip short of him, or less than kDeep in him
    bool sideways = false;  // the tip goes sideways in him in this image
    bool lateStroke = false;  // the hand went kThrustHand only since the thrust began
};

class Swing {
public:
    bool active() const { return active_; }
    uint32_t number() const { return number_; }  // a new one for each swing, from 1
    // The next swing's number is above `n` at least (a second blade's own track, RealHit.cpp:
    // never the same number as the first one's).
    void NumberFrom(uint32_t n) { number_ = number_ < n ? n : number_; }
    // How fast a point of the blade moves (cm/s).
    float speed(int point) const {
        return point >= 0 && point < kPoints ? speed_[point] : 0.0f;
    }

    // Something stopped this stroke, so it hits nobody any more. The next one can.
    bool spent() const { return spent_; }

    // The tip moves along the blade in this image.
    bool thrust() const { return thrust_; }
    float travel() const { return travel_; }  // cm forward in this thrust
    float thrustHand() const { return thrustHand_; }  // cm by the hand since it began

    float swept() const { return swept_; }  // cm: the furthest that the tip got in it
    float hand() const { return hand_; }    // and the hand
    // cm/s: the tip's fastest in this stroke so far. The speed where the blade meets someone
    // is often less (the stroke slows, or it meets him nearer the hilt), so how hard a stroke
    // was is read here (HeavySwing.h).
    float peak() const { return peak_; }

    // A flick or a poke may not hit, and nor may pulling it back out. `deep` is how much of
    // the drawn blade is past the place where it met someone (cm): less than 0 is short of
    // him. `run`: how fast Jin himself goes (cm/s).
    //
    // In an image along the blade only a thrust may land, as before: pulling it back out, or
    // the end of a cut that runs along the blade, is not one. In an image to the side a cut
    // may, and so may a thrust whose tip is in him: once it is in, the hand wobbles.
    // `scale`: BladeScale of this blade (a shorter one needs a shorter sweep for a cut).
    Judged Judge(float deep, float run = 0.0f, float scale = 1.0f) const {
        Judged judged;
        const float sc = std::isfinite(scale) && scale > 0.0f && scale < 1.0f ? scale : 1.0f;
        const bool thrusts =
            travel_ >= kThrust && std::fmax(hand_, thrustHand_) >= kThrustHand;
        if (thrust_) {
            if (thrusts && deep >= -kThrustReach) {
                judged.stroke = Stroke::Thrust;
                judged.reach = !(deep >= kDeep);
            }
        } else if (swept_ >= CutNeeded(run) * sc && hand_ >= HandNeeded(run, swept_, sc)) {
            judged.stroke = Stroke::Cut;
        } else if (thrusts && deep >= kDeep) {
            judged.stroke = Stroke::Thrust;
            judged.sideways = true;
        }
        judged.lateStroke = judged.stroke == Stroke::Thrust && !(hand_ >= kThrustHand);
        return judged;
    }
    bool MayHit(float deep, float run = 0.0f, float scale = 1.0f) const {
        return Judge(deep, run, scale).stroke != Stroke::None;
    }

    // The blade's points in Jin's space (cm). The two images of a stereo pair can have the
    // same ones: that is not a stop. `dt` is since the last call.
    void Update(const float points[kPoints][3], float dt) {
        float sum = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            sum += points[i][0] + points[i][1] + points[i][2];
        }
        if (!std::isfinite(sum) || !(dt > 0.0f && dt <= kGap)) {
            Stop();
            if (std::isfinite(sum)) {
                Keep(points);
            }
            return;
        }
        since_ += dt;
        clock_ += dt;
        if (!known_) {
            Keep(points);
            return;
        }
        float moved[kPoints];
        float most = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            const float d[3] = {points[i][0] - last_[i][0], points[i][1] - last_[i][1],
                                points[i][2] - last_[i][2]};
            moved[i] = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            most = std::fmax(most, moved[i]);
        }
        if (most < 0.001f) {  // the same image again, or it does not move
            if (since_ > kStill) {
                std::memset(speed_, 0, sizeof(speed_));
                active_ = false;
                thrust_ = false;
                travel_ = thrustHand_ = 0.0f;
                std::memset(way_, 0, sizeof(way_));
            }
            return;
        }
        // After a pause, it has only moved since the last image or two.
        const float time = std::fmin(since_, kStill);
        if (most / time > kFastest || most > kFarthest) {
            Stop();
            Keep(points);
            return;
        }
        for (int i = 0; i < kPoints; ++i) {
            speed_[i] = moved[i] / time;
        }
        // A hand in the headset is never quite still, so a tip slower than the end of a swing
        // for kStill is a rest too. The hand of a thrust is measured from where it began, and
        // that is where the hand starts to move, not where it drifted from long before.
        slow_ = speed_[kPoints - 1] < kEnd ? slow_ + since_ : 0.0f;
        if (slow_ > kStill) {
            travel_ = 0.0f;
        }
        const bool begins = !(travel_ > 0.0f);
        float along = 0.0f, size = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const float way = points[kPoints - 1][k] - points[0][k];
            along += (points[kPoints - 1][k] - last_[kPoints - 1][k]) * way;
            size += way * way;
        }
        along = size > 1.0f ? along / std::sqrt(size) : 0.0f;
        // A hand in the headset wobbles: one image to the side, or a little back, takes that
        // off the way forward, and only pulling back starts it again.
        const bool forward = std::fabs(along) >= kAlong * moved[kPoints - 1];
        if (forward && along > 0.0f) {
            travel_ += along;
        } else if (along < -kPullBack) {
            travel_ = 0.0f;
        } else {
            travel_ = std::fmax(0.0f, travel_ + std::fmin(along, 0.0f));
        }
        if (begins || !(travel_ > 0.0f)) {
            thrustHand_ = 0.0f;
            std::memcpy(thrustFrom_, last_[0], sizeof(thrustFrom_));
        }
        if (travel_ > 0.0f) {
            thrustHand_ = std::fmax(thrustHand_, Apart(points[0], thrustFrom_));
        }
        thrust_ = forward || (travel_ > 0.0f && std::fabs(along) >= kWobble * moved[kPoints - 1]);
        // More than 90 degrees from the way it went: the stroke is over, however fast it is.
        float same = 0.0f, tipWas[3], handWas[3];
        for (int k = 0; k < 3; ++k) {
            const float way = points[kPoints - 1][k] - last_[kPoints - 1][k];
            same += way * way_[k];
            way_[k] = way;
            tipWas[k] = last_[kPoints - 1][k];
            handWas[k] = last_[0][k];
        }
        Keep(points);
        const float tip = speed_[kPoints - 1];
        if (active_ && (tip < kEnd || same < 0.0f)) {
            active_ = false;
        }
        if (!active_ && tip >= kStart) {
            active_ = true;
            targets_ = 0;
            spent_ = false;
            swept_ = hand_ = peak_ = 0.0f;
            std::memcpy(tipFrom_, tipWas, sizeof(tipFrom_));
            std::memcpy(handFrom_, handWas, sizeof(handFrom_));
            ++number_;
        }
        if (active_) {
            swept_ = std::fmax(swept_, Apart(points[kPoints - 1], tipFrom_));
            hand_ = std::fmax(hand_, Apart(points[0], handFrom_));
            peak_ = std::fmax(peak_, tip);
        }
    }

    // Whether Hit (or Guarded) would take `target` now, without taking it: for what must happen
    // just before, such as an enemy's paired deflect at the contact (CombatArbiter.h).
    bool MayMeet(uintptr_t target, int point) const {
        if (!active_ || spent_ || target == 0 || !(speed(point) >= kTouch) ||
            targets_ >= kMostTargets) {
            return false;
        }
        for (int i = 0; i < targets_; ++i) {
            if (target_[i] == target) {
                return false;
            }
        }
        for (const Lately& hit : lately_) {
            if (hit.target == target && clock_ - hit.time < kAgain) {
                return false;
            }
        }
        return true;
    }

    // True once for each target in each swing, if `point` is fast enough there.
    bool Hit(uintptr_t target, int point) {
        if (!active_ || spent_ || target == 0 || !(speed(point) >= kTouch)) {
            return false;
        }
        for (int i = 0; i < targets_; ++i) {
            if (target_[i] == target) {
                return false;
            }
        }
        if (targets_ >= kMostTargets) {
            return false;
        }
        Lately* use = &lately_[0];
        for (Lately& hit : lately_) {
            if (hit.target == target) {
                if (clock_ - hit.time < kAgain) {
                    return false;
                }
                use = &hit;
                break;
            }
            if (hit.time < use->time) {
                use = &hit;
            }
        }
        use->target = target;
        use->time = clock_;
        target_[targets_++] = target;
        return true;
    }

    // The same, but a guard stopped it: it counts as the hit on this target, and ends what
    // this stroke can do.
    bool Guarded(uintptr_t target, int point) {
        if (!Hit(target, point)) {
            return false;
        }
        spent_ = true;
        return true;
    }

    // A hit of this stroke was held (BlockCooldown.h: it touched someone just after a block):
    // it hits nobody any more. The next stroke can.
    void Spend() {
        if (active_) {
            spent_ = true;
        }
    }

    // Put away, dropped, or not known. The number goes on.
    void Stop() {
        known_ = false;
        active_ = false;
        spent_ = false;
        since_ = 0.0f;
        targets_ = 0;
        thrust_ = false;
        travel_ = thrustHand_ = slow_ = 0.0f;
        swept_ = hand_ = peak_ = 0.0f;
        std::memset(way_, 0, sizeof(way_));
        std::memset(speed_, 0, sizeof(speed_));
    }

private:
    struct Lately {
        uintptr_t target = 0;
        double time = -1.0e9;
    };

    static float Apart(const float a[3], const float b[3]) {
        const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    }

    void Keep(const float points[kPoints][3]) {
        std::memcpy(last_, points, sizeof(last_));
        known_ = true;
        since_ = 0.0f;
    }

    bool known_ = false;
    bool active_ = false;
    bool spent_ = false;
    bool thrust_ = false;
    float travel_ = 0.0f;
    float thrustHand_ = 0.0f;
    float thrustFrom_[3] = {};  // where the hand was as the thrust began
    float slow_ = 0.0f;         // s the tip has been slower than kEnd
    float swept_ = 0.0f;
    float hand_ = 0.0f;
    float peak_ = 0.0f;
    float way_[3] = {};  // the tip's last move
    float tipFrom_[3] = {};  // where the stroke started
    float handFrom_[3] = {};
    double clock_ = 0.0;
    Lately lately_[kLately];
    uint32_t number_ = 0;
    float since_ = 0.0f;  // s since last_
    float last_[kPoints][3] = {};
    float speed_[kPoints] = {};
    uintptr_t target_[kMostTargets] = {};
    int targets_ = 0;
};

}  // namespace tsv::swing
