#pragma once

// The katana's scabbard and the tanto's sheath as physical things, and as weapons. No game or
// Windows code here, so it can be tested on its own (scabbard_selftest).
//
// The owner, bout 169: "The katana and the scabbard don't have physical colliders for each
// other. They don't interact, and they should." And: "We also need to be able to grab the
// tanto's scabbard, and it needs the same functionality, all physical, where everything can
// bump into each other." Then: a held scabbard is also a WEAPON, the way the tanto blocks and
// hits: it blocks (BlockHit.cpp), and a scabbard that hits an enemy does small blunt damage
// (RealHit.cpp), more for a poke along its axis; never a finisher, no cuts.
//
// What is here:
//   - capsules round the katana's scabbard (two, along its curve) and the tanto's sheath (one),
//     and round a blade that lies or hangs somewhere else, for SwordBody.h's stop: the drawn
//     blade stops at them as it stops at Jin's body (docs/SWORD-BODY.md);
//   - the clean exception: a blade lined up with ITS OWN sheath's mouth, its tip in the path
//     in, goes in (MouthOpen), so that sheathing is never blocked;
//   - which thing a left grip takes: the katana's scabbard, the tanto's sheath, the bow or a
//     gadget (ChooseLeft, GrabChoice.h's scorer);
//   - the tanto's sheath in either hand (SheathHold): it moves with the hand; let go near its
//     place on the belt it goes back there, far from it it falls, and it is taken (and force
//     pulled) from the ground again (the owner, 2026-12-06);
//   - scabbard.txt, and the blunt hits' damage (Amount, IsPoke, Swing).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/GrabChoice.h"
#include "game/NativeDraw.h"
#include "game/NativeDrop.h"
#include "game/NativeSword.h"
#include "game/SwordBody.h"

namespace tsv::scabbard {

enum class Kind { Katana, Tanto };  // whose sheath

inline const char* KindName(Kind k) {
    return k == Kind::Tanto ? "the tanto's sheath" : "the katana's scabbard";
}

// --- scabbard.txt ----------------------------------------------------------------------
// On by default (no file is the default). Words on any line, a number after some of them; a
// number out of its range keeps the default.
//   off           a held scabbard is no weapon (no blocks, no hits); it still stops the blade
//   noblock       it does not block
//   nohits        it does not hit
//   blunt <x>     the katana's scabbard's hit, of the katana's damage (0 to 2; 0.15)
//   sheath <x>    the tanto's sheath's hit, of the katana's damage (0 to 2; 0.08)
//   poke <x>      the katana's scabbard's poke along its axis (0 to 2; 0.3); the tanto's
//                 sheath pokes at the same share of its own (poke * sheath / blunt's defaults)
//   speed <cm/s>  how fast it must move to hit (100 to 1500; 250)
inline constexpr float kBluntDefault = 0.15f;
inline constexpr float kSheathDefault = 0.08f;
inline constexpr float kPokeDefault = 0.3f;
inline constexpr float kSpeedDefault = 250.0f;
inline constexpr float kTantoPoke = kSheathDefault / kBluntDefault;  // of `poke`

struct Config {
    bool on = true;
    bool block = true;
    bool hits = true;
    float blunt = kBluntDefault;
    float sheath = kSheathDefault;
    float poke = kPokeDefault;
    float speed = kSpeedDefault;
};

inline Config Parse(const std::string& text) {
    Config c;
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
        }
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") {
            c.on = false;
        } else if (w == "noblock") {
            c.block = false;
        } else if (w == "nohits") {
            c.hits = false;
        } else if (w == "blunt") {
            number(i + 1, 0.0f, 2.0f, &c.blunt);
        } else if (w == "sheath") {
            number(i + 1, 0.0f, 2.0f, &c.sheath);
        } else if (w == "poke") {
            number(i + 1, 0.0f, 2.0f, &c.poke);
        } else if (w == "speed") {
            number(i + 1, 100.0f, 1500.0f, &c.speed);
        }
    }
    return c;
}

inline bool Blocks(const Config& c) { return c.on && c.block; }
inline bool Hits(const Config& c) { return c.on && c.hits; }

// --- Blunt hits ---------------------------------------------------------------------------
inline constexpr float kPokeShare = 0.8f;  // of its speed along its axis, toward its far end

// A poke: it moves along its own axis, its far end (`to`) first. `from` is the end in the hand.
inline bool IsPoke(const float velocity[3], const float from[3], const float to[3]) {
    float axis[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    const float speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] +
                                  velocity[2] * velocity[2]);
    if (!(length > 1.0f) || !(speed > 1.0f)) {
        return false;
    }
    const float along =
        (velocity[0] * axis[0] + velocity[1] * axis[1] + velocity[2] * axis[2]) / length;
    return along >= kPokeShare * speed;
}

// Of the katana's damage.
inline float Share(Kind k, bool poke, const Config& c) {
    if (k == Kind::Katana) {
        return poke ? c.poke : c.blunt;
    }
    return poke ? c.poke * kTantoPoke : c.sheath;
}

// What a blunt hit does, from what the katana's hit would (`plain`).
inline float Amount(float plain, Kind k, bool poke, const Config& c) {
    const float a = plain * Share(k, poke, c);
    return std::isfinite(a) && a > 0.0f ? a : 0.0f;
}

// One swing of a held scabbard: fast enough to hit, and each enemy hit once in it. It ends
// when it slows to half the speed that hits.
class Swing {
public:
    static constexpr int kMost = 4;

    // `fastest`: the fastest of its places in this image (cm/s).
    void Update(float fastest, const Config& c) {
        fast_ = std::isfinite(fastest) && fastest >= c.speed;
        if (!(std::isfinite(fastest) && fastest >= 0.5f * c.speed)) {
            if (count_ > 0) {
                ++number_;
            }
            count_ = 0;
        }
    }
    bool fast() const { return fast_; }
    unsigned number() const { return number_; }
    bool May(uint64_t target) const {
        if (!fast_ || target == 0) {
            return false;
        }
        for (int i = 0; i < count_; ++i) {
            if (hit_[i] == target) {
                return false;
            }
        }
        return count_ < kMost;
    }
    void Hit(uint64_t target) {
        if (count_ < kMost) {
            hit_[count_++] = target;
        }
    }

private:
    bool fast_ = false;
    int count_ = 0;
    uint64_t hit_[kMost] = {};
    unsigned number_ = 0;
};

// --- Colliders (Jin's model space, cm) -------------------------------------------------------
// The katana's scabbard: joint 592's frame (its mouth at 0, +Z toward its end; NativeDraw.h),
// the dropped scabbard's body (NativeDrop.h kScabbardBody) to 88.5, along the blade's curve.
inline constexpr float kKatanaFrom = 2.0f;
inline constexpr float kKatanaTo = 88.5f;
inline constexpr float kKatanaRadius = 2.6f;
// The tanto's sheath: where the tanto rests (Tanto.h: its mouth at the guard, 0, the blade
// along +Z to its tip), to a little past its tip.
inline constexpr float kTantoMore = 2.0f;
inline constexpr float kTantoRadius = 2.0f;
inline constexpr int kKatanaPieces = 2;

inline void KatanaCapsules(const float frame[16], float curve, float level,
                           swordbody::Capsule out[kKatanaPieces]) {
    float at[kKatanaPieces + 1][3];
    for (int i = 0; i <= kKatanaPieces; ++i) {
        const float z = kKatanaFrom + (kKatanaTo - kKatanaFrom) * static_cast<float>(i) /
                                          static_cast<float>(kKatanaPieces);
        const float local[3] = {0.0f, nativedraw::CurveY(z, curve, level), z};
        nativedraw::ToModel(local, frame, at[i]);
    }
    for (int i = 0; i < kKatanaPieces; ++i) {
        swordbody::Set(at[i], at[i + 1], kKatanaRadius, &out[i]);
    }
}

inline void TantoCapsule(const float frame[16], float length, swordbody::Capsule* out) {
    const float a[3] = {0.0f, 0.0f, 0.0f}, b[3] = {0.0f, 0.0f, length + kTantoMore};
    float from[3], to[3];
    nativedraw::ToModel(a, frame, from);
    nativedraw::ToModel(b, frame, to);
    swordbody::Set(from, to, kTantoRadius, out);
}

// A blade somewhere else (lying where it fell, say): straight, from its guard to its tip.
inline void BladeCapsule(const float frame[16], float guard, float tip, float radius,
                         swordbody::Capsule* out) {
    const float a[3] = {0.0f, 0.0f, guard}, b[3] = {0.0f, 0.0f, tip};
    float from[3], to[3];
    nativedraw::ToModel(a, frame, from);
    nativedraw::ToModel(b, frame, to);
    swordbody::Set(from, to, radius, out);
}

// --- The clean exception: a blade at its own sheath's mouth goes in -----------------------
inline constexpr float kLinedUp = 0.7f;      // cos 45 degrees from the sheath's axis
inline constexpr float kMouthRoom = 4.0f;    // cm round the sheath, past its own radius
inline constexpr float kMouthBefore = 12.0f; // cm in front of the mouth

// `blade` is the drawn blade's frame (its +Z to the tip), `tip` its tip there; `sheath` its
// OWN sheath's frame (the mouth at 0, +Z inside), `length` how deep, `radius` how thick,
// `curve` and `level` its curve (nativedraw::CurveY; 0 straight).
inline bool MouthOpen(const float blade[16], const float tip[3], const float sheath[16],
                      float length, float radius, float curve = 0.0f,
                      float level = nativedraw::kLevel) {
    if (!nativesword::Rigid(blade) || !nativesword::Rigid(sheath)) {
        return false;
    }
    const float lined = blade[8] * sheath[8] + blade[9] * sheath[9] + blade[10] * sheath[10];
    if (!(lined >= kLinedUp)) {
        return false;
    }
    float at[3], local[3];
    nativedraw::ToModel(tip, blade, at);
    if (!nativedraw::ToLocal(at, sheath, local)) {
        return false;
    }
    const float y = local[1] - nativedraw::CurveY(local[2], curve, level);
    return std::hypot(local[0], y) <= radius + kMouthRoom && local[2] >= -kMouthBefore &&
           local[2] <= length + 4.0f;
}

// --- Which thing a left grip takes ----------------------------------------------------------
// The owner's order: the katana's scabbard, the tanto's sheath, the bow, the gadgets. By
// GrabChoice.h's scorer, with no way of the palm for any of them (the scabbard at his left hip
// and the sheath at his front right are far apart: nearness decides, the order breaks a tie).
enum class LeftPick { None = -1, Scabbard = 0, Sheath = 1, Bow = 2, Gadget = 3 };

inline const char* LeftName(LeftPick p) {
    switch (p) {
        case LeftPick::Scabbard: return "the katana's scabbard";
        case LeftPick::Sheath: return "the tanto's sheath";
        case LeftPick::Bow: return "the bow";
        case LeftPick::Gadget: return "a gadget";
        default: return "nothing";
    }
}

inline constexpr float kSheathReach = 14.0f;  // cm from the sheath's middle to the left wrist

struct LeftReach {
    // cm from the left wrist (-1 not known), its reach, and whether it may be taken now.
    float scabbard = -1.0f, scabbardReach = nativedraw::kReach[0];
    bool scabbardFree = false;
    float sheath = -1.0f, sheathReach = kSheathReach;
    bool sheathFree = false;
    float bow = -1.0f, bowReach = 0.0f;
    bool bowFree = false;
    float gadget = -1.0f, gadgetReach = 0.0f;
    bool gadgetFree = false;
    grab::Hand hand;
    grab::Weights weights;
};

inline LeftPick ChooseLeft(const LeftReach& r, grab::Result* result = nullptr) {
    grab::Candidate c[4];
    const float distance[4] = {r.scabbard, r.sheath, r.bow, r.gadget};
    const float reach[4] = {r.scabbardReach, r.sheathReach, r.bowReach, r.gadgetReach};
    const bool free[4] = {r.scabbardFree, r.sheathFree, r.bowFree, r.gadgetFree};
    for (int i = 0; i < 4; ++i) {
        c[i].id = i;
        c[i].available = free[i];
        c[i].distance = distance[i];
        c[i].reach = reach[i];
        c[i].around = reach[i];
        c[i].priority = 1.0f - static_cast<float>(i) / 3.0f;
    }
    const grab::Result chosen = grab::Choose(c, 4, r.hand, r.weights);
    if (result) {
        *result = chosen;
    }
    return static_cast<LeftPick>(chosen.id);
}

// --- The tanto's sheath in a hand, on the ground, and back on the belt ---------------------
// Bout 169: the left hand takes it, it is tethered to kTether, and let go it goes back to the
// belt. The owner, 2026-12-06: "tanto scabbard should also be grippable and droppable". So, as
// the katana's scabbard (NativeDraw.h: let go further than kHip from the hip, it falls):
//   - either hand holds it (`side`, the hand whose grip and place are given);
//   - let go further than `dropFrom` cm from its place on the belt it FALLS (the caller drops it
//     with nativedrop::Fallen, SheathBody, and gives where it lies in `lying`), nearer it goes
//     back on the belt (re-attached) as before; `dropFrom` 0 or less: never, and the tether;
//   - on the ground a grip of either hand takes it again (`pickUp`, the caller's force pull
//     brings it from where it lay): in the hand as it was last held;
//   - `back`: from the ground (or a hand) to the belt at once (a load, fast travel, riding).
inline constexpr float kTether = 45.0f;  // cm from its place on the belt, at most (no drop)
inline constexpr float kReturn = 0.08f;  // s: back to the belt (the katana's scabbard's)
inline constexpr float kGripGlide = nativedraw::kHoldMove;  // s into its grip, as the katana's scabbard

// What falls: from its mouth to a little past the tanto's tip, straight, no point; it
// balances near its middle (a light, even thing). As a rigid body (weapon_physics.txt): 0.15 kg
// and no guard, as the katana's scabbard is a heavier one.
inline nativedrop::Body SheathBody(float length) {
    const float l = std::isfinite(length) && length > 8.0f && length < 60.0f ? length : 26.0f;
    nativedrop::Body b{{-1.0f, l + kTantoMore}, 0.45f * l, false};
    b.curved = false;
    b.mass = 0.15f;
    b.guard = 0.0f;
    return b;
}

class SheathHold {
public:
    struct Input {
        float dt = 0.0f;
        int side = 0;            // the hand `grip` and `hand` are for (0 left, 1 right)
        bool grip = false;       // that hand's grip
        bool take = false;       // that grip went down with the sheath picked (on the belt)
        bool handValid = false;
        float hand[16] = {};     // that hand (Jin's model space)
        bool homeValid = false;
        float home[16] = {};     // where it rests on the belt
        bool away = false;       // let go of it now (riding, a game move, Jin dead)
        float dropFrom = 0.0f;   // cm: let go further from home, it falls (0: never, tethered)
        bool lyingKnown = false;
        float lying[16] = {};    // where it lies on the ground now (Jin's model space)
        bool pickUp = false;     // on the ground: that grip takes it again
        bool back = false;       // on the ground or in a hand: back on the belt now
        // The weapon system's grip (Weapon.h ScabbardInHand, ScabbardDef.h): the sheath in
        // that hand's joint space, as the katana's scabbard is held. Taken, it glides there
        // from where it was taken (kGripGlide); not known: held where it was taken, as before.
        bool gripKnown = false;
        float gripPose[16] = {};
    };
    struct Output {
        bool held = false;
        int side = 0;            // the hand that holds it
        bool moved = false;      // not where it rests: `pose` is where it is
        bool taken = false;
        bool released = false;   // let go, near the belt: it goes back
        bool dropped = false;    // let go far from the belt: it falls from `pose` now
        bool onGround = false;   // it lies (or falls) on the ground
        bool pickedUp = false;   // taken from the ground
        bool home = false;       // back on the belt (this image)
        float pose[16] = {};
        float off = 0.0f;        // cm from where it rests
    };

    Output Update(const Input& in) {
        Output out;
        const float dt = in.dt >= 0.0f && in.dt <= 0.5f ? in.dt : 0.0f;
        if (!in.homeValid || !nativesword::Rigid(in.home)) {
            *this = SheathHold();
            return out;
        }
        constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        if (in.back && (ground_ || held_)) {
            ground_ = held_ = false;
            moved_ = true;  // glides back from where it is
            out.released = true;
        }
        // A hand lost for a moment keeps it where it was: only the grip (or `away`) lets go.
        if (held_ && in.side == side_ && (!in.grip || in.away)) {
            held_ = false;
            const float off = std::hypot(pose_[12] - in.home[12], pose_[13] - in.home[13],
                                         pose_[14] - in.home[14]);
            if (in.dropFrom > 0.0f && off > in.dropFrom && !in.away) {
                ground_ = true;
                out.dropped = true;
            } else {
                out.released = true;
            }
        }
        if (ground_ && in.lyingKnown && nativesword::Rigid(in.lying)) {
            std::memcpy(pose_, in.lying, sizeof(pose_));
        }
        if (ground_ && in.pickUp && in.grip && in.handValid && !in.away &&
            nativesword::Rigid(in.hand)) {
            // In the hand as it was last held (the katana's TakeScabbard); else where the hand
            // is, along its way.
            if (in.gripKnown && nativesword::Rigid(in.gripPose)) {
                std::memcpy(grip_, in.gripPose, sizeof(grip_));  // the pull brings it there
                haveGrip_ = true;
            } else if (!haveGrip_) {
                nativesword::Carry(pose_, in.hand, kIdentity, grip_);
                haveGrip_ = true;
            }
            std::memcpy(gripFrom_, grip_, sizeof(gripFrom_));
            glide_ = 1.0f;
            ground_ = false;
            held_ = true;
            side_ = in.side;
            out.pickedUp = out.taken = true;
        }
        if (!held_ && !ground_ && in.take && in.grip && in.handValid && !in.away &&
            nativesword::Rigid(in.hand)) {
            const float* from = moved_ ? pose_ : in.home;
            if (nativesword::Carry(from, in.hand, kIdentity, grip_)) {
                held_ = true;
                haveGrip_ = true;
                side_ = in.side;
                out.taken = true;
                std::memcpy(gripFrom_, grip_, sizeof(gripFrom_));  // from where it was taken
                glide_ = 0.0f;
            }
        }
        if (held_ && in.side == side_ && in.handValid) {
            if (in.gripKnown && nativesword::Rigid(in.gripPose)) {
                // Into the weapon system's grip, as the katana's scabbard glides into its own.
                glide_ = std::fmin(1.0f, glide_ + dt / kGripGlide);
                if (!nativedraw::Blend(gripFrom_, in.gripPose,
                                       nativedraw::SmoothStep(0.0f, 1.0f, glide_), grip_)) {
                    std::memcpy(grip_, in.gripPose, sizeof(grip_));
                }
            }
            nativedraw::Compose(grip_, in.hand, pose_);
            float d[3] = {pose_[12] - in.home[12], pose_[13] - in.home[13],
                          pose_[14] - in.home[14]};
            const float away = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (!(in.dropFrom > 0.0f) && away > kTether) {
                for (int k = 0; k < 3; ++k) {
                    pose_[12 + k] = in.home[12 + k] + d[k] * kTether / away;
                }
            }
            moved_ = true;
        } else if (ground_ || held_) {
            moved_ = true;
        } else if (moved_) {
            const float share = 1.0f - std::exp(-dt / kReturn);
            if (!nativedraw::Blend(pose_, in.home, share, pose_)) {
                moved_ = false;
            } else {
                const float off = std::hypot(pose_[12] - in.home[12], pose_[13] - in.home[13],
                                             pose_[14] - in.home[14]);
                const float lined = pose_[0] * in.home[0] + pose_[1] * in.home[1] +
                                    pose_[2] * in.home[2] + pose_[8] * in.home[8] +
                                    pose_[9] * in.home[9] + pose_[10] * in.home[10];
                moved_ = !(off < 0.05f && lined > 1.9999f);
            }
            out.home = !moved_;
        }
        out.held = held_;
        out.side = side_;
        out.moved = moved_;
        out.onGround = ground_;
        std::memcpy(out.pose, moved_ ? pose_ : in.home, sizeof(out.pose));
        out.off = std::hypot(out.pose[12] - in.home[12], out.pose[13] - in.home[13],
                             out.pose[14] - in.home[14]);
        return out;
    }

    bool held() const { return held_; }
    int side() const { return side_; }
    bool onGround() const { return ground_; }

private:
    bool held_ = false;
    bool moved_ = false;
    bool ground_ = false;
    bool haveGrip_ = false;
    int side_ = 0;
    float grip_[16] = {};
    float gripFrom_[16] = {};
    float glide_ = 1.0f;
    float pose_[16] = {};
};

// The joint the sheath hangs on, moved so that the sheath is at `pose`: its thing is
// `offset` * the joint (Tanto.h, joint 594), so the joint is the inverse of `offset` * pose;
// here `joint` * inverse(`home`) * `pose`, from the joint as the game posed it.
inline bool MovedJoint(const float joint[16], const float home[16], const float pose[16],
                       float out[16]) {
    return nativesword::Carry(joint, home, pose, out);
}

}  // namespace tsv::scabbard
