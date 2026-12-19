#pragma once

// Two hands on one weapon, for every weapon (the weapon system, docs/WEAPON-SYSTEM.md). No game
// code here, so it can be tested on its own (two_hand_selftest).
//
// The owner, bout 227: "with this new weapon equipping system, we still need to account for
// two-handing everything that can be two-handed. If the hands fit and you can grip them, you
// should be able to two-hand it, even if it's a little tanto. Right now, all the two-handing
// is broken."
//
// Why it broke: the only two-hand grip was the katana's, held in the RIGHT hand, with the left
// as the second (HiltAnchor.h LeftHold); with grab_system.txt's selection on, a new left press
// took the hilt only when the grab core hovered the katana for the left hand, and the core
// rarely hovers a blade the other hand already holds. The katana in the left hand and the
// tanto in either had no second hand at all.
//
// The mechanic here, one rule whichever hand holds it first:
//   - each weapon declares its handle span (HandleSpan: the grippable length behind the guard,
//     along its own Z) and the place of the main hand on it;
//   - the OTHER hand's grip going down with its palm within kJoinReach of the span joins it as
//     the support hand, at its own spot on the handle (SupportSpot: where its palm is, kept a
//     fist from the main hand; a short handle lets the support hand hang over the pommel end by
//     up to kOverhang, so two hands fit even on the tanto);
//   - it stays while the weapon is in the main hand and as the first hand does (SecondGrip.h,
//     2026-12-18: its grip debounced, the player's hands pulled apart; before, the grip up for
//     one image or the palm kTwoLetGo from its spot let go); it glides on in kTake and off in
//     kLeave, so letting go (either hand) goes back to one hand smoothly;
//   - the main hand alone places and turns the weapon; the support hand is posed on the handle
//     and never steers it (GripRoles below; the owner, 2026-12-01: "the left hand must NEVER
//     steer the blade, only make it lighter");
//   - the weight is NativeWeight.h's both-hands share (WeightFor's `both` = weight()).
//
// Grip roles (GripRoles; the owner, bout 229: "Two-handing is back, but it has the original
// bug"): the FIRST hand to grip a weapon is its REAL grip, and owns it: its place, its turn, the
// swing, its forward or reverse grip, the sheathe, the drop and the throw. The SECOND is a FAKE
// grip: that hand is only posed on the handle, and never takes it, re-grips it, snaps its grip,
// force pulls, drops it, or moves it to its own hand. By grip order, never by left or right,
// and decided again each time the weapon is equipped. The roles reset when either hand lets go;
// when the real hand lets go while the fake one still grips, the fake one becomes the real
// grip, the weapon staying where it is (HandOver).
//
// The original bug, both halves: the support hand turned the main hand toward itself
// (AimMain), so the second grip steered the weapon; and the other hand's grip pressed at a held
// weapon's handle took it over (DualWield.h PassTo: the weapon jumped to the second hand,
// its grip decided again), so with the left hand first the right could never be the second.

#include <cmath>
#include <cstdint>

#include "game/SecondGrip.h"

namespace tsv::weapon {

struct HandleSpan {
    float from = 0.0f;  // cm along the weapon's Z: the pommel end of the grip
    float to = 0.0f;    // the guard end
};

inline constexpr float kFist = 8.0f;        // cm of handle a fist takes
// A support fist may cup the main one (its middle kSpread from the main hand's, not a whole
// fist) and hang past the pommel end by kOverhang: that is how two hands hold a tanto.
inline constexpr float kSpread = 0.6f * kFist;
inline constexpr float kOverhang = 6.0f;
inline constexpr float kJoinReach = 12.0f;  // cm from the palm to the handle to join
inline constexpr float kTwoLetGo = 40.0f;   // cm from its spot: it lets go
inline constexpr float kTwoTake = 0.15f;    // s to glide on
inline constexpr float kTwoLeave = 0.25f;   // and off
inline constexpr float kMostAim = 1.2f;     // rad the support hand may turn the weapon

// Where a support hand may hold, nearest to `want` (cm along Z), with the main hand's fist at
// `main`: within [from - kOverhang, to], at least kSpread from the main hand's middle. NAN when
// there is no room (a handle shorter than that).
inline float SupportSpot(const HandleSpan& span, float main, float want) {
    if (!std::isfinite(span.from) || !std::isfinite(span.to) || !(span.to > span.from) ||
        !std::isfinite(main) || !std::isfinite(want)) {
        return NAN;
    }
    const float low = span.from - kOverhang + 0.5f * kFist;  // the support fist's middle
    const float high = span.to - 0.5f * kFist;
    float best = NAN, bestOff = 1.0e9f;
    // Below the main hand, and above it.
    const float ranges[2][2] = {{low, main - kSpread}, {main + kSpread, high}};
    for (const auto& r : ranges) {
        if (r[0] > r[1]) {
            continue;
        }
        const float at = std::fmax(r[0], std::fmin(r[1], want));
        const float off = std::fabs(at - want);
        if (off < bestOff) {
            bestOff = off;
            best = at;
        }
    }
    return best;
}

// Whether the hands fit on this handle at all.
inline bool HandsFit(const HandleSpan& span, float main) {
    return std::isfinite(SupportSpot(span, main, main));
}

// --- Two hands on a short handle: interlocked --------------------------------------------------
// The owner, bout 230: "with both hands on the short tanto handle, use the same grip on both
// hands and offset the fingers so they interlock." A handle with no room for a second fist on
// it (only hanging off its pommel end: the tanto's) is held by both hands at ONE place, in the
// real hand's grip (forward or reverse), each hand's fingers between the other's: along the
// handle the fingers repeat every kFingerPitch, so one hand's at a sine phase and the other's at
// a cosine phase (a quarter of the two-finger cycle) is half a finger pitch apart: the second
// hand sits kInterlockShift toward the pommel (FingerPose.h InterlockBend bends them to match).
inline constexpr float kFingerPitch = 2.0f;                     // cm from one finger to the next
inline constexpr float kInterlockShift = 0.5f * kFingerPitch;   // the quarter cycle, in cm

// Whether two fists only fit on this handle with the second hanging off its pommel end: then
// the hands interlock instead. `main`: the main hand's fist's middle (cm along Z).
inline bool Interlocks(const HandleSpan& span, float main) {
    if (!std::isfinite(span.from) || !std::isfinite(span.to) || !(span.to > span.from) ||
        !std::isfinite(main)) {
        return false;
    }
    const float low = span.from + 0.5f * kFist;  // a whole fist on the handle
    const float high = span.to - 0.5f * kFist;
    return low > main - kSpread && main + kSpread > high;
}

// Where the second hand's fist's middle goes when they interlock: on the main hand's, half a
// finger pitch toward the pommel.
inline float InterlockSpot(float main) { return main - kInterlockShift; }

// How far a palm (in the weapon's frame, cm) is from the handle's line within the span.
inline float FromHandle(const HandleSpan& span, const float palm[3]) {
    const float z = std::fmax(span.from - kOverhang, std::fmin(span.to, palm[2]));
    return std::hypot(palm[0], palm[1], palm[2] - z);
}

// The frame the hands are measured on and posed on: the weapon as SHOWN in the hand (`shown`,
// when `fresh`), never where it would be along its scabbard. Bout 232 (the owner: "I still
// can't two-hand the katana if I pick it up with my left hand first and then grab it with my
// right hand second"): the katana's was NativeDraw's sword place along the scabbard's curve, tens
// of centimetres from the hand that held it, so a second hand on the shown handle was never
// within kJoinReach of it (the right-main katana never asked: HiltAnchor.h LeftHold has it).
// False: not known this image (no two hands then).
inline bool ShownFrame(bool fresh, const float shown[16], float out[16]) {
    if (!fresh || !shown) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(shown[i])) {
            return false;
        }
        out[i] = shown[i];
    }
    return true;
}

enum class TwoEvent : uint8_t { None, Joined, Left };

struct TwoHandInput {
    bool held = false;        // the weapon is in the main hand
    int main = -1;            // which hand holds it (0 left, 1 right)
    float mainAt = 0.0f;      // cm along its Z where the main hand holds
    bool grip[2] = {};        // each hand's grip is down
    bool free[2] = {};        // each hand holds nothing else
    bool known[2] = {};       // each hand is tracked
    float palm[2][3] = {};    // each hand's palm (its controller's grip), in the weapon's frame
    float dt = 0.0f;
    // With a rule (SecondGrip.h, Update's `rule`): each grip's analog value (under 0: not
    // known), whether the game has the arms now (no join then; a held second hand stays a
    // while), and how the hands being pulled apart is measured: the two palms (a sword's), or
    // the support palm from its spot (`apartFromSpot`: a pole's, whose palms are far apart).
    float gripValue[2] = {-1.0f, -1.0f};
    bool gameArms = false;
    bool apartFromSpot = false;
};

class TwoHand {
public:
    // `why` gets why it left (a literal), for the log. `rule` (SecondGrip.h, 2026-12-18): the
    // second hand stays as the first does (its grip debounced, the player's hands pulled apart,
    // held through a lost hand and the game's arms); null: the rule before (kTwoLetGo from its
    // spot, the grip or a lost hand at once). `tally` (may be null): for the 10 s log.
    TwoEvent Update(const TwoHandInput& in, const HandleSpan& span, const char** why = nullptr,
                    const secondgrip::Config* rule = nullptr, secondgrip::Tally* tally = nullptr) {
        if (rule) {
            return Kept(in, span, why, *rule, tally);
        }
        TwoEvent event = TwoEvent::None;
        const char* reason = "";
        const int other = in.main == 0 ? 1 : in.main == 1 ? 0 : -1;
        bool pressed = false;
        if (other >= 0) {
            pressed = in.grip[other] && !was_[other];
        }
        for (int s = 0; s < 2; ++s) {
            was_[s] = in.grip[s];
        }
        if (hold_) {
            float stay = 1.0e9f;
            if (other == support_ && in.known[support_]) {
                const float* p = in.palm[support_];
                stay = std::hypot(p[0], p[1], p[2] - spot_);
            }
            if (!in.held || in.main != main_) {
                reason = !in.held ? "the main hand let go" : "the weapon changed hands";
            } else if (!in.grip[support_]) {
                reason = "the support hand let go";
            } else if (!in.known[support_]) {
                reason = "the support hand was lost";
            } else if (!(stay <= kTwoLetGo)) {
                reason = "the support hand moved away";
            }
            if (reason[0] != '\0') {
                hold_ = false;
                event = TwoEvent::Left;
            }
        } else if (in.held && other >= 0 && pressed && in.free[other] && in.known[other] &&
                   FromHandle(span, in.palm[other]) <= kJoinReach) {
            const float at = SupportSpot(span, in.mainAt, in.palm[other][2]);
            if (std::isfinite(at)) {
                hold_ = true;
                main_ = in.main;
                support_ = other;
                spot_ = at;
                event = TwoEvent::Joined;
            } else {
                reason = "no room for a second fist";
            }
        }
        if (in.dt >= 0.0f && std::isfinite(in.dt)) {
            time_ = hold_ ? std::fmin(1.0f, time_ + in.dt / kTwoTake)
                          : std::fmax(0.0f, time_ - in.dt / kTwoLeave);
        }
        if (why) {
            *why = reason;
        }
        return event;
    }

    bool hold() const { return hold_; }
    // Why it let go in the last Update (with a rule; Cause::None: it did not), and the number.
    secondgrip::Cause cause() const { return cause_; }
    float number() const { return number_; }
    int main() const { return main_; }
    int support() const { return support_; }
    float spot() const { return spot_; }
    // A weapon that steers with both hands (WeaponDef.steersWithBoth, a pole): the support
    // hand's place along the haft, read again from its palm (SlideSpot). Only while it holds, and
    // only a number.
    void Slide(float spot) {
        if (hold_ && std::isfinite(spot)) {
            spot_ = spot;
        }
    }
    // 0 to 1, eased: the support hand's share (on the handle, the weight, the aim).
    float weight() const {
        const float t = time_;
        return t * t * (3.0f - 2.0f * t);
    }
    void Clear() { *this = TwoHand(); }

private:
    // The join as before; the stay by the rule (SecondGrip.h).
    TwoEvent Kept(const TwoHandInput& in, const HandleSpan& span, const char** why,
                  const secondgrip::Config& rule, secondgrip::Tally* tally) {
        TwoEvent event = TwoEvent::None;
        const char* reason = "";
        cause_ = secondgrip::Cause::None;
        number_ = 0.0f;
        const int other = in.main == 0 ? 1 : in.main == 1 ? 0 : -1;
        bool pressed = false;
        if (other >= 0) {
            pressed = in.grip[other] && !was_[other];
        }
        for (int s = 0; s < 2; ++s) {
            was_[s] = in.grip[s];
        }
        if (hold_) {
            if (!in.held || in.main != main_) {
                reason = !in.held ? "the main hand let go" : "the weapon changed hands";
                cause_ = secondgrip::Cause::Main;
                secondgrip::Keep::Note(cause_, 0.0f, tally);
            } else {
                const bool known = other == support_ && in.known[support_];
                secondgrip::Input s;
                s.dt = in.dt;
                s.grip = in.grip[support_];
                s.value = in.gripValue[support_];
                s.known = known;
                s.gameArms = in.gameArms;
                if (known) {
                    const float* p = in.palm[support_];
                    s.away = std::hypot(p[0], p[1], p[2] - spot_);
                    if (in.apartFromSpot) {
                        s.apart = s.away;
                    } else if (in.known[main_]) {
                        const float* m = in.palm[main_];
                        s.apart = std::hypot(p[0] - m[0], p[1] - m[1], p[2] - m[2]);
                    }
                }
                cause_ = keep_.Update(s, rule, tally);
                number_ = keep_.number();
                if (cause_ != secondgrip::Cause::None) {
                    reason = secondgrip::CauseName(cause_);
                }
            }
            if (reason[0] != '\0') {
                hold_ = false;
                event = TwoEvent::Left;
            }
        } else if (in.held && !in.gameArms && other >= 0 && pressed && in.free[other] && in.known[other] &&
                   FromHandle(span, in.palm[other]) <= kJoinReach) {
            const float at = SupportSpot(span, in.mainAt, in.palm[other][2]);
            if (std::isfinite(at)) {
                hold_ = true;
                main_ = in.main;
                support_ = other;
                spot_ = at;
                event = TwoEvent::Joined;
                keep_.Start();
                if (tally) ++tally->taken;
            } else {
                reason = "no room for a second fist";
            }
        }
        if (in.dt >= 0.0f && std::isfinite(in.dt)) {
            time_ = hold_ ? std::fmin(1.0f, time_ + in.dt / kTwoTake)
                          : std::fmax(0.0f, time_ - in.dt / kTwoLeave);
        }
        if (why) {
            *why = reason;
        }
        return event;
    }

    secondgrip::Keep keep_;
    secondgrip::Cause cause_ = secondgrip::Cause::None;
    float number_ = 0.0f;
    bool was_[2] = {true, true};  // a grip that is already down joins nothing
    bool hold_ = false;
    int main_ = -1;
    int support_ = -1;
    float spot_ = 0.0f;
    float time_ = 0.0f;
};

// --- Grip roles: the first hand real, the second fake ----------------------------------------

// What a hand may do with a weapon.
enum class Act : uint8_t {
    Take,      // take it into this hand (from its sheath, the ground, a toss, the other hand)
    Grip,      // decide or snap its grip (forward or reverse), re-grip it
    Steer,     // place or turn it (the swing)
    Pull,      // force pull (this hand is busy while it holds the weapon either way)
    Drop,      // let it fall or throw it by letting go
    Sheathe,   // put it away
    Reparent,  // move it to this hand's joint
    Pose,      // be posed on its handle
};

inline const char* ActName(Act a) {
    switch (a) {
        case Act::Take: return "take";
        case Act::Grip: return "grip";
        case Act::Steer: return "steer";
        case Act::Pull: return "pull";
        case Act::Drop: return "drop";
        case Act::Sheathe: return "sheathe";
        case Act::Reparent: return "reparent";
        case Act::Pose: return "pose";
    }
    return "?";
}

enum class RoleEvent : uint8_t {
    None,
    Equipped,    // a hand took it: that hand is the real grip
    FakeOn,      // the other hand came onto its handle: the fake grip
    FakeOff,     // the fake hand let go
    HandedOver,  // the real hand let go while the fake held on: the fake one is the real grip now
    Unequipped,  // no hand holds it
};

class GripRoles {
public:
    GripRoles() = default;
    // The roles as they are now: `real` holds the weapon (-1: no hand), `fake` is the second
    // hand on its handle (-1: none; never the real hand).
    static GripRoles Of(int real, int fake) {
        GripRoles r;
        r.real_ = real == 0 || real == 1 ? real : -1;
        r.fake_ = r.real_ >= 0 && (fake == 0 || fake == 1) && fake != r.real_ ? fake : -1;
        return r;
    }

    // Each image: `holder` the hand the weapon system has it in (-1 none), `second` the hand
    // posed on its handle as the second grip (-1 none). A second hand that is the holder, or with
    // no holder, is no fake grip.
    RoleEvent Update(int holder, int second) {
        const GripRoles next = Of(holder, second);
        RoleEvent e = RoleEvent::None;
        if (next.real_ != real_) {
            e = next.real_ < 0                           ? RoleEvent::Unequipped
                : real_ >= 0 && fake_ == next.real_      ? RoleEvent::HandedOver
                                                         : RoleEvent::Equipped;
        } else if (next.fake_ != fake_) {
            e = next.fake_ >= 0 ? RoleEvent::FakeOn : RoleEvent::FakeOff;
        }
        from_ = real_;
        *this = GripRoles{next.real_, next.fake_, from_};
        return e;
    }

    int real() const { return real_; }
    int fake() const { return fake_; }
    int from() const { return from_; }  // the real hand before the last Update
    bool held() const { return real_ >= 0; }

    // Whether `hand` may do `act` with this weapon. Loose or put away, any hand may take or
    // pull it. Held, only the real hand owns it; the other hand may only be posed on its handle
    // (the fake grip), and nothing else: no take, re-grip, snap, steer, pull, drop or move.
    bool Allows(int hand, Act act) const {
        if (hand != 0 && hand != 1) {
            return false;
        }
        if (real_ < 0) {
            return act == Act::Take || act == Act::Pull;
        }
        if (hand == real_) {
            return act != Act::Take && act != Act::Pull && act != Act::Pose;
        }
        return act == Act::Pose && (fake_ < 0 || fake_ == hand);
    }

    // The real hand's grip went up while the fake one's is still down: the fake hand, which
    // becomes the real grip (the caller moves the weapon to it where it is, its grip read from
    // how that hand already sits on the handle). -1: no hand-over (no fake grip, the real grip
    // still down, or the fake let go too: it falls).
    int HandOver(bool realGrip, bool fakeGrip) const {
        return real_ >= 0 && fake_ >= 0 && !realGrip && fakeGrip ? fake_ : -1;
    }

private:
    GripRoles(int real, int fake, int from) : real_(real), fake_(fake), from_(from) {}

    int real_ = -1;
    int fake_ = -1;
    int from_ = -1;
};

inline const char* RoleEventName(RoleEvent e) {
    switch (e) {
        case RoleEvent::None: return "none";
        case RoleEvent::Equipped: return "equipped";
        case RoleEvent::FakeOn: return "a fake grip on";
        case RoleEvent::FakeOff: return "the fake grip off";
        case RoleEvent::HandedOver: return "handed over";
        case RoleEvent::Unequipped: return "unequipped";
    }
    return "?";
}

// The weapon's direction from both hands: its Z runs from the main hand's place to the support
// hand's, (support - main) / (supportAt - mainAt). `main` and `support` are the two palms (one
// space), `mainAt` and `supportAt` where they hold along its Z. False when they are on each
// other or the spots are.
inline bool BothHandsAxis(const float main[3], const float support[3], float mainAt, float supportAt,
                          float out[3]) {
    const float along = supportAt - mainAt;
    if (!(std::fabs(along) > 1.0f)) {
        return false;
    }
    float d[3];
    for (int k = 0; k < 3; ++k) {
        d[k] = (support[k] - main[k]) / along;
    }
    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(l > 1.0e-3f) || !std::isfinite(l)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = d[k] / l;
    }
    return true;
}

// --- Poles: the line through both palms (docs/MORE-WEAPONS.md section 3, P1) -------------------
// For a sword the second hand never steers (GripRoles). A spear's line IS the line through both
// hands: held at one hand with the other only posed on it, a 2.6 m pole would swing round the main
// wrist. A def with `steersWithBoth` (Weapon.h) is instead held like this while two hands are on:
//   - its Z runs from the rear palm to the front palm (whichever is the real grip);
//   - its roll is the REAL hand's (the one-hand frame's X, made square to the new Z), so turning
//     the main wrist turns a halberd's blade;
//   - the real hand's fingers' middle stays where it holds (`mainAt` along its Z), so the real
//     hand still owns its place;
//   - the support hand's place along the haft is read again each image from how far its palm is
//     from the real one (SlideSpot): a thrust slides the haft through the front hand.
// Roles are unchanged: the real hand still owns the take, the drop and the throw.

// The support hand's place along the haft from the palms' distance (`apart`, cm), on the side of
// the main hand it joined on (`spotWas`): within [from - kOverhang, to] as SupportSpot, and at
// least kSpread from the main hand. NAN when not a number.
inline float SlideSpot(const HandleSpan& span, float mainAt, float spotWas, float apart) {
    if (!std::isfinite(mainAt) || !std::isfinite(spotWas) || !std::isfinite(apart) ||
        !std::isfinite(span.from) || !std::isfinite(span.to) || !(span.to > span.from)) {
        return NAN;
    }
    const float low = span.from - kOverhang + 0.5f * kFist;
    const float high = span.to - 0.5f * kFist;
    const float d = std::fmax(kSpread, std::fabs(apart));
    if (spotWas >= mainAt) {
        return std::fmax(mainAt + kSpread, std::fmin(high, mainAt + d));
    }
    return std::fmin(mainAt - kSpread, std::fmax(low, mainAt - d));
}

// The weapon's frame (rows X, Y, Z, place; Jin's model space) with both palms steering it.
// `one`: its frame from the real hand alone (Weapon.h FrameFromHand); `mainAt`: where on its Z
// that hand's fingers' middle is (so it is at one's place + Z * mainAt); `support`: the support
// hand's fingers' middle, same space; `spot`: the support hand's place along its Z (ahead of
// `mainAt` or behind it); `share`: 0 to 1, the support hand's eased share (TwoHand::weight), its
// way eased from the one-hand frame's to the palms'. False (`out` = `one`) when the palms are on
// each other, or anything is not a number.
inline bool BothPalmsFrame(const float one[16], float mainAt, const float support[3], float spot, float share,
                           float out[16]) {
    for (int i = 0; i < 16; ++i) {
        out[i] = one[i];
    }
    if (!std::isfinite(mainAt) || !std::isfinite(spot) || !std::isfinite(share) || !(share > 0.0f) ||
        !(std::fabs(spot - mainAt) > 1.0f)) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(one[i])) {
            return false;
        }
    }
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(support[k])) {
            return false;
        }
    }
    const float zOne[3] = {one[8], one[9], one[10]};
    float palm[3];
    for (int k = 0; k < 3; ++k) {
        palm[k] = one[12 + k] + zOne[k] * mainAt;
    }
    // From the real palm toward the support palm is +Z when the support hand is ahead of it.
    float two[3];
    if (!BothHandsAxis(palm, support, mainAt, spot, two)) {
        return false;
    }
    const float t = std::fmin(1.0f, share);
    float z[3];
    for (int k = 0; k < 3; ++k) {
        z[k] = zOne[k] * (1.0f - t) + two[k] * t;
    }
    float zl = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (!(zl > 1.0e-3f)) {  // the two ways opposite, half way: the palms' way
        for (int k = 0; k < 3; ++k) {
            z[k] = two[k];
        }
        zl = 1.0f;
    }
    for (int k = 0; k < 3; ++k) {
        z[k] /= zl;
    }
    // The real hand's roll: its X made square to the new Z (its Y if X lies along it).
    float x[3] = {one[0], one[1], one[2]};
    float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    if (std::fabs(along) > 0.95f) {
        x[0] = one[4];
        x[1] = one[5];
        x[2] = one[6];
        along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    }
    for (int k = 0; k < 3; ++k) {
        x[k] -= z[k] * along;
    }
    const float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    if (!(xl > 1.0e-4f)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        x[k] /= xl;
    }
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = palm[k] - z[k] * mainAt;  // the real hand's fingers stay where they hold
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return true;
}

// Turns `v` about the unit `axis` by `angle` (Rodrigues).
inline void TurnAbout(const float axis[3], float angle, float v[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    const float d = axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2];
    const float x[3] = {axis[1] * v[2] - axis[2] * v[1], axis[2] * v[0] - axis[0] * v[2],
                        axis[0] * v[1] - axis[1] * v[0]};
    for (int k = 0; k < 3; ++k) {
        v[k] = v[k] * c + x[k] * s + axis[k] * d * (1.0f - c);
    }
}

// --- The second hand's turn round the handle ---------------------------------------------------
// Left-hand mode (bout 230, captures/LEFT-HAND-MODE-RESEARCH-2026-12-08.md): the fake grip is
// posed in that hand's own two-hand grip on the handle, and turned round the handle (the
// handle's +Z) to follow the player's own hand, as the verified left second hand on the katana
// is (HiltAnchor.h LeftTurnFor): otherwise the arm twists to reach one fixed grip whatever the
// player's hand does. For any hand and any handle.

inline constexpr float kTurnEase = 0.06f;  // s to turn with the player (hilt::LeftHold kTurn)

// How far (rad, about +Z) to turn a hand posed on a handle so that it lies as much like the
// player's as it can: `ownFingers`, `ownThumb` the posed hand's ways, `realFingers`,
// `realThumb` the player's, all in the handle's space (only X and Y count). A hand that points
// along the handle says nothing about it: `last` is kept (0 if it is not a number).
inline float HandleTurn(const float ownFingers[3], const float ownThumb[3],
                        const float realFingers[3], const float realThumb[3], float last) {
    const float keep = std::isfinite(last) ? last : 0.0f;
    const float* const own[2] = {ownFingers, ownThumb};
    const float* const real[2] = {realFingers, realThumb};
    float c = 0.0f, s = 0.0f;
    for (int i = 0; i < 2; ++i) {
        c += own[i][0] * real[i][0] + own[i][1] * real[i][1];
        s += own[i][0] * real[i][1] - own[i][1] * real[i][0];
    }
    if (!std::isfinite(c) || !std::isfinite(s)) {
        return keep;
    }
    return std::hypot(c, s) > 0.25f ? std::atan2(s, c) : keep;
}

// Eases a turn `now` toward `want` the short way round, over kTurnEase. `snap`: at once (the
// hand just came onto the handle).
inline float EaseTurn(float now, float want, float dt, bool snap) {
    if (!std::isfinite(want)) {
        return std::isfinite(now) ? now : 0.0f;
    }
    if (snap || !std::isfinite(now)) {
        return std::remainder(want, 6.2831853f);
    }
    const float by = std::remainder(want - now, 6.2831853f);
    const float share = dt > 0.0f && std::isfinite(dt) ? 1.0f - std::exp(-dt / kTurnEase) : 0.0f;
    return std::remainder(now + by * share, 6.2831853f);
}

// The main hand's turn that points the weapon's Z (`now`, unit) along `want` (unit), by
// `share` (0 to 1) and at most kMostAim: `axis` and `angle` to apply to the main hand (its
// fingers and thumb). False when no turn is needed or it cannot be found. Not applied to a
// support hand: a fake grip never steers (GripRoles, bout 229).
inline bool AimMain(const float now[3], const float want[3], float share, float axis[3],
                    float* angle) {
    const float c = now[0] * want[0] + now[1] * want[1] + now[2] * want[2];
    float x[3] = {now[1] * want[2] - now[2] * want[1], now[2] * want[0] - now[0] * want[2],
                  now[0] * want[1] - now[1] * want[0]};
    const float s = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    if (!(s > 1.0e-5f) || !std::isfinite(c) || !(share > 0.0f)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        axis[k] = x[k] / s;
    }
    const float full = std::atan2(s, c);
    *angle = std::fmin(kMostAim, full) * std::fmin(1.0f, share);
    return true;
}

}  // namespace tsv::weapon
