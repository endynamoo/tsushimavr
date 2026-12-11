#pragma once

// The blade cleaning system (blade_wipe.txt's cleaning words; docs/BLADE-WIPE.md "The blade
// cleaning system"): one system every weapon calls, with its numbers in the weapon's blood
// profile (WeaponBlood.h: the guard, the tip, the hilt's end and the edge's side). No game code
// here, so it is tested on its own (blade_cleaning_selftest).
//
// The owner, 2026-12-10: "the cleaning the blade function ... is technically correct, but ... it
// doesn't clean enough. ... the game, the way it does it is it's a gesture where it flicks the
// sword. ... if it's your right hand, you'd flick it like fishing line. And it would be like
// probably -35-degree angle to 35-degree angle of just slapping it down. And it can happen during
// combat, but it shouldn't keep Jin in any kind of animation. It should just fling the blood off
// the sword. ... then when you want to clean the hilt, that's when you rub the sword down. ... we
// need to add that additional cleaning function to the gesture that cleans the blade with the
// trigger, so that the hilt and the blade get clean. And we need to do that for all the weapons,
// so this needs to be a decoupled code that the weapons call."
// And earlier: "I want to clean the blade with my bicep as well. ... Just make sure ... that the
// blade is upside down so it's not the sharp end that you're slicing your arm with".
//
// Three ways, one state per weapon (CleanState: its blade's blood and its hilt's, the mod's own
// count, 0 clean to 1; the game's blood is what the setters change):
// - FLICK (chiburi): a fast wrist flick of the held weapon, the tip snapping down through
//   `flick_arc` or more at `flick_speed` or faster, flings `flick_amount` of the BLADE's blood
//   off (negative spots along the blade from clear of the hilt to the tip: the hilt keeps its
//   blood). Nothing of the game's is played: no animation, no input, no hit. FlickDetector.
// - WIPE (BladeWipe.h, the free hand's trigger pinch): DONE cleans the blade AND the hilt
//   (`wipe_amount`: 1, the whole of both: the strips over the hilt too, then the game's clean of
//   the whole model, and a second clean a moment later).
// - ARM WIPE: the blade drawn along the other arm (its bicep or forearm, the body's capsules),
//   its SPINE to the arm (the edge away), over `kArmStroke` of the blade: the same as the wipe.
//   The edge to the arm never wipes (ArmWiper, SpineFacing).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace tsv::bladeclean {

inline constexpr float kDeg = 57.29578f;

// --- Settings (blade_wipe.txt) ---------------------------------------------------------------------

struct Config {
    bool on = false;            // blade_wipe.txt is there (the whole system goes with it)
    bool flick = true;          // `flick on|off`
    float flickSpeed = 800.0f;  // deg/s the blade must turn at, at its peak (`flick_speed`)
    float flickArc = 45.0f;     // deg it must sweep (`flick_arc`): the owner's +35 to -35 is 70
    float flickAmount = 0.8f;   // of the blade's blood a flick takes (`flick_amount`)
    bool arm = true;            // `arm on|off`: the arm wipe
    float wipeAmount = 1.0f;    // of the blade's and the hilt's a wipe takes (`wipe_amount`)
    bool operator==(const Config& o) const {
        return on == o.on && flick == o.flick && flickSpeed == o.flickSpeed && flickArc == o.flickArc &&
               flickAmount == o.flickAmount && arm == o.arm && wipeAmount == o.wipeAmount;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

inline float Clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }  // NAN: 0

// The cleaning words of blade_wipe.txt, on any line; the wipe's own words (BladeWipe.h Parse) are
// left to it. "flick on|off" (or "flick" alone: on), "flick_speed <deg/s>" (300 to 3000),
// "flick_arc <deg>" (15 to 150), "flick_amount <0-1>" (0.1 to 1), "arm on|off",
// "wipe_amount <0-1>" (0.1 to 1). Anything else is skipped. No file: all off.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    size_t at = 0;
    const auto word = [&text, &at](std::string* out) {
        while (at < text.size() && std::strchr(" \t\r\n,;", text[at])) ++at;
        const size_t from = at;
        while (at < text.size() && !std::strchr(" \t\r\n,;", text[at])) ++at;
        *out = text.substr(from, at - from);
        return !out->empty();
    };
    // The next word without taking it.
    const auto peek = [&text, &at, &word](std::string* out) {
        const size_t was = at;
        const bool got = word(out);
        at = was;
        return got;
    };
    const auto number = [&word](float* out) {
        std::string w;
        if (!word(&w)) return false;
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (end == w.c_str() || !std::isfinite(v)) return false;
        *out = v;
        return true;
    };
    const auto onOff = [&peek, &word](bool* out) {
        std::string w;
        if (peek(&w) && (w == "on" || w == "off")) {
            word(&w);
            *out = w == "on";
        } else {
            *out = true;
        }
    };
    const auto limit = [](float v, float lo, float hi) { return std::fmax(lo, std::fmin(hi, v)); };
    std::string w;
    while (word(&w)) {
        float v = 0.0f;
        if (w == "flick") {
            onOff(&c.flick);
        } else if (w == "arm") {
            onOff(&c.arm);
        } else if (w == "flick_speed" && number(&v)) {
            c.flickSpeed = limit(v, 300.0f, 3000.0f);
        } else if (w == "flick_arc" && number(&v)) {
            c.flickArc = limit(v, 15.0f, 150.0f);
        } else if (w == "flick_amount" && number(&v)) {
            c.flickAmount = limit(v, 0.1f, 1.0f);
        } else if (w == "wipe_amount" && number(&v)) {
            c.wipeAmount = limit(v, 0.1f, 1.0f);
        }
    }
    return c;
}

// --- The state of one weapon -------------------------------------------------------------------------

// What a hit leaves (the mod's count: the game's own level is one number for the whole model).
inline constexpr float kHitBlade = 0.35f;      // a hit's blood on the blade
inline constexpr float kHitBladeKill = 0.5f;   // and a kill's
inline constexpr float kHitHilt = 0.08f;       // the hand's blood passed on to the hilt (Blood.h)

struct CleanState {
    float blade = 0.0f;  // 0 clean to 1
    float hilt = 0.0f;
    uint32_t hits = 0, flicks = 0, wipes = 0;
    void Hit(bool killed) {
        blade = std::fmin(1.0f, blade + (killed ? kHitBladeKill : kHitBlade));
        hilt = std::fmin(1.0f, hilt + kHitHilt);
        ++hits;
    }
    // A flick: `amount` of the blade's blood, none of the hilt's.
    void Flick(float amount) {
        blade *= 1.0f - Clamp01(amount);
        if (blade < 1.0e-3f) blade = 0.0f;
        ++flicks;
    }
    // A wipe (the hand's or the arm's): `amount` of both.
    void Wipe(float amount) {
        const float keep = 1.0f - Clamp01(amount);
        blade *= keep;
        hilt *= keep;
        if (blade < 1.0e-3f) blade = 0.0f;
        if (hilt < 1.0e-3f) hilt = 0.0f;
        ++wipes;
    }
};

// One weapon instance: its blade's kind (WeaponBlood.h BladeId's number) and, for weapons there
// can be many of (an enemy's), the game's object (0 for the katana and the tanto).
struct Key {
    int blade = -1;
    uintptr_t instance = 0;
    bool operator==(const Key& o) const { return blade == o.blade && instance == o.instance; }
};

class CleanTable {
public:
    static constexpr int kMost = 8;
    CleanState& Of(const Key& k) {
        for (int i = 0; i < count_; ++i) {
            if (keys_[i] == k) return states_[i];
        }
        int at = count_;
        if (count_ < kMost) {
            ++count_;
        } else {
            at = next_;  // the oldest goes (two own blades never do: they come first)
            next_ = next_ + 1 >= kMost ? 2 : next_ + 1;
        }
        keys_[at] = k;
        states_[at] = CleanState{};
        return states_[at];
    }
    int count() const { return count_; }

private:
    Key keys_[kMost];
    CleanState states_[kMost];
    int count_ = 0;
    int next_ = 2;
};

// --- Where the blood is taken off (the game's setters: Gash.h WipeStrip, SET_BLOOD_LEVEL) ----------------

inline constexpr float kClearOfHilt = 7.0f;  // cm past the guard: a strip there (radius 7) spares the hilt
inline constexpr float kFlickStep = 6.0f;    // cm between a flick's strips
inline constexpr float kHiltStep = 4.0f;     // cm between the hilt's strips (a wipe)

// A flick's strips along the blade's own Z: from kClearOfHilt past the guard to the tip, every
// kFlickStep cm, the last at the tip. `out` gets at most `most`.
inline int FlickStrips(float guard, float tip, float* out, int most) {
    if (!std::isfinite(guard) || !std::isfinite(tip) || tip <= guard || most <= 0) return 0;
    int n = 0;
    float z = std::fmin(guard + kClearOfHilt, 0.5f * (guard + tip));
    for (; z < tip - 1.0e-3f && n < most; z += kFlickStep) out[n++] = z;
    if (n < most) out[n++] = tip;
    return n;
}

// The hilt's strips (a wipe cleans it too): from its end to the guard, every kHiltStep cm, the
// last at the guard.
inline int HiltStrips(float hiltEnd, float guard, float* out, int most) {
    if (!std::isfinite(hiltEnd) || !std::isfinite(guard) || guard <= hiltEnd || most <= 0) return 0;
    int n = 0;
    for (float z = hiltEnd; z < guard - 1.0e-3f && n < most; z += kHiltStep) out[n++] = z;
    if (n < most) out[n++] = guard;
    return n;
}

// --- Vectors ---------------------------------------------------------------------------------------------

inline float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Len3(const float a[3]) { return std::sqrt(Dot3(a, a)); }
inline bool Unit3(float v[3]) {
    const float l = Len3(v);
    if (!std::isfinite(l) || l < 1.0e-6f) return false;
    for (int k = 0; k < 3; ++k) v[k] /= l;
    return true;
}
inline bool Finite3(const float v[3]) { return std::isfinite(v[0] + v[1] + v[2]); }

// The angle between two unit ways (deg).
inline float AngleDeg(const float a[3], const float b[3]) {
    const float c = std::fmax(-1.0f, std::fmin(1.0f, Dot3(a, b)));
    return std::acos(c) * kDeg;
}

// How far a way points up (deg, -90 to 90): its Z is up (Jin's model space: forward, left, up).
inline float Elevation(const float way[3]) {
    return std::asin(std::fmax(-1.0f, std::fmin(1.0f, way[2]))) * kDeg;
}

// The weapon's edge in the space its frame is in: `edgeLocal` (the profile's, square to its Z)
// through the frame's X and Y rows (a game matrix: rows the axes, then the place).
inline bool EdgeOf(const float frame[16], const float edgeLocal[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = edgeLocal[0] * frame[k] + edgeLocal[1] * frame[4 + k] + edgeLocal[2] * frame[8 + k];
    }
    return Unit3(out);
}

// --- FLICK ---------------------------------------------------------------------------------------------

inline constexpr float kFlickStart = 0.5f;     // of flick_speed: a turn this fast may be a flick
inline constexpr float kFlickKeep = 0.25f;     // and it goes on while this fast
inline constexpr float kFlickMostTime = 0.3f;  // s: longer is a swing, not a flick
inline constexpr float kFlickMostArc = 140.0f; // deg: a wider sweep is a swing
inline constexpr float kFlickDrop = 0.5f;      // of the arc the tip must go DOWN
inline constexpr float kFlickHighEnd = 25.0f;  // deg: and it ends no higher than this
// The hand's speed over the tip's from the turn alone (peak rad/s x the length): a flick turns at
// the wrist (the hand hardly moves, about 0.1 to 0.3), a swing at the shoulder (0.6 to 0.8).
inline constexpr float kWristShare = 0.45f;
inline constexpr float kFlickCooldown = 0.4f;  // s after a flick before the next

struct FlickInput {
    bool allowed = false;                // held in a hand, not wiped, not in a game move
    float dt = 0.0f;                     // s since the last
    float axis[3] = {NAN, NAN, NAN};     // the blade's way, hilt to tip (model space, Z up)
    float hand[3] = {NAN, NAN, NAN};     // the holding hand's place (cm, the same space)
    float length = 80.0f;                // cm from the hand to the tip
    bool hit = false;                    // this blade landed a hit just now (RealHit, gash)
};

struct FlickShape {
    float peak = 0.0f;       // deg/s
    float arc = 0.0f;        // deg swept
    float time = 0.0f;       // s
    float from = 0.0f;       // the tip's elevation at the start (deg)
    float to = 0.0f;         // and at the end
    float wrist = 0.0f;      // the hand's share of the speed (kWristShare)
    bool hit = false;
};

enum class FlickEvent { None, Flick, Refused };

class FlickDetector {
public:
    FlickEvent Update(const FlickInput& in, const Config& c) {
        why_ = nullptr;
        cooldown_ = std::fmax(0.0f, cooldown_ - (in.dt > 0.0f && in.dt < 0.5f ? in.dt : 0.0f));
        float axis[3] = {in.axis[0], in.axis[1], in.axis[2]};
        const bool axisOk = Unit3(axis);
        if (!in.allowed || !c.on || !c.flick || !axisOk || !Finite3(in.hand) || !(in.dt > 1.0e-4f) ||
            in.dt > 0.1f) {
            active_ = false;
            have_ = axisOk && Finite3(in.hand) && in.allowed && c.on && c.flick;
            if (have_) Keep(axis, in.hand);
            return FlickEvent::None;
        }
        if (!have_) {
            Keep(axis, in.hand);
            have_ = true;
            return FlickEvent::None;
        }
        const float turn = AngleDeg(last_, axis) / in.dt;  // deg/s
        const float moved[3] = {in.hand[0] - hand_[0], in.hand[1] - hand_[1], in.hand[2] - hand_[2]};
        const float handSpeed = Len3(moved) / in.dt;
        FlickEvent event = FlickEvent::None;
        if (!active_) {
            if (turn >= kFlickStart * c.flickSpeed) {
                active_ = true;
                shape_ = FlickShape{};
                shape_.from = Elevation(last_);
                shape_.peak = turn;
                shape_.arc = turn * in.dt;
                shape_.time = in.dt;
                shape_.hit = in.hit;
                handTravel_ = handSpeed * in.dt;
            }
        } else if (turn >= kFlickKeep * c.flickSpeed && shape_.time < kFlickMostTime + 0.1f) {
            shape_.peak = std::fmax(shape_.peak, turn);
            shape_.arc += turn * in.dt;
            shape_.time += in.dt;
            shape_.hit = shape_.hit || in.hit;
            handTravel_ += handSpeed * in.dt;
        } else {
            active_ = false;
            shape_.to = Elevation(last_);
            shape_.hit = shape_.hit || in.hit;
            const float tipFromTurn = shape_.peak / kDeg * std::fmax(10.0f, in.length);
            shape_.wrist = (handTravel_ / std::fmax(shape_.time, 1.0e-3f)) / std::fmax(1.0f, tipFromTurn);
            event = Judge(c);
        }
        Keep(axis, in.hand);
        return event;
    }

    const FlickShape& last() const { return shape_; }
    const char* why() const { return why_ ? why_ : ""; }
    bool active() const { return active_; }
    void Reset() { *this = FlickDetector(); }

private:
    FlickEvent Judge(const Config& c) {
        // Slower than a flick at its peak: nothing at all (most of the blade's moves).
        if (shape_.peak < c.flickSpeed) return FlickEvent::None;
        const float drop = shape_.from - shape_.to;
        if (shape_.hit) {
            why_ = "the blade met something (a swing)";
        } else if (shape_.time > kFlickMostTime) {
            why_ = "too long for a flick (a swing)";
        } else if (shape_.arc < c.flickArc) {
            why_ = "too short an arc";
        } else if (shape_.arc > kFlickMostArc) {
            why_ = "too wide an arc (a swing)";
        } else if (drop < kFlickDrop * shape_.arc || shape_.to > kFlickHighEnd) {
            why_ = "the tip did not snap down";
        } else if (shape_.wrist > kWristShare) {
            why_ = "the arm swung it, not the wrist";
        } else if (cooldown_ > 0.0f) {
            why_ = "too soon after the last flick";
        }
        if (why_) return FlickEvent::Refused;
        cooldown_ = kFlickCooldown;
        return FlickEvent::Flick;
    }
    void Keep(const float axis[3], const float hand[3]) {
        std::memcpy(last_, axis, sizeof(last_));
        std::memcpy(hand_, hand, sizeof(hand_));
    }

    bool have_ = false;
    bool active_ = false;
    float last_[3] = {0.0f, 0.0f, 1.0f};
    float hand_[3] = {0.0f, 0.0f, 0.0f};
    float handTravel_ = 0.0f;
    float cooldown_ = 0.0f;
    FlickShape shape_;
    const char* why_ = nullptr;
};

// --- ARM WIPE ------------------------------------------------------------------------------------------

inline constexpr float kBicepRadius = 5.0f;    // cm: the upper arm's capsule (SelfTouch's)
inline constexpr float kForearmRadius = 4.0f;  // and the forearm's
inline constexpr float kBladeHalf = 0.4f;      // cm: half the blade's thickness
inline constexpr float kArmTouch = 3.0f;       // cm from the arm's surface: touching it
inline constexpr float kSpineCos = 0.5f;       // the spine within 60 deg of the way to the arm
inline constexpr float kArmStroke = 0.45f;     // of the blade drawn over the arm: a wipe
inline constexpr float kArmStripStep = 3.0f;   // cm the blade slides between strips
inline constexpr float kArmGap = 0.15f;        // s off the arm a stroke survives
inline constexpr float kArmRearm = 0.3f;       // s clear of the arm before the next stroke

// Which way the blade's edge faces the arm: from the blade's point nearest the arm to the arm's
// nearest point, square to the blade, against the edge (both in one space). Above kSpineCos the
// EDGE faces the arm, below -kSpineCos the SPINE does, between them the flat.
enum class Facing { Unknown, Spine, Flat, Edge };

inline const char* FacingName(Facing f) {
    switch (f) {
        case Facing::Spine: return "the spine";
        case Facing::Flat: return "the flat";
        case Facing::Edge: return "the edge";
        default: return "?";
    }
}

inline Facing SpineFacing(const float edge[3], const float axis[3], const float bladePoint[3],
                          const float armPoint[3], float* dotOut = nullptr) {
    float to[3] = {armPoint[0] - bladePoint[0], armPoint[1] - bladePoint[1], armPoint[2] - bladePoint[2]};
    float a[3] = {axis[0], axis[1], axis[2]};
    float e[3] = {edge[0], edge[1], edge[2]};
    if (!Unit3(a) || !Unit3(e)) return Facing::Unknown;
    const float along = Dot3(to, a);
    for (int k = 0; k < 3; ++k) to[k] -= a[k] * along;
    if (!Unit3(to)) return Facing::Unknown;
    const float d = Dot3(e, to);
    if (dotOut) *dotOut = d;
    return d <= -kSpineCos ? Facing::Spine : d >= kSpineCos ? Facing::Edge : Facing::Flat;
}

// The nearest points of two segments p0-p1 and q0-q1: their shares along each (0 to 1) and the
// distance between them.
inline float SegmentsApart(const float p0[3], const float p1[3], const float q0[3], const float q1[3],
                           float* s, float* t) {
    float d1[3], d2[3], r[3];
    for (int k = 0; k < 3; ++k) {
        d1[k] = p1[k] - p0[k];
        d2[k] = q1[k] - q0[k];
        r[k] = p0[k] - q0[k];
    }
    const float a = Dot3(d1, d1), e = Dot3(d2, d2), f = Dot3(d2, r);
    float sc = 0.0f, tc = 0.0f;
    if (a < 1.0e-6f && e < 1.0e-6f) {
        sc = tc = 0.0f;
    } else if (a < 1.0e-6f) {
        tc = Clamp01(f / e);
    } else {
        const float c = Dot3(d1, r);
        if (e < 1.0e-6f) {
            sc = Clamp01(-c / a);
        } else {
            const float b = Dot3(d1, d2);
            const float denom = a * e - b * b;
            sc = denom > 1.0e-6f ? Clamp01((b * f - c * e) / denom) : 0.0f;
            tc = (b * sc + f) / e;
            if (tc < 0.0f) {
                tc = 0.0f;
                sc = Clamp01(-c / a);
            } else if (tc > 1.0f) {
                tc = 1.0f;
                sc = Clamp01((b - c) / a);
            }
        }
    }
    float diff[3];
    for (int k = 0; k < 3; ++k) diff[k] = (p0[k] + d1[k] * sc) - (q0[k] + d2[k] * tc);
    *s = sc;
    *t = tc;
    return Len3(diff);
}

struct ArmInput {
    bool allowed = false;
    float dt = 0.0f;
    float guard[3] = {NAN, NAN, NAN};  // the blade's guard and tip (model space)
    float tip[3] = {NAN, NAN, NAN};
    float guardZ = 0.0f, tipZ = 0.0f;  // and along its own Z (the strips' places)
    float edge[3] = {NAN, NAN, NAN};   // its edge's way (the same space; EdgeOf)
    bool armKnown = false;              // the OTHER arm: shoulder, elbow, wrist
    float shoulder[3] = {NAN, NAN, NAN};
    float elbow[3] = {NAN, NAN, NAN};
    float wrist[3] = {NAN, NAN, NAN};
};

enum class ArmEvent { None, Touch, EdgeIn, Strip, Done, Lost };

class ArmWiper {
public:
    ArmEvent Update(const ArmInput& in, const Config& c) {
        stripZ_ = NAN;
        const float dt = in.dt > 0.0f && in.dt < 0.5f ? in.dt : 0.0f;
        if (!in.allowed || !c.on || !c.arm || !in.armKnown || !Finite3(in.guard) || !Finite3(in.tip) ||
            !Finite3(in.edge) || !Finite3(in.shoulder) || !Finite3(in.elbow) || !Finite3(in.wrist) ||
            !(in.tipZ > in.guardZ)) {
            const bool was = touching_;
            Clear();
            return was ? ArmEvent::Lost : ArmEvent::None;
        }
        // The nearer of the bicep and the forearm.
        float s1 = 0, t1 = 0, s2 = 0, t2 = 0;
        const float g1 = SegmentsApart(in.guard, in.tip, in.shoulder, in.elbow, &s1, &t1) - kBicepRadius;
        const float g2 = SegmentsApart(in.guard, in.tip, in.elbow, in.wrist, &s2, &t2) - kForearmRadius;
        const bool bicep = g1 <= g2;
        const float gap = (bicep ? g1 : g2) - kBladeHalf;
        const float s = bicep ? s1 : s2, t = bicep ? t1 : t2;
        const float* a0 = bicep ? in.shoulder : in.elbow;
        const float* a1 = bicep ? in.elbow : in.wrist;
        float bladePoint[3], armPoint[3], axis[3];
        for (int k = 0; k < 3; ++k) {
            axis[k] = in.tip[k] - in.guard[k];
            bladePoint[k] = in.guard[k] + axis[k] * s;
            armPoint[k] = a0[k] + (a1[k] - a0[k]) * t;
        }
        const bool contact = std::isfinite(gap) && gap <= kArmTouch;
        facing_ = contact ? SpineFacing(in.edge, axis, bladePoint, armPoint, &facingDot_) : Facing::Unknown;
        const float z = in.guardZ + (in.tipZ - in.guardZ) * s;
        const float length = in.tipZ - in.guardZ;
        bicep_ = bicep;
        z_ = z;
        clear_ = contact ? 0.0f : clear_ + dt;
        if (!touching_) {
            if (spent_) {
                if (clear_ >= kArmRearm) spent_ = false;
                return ArmEvent::None;
            }
            if (contact && facing_ == Facing::Spine) {
                touching_ = true;
                low_ = high_ = stripFrom_ = z;
                quiet_ = 0.0f;
                time_ = 0.0f;
                edgeSaid_ = false;
                return ArmEvent::Touch;
            }
            if (contact && facing_ == Facing::Edge && !edgeSaid_) {
                edgeSaid_ = true;
                return ArmEvent::EdgeIn;
            }
            if (!contact) edgeSaid_ = false;
            return ArmEvent::None;
        }
        time_ += dt;
        if (contact && facing_ == Facing::Spine) {
            quiet_ = 0.0f;
            low_ = std::fmin(low_, z);
            high_ = std::fmax(high_, z);
            ArmEvent e = ArmEvent::None;
            if (std::fabs(z - stripFrom_) >= kArmStripStep) {
                stripZ_ = z;
                stripFrom_ = z;
                e = ArmEvent::Strip;
            }
            if (high_ - low_ >= kArmStroke * length) {
                touching_ = false;
                spent_ = true;
                clear_ = 0.0f;
                return ArmEvent::Done;
            }
            return e;
        }
        quiet_ += dt;
        if (quiet_ > kArmGap) {
            touching_ = false;
            return ArmEvent::Lost;
        }
        return ArmEvent::None;
    }

    bool touching() const { return touching_; }
    bool bicep() const { return bicep_; }
    const char* part() const { return bicep_ ? "bicep" : "forearm"; }
    Facing facing() const { return facing_; }
    float facingDot() const { return facingDot_; }
    // Along the blade's own Z: where it touches now, and the stretch drawn over the arm.
    float z() const { return z_; }
    float low() const { return low_; }
    float high() const { return high_; }
    float time() const { return time_; }
    float stripZ() const { return stripZ_; }
    void Reset() { *this = ArmWiper(); }

private:
    void Clear() {
        touching_ = false;
        spent_ = false;
        edgeSaid_ = false;
        clear_ = 1.0f;
        facing_ = Facing::Unknown;
    }

    bool touching_ = false;
    bool spent_ = false;     // a stroke wiped: nothing until the blade is clear of the arm
    bool edgeSaid_ = false;  // the edge to the arm said once a touch
    bool bicep_ = true;
    Facing facing_ = Facing::Unknown;
    float facingDot_ = 0.0f;
    float z_ = NAN;
    float low_ = 0.0f, high_ = 0.0f;
    float stripFrom_ = 0.0f;
    float stripZ_ = NAN;
    float quiet_ = 0.0f;
    float clear_ = 1.0f;
    float time_ = 0.0f;
};

}  // namespace tsv::bladeclean
