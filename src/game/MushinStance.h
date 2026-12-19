#pragma once

// Mushin's stance (2026-12-18): Mushin begun by the body, not by a button. The owner:
//
// > "We need to change the button for Mushin to a gesture similar to raiken where you hold the
// > weapon and do the same stance to enter Mushin that way sprint gets a dedicated button."
//
// Raiken's stance (Raiken.h: both fists chambered at the ribs, holding nothing, the thumbs on
// the thumb rests) with a weapon held. Raiken and this never steal from each other: Raiken asks
// for both hands FREE, this for a weapon in a hand.
//
// The stance (Check), one of:
//   - one hand holds a melee weapon (the katana, the tanto, an enemy's weapon; never a gadget),
//     the other is a closed free fist (grip and trigger), each chambered at its side of the ribs
//     (Raiken's ranges, raiken.txt's `forward` `side` `below`, scaled by the player's height);
//   - a weapon in each hand (dual_wield.txt), each at its side of the ribs;
//   - two hands on one weapon's handle (TwoHand.h): the weapon's hand at its side of the ribs,
//     the second hand within `kTogetherCm` of it;
// and both thumbs on the thumb rests (ThumbSense.h, where the controller has them). Held
// `hold` s (0.3) it begins Mushin (its cost, 1 Ki); while Mushin runs, held `end` s (1) it ends
// it (sheathing still does). A guard out in front never counts: the hands must be at the ribs,
// no more than 20 cm ahead of the head and out to their sides; the jutsu clap, a seal and the
// horse call's whistle hold it off (GestureGuard.h), and while it is held it holds off the
// gestures a closed fist at the ribs could set off (the map scroll, the horse call, the focus
// grip, a belt gadget).
//
// `upright <deg>` (0, the default: not asked) also asks the weapon hand's controller to point
// within that of straight up or down (the blade held vertical); the angle is logged with each
// try either way, so the owner's real pose can be read from the log first.
//
// mushin.txt's words (Mushin.h Parse): `stance off` (the stance does nothing), `stance hold
// <s>`, `stance end <s>`, `stance upright <deg>`; `kick l3` brings back the old kick (the left
// grip on the scabbard and L3), for a test.
//
// Pure logic, no game or Windows code: tested in tests/mushin_stance_selftest.cpp. The XR
// thread feeds it (HeadTracking.cpp UpdateRaikenStance -> mushin::UpdateStance), the pose job
// takes its toggle (Mushin.cpp Drive -> Mushin.h Focus's `stance`).

#include <cmath>
#include <cstdint>

#include "game/Raiken.h"

namespace tsv::mushinstance {

inline constexpr float kHoldDefault = 0.3f;    // s held to begin
inline constexpr float kEndDefault = 1.0f;     // s held to end, while Mushin runs
inline constexpr float kHoldLeast = 0.1f, kHoldMost = 3.0f;
inline constexpr float kUprightMost = 80.0f;   // deg
inline constexpr float kTogetherCm = 25.0f;    // two hands on one handle: this close (x scale)
inline constexpr float kFist = raiken::kFist;  // grip and trigger past this: a fist
// A try (the weapon held, the other hand ready, the thumbs down, but not at the ribs) held this
// long is logged once, its places with it; not more often than kTryEveryMs.
inline constexpr uint64_t kTryMs = 250;
inline constexpr uint64_t kTryEveryMs = 3000;

struct Settings {
    bool on = true;
    uint64_t holdMs = static_cast<uint64_t>(kHoldDefault * 1000.0f + 0.5f);
    uint64_t endMs = static_cast<uint64_t>(kEndDefault * 1000.0f + 0.5f);
    float upright = 0.0f;  // deg; 0: not asked
    bool operator==(const Settings& o) const {
        return on == o.on && holdMs == o.holdMs && endMs == o.endMs && upright == o.upright;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// One image of the player's hands, in the headset's tracking space (as Raiken.h PoseInput).
struct PoseInput {
    uint64_t now = 0;
    bool headValid = false;
    float head[3] = {};
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bool handValid[2] = {};
    float hand[2][3] = {};
    float handQ[2][4] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
    float grip[2] = {};
    float trigger[2] = {};
    bool weapon[2] = {};   // the hand holds a melee weapon as its real grip (CameraProbe.h HandHoldsWeapon)
    bool second[2] = {};   // the hand is the second grip on a weapon's handle (two hands)
    bool free[2] = {};     // the hand holds nothing
    int rest[2] = {-1, -1};  // ThumbSense.h DownOf: -1 no sensor, 0 off, 1 on
    float scale = 1.0f;    // Raiken.h ScaleFor the player's height
    bool active = false;   // Mushin runs now (the end's hold applies)
    bool guarded = false;  // the gesture guard holds it off now (GestureGuard.h)
    // Raiken's ranges (raiken.txt; the defaults without it).
    raiken::Range forward{raiken::kForwardMin, raiken::kForwardMax};
    raiken::Range side{raiken::kSideMin, raiken::kSideMax};
    raiken::Range below{raiken::kBelowMin, raiken::kBelowMax};
};

// Why the stance is not held (the first that fails), for the log.
enum class Miss : uint8_t {
    None, Off, NotTracked, NoWeapon, OtherHand, Thumbs, Forward, Side, Below, Apart, Upright, Guard
};

inline const char* MissName(Miss m) {
    switch (m) {
        case Miss::None: return "held";
        case Miss::Off: return "the stance is off (mushin.txt)";
        case Miss::NotTracked: return "the head or a hand not tracked";
        case Miss::NoWeapon: return "no weapon in a hand";
        case Miss::OtherHand: return "the other hand is not a closed free fist, a weapon or on the handle";
        case Miss::Thumbs: return "a thumb is off its thumb rest";
        case Miss::Forward: return "a hand too far ahead or behind";
        case Miss::Side: return "a hand not at its side of the ribs";
        case Miss::Below: return "a hand too high or too low";
        case Miss::Apart: return "the two hands on the handle too far apart";
        case Miss::Upright: return "the weapon not held upright";
        case Miss::Guard: return "another gesture holds the hands";
    }
    return "?";
}

// A try: the hands are ready (weapon, other hand, thumbs) and only the places, the angle or the
// guard fail. Worth a log line with the places.
inline bool IsTry(Miss m) { return m >= Miss::Forward; }

enum class Form : uint8_t { None, OneHand, Dual, TwoHands };

inline const char* FormName(Form f) {
    switch (f) {
        case Form::OneHand: return "the weapon in one hand, the other a fist";
        case Form::Dual: return "a weapon in each hand";
        case Form::TwoHands: return "two hands on one handle";
        default: return "none";
    }
}

// The controller's pointing (its -Z, OpenXR's grip pose) from straight up or down, deg (0: the
// weapon vertical, 90: level).
inline float TiltFromVertical(const float q[4]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // (0, 0, -1) turned by q: its Y.
    const float upY = -(2.0f * (y * z - w * x));
    const float c = std::fabs(upY) > 1.0f ? 1.0f : std::fabs(upY);
    return std::acos(c) * 57.29578f;
}

struct Result {
    Miss miss = Miss::None;
    Form form = Form::None;
    int main = -1;          // the weapon's hand (0 left, 1 right)
    raiken::Place place[2];
    float apart = 0.0f;     // cm between the hands (two hands)
    float tilt = 90.0f;     // the weapon hand's tilt from vertical, deg
};

inline Result Check(const Settings& s, const PoseInput& in) {
    Result r;
    if (!s.on) return r.miss = Miss::Off, r;
    if (!in.headValid || !in.handValid[0] || !in.handValid[1]) return r.miss = Miss::NotTracked, r;
    // The weapon's hand: the right first (the usual sword hand), else the left.
    r.main = in.weapon[1] ? 1 : (in.weapon[0] ? 0 : -1);
    if (r.main < 0) return r.miss = Miss::NoWeapon, r;
    const int other = 1 - r.main;
    const bool fist = in.free[other] && in.grip[other] >= kFist && in.trigger[other] >= kFist;
    if (in.weapon[other]) r.form = Form::Dual;
    else if (in.second[other]) r.form = Form::TwoHands;
    else if (fist) r.form = Form::OneHand;
    else return r.miss = Miss::OtherHand, r;
    for (int side = 0; side < 2; ++side) {
        if (in.rest[side] == 0) return r.miss = Miss::Thumbs, r;  // -1: no sensor, not asked
    }
    const float k = std::isfinite(in.scale) && in.scale > 0.0f ? in.scale : 1.0f;
    raiken::PoseInput p;  // Raiken's places (Raiken.h PlaceOf)
    p.headValid = true;
    for (int i = 0; i < 3; ++i) p.head[i] = in.head[i];
    for (int i = 0; i < 4; ++i) p.headQ[i] = in.headQ[i];
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < 3; ++i) p.hand[side][i] = in.hand[side][i];
        r.place[side] = raiken::PlaceOf(p, side);
    }
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = (in.hand[0][i] - in.hand[1][i]) * 100.0f;
        d2 += d * d;
    }
    r.apart = std::sqrt(d2);
    r.tilt = TiltFromVertical(in.handQ[r.main]);
    // At the ribs: both hands (one hand, dual), or the weapon's hand and the second near it.
    for (int side = 0; side < 2; ++side) {
        if (r.form == Form::TwoHands && side == other) continue;
        if (!in.forward.In(r.place[side].forward, k)) return r.miss = Miss::Forward, r;
        if (!in.side.In(r.place[side].side, k)) return r.miss = Miss::Side, r;
        if (!in.below.In(r.place[side].below, k)) return r.miss = Miss::Below, r;
    }
    if (r.form == Form::TwoHands && !(r.apart <= kTogetherCm * k)) return r.miss = Miss::Apart, r;
    if (s.upright > 0.0f && !(r.tilt <= s.upright)) return r.miss = Miss::Upright, r;
    if (in.guarded) return r.miss = Miss::Guard, r;
    return r;
}

struct StanceOut {
    Result result;
    bool fire = false;     // held its time: the toggle now
    bool holding = false;  // in the stance now (counting, or fired and not yet let go)
    bool began = false;    // taken this image (for the log)
    bool dropped = false;  // ... and let go before its time
    uint64_t heldMs = 0;
    bool tryLog = false;   // a try that is not the stance: log it (once per try, kTryEveryMs apart)
};

// The stance's beat (as Raiken.h Stance): fires once when held `hold` (or `end` while Mushin
// runs); then not again until it is let go.
class Stance {
public:
    StanceOut Update(const Settings& s, const PoseInput& in) {
        StanceOut out;
        out.result = Check(s, in);
        const Miss m = out.result.miss;
        // A try: counted while the hands are ready and only the places fail.
        if (IsTry(m)) {
            if (!trying_) {
                trying_ = true;
                tryLogged_ = false;
                tryAt_ = in.now;
            }
            if (!tryLogged_ && in.now - tryAt_ >= kTryMs &&
                (lastTryLog_ == 0 || in.now - lastTryLog_ >= kTryEveryMs)) {
                tryLogged_ = true;
                lastTryLog_ = in.now ? in.now : 1;
                out.tryLog = true;
            }
        } else {
            trying_ = false;
        }
        if (m != Miss::None) {
            out.dropped = held_ && !fired_;
            out.heldMs = held_ ? in.now - since_ : 0;
            held_ = fired_ = false;
            return out;
        }
        if (!held_) {
            held_ = true;
            fired_ = false;
            since_ = in.now;
            out.began = true;
        }
        out.holding = true;
        out.heldMs = in.now - since_;
        const uint64_t need = in.active ? s.endMs : s.holdMs;
        if (!fired_ && out.heldMs >= need) {
            fired_ = true;
            out.fire = true;
        }
        return out;
    }
    bool held() const { return held_; }

private:
    bool held_ = false;
    bool fired_ = false;
    uint64_t since_ = 0;
    bool trying_ = false;
    bool tryLogged_ = false;
    uint64_t tryAt_ = 0;
    uint64_t lastTryLog_ = 0;
};

}  // namespace tsv::mushinstance
