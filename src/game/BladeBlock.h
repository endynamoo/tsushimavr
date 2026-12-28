#pragma once

// Physical blocks: how the player's blade meets an enemy's. No game code here, so it can be
// tested on its own (block_selftest).
//
// The player's rule is how far the blade is from a right angle to the attack, which is the
// way the enemy's blade moves there: up to 13 degrees is a perfect parry, up to 32.5 a soft
// one, and up to 45 a block. One hand or both hands parry alike (owner, 2026-12-06: "for
// maximum fun"); the parry windows are 30% easier than before (10 and 25 degrees, swings of
// 1200 and 2400 cm/s, a 45 degree turn, 35 degrees off), and a pole's (spear, naginata)
// reach to meet the blade is 15% bigger. If it hardly moves, it is the angle between the
// two blades.
// The left hand never steers the blade: it only counts as the second hand.

#include <cmath>

namespace tsv::blade {

enum class Guard { None, Block, Soft, Perfect };

inline constexpr float kEasier = 1.3f;  // the parry windows, 30% wider (2026-12-06)
inline constexpr float kPerfect = 10.0f * kEasier;  // degrees from a right angle
inline constexpr float kSoft = 25.0f * kEasier;
inline constexpr float kBlock = 45.0f;
inline constexpr float kNear = 60.0f;     // cm between the blades: they meet
inline constexpr float kPoleReach = 1.15f;  // a pole's thrust meets the blade 15% further out
inline constexpr float kMoving = 100.0f;  // cm/s of the enemy's blade there
inline constexpr double kRecent = 0.25;   // s before the hit that count

inline constexpr double kCover = 0.2;     // s that a met attack stays blocked

inline constexpr double kClash = 0.4;     // s after it that the attacker is not hit

inline const char* Name(Guard guard) {
    return guard == Guard::Perfect ? "perfect parry"
           : guard == Guard::Soft  ? "soft parry"
           : guard == Guard::Block ? "block"
                                   : "none";
}

// `off` is in degrees from a right angle. One hand or both: either can parry perfectly.
inline Guard Classify(float off, bool /*twoHands*/) {
    if (!(off >= 0.0f && off <= kBlock)) {  // not a number, too
        return Guard::None;
    }
    if (off > kSoft) {
        return Guard::Block;
    }
    return off <= kPerfect ? Guard::Perfect : Guard::Soft;
}

// The game's parry (game_parry.txt): what a met attack becomes, by how fast the player's
// blade swings into it (cm/s of its tip round its hilt, its fastest just now: a push does
// not count) as well as its angle. Holding the blade
// still is a block; a quick swing a soft parry; a fast one near a right angle a perfect
// parry, with one hand or both. Fast is a firm strike, not one that would hurt the hand.
// 30% easier since 2026-12-06: 30% slower swings, and a 30% smaller turn.
inline constexpr float kSoftSwing = 1200.0f * (2.0f - kEasier);  // 840
inline constexpr float kPerfectSwing = 2400.0f * (2.0f - kEasier);  // 1680

// A perfect parry also needs the blade to turn this much (degrees) in the swing: the wrist
// turns into it, so holding still and pushing does not count.
inline constexpr float kPerfectTurn = 45.0f * (2.0f - kEasier);  // 31.5
inline constexpr float kPerfectOff = 35.0f * kEasier;  // degrees from a right angle, at most

// `ease` (ParryWindow.h, parry_window): the perfect parry's angle times it (at most kBlock), its
// turn divided by it; the caller divides `perfect` itself.
inline Guard ClassifySwing(float off, float swing, bool /*twoHands*/, float soft = kSoftSwing,
                           float perfect = kPerfectSwing, float turned = 180.0f, float ease = 1.0f) {
    if (!(off >= 0.0f && off <= kBlock) || !(swing >= 0.0f)) {
        return Guard::None;
    }
    if (!(ease >= 0.5f && ease <= 3.0f)) ease = 1.0f;
    const float perfectOff = std::fmin(kPerfectOff * ease, kBlock);
    if (swing >= perfect && off <= perfectOff && turned >= kPerfectTurn / ease) {
        return Guard::Perfect;
    }
    return swing >= soft ? Guard::Soft : Guard::Block;
}

// A parry swings into the attack: the player's blade (`mine`, cm/s of its tip round the
// hilt) against the way the enemy's moves (`theirs`), not across it. Swinging the same
// way as the attack, or when the attack's way is not known, it is only a block.
inline Guard Against(Guard guard, const float mine[3], const float theirs[3]) {
    if (guard != Guard::Soft && guard != Guard::Perfect) {
        return guard;
    }
    float dot = 0.0f, a = 0.0f, b = 0.0f;
    for (int k = 0; k < 3; ++k) {
        dot += mine[k] * theirs[k];
        a += mine[k] * mine[k];
        b += theirs[k] * theirs[k];
    }
    if (!(a > 1.0f && b >= kMoving * kMoving) || !std::isfinite(dot)) {
        return Guard::Block;
    }
    return dot < -0.17f * std::sqrt(a * b) ? guard : Guard::Block;  // within 80 degrees
}

// How the player's blade moves where it meets an attack (`along`: 0 its hilt, 1 its tip),
// round the place along it that it turns about, from how its hilt and tip move (cm/s), for
// Against. Its turn is its tip's motion round its hilt across it; the place it turns about is
// where that turn best cancels the hilt's own motion across it. The answer is that turn times
// how far the meeting place is from there along the blade (a share of its length): with the
// turn past that place, against it before it, and nothing at it.
//
// Why (the owner, 2026-12-06: "Katana reverse grip should be good at defense but it's
// currently not"): a forward blade is swung by the wrist, the elbow or the shoulder, which are
// at its hilt or behind it, so where it meets an attack moves the way its tip moves round its
// hilt, which is all Against was ever given. A blade held in REVERSE lies along the forearm,
// out of the little finger's side, and is swept by the forearm round the elbow, which lies
// along the blade some 25 cm from the fist: the part between the fist and the elbow, where a
// cut across the forearm meets it, moves with the fist, AGAINST the way its tip moves round
// it. So a reverse-held katana swept up into a downward cut was its tip going down with the
// cut, and every such parry was taken for a block. With its turn about the elbow, it is a
// parry, graded as a forward one (the same windows, one hand or both).
inline void MotionAt(const float hilt[3], const float tip[3], const float hiltMove[3],
                     const float tipMove[3], float along, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    float way[3], turn[3], across[3];
    float size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        way[k] = tip[k] - hilt[k];
        size += way[k] * way[k];
    }
    if (!(size > 1.0f) || !std::isfinite(size + along)) {
        return;
    }
    size = std::sqrt(size);
    for (int k = 0; k < 3; ++k) {
        way[k] /= size;
    }
    float t = 0.0f, h = 0.0f;
    for (int k = 0; k < 3; ++k) {
        t += (tipMove[k] - hiltMove[k]) * way[k];
        h += hiltMove[k] * way[k];
    }
    float turns = 0.0f, meets = 0.0f;
    for (int k = 0; k < 3; ++k) {
        turn[k] = tipMove[k] - hiltMove[k] - way[k] * t;  // across the blade only
        across[k] = hiltMove[k] - way[k] * h;
        turns += turn[k] * turn[k];
        meets += turn[k] * across[k];
    }
    if (!(turns > 1.0f) || !std::isfinite(turns + meets)) {
        return;  // it hardly turns: a push, no swing
    }
    const float pivot = -meets / turns;  // along it, a share of its length
    const float by = along - pivot;
    for (int k = 0; k < 3; ++k) {
        out[k] = turn[k] * by;
    }
}

struct Crossing {
    float distance = 1.0e9f;  // cm, between the two blades
    float off = 90.0f;        // degrees from a right angle to the attack
    float blades = 90.0f;     // the same for the two blades; 90 is side by side
    float along = 0.0f;       // where on the first blade: 0 its hilt, 1 its tip
    float mine = 0.5f;        // where on the second (the player's): 0 its hilt, 1 its tip
    float at[3] = {};         // in the middle between their nearest places
    float move[3] = {};       // how the first blade moves there (cm/s), or 0
    // From the second's nearest place to the first's (cm): which way, and how far, the player's
    // blade would go to touch the attack's (MagneticBlock.h PullToward).
    float gap[3] = {};
};

// How far a blade is from a right angle to a move (degrees), or 90 if either is unreadable.
inline float OffMove(const float move[3], const float hilt[3], const float tip[3]) {
    float dot = 0.0f, a = 0.0f, b = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float way = tip[k] - hilt[k];
        dot += move[k] * way;
        a += move[k] * move[k];
        b += way * way;
    }
    if (!(a > 1.0e-6f && b > 1.0e-6f) || !std::isfinite(a + b + dot)) {
        return 90.0f;
    }
    return std::asin(std::fmin(1.0f, std::fabs(dot) / std::sqrt(a * b))) * 57.29578f;
}

// How an enemy's blade moves.
class Motion {
public:
    // Its hilt, and the way it points (1 long).
    void Add(double time, const float hilt[3], const float way[3]) {
        const float sum = hilt[0] + hilt[1] + hilt[2] + way[0] + way[1] + way[2];
        if (!std::isfinite(time) || !std::isfinite(sum)) {
            return;
        }
        if (count_ > 0 && time < places_[next_].time) {
            count_ = 0;  // time went back
        }
        next_ = (next_ + 1) % kPlaces;
        places_[next_].time = time;
        for (int k = 0; k < 3; ++k) {
            places_[next_].hilt[k] = hilt[k];
            places_[next_].way[k] = way[k];
        }
        count_ = count_ < kPlaces ? count_ + 1 : kPlaces;
    }

    // The speed (cm/s) at `at` cm along it. From 0.008 to 0.05 s, as long as it can be, so
    // that images with the same place do not count as a stop. False if it is not known.
    bool At(float at, float out[3]) const {
        out[0] = out[1] = out[2] = 0.0f;
        const Place& now = places_[next_];
        const Place* was = nullptr;
        for (int i = 1; i < count_; ++i) {
            const Place& place = places_[(next_ - i + kPlaces) % kPlaces];
            if (now.time - place.time > 0.05) {
                break;
            }
            was = &place;
        }
        if (!was || now.time - was->time < 0.008) {
            return false;
        }
        const float time = static_cast<float>(now.time - was->time);
        for (int k = 0; k < 3; ++k) {
            out[k] = (now.hilt[k] + now.way[k] * at - was->hilt[k] - was->way[k] * at) / time;
        }
        return true;
    }

private:
    struct Place {
        double time = 0.0;
        float hilt[3] = {};
        float way[3] = {};
    };
    static constexpr int kPlaces = 16;
    Place places_[kPlaces];
    int next_ = 0;
    int count_ = 0;
};

// Two blades, each from its hilt to its tip.
inline Crossing Cross(const float a0[3], const float a1[3], const float b0[3],
                      const float b1[3]) {
    float u[3], v[3], w[3];
    float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f, e = 0.0f;
    for (int k = 0; k < 3; ++k) {
        u[k] = a1[k] - a0[k];
        v[k] = b1[k] - b0[k];
        w[k] = a0[k] - b0[k];
        a += u[k] * u[k];
        b += u[k] * v[k];
        c += v[k] * v[k];
        d += u[k] * w[k];
        e += v[k] * w[k];
    }
    Crossing out;
    if (!(a > 1.0f && c > 1.0f) || !std::isfinite(a + b + c + d + e)) {
        return out;  // no blade
    }
    const auto clamp = [](float x) { return std::fmax(0.0f, std::fmin(1.0f, x)); };
    const float same = a * c - b * b;  // near 0: side by side, and any place will do
    float s = same > 1.0e-4f * a * c ? clamp((b * e - c * d) / same) : 0.0f;
    const float t = clamp((b * s + e) / c);
    s = clamp((b * t - d) / a);
    float size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float apart = w[k] + u[k] * s - v[k] * t;
        size += apart * apart;
        out.gap[k] = apart;
        out.at[k] = 0.5f * (a0[k] + u[k] * s + b0[k] + v[k] * t);
    }
    out.distance = std::sqrt(size);
    const float cosine = std::fmin(1.0f, std::fabs(b) / std::sqrt(a * c));
    out.blades = std::asin(cosine) * 57.29578f;  // which way they point does not matter
    out.off = out.blades;
    out.along = s;
    out.mine = t;
    return out;
}

// The enemy's blade (the first one) and the player's, with how the enemy's moves. `from`:
// how far a0 is along the enemy's blade from where its motion is measured (its origin).
inline Crossing Cross(const Motion& motion, const float a0[3], const float a1[3],
                      const float b0[3], const float b1[3], float from = 0.0f) {
    Crossing out = Cross(a0, a1, b0, b1);
    float length = 0.0f, speed = 0.0f, move[3];
    for (int k = 0; k < 3; ++k) {
        length += (a1[k] - a0[k]) * (a1[k] - a0[k]);
    }
    if (out.distance < 1.0e8f && motion.At(from + out.along * std::sqrt(length), move)) {
        speed = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
        for (int k = 0; k < 3; ++k) {
            out.move[k] = move[k];
        }
        if (speed >= kMoving) {
            out.off = OffMove(move, b0, b1);
        }
    }
    return out;
}

// How soon a point (a spear's tip) reaches Jin: from its distance to him over time.
// A thrust comes along the spear, so where it crosses the blade hardly moves, and the
// crossing's own time to meet is not known (2026-12-02: it was 1e12 ms).
class Approach {
public:
    static constexpr float kClosing = 150.0f;  // cm/s toward him: slower is not coming
    static constexpr float kEase = 0.06f;      // s

    // Seconds until it reaches him, or a big number.
    float Update(double time, float distance) {
        if (!std::isfinite(time) || !std::isfinite(distance)) {
            return eta_ = kNever;
        }
        if (known_ && time > time_ && time - time_ < 0.25) {
            const float dt = static_cast<float>(time - time_);
            const float speed = (distance_ - distance) / dt;
            speed_ += (speed - speed_) * (1.0f - std::exp(-dt / kEase));
        } else {
            speed_ = 0.0f;
        }
        known_ = true;
        time_ = time;
        distance_ = distance;
        eta_ = speed_ >= kClosing ? std::fmax(0.0f, distance) / speed_ : kNever;
        return eta_;
    }
    float eta() const { return eta_; }
    float distance() const { return distance_; }

    static constexpr float kNever = 1.0e9f;

private:
    bool known_ = false;
    double time_ = 0.0;
    float distance_ = 0.0f;
    float speed_ = 0.0f;
    float eta_ = kNever;
};

// How far a point is from a blade, from its hilt to its tip (cm).
inline float PointToBlade(const float p[3], const float b0[3], const float b1[3]) {
    float v[3], w[3], vv = 0.0f, vw = 0.0f;
    for (int k = 0; k < 3; ++k) {
        v[k] = b1[k] - b0[k];
        w[k] = p[k] - b0[k];
        vv += v[k] * v[k];
        vw += v[k] * w[k];
    }
    const float t = vv > 1.0f ? std::fmax(0.0f, std::fmin(1.0f, vw / vv)) : 0.0f;
    float size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float d = w[k] - v[k] * t;
        size += d * d;
    }
    return std::sqrt(size);
}

// A pole's thrust (a spear, a naginata) comes along its own line, so how far that line is
// from the blade hardly changes as it comes: Recent::Closing never saw it coming, its time
// to meet stayed unknown (1e12 ms in the log of 2026-12-02), and LB went down only once
// the game's hit window was open, or 0.9 s early for a block that was let go before it
// landed. Its time to meet is how soon its point reaches the blade instead (Approach).
// Whether to use the point's: its blades' lines are close enough to meet, and the point
// is coming.
inline bool ThrustTiming(float linesApart, float pointEta, float reach = kPoleReach) {
    return std::isfinite(linesApart) && linesApart <= kNear * reach && std::isfinite(pointEta) &&
           pointEta < Approach::kNever;
}

// Whether LB may go down for this guard yet (game_parry.txt). A block waits for the attack's
// hit window. Bout 133 (the intro's beach fight, many allies and Mongols): 66 of the mod's 69
// presses came before their attack's window opened, and only 2 of those windows ever opened
// after. What closed in on the blade was an enemy walking or running up with his blade out
// (21 presses from over 3 m), the player's own swing toward a held blade, or an ally's swing
// at a Mongol beside Jin; each held LB 1.6 s, so it was down for up to 7.7 s at a time: Jin
// guarded by himself, the game's two-handed guard took his arms, a killing swing had to let
// go of LB first, and the player's own cuts were kept off as "just after a guard". The two
// real ones opened their windows 150 to 390 ms after the early press, still in time for the
// game's block, and an attack whose LB is late is met by the blade itself as before. A
// parry needs the player's own swing into the attack, and a pole's thrust (timed by its
// point) has no window early enough, so neither waits.
inline bool MayPressBeforeWindow(Guard guard, bool windowOpen, bool byPoint) {
    return guard != Guard::Block || windowOpen || byPoint;
}

// How one enemy's blade and the player's have been just now.
class Recent {
public:
    void Add(double time, const Crossing& crossing) {
        if (!std::isfinite(time) || !std::isfinite(crossing.distance + crossing.off)) {
            return;
        }
        if (count_ > 0 && time < last_) {
            Clear();  // time went back
        }
        last_ = time;
        next_ = (next_ + 1) % kSamples;
        time_[next_] = time;
        crossing_[next_] = crossing;
        count_ = count_ < kSamples ? count_ + 1 : kSamples;
    }

    // Where they were nearest, in the last kRecent seconds.
    Crossing Nearest(double now) const {
        Crossing best;
        for (int i = 0; i < count_; ++i) {
            const int at = (next_ - i + kSamples) % kSamples;
            const double age = now - time_[at];
            if (age >= 0.0 && age <= kRecent && crossing_[at].distance < best.distance) {
                best = crossing_[at];
            }
        }
        return best;
    }

    // Where the angle was best in that time, of the places near enough to meet.
    Crossing Best(double now, float reach = 1.0f) const {
        Crossing best;
        for (int i = 0; i < count_; ++i) {
            const int at = (next_ - i + kSamples) % kSamples;
            const double age = now - time_[at];
            if (age >= 0.0 && age <= kRecent && crossing_[at].distance <= kNear * reach &&
                crossing_[at].off < best.off) {
                best = crossing_[at];
            }
        }
        return best;
    }

    // The newest crossing, and how long until the blades meet at the speed they are closing
    // now (seconds; a large number when they are not closing). From the newest sample and
    // one 0.02 to 0.1 s before it. False with fewer than two samples in that time.
    bool Closing(double now, Crossing* latest, float* eta) const {
        if (count_ < 2 || !(now - time_[next_] <= kRecent)) {
            return false;
        }
        *latest = crossing_[next_];
        for (int i = 1; i < count_; ++i) {
            const int at = (next_ - i + kSamples) % kSamples;
            const double dt = time_[next_] - time_[at];
            if (dt < 0.02) {
                continue;
            }
            if (dt > 0.1) {
                break;
            }
            const float speed =
                static_cast<float>((crossing_[at].distance - latest->distance) / dt);
            *eta = speed > kClosing ? latest->distance / speed : 1.0e9f;
            return std::isfinite(*eta);
        }
        return false;
    }

    // The newest crossing, if it is no older than kRecent (MagneticBlock.h: the magnet's pull).
    bool Newest(double now, Crossing* out) const {
        if (count_ < 1 || !(now - time_[next_] <= kRecent) || !(now >= time_[next_])) {
            return false;
        }
        *out = crossing_[next_];
        return true;
    }

    void Clear() { count_ = 0; }

private:
    static constexpr float kClosing = 100.0f;  // cm/s: slower than this is not an attack
    static constexpr int kSamples = 64;  // 0.25 s at up to 256 a second
    double time_[kSamples] = {};
    Crossing crossing_[kSamples];
    double last_ = 0.0;
    int next_ = 0;
    int count_ = 0;
};

// What the player's blade makes of an attack now. If the angle is wrong where they were
// nearest, but was right just before, that is a block. It is never a parry.
// `reach`: kPoleReach for a pole, so its thrust meets the blade further out.
inline Guard Meet(const Recent& recent, double now, bool twoHands, Crossing* at,
                  float reach = 1.0f) {
    *at = recent.Nearest(now);
    if (!(at->distance <= kNear * reach)) {
        return Guard::None;
    }
    const Guard guard = Classify(at->off, twoHands);
    if (guard != Guard::None) {
        return guard;
    }
    const Crossing best = recent.Best(now, reach);
    if (Classify(best.off, twoHands) == Guard::None) {
        return Guard::None;
    }
    *at = best;
    return Guard::Block;
}

// After an attack was met, the rest of it is too: it asks for its hit many times. The
// next attack of a series comes later than this (0.48 s at the least, in one recording).
class Cover {
public:
    void Set(double now) {
        since_ = now;
        set_ = std::isfinite(now);
    }
    bool Covers(double now) const {
        return Within(now, kCover);
    }
    // The block's own move is not a swing at the attacker.
    bool Clashes(double now) const { return Within(now, kClash); }

private:
    bool Within(double now, double time) const {
        return set_ && now >= since_ && now - since_ <= time;
    }
    double since_ = 0.0;
    bool set_ = false;
};

// game_parry.txt: whether LB, pressed `since` s ago for `guard`, still lets the game guard
// the hit that comes now (`lbDown`: LB is down on the pad now). A block only while LB is
// down: the game does not block with it up. A parry is judged when LB goes down, so its
// short press counts a little after it is let go. Otherwise the mod meets the hit itself,
// as it did before game_parry.txt. In bout 14 (11:18:48.630) a block pressed 4095 ms
// before, its LB long let go, was left to the game and Jin lost 30 health.
inline constexpr double kParryCounts = 0.4;  // s after a parry's press
inline bool PressCounts(Guard guard, double since, bool lbDown) {
    if (!(since >= 0.0) || guard == Guard::None) {
        return false;
    }
    if (guard == Guard::Block) {
        return lbDown;
    }
    return lbDown || since <= kParryCounts;
}

// The same, with B (the game's dodge) pressed after LB: the dodge ends the game's guard, and
// LB still held does not bring it back. Bout 227 (12:45:45.454 to :46.752): a block pressed
// 1.3 s early, B 100 ms after it, LB held on; the attack went to the game, and Jin lost 54.
inline bool PressCounts(Guard guard, double since, bool lbDown, bool dodgedSince) {
    return !dodgedSince && PressCounts(guard, since, lbDown);
}

// After the mod met an attack itself (its request on Jin dropped), the rest of that attack
// is the mod's too: no LB for the game against it, and every request of it dropped, until
// its hit window shuts (and at least kCover, at most kMetHolds). Bout 227 (the owner died
// four times, 12:41:36 to 12:45:50): the mod met a pole's attack, then pressed LB for the
// game 10 to 53 ms later while its window was open; 60 ms after that press the rest of its
// requests went to the game's guard, which never stopped them (70 -> 27.5 -> 1 health).
inline constexpr double kMetHolds = 1.5;  // s
inline bool MetAttackHolds(double sinceMet, bool windowShutSince) {
    if (!(sinceMet >= 0.0) || sinceMet > kMetHolds) {
        return false;
    }
    return sinceMet <= kCover || !windowShutSince;
}

// A parry slip (the log's "parry slip:" line): within this long after the blade was set
// against an attack (LB pressed, or the mod met it), Jin lost health or the sword left
// his hand.
inline constexpr double kSlipWindow = 1.0;  // s
inline bool IsSlip(double sinceGuard, float healthBefore, float healthNow, bool swordLeft) {
    if (!(sinceGuard >= 0.0 && sinceGuard <= kSlipWindow)) {
        return false;
    }
    return swordLeft || healthNow < healthBefore - 0.01f;  // false for numbers that are not
}

// The hit of an attack on Jin (BlockHit.cpp Meets), live 2026-12-11 12:25:48 (the owner: "I
// think I parried and died at the same time"): a spearman's red thrust hit at :48.254 with the
// blade 28.2 cm from the shaft at 45.9 degrees; Meet's sword gate (kBlock 45) said none, so the
// pole's own rule (PoleParry.h ClassifyPoleThrust, up to its blockOff) never graded it, and
// 33 ms later the mod judged a perfect parry against the attack that had already struck.
//
// Whether the hit's grade goes on to the swing rules (game_parry.txt): the angle gate found a
// guard, or the attack is a pole's and the blade is within its reach (`poleMeet` cm: the pole's
// rule grades the angle itself).
inline bool GradeAtHit(Guard meet, bool pole, float distance, float poleMeet) {
    return meet != Guard::None || (pole && distance >= 0.0f && distance <= poleMeet);
}

// The blade, closing in on the attack at its hit (Recent::Closing: `distance` cm now, `eta` s
// to reach it at that speed), is within `meet` cm in `ahead` s: the hit request comes a frame or
// two before the blades cross (the same fight, :48.827: 60.2 cm at the hit, 12.2 cm 48 ms later,
// and Jin died to it). A blade that is not closing, or further, misses as before.
inline constexpr double kMeetAhead = 0.05;  // s
inline bool MeetsSoon(float distance, float eta, float meet, double ahead = kMeetAhead) {
    if (!(distance >= 0.0f) || !(meet > 0.0f) || !(eta > 0.0f) || !std::isfinite(eta) ||
        eta >= 1.0e8f || !(ahead >= 0.0)) {
        return false;
    }
    if (distance <= meet) {
        return true;
    }
    const double speed = static_cast<double>(distance) / eta;  // eta = distance / speed
    return (distance - meet) / speed <= ahead;
}

// After a hit of an attack that the blade did not meet, that attack has struck: no guard (LB,
// the guard by key) is judged against it for this long, so no "perfect parry" is said for a
// blow that already landed (:48.287, 33 ms after the spear's hit; :48.875, 48 ms after the
// sword's that downed Jin). The next attack of a series comes 0.48 s after at the least.
inline constexpr double kAfterUnmetHit = 0.45;  // s
inline bool HitCameUnmet(double sinceHit) {
    return sinceHit >= 0.0 && sinceHit <= kAfterUnmetHit;
}

// An attacker with no health left (the mod's own counter killed him a frame before his hit
// came, :48.245 and :48.254): his hit is no hit. `most`: his most health (0 when not read).
inline bool DeadAttacker(float health, float most) {
    return most > 0.0f && std::isfinite(health) && health <= 0.0f;
}

// A perfect parry's geometry. The owner (live 2026-12-11 14:11:53.894 and :54.121): "I did a
// stab, and it shouldn't have hit, but it did hit." Jin's own swing at a Shieldman (swing 44,
// told toward him 23 ms before) closed on the Shieldman's held blade at 838 cm/s, and the guard
// was judged a PERFECT parry with the blades 62.0 cm apart, 100 ms before they would meet, before
// any hit window; another at 87.9 cm, 177 ms. The closing speed was Jin's swing, not an attack,
// and every perfect now opens the dash-kill (ParryCounter.h), a sure kill through his guard. The
// timing (parry_window, perfect_speed: the owner's 20% easier) stays; the geometry is tight:
//   - the blades meet: within kPerfectApart cm (times the weapon's reach), or within
//     kPerfectSoonApart while they will meet in kPerfectSoon s (a fast swing between two frames);
//     a pole's thrust, timed by its point, by how far its line is from the blade;
//   - an attack: its hit window open, or the game grading its attack on Jin (`attackOn`);
//   - coming at Jin: the attacker's blade moves toward Jin's chest at kAtJin cm/s or more
//     (`towardJin`, cm/s; kTowardNotAsked where the hit itself tells, NaN when not known).
inline constexpr float kPerfectApart = 25.0f;      // cm between the blades
inline constexpr float kMetApart = 40.0f;          // cm (times the weapon's reach): farther apart at the hit is no parry
inline constexpr float kPerfectSoonApart = 50.0f;  // cm, while they meet in kPerfectSoon
inline constexpr float kPerfectSoon = 0.03f;       // s
inline constexpr float kAtJin = 200.0f;            // cm/s of the attacker's blade toward Jin
inline constexpr float kTowardNotAsked = 1.0e9f;

enum class PerfectWhy { Meets, Apart, NoAttack, NotAtJin };

inline const char* PerfectWhyName(PerfectWhy why) {
    return why == PerfectWhy::Meets      ? "the blades meet, an attack coming at Jin"
           : why == PerfectWhy::Apart    ? "the blades too far apart to meet yet"
           : why == PerfectWhy::NoAttack ? "no attack: no hit window, the game grades none on Jin"
                                         : "the attacker's blade not coming at Jin";
}

inline PerfectWhy PerfectMeets(float apart, float eta, float reach, bool byPoint, bool attackOn,
                               float towardJin) {
    if (!attackOn) {
        return PerfectWhy::NoAttack;
    }
    if (!(towardJin >= kAtJin)) {  // not a number, too
        return PerfectWhy::NotAtJin;
    }
    if (!(reach > 0.0f) || !std::isfinite(reach)) reach = 1.0f;
    if (!(apart >= 0.0f) || !std::isfinite(apart)) {
        return PerfectWhy::Apart;
    }
    if (apart <= kPerfectApart * reach) {
        return PerfectWhy::Meets;
    }
    const bool soon = !byPoint && eta >= 0.0f && eta <= kPerfectSoon;
    return soon && apart <= kPerfectSoonApart * reach ? PerfectWhy::Meets : PerfectWhy::Apart;
}

// How fast a blade at `at`, moving `move` (cm/s), comes toward `chest` (cm/s; below 0 away), or
// NaN when not known.
inline float TowardPoint(const float at[3], const float move[3], const float chest[3]) {
    float d[3], size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        d[k] = chest[k] - at[k];
        size += d[k] * d[k];
    }
    if (!(size > 1.0f) || !std::isfinite(size)) {
        return std::nanf("");
    }
    size = std::sqrt(size);
    const float toward = (move[0] * d[0] + move[1] * d[1] + move[2] * d[2]) / size;
    return std::isfinite(toward) ? toward : std::nanf("");
}

}  // namespace tsv::blade
