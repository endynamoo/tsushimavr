#pragma once

// Keeps the drawn katana's blade out of Jin's own body: his torso, thighs and shins, both
// upper arms and the forearm and palm of the hand that is not on the hilt. No game code here,
// so it can be tested on its own (sword_body_selftest).
//
// It works as BladeTouch.h does for walls (physical_sword.txt), with its planes, its solve
// and its correction: the sword turns round the hand that holds it as well as moving it, and
// the hand is drawn where the stopped sword is held. Only the things it meets differ: here
// they are capsules round Jin's posed joints, in his model space (cm), so that his walking
// and turning do not move them, only his own limbs do.
//
// Each place along the blade (from the guard to the tip) goes from where it was drawn one
// image ago to where the player's sword has it. The first capsule it meets on the way gives
// a plane through the point of the capsule's surface where it met it, facing out from the
// capsule's axis. So it never goes through to the far side of a thin arm or leg in one fast
// swing, and where a limb moves onto the drawn blade the blade is pushed out the near way.
// Each image's planes are found again from where it was drawn last: it slides along the
// curve of a limb, without jitter. It lets go as soon as the player's sword is out of the
// body and nothing is between it and the drawn one, and glides there.
//
// His ARMOUR (Armour, 2026-12-10): the capsules are his bare body plus how far his armour
// stands out of it, by region (the breastplate, the shoulder guards, the skirt's plates, the
// thigh and shin plates, the bracers), so a blade stops at what is drawn, not inside it.
//
// What it does not stop at: a capsule that the blade is already in when it starts (drawn out
// of the scabbard across his belly, for example) until the player's blade is out of it, and
// anything near the scabbard's path, so that the blade still goes into the scabbard at his
// hip. Held too far from the player's sword (kMost, kMostTurn) it lets the body through.
// When it is on at all is the caller's (not in the game's own moves, nor while sheathing).

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/BladeTouch.h"

namespace tsv::swordbody {

using bladetouch::Correction;
using bladetouch::Distance;
using bladetouch::Dot;
using bladetouch::Plane;

struct Capsule {
    float a[3] = {};
    float b[3] = {};
    float radius = 0.0f;
};

// Jin's body with armour (cm): the torso is wider than it is deep, so two tubes side by
// side, a little to the front of his spine's joints.
inline constexpr float kTorso = 12.5f;
inline constexpr float kTorsoAcross = 5.0f;   // each tube's axis from the middle
inline constexpr float kTorsoForward = 2.0f;  // in front of the spine's joints
inline constexpr float kTorsoBelowHips = 4.0f;
inline constexpr float kThigh = 8.5f;
inline constexpr float kShin = 6.0f;
inline constexpr float kUpperArm = 6.0f;
inline constexpr float kForearm = 5.0f;
inline constexpr float kPalm = 4.0f;
inline constexpr float kPalmAlong = 7.0f;   // the palm's middle from the wrist
inline constexpr float kScabbardRoom = 7.0f;  // round the scabbard's path: never stops there
// His armour's own pieces (the owner, 2026-12-10: "The blades can still go through Jin, but I
// think it's because of his armor"): the shoulder guards along the top of each upper arm, and
// the skirt's plates round each hip down the thigh.
inline constexpr float kShoulderFrom = 3.0f;  // cm along the upper arm from the shoulder joint
inline constexpr float kShoulderTo = 15.0f;
inline constexpr float kSkirtAlong = 0.45f;   // of the thigh, from the hip joint

inline constexpr int kMostCapsules = 24;
inline constexpr int kSamples = 10;  // along the blade
inline constexpr float kFrom = 9.0f;   // the guard, along the sword's Z
inline constexpr float kTo = 85.0f;    // the tip (85.6)
inline constexpr int kMostPlanes = 24;
// The thin things (a scabbard, a sheath, another blade: kBodyParts on) fit between two places
// of the blade (8.4 cm apart on the katana): between each two, this many more for them.
inline constexpr int kBetween = 3;
inline constexpr int kPlaces = kSamples + (kSamples - 1) * kBetween;
inline constexpr float kMost = 40.0f;      // cm of any place from the player's: lets it through
inline constexpr float kMostTurn = 1.2f;   // rad (69 deg): too
inline constexpr float kFade = bladetouch::kFade;
inline constexpr float kJump = 60.0f;      // cm of the hand in one image: starts again

// The places along the blade, in the sword's space, how thick it is there, and the hand
// (what it turns round).
struct Shape {
    float local[kSamples][3] = {};
    float radius[kSamples] = {};
    float hand[3] = {};
    // cm of any place from the player's: lets it through (kMost; a weapon longer than the
    // katana's blade, by its length: the same turn moves its tip further).
    float most = kMost;
};

// A straight sword held at `handZ` along it (hilt::Middle). The caller may add the curve.
inline Shape Straight(float handZ) {
    Shape shape;
    for (int i = 0; i < kSamples; ++i) {
        shape.local[i][2] = kFrom + (kTo - kFrom) * static_cast<float>(i) / (kSamples - 1);
        shape.radius[i] = i == 0 ? 3.0f : i == kSamples - 1 ? 0.8f : 1.2f;
    }
    shape.hand[2] = handZ;
    return shape;
}

// The point of a capsule's axis nearest to `p`.
inline void Nearest(const float p[3], const Capsule& c, float out[3]) {
    const float ab[3] = {c.b[0] - c.a[0], c.b[1] - c.a[1], c.b[2] - c.a[2]};
    const float ap[3] = {p[0] - c.a[0], p[1] - c.a[1], p[2] - c.a[2]};
    const float length = Dot(ab, ab);
    float t = length > 1.0e-8f ? Dot(ap, ab) / length : 0.0f;
    t = std::fmax(0.0f, std::fmin(1.0f, t));
    for (int k = 0; k < 3; ++k) {
        out[k] = c.a[k] + ab[k] * t;
    }
}

// How far `p` is from the capsule's axis.
inline float FromAxis(const float p[3], const Capsule& c) {
    float q[3];
    Nearest(p, c, q);
    return Distance(p, q);
}

inline bool Inside(const float p[3], const Capsule& c, float more) {
    return FromAxis(p, c) < c.radius + more;
}

// Any way at right angles to the capsule's axis.
inline void Across(const Capsule& c, float out[3]) {
    const float ab[3] = {c.b[0] - c.a[0], c.b[1] - c.a[1], c.b[2] - c.a[2]};
    const float other[3] = {std::fabs(ab[0]) < std::fabs(ab[1]) ? 1.0f : 0.0f,
                            std::fabs(ab[0]) < std::fabs(ab[1]) ? 0.0f : 1.0f, 0.0f};
    bladetouch::Cross(ab, other, out);
    const float size = std::sqrt(Dot(out, out));
    if (size > 1.0e-6f) {
        for (int k = 0; k < 3; ++k) {
            out[k] /= size;
        }
    } else {
        out[0] = 0.0f;
        out[1] = 0.0f;
        out[2] = 1.0f;
    }
}

// Where a place of the blade (`radius` thick) going from `from` to `to` first meets the
// capsule: the point of its surface there, and the way it faces. Already in it at `from`
// (a limb that moved onto it, or one it rests on), the nearest way out.
inline bool Meet(const float from[3], const float to[3], const Capsule& c, float radius,
                 float at[3], float out[3]) {
    const float reach = c.radius + radius;
    float q[3], hit[3];
    Nearest(from, c, q);
    if (Distance(from, q) < reach) {
        std::memcpy(hit, from, sizeof(hit));
    } else {
        const float length = Distance(from, to);
        if (!(length > 1.0e-4f)) {
            return false;
        }
        const int steps =
            static_cast<int>(std::fmin(64.0f, std::fmax(1.0f, std::ceil(length / (0.25f * reach)))));
        int found = -1;
        float point[3];
        for (int s = 1; s <= steps && found < 0; ++s) {
            const float t = static_cast<float>(s) / steps;
            for (int k = 0; k < 3; ++k) {
                point[k] = from[k] + (to[k] - from[k]) * t;
            }
            if (Inside(point, c, radius)) {
                found = s;
            }
        }
        if (found < 0) {
            return false;
        }
        float low = static_cast<float>(found - 1) / steps, high = static_cast<float>(found) / steps;
        for (int round = 0; round < 12; ++round) {
            const float mid = 0.5f * (low + high);
            for (int k = 0; k < 3; ++k) {
                point[k] = from[k] + (to[k] - from[k]) * mid;
            }
            if (Inside(point, c, radius)) {
                high = mid;
            } else {
                low = mid;
            }
        }
        for (int k = 0; k < 3; ++k) {
            hit[k] = from[k] + (to[k] - from[k]) * low;
        }
        Nearest(hit, c, q);
    }
    float way[3] = {hit[0] - q[0], hit[1] - q[1], hit[2] - q[2]};
    const float size = std::sqrt(Dot(way, way));
    if (size > 1.0e-3f) {
        for (int k = 0; k < 3; ++k) {
            way[k] /= size;
        }
    } else {
        // On the axis: back the way it came, else any way out.
        float back[3] = {from[0] - to[0], from[1] - to[1], from[2] - to[2]};
        const float b = std::sqrt(Dot(back, back));
        if (b > 1.0e-3f) {
            for (int k = 0; k < 3; ++k) {
                way[k] = back[k] / b;
            }
        } else {
            Across(c, way);
        }
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = way[k];
        at[k] = q[k] + way[k] * c.radius;
    }
    return std::isfinite(at[0] + at[1] + at[2] + out[0] + out[1] + out[2]);
}

// Jin's joints as posed, in his model space. Whatever is not known is left out.
struct Joints {
    bool torso = false;
    float hips[3] = {}, chest[3] = {};
    float forward[3] = {1.0f, 0.0f, 0.0f}, left[3] = {0.0f, 1.0f, 0.0f};
    bool legs = false;
    float leg[2][3][3] = {};  // each side: hip, knee, ankle
    bool upperArm[2] = {};
    float shoulder[2][3] = {}, elbow[2][3] = {};
    bool forearm[2] = {};  // and the palm: not for a hand on the hilt
    float wrist[2][3] = {}, fingers[2][3] = {};
};

// How far his armour stands out of his bare body (cm), by region. The bare capsules above
// are his body; these are added to their radii (the chest's moves the torso's tubes forward,
// where the breastplate is), and the shoulder guards and the skirt are capsules of their own,
// as thick as the upper arm and the thigh plus their pads. With `on` false he is bare: the
// capsules as before (and no shoulder guards or skirt).
// The defaults are generous, from what was measured on him: the gadgets on his chest were
// inside the armour at 14 to 16 cm in front of the chest joint and on it at 19 to 21 (bouts
// 68 and 101, TorsoGadgets.h), so the front is at 2 + 3 + 12.5 + 3 = 20.5 cm; the bracer's
// surface is 6.5 cm from the forearm's line (bouts 116 to 118), so the forearm is 5 + 1.5.
// The shoulder guards, the skirt and the thigh and shin plates are not measured: generous.
enum Region {
    kRegionTorso, kRegionChest, kRegionShoulder, kRegionArm, kRegionForearm, kRegionSkirt,
    kRegionThigh, kRegionShin, kRegions
};

inline const char* RegionName(int r) {
    switch (r) {
        case kRegionTorso: return "torso";
        case kRegionChest: return "chest";
        case kRegionShoulder: return "shoulder";
        case kRegionArm: return "arm";
        case kRegionForearm: return "forearm";
        case kRegionSkirt: return "skirt";
        case kRegionThigh: return "thigh";
        case kRegionShin: return "shin";
        default: return "?";
    }
}

inline constexpr float kMostPad = 30.0f;  // cm: a pad beyond this is not read

struct Armour {
    bool on = true;
    float pad[kRegions] = {3.0f, 3.0f, 5.0f, 1.5f, 1.5f, 5.0f, 2.5f, 1.5f};
    float Pad(int region) const {
        return on && region >= 0 && region < kRegions && std::isfinite(pad[region])
                   ? std::fmax(0.0f, std::fmin(kMostPad, pad[region]))
                   : 0.0f;
    }
    // His bare body: the capsules as they were before the armour.
    static Armour Bare() {
        Armour a;
        a.on = false;
        return a;
    }
};

inline bool Same(const Armour& a, const Armour& b) {
    bool same = a.on == b.on;
    for (int r = 0; r < kRegions; ++r) {
        same = same && a.pad[r] == b.pad[r];
    }
    return same;
}

inline int RegionOf(const char* name) {
    for (int r = 0; r < kRegions; ++r) {
        if (name && std::strcmp(name, RegionName(r)) == 0) {
            return r;
        }
    }
    return -1;
}

// Each part of him has its own place in the list, so that a part keeps it from one image
// to the next. A part that is not known has no radius, and is left out.
enum Part {
    kTorsoLeft, kTorsoRight, kThighLeft, kShinLeft, kThighRight, kShinRight,
    kUpperArmLeft, kForearmLeft, kPalmLeft, kUpperArmRight, kForearmRight, kPalmRight,
    kShoulderLeft, kShoulderRight, kSkirtLeft, kSkirtRight,  // his armour's (Armour)
    kBodyParts,
    // Not his body (Scabbard.h, bout 169): the katana's scabbard in two along its curve, the
    // tanto's sheath, and the other blade where it lies. Build leaves them out; the caller
    // fills them. The scabbard's path (`skip`) never leaves these out: only the caller does,
    // for a blade at its own sheath's mouth (scabbard::MouthOpen).
    kScabbardNear = kBodyParts, kScabbardFar, kSheath, kOtherBlade,
    // More weapons lying in the world (CollisionLayer.h C3, the lying registry): lying enemy
    // weapons, or the katana beside the lying tanto. The caller fills them; empty, they are left out.
    kMoreLying, kMoreLyingLast = kMoreLying + 3, kParts
};
static_assert(kParts == kMostCapsules, "one place for each part");
static_assert(kParts <= 32, "a bit for each part");
inline constexpr int kMoreLyingCount = kMoreLyingLast - kMoreLying + 1;

inline void Set(const float a[3], const float b[3], float radius, Capsule* out) {
    std::memcpy(out->a, a, sizeof(out->a));
    std::memcpy(out->b, b, sizeof(out->b));
    out->radius = radius;
}

// Which part of him a capsule is, for the log ("his left shoulder guard").
inline const char* PartName(int part) {
    switch (part) {
        case kTorsoLeft: return "his chest, left";
        case kTorsoRight: return "his chest, right";
        case kThighLeft: return "his left thigh";
        case kShinLeft: return "his left shin";
        case kThighRight: return "his right thigh";
        case kShinRight: return "his right shin";
        case kUpperArmLeft: return "his left upper arm";
        case kForearmLeft: return "his left forearm";
        case kPalmLeft: return "his left palm";
        case kUpperArmRight: return "his right upper arm";
        case kForearmRight: return "his right forearm";
        case kPalmRight: return "his right palm";
        case kShoulderLeft: return "his left shoulder guard";
        case kShoulderRight: return "his right shoulder guard";
        case kSkirtLeft: return "his armour's skirt, left";
        case kSkirtRight: return "his armour's skirt, right";
        case kScabbardNear: return "the katana's scabbard";
        case kScabbardFar: return "the katana's scabbard's end";
        case kSheath: return "the tanto's sheath";
        case kOtherBlade: return "the other blade";
        case kMoreLying:
        case kMoreLying + 1:
        case kMoreLying + 2:
        case kMoreLyingLast: return "a weapon lying there";
        default: return "?";
    }
}

// The region of the armour a part of him is in, or -1 (the palms, and what is not his body).
inline int RegionOfPart(int part) {
    switch (part) {
        case kTorsoLeft:
        case kTorsoRight: return kRegionTorso;
        case kThighLeft:
        case kThighRight: return kRegionThigh;
        case kShinLeft:
        case kShinRight: return kRegionShin;
        case kUpperArmLeft:
        case kUpperArmRight: return kRegionArm;
        case kForearmLeft:
        case kForearmRight: return kRegionForearm;
        case kShoulderLeft:
        case kShoulderRight: return kRegionShoulder;
        case kSkirtLeft:
        case kSkirtRight: return kRegionSkirt;
        default: return -1;
    }
}

// The capsules of his body, kMostCapsules of them (see Part), with his armour on them.
// Without `armour`: his bare body, as before.
inline void Build(const Joints& j, Capsule out[kMostCapsules], const Armour& armour) {
    for (int c = 0; c < kMostCapsules; ++c) {
        out[c] = Capsule();
    }
    if (j.torso) {
        float up[3] = {j.chest[0] - j.hips[0], j.chest[1] - j.hips[1], j.chest[2] - j.hips[2]};
        const float length = std::sqrt(Dot(up, up));
        if (length > 1.0f) {
            for (int k = 0; k < 3; ++k) {
                up[k] /= length;
            }
            for (int side = 0; side < 2; ++side) {
                const float way = side == 0 ? kTorsoAcross : -kTorsoAcross;
                const float forward = kTorsoForward + armour.Pad(kRegionChest);
                float a[3], b[3];
                for (int k = 0; k < 3; ++k) {
                    const float shift = j.left[k] * way + j.forward[k] * forward;
                    a[k] = j.hips[k] + shift - up[k] * kTorsoBelowHips;
                    b[k] = j.chest[k] + shift;
                }
                Set(a, b, kTorso + armour.Pad(kRegionTorso), &out[kTorsoLeft + side]);
            }
        }
    }
    if (j.legs) {
        for (int side = 0; side < 2; ++side) {
            const auto& leg = j.leg[side];
            Set(leg[0], leg[1], kThigh + armour.Pad(kRegionThigh), &out[kThighLeft + 2 * side]);
            Set(leg[1], leg[2], kShin + armour.Pad(kRegionShin), &out[kShinLeft + 2 * side]);
            if (armour.on && armour.Pad(kRegionSkirt) > 0.0f) {
                float to[3];
                for (int k = 0; k < 3; ++k) {
                    to[k] = leg[0][k] + (leg[1][k] - leg[0][k]) * kSkirtAlong;
                }
                Set(leg[0], to, kThigh + armour.Pad(kRegionSkirt), &out[kSkirtLeft + side]);
            }
        }
    }
    for (int side = 0; side < 2; ++side) {
        const int first = side == 0 ? kUpperArmLeft : kUpperArmRight;
        if (j.upperArm[side]) {
            Set(j.shoulder[side], j.elbow[side], kUpperArm + armour.Pad(kRegionArm), &out[first]);
            // The shoulder guard: along the top of the upper arm, as that arm is (never for an
            // arm that is no stop: the hand's own in a reverse grip, ArmStopsFor).
            float way[3] = {j.elbow[side][0] - j.shoulder[side][0],
                            j.elbow[side][1] - j.shoulder[side][1],
                            j.elbow[side][2] - j.shoulder[side][2]};
            const float length = std::sqrt(Dot(way, way));
            if (armour.on && armour.Pad(kRegionShoulder) > 0.0f && length > 1.0f) {
                const float from = std::fmin(kShoulderFrom, length), to = std::fmin(kShoulderTo, length);
                float a[3], b[3];
                for (int k = 0; k < 3; ++k) {
                    a[k] = j.shoulder[side][k] + way[k] / length * from;
                    b[k] = j.shoulder[side][k] + way[k] / length * to;
                }
                Set(a, b, kUpperArm + armour.Pad(kRegionShoulder),
                    &out[side == 0 ? kShoulderLeft : kShoulderRight]);
            }
        }
        if (j.forearm[side]) {
            float palm[3];
            for (int k = 0; k < 3; ++k) {
                palm[k] = j.wrist[side][k] + kPalmAlong * j.fingers[side][k];
            }
            Set(j.elbow[side], j.wrist[side], kForearm + armour.Pad(kRegionForearm), &out[first + 1]);
            Set(palm, palm, kPalm, &out[first + 2]);
        }
    }
}

inline void Build(const Joints& j, Capsule out[kMostCapsules]) { Build(j, out, Armour::Bare()); }

inline bool Present(const Capsule& c) {
    return c.radius > 0.0f && std::isfinite(c.a[0] + c.a[1] + c.a[2] + c.b[0] + c.b[1] + c.b[2]);
}

class Stopper {
public:
    bool touching() const { return touching_; }
    float pushed() const { return pushed_; }  // cm the furthest place is from the player's
    int planes() const { return planes_; }
    unsigned through() const { return through_; }    // times it let the body through
    unsigned started() const { return started_; }    // times it began in something
    uint32_t passing() const { return passing_; }    // capsules it goes through now
    uint32_t met() const { return met_; }            // capsules that stopped it this image

    // `sword` is the player's (in his model space), `capsules` his body, `skip` what it never
    // stops near (the scabbard's path). Returns how the drawn sword differs from the player's:
    // turned round the player's hand, and moved (bladetouch::Place).
    Correction Update(const float sword[16], const Shape& shape, const Capsule* capsules,
                      int count, const Capsule* skip, int skipCount, bool active, float dt,
                      float turnLength) {
        bool ok = dt > 0.0f && dt <= 0.5f && count >= 0 && count <= kMostCapsules;
        bool any = false;
        for (int c = 0; c < count && ok; ++c) {
            any = any || Present(capsules[c]);
        }
        for (int k = 0; k < 16; ++k) {
            ok = ok && std::isfinite(sword[k]);
        }
        float pivot[3], player[kSamples][3];
        bladetouch::ToWorld(shape.hand, sword, pivot);
        for (int i = 0; i < kSamples; ++i) {
            bladetouch::ToWorld(shape.local[i], sword, player[i]);
        }
        if (!ok || (valid_ && !(Distance(pivot, lastPivot_) < kJump))) {
            Reset();
            return Correction();
        }
        std::memcpy(lastPivot_, pivot, sizeof(lastPivot_));
        const float keep = std::exp(-dt / kFade);
        for (int k = 0; k < 3; ++k) {
            glide_.turn[k] *= keep;
            glide_.move[k] *= keep;
        }
        if (!active || !any) {
            Let(Correction());
            planes_ = 0;
            met_ = 0;
            valid_ = false;
            passing_ = 0;
            return Out(pivot, player, Correction());
        }
        // Not stopped by what it is in when it starts, until the player's blade is out.
        if (!valid_) {
            for (int i = 0; i < kSamples; ++i) {
                std::memcpy(last_[i], player[i], sizeof(last_[i]));
            }
            for (int c = 0; c < count; ++c) {
                if (Present(capsules[c]) && InAny(player, shape, capsules[c])) {
                    passing_ |= 1u << c;
                }
            }
            started_ += passing_ != 0 ? 1 : 0;
            valid_ = true;
        }
        for (int c = 0; c < count; ++c) {
            // Out when the player's blade is, and the drawn one that glides to it.
            if ((passing_ & (1u << c)) &&
                (!Present(capsules[c]) ||
                 (!InAny(player, shape, capsules[c]) && !InAny(last_, shape, capsules[c])))) {
                passing_ &= ~(1u << c);
            }
        }
        bool skipped[kSamples] = {};
        for (int i = 0; i < kSamples; ++i) {
            for (int s = 0; s < skipCount && skip; ++s) {
                skipped[i] = skipped[i] || Inside(player[i], skip[s], 0.0f) ||
                             Inside(last_[i], skip[s], 0.0f);
            }
        }
        Plane planes[kMostPlanes];
        uint32_t used[kPlaces] = {};  // which capsules each place has a plane for
        uint32_t met = 0;
        int planeCount = 0;
        bladetouch::Shape turn;  // what Solve turns it round
        std::memcpy(turn.local[bladetouch::kHand], shape.hand, sizeof(shape.hand));
        Correction fix;
        for (int round = 0; round < 3; ++round) {
            bool added = false;
            for (int p = 0; p < kPlaces && planeCount < kMostPlanes; ++p) {
                float local[3], at[3], was[3], radius;
                Between(shape, player, p, local, at, was, &radius);
                const int i = p < kSamples ? p : -1;  // one of the blade's own places
                float now[3];
                bladetouch::Place(fix, pivot, at, now);
                Plane best;
                int bestCapsule = -1;
                float deepest = 0.01f;
                for (int c = i < 0 ? kBodyParts : 0; c < count; ++c) {
                    if (((passing_ | used[p]) & (1u << c)) || !Present(capsules[c])) {
                        continue;
                    }
                    if (i >= 0 && skipped[i] && c < kBodyParts) {
                        continue;  // the scabbard's path: only his body is left out there
                    }
                    Plane plane;
                    if (!Meet(was, now, capsules[c], radius, plane.at, plane.out)) {
                        continue;
                    }
                    const float gap[3] = {now[0] - plane.at[0], now[1] - plane.at[1],
                                          now[2] - plane.at[2]};
                    const float in = radius - Dot(gap, plane.out);
                    if (in > deepest) {
                        deepest = in;
                        best = plane;
                        bestCapsule = c;
                    }
                }
                if (bestCapsule >= 0) {
                    std::memcpy(best.local, local, sizeof(best.local));
                    best.radius = radius;
                    planes[planeCount++] = best;
                    used[p] |= 1u << bestCapsule;
                    met |= 1u << bestCapsule;
                    added = true;
                }
            }
            if (!added) {
                break;
            }
            fix = bladetouch::Solve(sword, turn, planes, planeCount, Correction(), turnLength);
        }
        float size = 0.0f;
        for (int i = 0; i < kSamples; ++i) {
            float now[3];
            bladetouch::Place(fix, pivot, player[i], now);
            size = std::fmax(size, Distance(now, player[i]));
        }
        if (planeCount > 0 && (!(size <= shape.most) || !(bladetouch::Angle(fix) <= kMostTurn))) {
            // Pushed too far through him: it goes through what held it, and glides there.
            passing_ |= met;
            ++through_;
            planeCount = 0;
            fix = Correction();
        }
        planes_ = planeCount;
        met_ = planeCount > 0 ? met : 0u;
        if (planeCount > 0) {
            glide_ = Correction();  // held again: from where the planes have it
        } else {
            Let(Correction());
        }
        fix_ = fix;
        return Out(pivot, player, fix);
    }

    void Reset() {
        Stopper fresh;  // the counts only count up, for the log
        fresh.through_ = through_;
        fresh.started_ = started_;
        *this = fresh;
    }

private:
    // Place `p` of kPlaces: the blade's own (below kSamples), or one between two of them (for
    // the thin things). Its place on the blade, where the player's has it, where the drawn one
    // was one image ago, and how thick it is.
    void Between(const Shape& shape, const float player[kSamples][3], int p, float local[3],
                 float at[3], float was[3], float* radius) const {
        int i = p, j = p;
        float t = 0.0f;
        if (p >= kSamples) {
            const int q = p - kSamples;
            i = q / kBetween;
            j = i + 1;
            t = static_cast<float>(q % kBetween + 1) / (kBetween + 1);
        }
        for (int k = 0; k < 3; ++k) {
            local[k] = shape.local[i][k] + (shape.local[j][k] - shape.local[i][k]) * t;
            at[k] = player[i][k] + (player[j][k] - player[i][k]) * t;
            was[k] = last_[i][k] + (last_[j][k] - last_[i][k]) * t;
        }
        *radius = shape.radius[i] + (shape.radius[j] - shape.radius[i]) * t;
    }

    // Any place of the player's blade in the capsule (and between them, for the thin ones).
    static bool InAny(const float player[kSamples][3], const Shape& shape, const Capsule& c) {
        for (int i = 0; i < kSamples; ++i) {
            if (Inside(player[i], c, shape.radius[i])) {
                return true;
            }
        }
        for (int i = 0; i + 1 < kSamples; ++i) {
            for (int s = 1; s <= kBetween; ++s) {
                const float t = static_cast<float>(s) / (kBetween + 1);
                float at[3];
                for (int k = 0; k < 3; ++k) {
                    at[k] = player[i][k] + (player[i + 1][k] - player[i][k]) * t;
                }
                if (Inside(at, c, shape.radius[i] + (shape.radius[i + 1] - shape.radius[i]) * t)) {
                    return true;
                }
            }
        }
        return false;
    }

    // Lets go of what held it last: it glides from there to `to`.
    void Let(const Correction& to) {
        for (int k = 0; k < 3; ++k) {
            glide_.turn[k] += fix_.turn[k] - to.turn[k];
            glide_.move[k] += fix_.move[k] - to.move[k];
        }
        fix_ = to;
    }

    Correction Out(const float pivot[3], const float player[kSamples][3],
                   const Correction& fix) {
        Correction out;
        for (int k = 0; k < 3; ++k) {
            out.turn[k] = fix.turn[k] + glide_.turn[k];
            out.move[k] = fix.move[k] + glide_.move[k];
        }
        pushed_ = 0.0f;
        for (int i = 0; i < kSamples; ++i) {
            bladetouch::Place(out, pivot, player[i], last_[i]);
            pushed_ = std::fmax(pushed_, Distance(last_[i], player[i]));
        }
        touching_ = planes_ > 0 && pushed_ > 0.1f;
        return out;
    }

    bool valid_ = false;
    bool touching_ = false;
    float last_[kSamples][3] = {};  // the drawn blade, one image ago
    float lastPivot_[3] = {};
    uint32_t passing_ = 0;
    uint32_t met_ = 0;
    Correction fix_;
    Correction glide_;
    float pushed_ = 0.0f;
    int planes_ = 0;
    unsigned through_ = 0;
    unsigned started_ = 0;
};

// Moves and turns a hand that holds the sword with the correction (`pivot` is the player's
// hand point on the sword): its wrist, and the ways of its fingers and thumb.
inline void MoveHand(const Correction& fix, const float pivot[3], float wrist[3],
                     float fingers[3], float thumb[3]) {
    bladetouch::Place(fix, pivot, wrist, wrist);
    bladetouch::PlaceDirection(fix, fingers, fingers);
    bladetouch::PlaceDirection(fix, thumb, thumb);
}

}  // namespace tsv::swordbody
