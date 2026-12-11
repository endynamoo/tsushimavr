#pragma once

// Enemy weapons, phase E3 (captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md section 7): a dead
// enemy's dropped sword taken into Jin's hand as a weapon of the weapon system. Pure: the
// def, the grips, the take's state and the rules; ForeignWeaponGame.cpp drives the game's
// object and CameraProbe.cpp (PoseForeign) the hand. Tested on its own (foreign_weapon_selftest).
//
// The owner, 2026-12-07: "begin the research for making enemy weapons equipable and grabbable
// and usable". The beta gate (2026-12-08): "a dead enemy's dropped weapon becomes a real
// weapon in the mod's weapon system".
//
// How the world object is driven (research H1, chosen over H3): the game's OWN weapon object
// is moved, not hidden behind a copy. It keeps the game's mesh, its light and its shadow, and
// needs no game-derived file (no unshippable dependencies). At the take it is made Keyframed
// (+0x9E4770, motion kind 1; the game's solver stops moving it) with no velocity or spin; each
// image its world place is written from the hand (FrameFromHand, the same grip maths as the
// katana and the tanto). At the release it is made Dynamic again with the hand's velocity and
// spin (ThrowRelease.h, the weapon system's W4): the game's own drop (DROP_GADGET does exactly
// this), so it falls, bounces and lies under the game's physics, and can be taken again.
//
// Fail safe: anything not as expected (its vtable, its parent, the setter's bytes, the motion
// kind not taking) is logged and the item is left alone.
//
// E3 takes the sword class only (katana 7, sabers 8 and 9, the elite sword 49). Spears and
// halberds (E4), axes, maces and shields (E5) are seen by the pull but not taken yet.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/EnemyWeaponProbe.h"
#include "game/HeldBlade.h"
#include "game/HiltAnchor.h"
#include "game/Swing.h"
#include "game/Weapon.h"

namespace tsv::foreignweapon {

inline constexpr char kName[] = "foreign";

// --- The game's code (static, build v1053.9.1110.1020) ---------------------------------------
// SetMotionKind(body = weapon + 0x300, kind): `cmp edx, 3; ja; ... mov [rcx+0x3C], edx; ...`;
// it stores the kind and, when the body is in a world, updates the body there. Kinds: 0 Fixed,
// 1 Keyframed, 2 Dynamic.
inline constexpr uint32_t kSetMotionKind = 0x9E4770;
inline constexpr char kSetMotionKindPattern[] =
    "83 FA 03 77 ?? 48 63 41 58 44 8B 44 C1 34 89 51 3C 48 63 41 58 44 39 44 C1 34";
inline constexpr uintptr_t kBody = 0x300;
// The weapon's vtable +0x178 / +0x180: its velocity and spin setters (float4*), the ones the
// ammo's throw uses (CameraProbe.cpp SetAmmoVelocity); checked at each use.
inline constexpr uint32_t kSetVelocity = 0x591F50;
inline constexpr uint32_t kSetSpin = 0x591F80;
inline constexpr uintptr_t kSetVelocitySlot = 0x178;
inline constexpr uintptr_t kSetSpinSlot = 0x180;
inline constexpr int kKeyframed = 1;
inline constexpr int kDynamic = 2;
// The weapon's vtable +0x160: TransformChanged (+0x5930B0), the game's own "my local place
// moved" (bout 240). With the world flag (+0xE2 bit 4) it calls +0x158, which rebuilds +0x150
// from the local scale/turn/place (+0x100/+0x110/+0x120) through +0x93B370, rebuilds the
// joints at [w+0x278] and stamps +0x1D4 with a new transform number; then it updates the
// physics body at +0x300 (+0x9E4A50 and +0x9E5220 copy [w+0x278] and the stamp into it), the
// render proxy at [w+0x2E8] (+0x9DBF80) and wakes the body ([w+0x328], +0x9DF140). The game's
// own mover (+0x9DF160: a body's step adds to +0x110/+0x120) calls it after each move.
// Writing +0x150 alone (E3's first build) moved none of these: the mesh is drawn from the
// joints and the body still had the old place, so the sword stayed where it was taken.
inline constexpr uint32_t kTransformChanged = 0x5930B0;
inline constexpr uintptr_t kTransformChangedSlot = 0x160;
inline constexpr uintptr_t kWorldFlags = 0xE2;  // byte: bit 4 is "in the world"
inline constexpr uint8_t kInWorld = 4;
inline constexpr uintptr_t kTransformStamp = 0x1D4;  // uint32: the game's transform number

// --- What E3 takes: one row per class (2026-12-10, the owner: "It should be inheriting the
// weapon system class ... so when we instantiate these weapons, they can inherit those properties
// from the class") ---------------------------------------------------------------------------------
// Each class is DATA for the weapon system: its names, its share of the katana's hit and weight,
// its geometry along its Z, both grips (forward and reverse, how clearly along the handle a hand
// must lie to snap to one), its default grip, its meet reach and throw. Make turns a row and the
// game's box into a weapon::WeaponDef, its grab anchors from its handle (Weapon.h
// DefaultAnchors), and the take uses the weapon system's own rules on it (DecideGrip, PickAnchor,
// LastGripFor, FrameFromHand, ThrowRelease): nothing here is per weapon code. A new class is a
// new row.
struct ClassSpec {
    int32_t type = -1;
    const char* name = "";      // "an enemy's saber"
    const char* lit = "";       // as the highlight names it
    float damage = 0.9f;        // of the katana's hit
    float mass = 0.9f;          // of the katana's weight
    float guardAbove = 8.0f;    // cm above the origin (research 4: "about +8")
    float pommelDefault = -14.0f;
    weapon::Grip defaultGrip = weapon::Grip::Forward;
    float snapCos = 0.2f;       // the grab core's `across`, as the katana's
    float meetReach = 15.0f;    // cm
    float throwScale = 1.0f;
};
inline constexpr ClassSpec kClasses[] = {
    {7, "an enemy's katana", "enemy's katana", 1.0f, 1.0f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f, 15.0f, 1.0f},
    {8, "an enemy's saber", "enemy's saber", 0.9f, 0.9f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f, 15.0f, 1.0f},
    {9, "an enemy's saber", "enemy's saber", 0.9f, 0.9f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f, 15.0f, 1.0f},
    {49, "an enemy's elite sword", "enemy's elite sword", 1.0f, 1.0f, 8.0f, -14.0f, weapon::Grip::Forward, 0.2f,
     15.0f, 1.0f},
};
inline const ClassSpec* ClassOf(int32_t type) {
    for (const ClassSpec& c : kClasses) {
        if (c.type == type) {
            return &c;
        }
    }
    return nullptr;
}

inline bool Takeable(int32_t type) { return ClassOf(type) != nullptr; }

// Its class's numbers (research section 4): its share of the katana's hit and its weight.
struct Numbers {
    float damage = 0.9f;
    float mass = 0.9f;
};
inline Numbers NumbersOf(int32_t type) {
    const ClassSpec* c = ClassOf(type);
    return c ? Numbers{c->damage, c->mass} : Numbers{};
}

inline const char* NameOf(int32_t type) {
    const ClassSpec* c = ClassOf(type);
    return c ? c->name : "an enemy's weapon";
}

// As the highlight names it ("the dropped enemy's saber lit").
inline const char* LitOf(int32_t type) {
    const ClassSpec* c = ClassOf(type);
    return c ? c->lit : "enemy's weapon";
}

inline constexpr weapon::WeaponClass kForeignClass{"an enemy's sword", false};

// Its geometry along its Z (the blade's way; its origin, the game's handle, is where an
// enemy's fist holds it: research 1.2).
inline constexpr float kGuardAbove = 8.0f;    // cm above the origin (research 4: "about +8")
inline constexpr float kPommelLeast = -6.0f;  // the handle reaches at least this far down
inline constexpr float kPommelMost = -35.0f;
inline constexpr float kPommelDefault = -14.0f;

// A taken weapon as the weapon system has it.
struct Foreign {
    bool ok = false;
    int32_t type = -1;
    float low = 0.0f, high = 0.0f;  // its box along its Z
    float damage = 1.0f;            // of the katana's hit
    weapon::WeaponDef def;
    const char* why = "";           // when not ok
};

// The weapon in the katana's FORWARD grip frame (Weapon.h: the fingers' middle at
// hilt::Middle(0)), held `reverse` or not, turned `turnDeg` round its blade, the hand `slide` cm
// up its Z from its origin. Forward: its Z along the grip's; reverse: half way round the grip's
// Y through the fingers' middle (as the katana's reverse grip, HeldBlade.h InGrip).
inline void GripPoseOf(bool reverse, float turnDeg, float slide, float out[16]) {
    const float a = std::isfinite(turnDeg) ? turnDeg * 0.0174532925f : 0.0f;
    const float c = std::cos(a), s = std::sin(a);
    const float m = hilt::Middle(0.0f);
    const float h = std::isfinite(slide) ? slide : 0.0f;
    for (int i = 0; i < 16; ++i) {
        out[i] = 0.0f;
    }
    const float flip = reverse ? -1.0f : 1.0f;
    out[0] = c * flip;
    out[1] = s * flip;
    out[4] = -s;
    out[5] = c;
    out[10] = flip;
    out[14] = reverse ? m + h : m - h;
    out[15] = 1.0f;
}

// The def from the game's type and box (`low`, `high` along its Z), and enemy_weapons.txt's
// `turn`, `slide` and `damage` (0: its class's). `holdAt`: where the fingers' middle is along its
// Z (the take's anchor, Weapon.h PickAnchor); NAN: `slide`, its authored place (the origin, where
// an enemy's fist holds it, moved by `slide`).
inline Foreign Make(int32_t type, float low, float high, float turnDeg = 0.0f, float slide = 0.0f,
                    float damage = 0.0f, float holdAt = NAN) {
    Foreign f;
    f.type = type;
    f.low = low;
    f.high = high;
    if (!Takeable(type)) {
        f.why = "not a sword (E3 takes swords only)";
        return f;
    }
    const float lowBox[4] = {0.0f, 0.0f, low, 1.0f}, highBox[4] = {0.0f, 0.0f, high, 1.0f};
    const float length = enemyweapons::BoxLength(lowBox, highBox);
    if (!std::isfinite(length) || !(high > kGuardAbove + 10.0f)) {
        f.why = "its box is not a sword's";
        return f;
    }
    const ClassSpec& c = *ClassOf(type);
    f.damage = std::isfinite(damage) && damage > 0.0f ? damage : c.damage;
    const float authored = std::isfinite(slide) ? std::fmax(-20.0f, std::fmin(20.0f, slide)) : 0.0f;
    const float h = std::isfinite(holdAt) ? std::fmax(-35.0f, std::fmin(c.guardAbove, holdAt)) : authored;

    heldblade::Spec s = heldblade::Katana(0.0f);  // its radii; the rest below
    s.pommel = low < kPommelLeast ? std::fmax(kPommelMost, low) : c.pommelDefault;
    s.hand = h;
    s.guard = c.guardAbove;
    s.tip = high;
    s.mass = c.mass;
    s.balance = s.guard + 0.1f * (s.tip - s.guard);
    s.curved = false;
    s.swingFrom = std::fmax(s.hand + 3.0f, s.guard - 4.0f);
    s.swingTo = s.tip;
    s.slide = 0.0f;

    weapon::WeaponDef& d = f.def;
    d.name = c.name;
    d.spec = s;
    d.cls = kForeignClass;
    GripPoseOf(false, turnDeg, h, d.grips[0].pose);
    GripPoseOf(true, turnDeg, h, d.grips[1].pose);
    for (weapon::GripPose& g : d.grips) {
        g.snapCos = c.snapCos;
        g.allowed = true;  // both grips, as the katana's
    }
    d.defaultGrip = c.defaultGrip;
    d.handle = weapon::HandleSpan{s.pommel, s.guard};
    d.slides = false;
    d.meetReach = c.meetReach;
    d.throwScale = c.throwScale;
    // Its grab anchor (Weapon.h): its handle, its authored place (not the take's) for a pull.
    d.spec.hand = authored;
    weapon::DefaultAnchors(d, "handle");
    d.spec.hand = h;
    f.ok = true;
    return f;
}

// The places along it that real hits and blocks follow (swing::kPoints, the tip last), on its Z.
inline float SwingZ(const Foreign& f, int i) { return heldblade::SwingZ(f.def.spec, i); }

// --- The take ---------------------------------------------------------------------------------
enum class Phase : uint8_t {
    Idle,     // nothing taken
    Asked,    // a hand took it: the game's thread makes it Keyframed
    Coming,   // Keyframed: it glides (a snap or the pull) into the hand
    Held,     // in the hand: its place is written every image
    Letting,  // let go: the game's thread makes it Dynamic with the hand's motion
};

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Idle: return "none";
        case Phase::Asked: return "asked";
        case Phase::Coming: return "coming";
        case Phase::Held: return "held";
        case Phase::Letting: return "let go";
    }
    return "?";
}

// One weapon at a time (E3), in one hand. The pose's thread asks, arrives and lets go; the
// game's thread takes, releases, refuses and sees it gone. The caller locks.
class Holder {
public:
    Phase phase() const { return phase_; }
    int side() const { return side_; }
    uintptr_t weapon() const { return weapon_; }
    weapon::Grip grip() const { return grip_; }
    float distance() const { return distance_; }
    // The game's object was made Keyframed (and must be made Dynamic again at the end).
    bool touched() const { return touched_; }

    // The hand of `side` holds it or it is coming to it: the hand is busy.
    bool Busy(int side) const {
        return side == side_ && (phase_ == Phase::Asked || phase_ == Phase::Coming || phase_ == Phase::Held);
    }
    bool Holding() const { return phase_ == Phase::Coming || phase_ == Phase::Held; }

    // A take by the hand of `side` from `distance` cm, held `grip`. Only with nothing taken.
    bool Ask(uintptr_t weapon, int side, weapon::Grip grip, float distance) {
        if (phase_ != Phase::Idle || weapon == 0 || side < 0 || side > 1) {
            return false;
        }
        weapon_ = weapon;
        side_ = side;
        grip_ = grip;
        distance_ = distance;
        touched_ = false;
        phase_ = Phase::Asked;
        return true;
    }
    // The game's thread made it Keyframed.
    bool Taken() {
        if (phase_ == Phase::Letting && !touched_) {
            touched_ = true;  // let go before the take was done: undo it at once
            return true;
        }
        if (phase_ != Phase::Asked) {
            return false;
        }
        touched_ = true;
        phase_ = Phase::Coming;
        return true;
    }
    // The game's thread could not take it: nothing of it was changed.
    void Refused() {
        if (phase_ == Phase::Asked || (phase_ == Phase::Letting && !touched_)) {
            Clear();
        }
    }
    // The glide is over.
    bool Arrived() {
        if (phase_ != Phase::Coming) {
            return false;
        }
        phase_ = Phase::Held;
        return true;
    }
    // Let go (the grip, the katana into its hand, Jin's death...). From Asked too: the take is
    // then undone as soon as the game's thread has done it, or never done.
    bool Let() {
        if (phase_ != Phase::Asked && phase_ != Phase::Coming && phase_ != Phase::Held) {
            return false;
        }
        phase_ = Phase::Letting;
        return true;
    }
    // The game's thread made it Dynamic again (or never took it).
    void Released() {
        if (phase_ == Phase::Letting) {
            Clear();
        }
    }
    // Gone (despawned, unreadable): whatever it was doing.
    void Gone() { Clear(); }

private:
    void Clear() {
        phase_ = Phase::Idle;
        weapon_ = 0;
        side_ = -1;
        touched_ = false;
    }
    Phase phase_ = Phase::Idle;
    uintptr_t weapon_ = 0;
    int side_ = -1;
    weapon::Grip grip_ = weapon::Grip::Forward;
    float distance_ = 0.0f;
    bool touched_ = false;
};

// --- The rules while it is held ----------------------------------------------------------------
// Why the hand of `side` must let it go now, or null. Hands are exclusive (the katana's and the
// tanto's TantoMayBeTaken / KatanaMayBeTaken pattern): the katana or the tanto coming into its
// hand drops it, as does Jin's death, riding, or the hand's grip going up.
struct HandsNow {
    bool gripHeld[2] = {};
    int katanaHand = -1;  // the katana's hand while it is in a hand, else -1
    int tantoHand = -1;   // the tanto's
    bool dead = false;
    bool riding = false;
};
inline const char* MustLetGo(const HandsNow& h, int side) {
    if (side < 0 || side > 1) {
        return "no hand";
    }
    if (h.dead) {
        return "Jin is dead";
    }
    if (h.riding) {
        return "riding";
    }
    if (h.katanaHand == side) {
        return "the katana came into its hand";
    }
    if (h.tantoHand == side) {
        return "the tanto came into its hand";
    }
    if (!h.gripHeld[side]) {
        return "the grip let go";
    }
    return nullptr;
}

// What the hand of `side` has of a take in `phase` by the hand `holderSide`, for every gate of
// that hand as the katana's: `held` closes the fingers round it and makes the hand hold
// something (the fist gate's "holds nothing" is false: its grip and trigger never make a free
// fist that drops it; Unarmed.h HandHolds.weapon), `coming` is a pull on its way (HandHolds.
// pulled). Either makes the hand busy for the force pull (ForcePull.h HandHolds.weapon).
struct InHand {
    bool held = false;
    bool coming = false;
    bool any() const { return held || coming; }
};
inline InHand InHandOf(Phase phase, int holderSide, int side) {
    InHand h;
    if (side < 0 || side > 1 || side != holderSide) {
        return h;
    }
    h.held = phase == Phase::Held;
    h.coming = phase == Phase::Asked || phase == Phase::Coming;
    return h;
}

// The katana's release rule (NativeDraw.h State::Held: "Only letting go drops it, and never a
// hand that was lost"), for a taken weapon's hand: it is let go only by a release of the grip
// seen while the hand is known, and stays let go until the grip is pressed again. A grip that
// reads up while the hand is lost does not drop it. One per take (`take`): the press that took
// it had the grip down. (Bout 239, 17:41:49.533: the take's own press was a 0.17 s tap among
// refused presses, so it was let go mid-glide, as the katana would be; the hand also counted as
// EMPTY to the fist gate and the fingers, fixed with Busy in CameraProbe.cpp's `holds`.)
class GripHold {
public:
    // True while the hand has let go (MustLetGo's "the grip let go").
    bool Update(uint32_t take, bool grip, bool handKnown) {
        if (!started_ || take != take_) {
            started_ = true;
            take_ = take;
            was_ = true;
            letGo_ = false;
        }
        const bool released = was_ && !grip;
        letGo_ = (letGo_ || (released && handKnown)) && !grip;
        was_ = grip;
        return letGo_;
    }

private:
    bool started_ = false;
    uint32_t take_ = 0;
    bool was_ = false;
    bool letGo_ = false;
};

// Its blade for real hits and blocks (RealHit.h): the FIRST blade with no other blade in a
// hand, the SECOND with the katana or the tanto in the other one (dual_wield.txt's tracks).
enum class Role : uint8_t { First, Second };
inline Role RoleOf(bool katanaHeld, bool tantoHeld) {
    return katanaHeld || tantoHeld ? Role::Second : Role::First;
}

// --- Writing its place -------------------------------------------------------------------------
// The game's +0x150 rows may carry a scale: its rows' lengths, kept at the take, so that what is
// written is the hand's frame at its own scale.
inline bool RowLengths(const float m[16], float out[3]) {
    for (int r = 0; r < 3; ++r) {
        const float l = std::sqrt(m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]);
        if (!std::isfinite(l) || l < 0.5f || l > 2.0f) {
            return false;
        }
        out[r] = l;
    }
    return true;
}
// Its rows made unit (Z kept, X and Y made square to it): a frame the weapon system's maths take.
inline bool Unscaled(const float m[16], float out[16]) {
    float z[3] = {m[8], m[9], m[10]}, x[3] = {m[0], m[1], m[2]};
    const float zl = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (!std::isfinite(zl) || zl < 1e-4f) {
        return false;
    }
    for (float& v : z) v /= zl;
    const float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    for (int k = 0; k < 3; ++k) x[k] -= z[k] * along;
    const float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    if (!std::isfinite(xl) || xl < 1e-4f) {
        return false;
    }
    for (float& v : x) v /= xl;
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = m[12 + k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return std::isfinite(out[12]) && std::isfinite(out[13]) && std::isfinite(out[14]);
}
// The matrix to write at +0x150: the frame's rows at the kept lengths, its last column as the
// game's (`was`).
inline void Scaled(const float frame[16], const float lengths[3], const float was[16], float out[16]) {
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) {
            out[r * 4 + k] = frame[r * 4 + k] * lengths[r];
        }
        out[r * 4 + 3] = was[r * 4 + 3];
    }
    for (int k = 0; k < 3; ++k) {
        out[12 + k] = frame[12 + k];
    }
    out[15] = was[15];
}

// How the game's local quaternion (+0x110, x y z w) is read against its rows: +1 as
// nativedraw::ToQuaternion has it, -1 its conjugate, 0 neither (then +0x110 is not written).
inline int QuaternionWay(const float game[4], const float rows[16]) {
    float q[4];
    nativedraw::ToQuaternion(rows, q);
    const float gl = std::sqrt(game[0] * game[0] + game[1] * game[1] + game[2] * game[2] + game[3] * game[3]);
    const float ql = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!std::isfinite(gl) || !std::isfinite(ql) || gl < 0.5f || ql < 0.5f) {
        return 0;
    }
    const float same = std::fabs((game[0] * q[0] + game[1] * q[1] + game[2] * q[2] + game[3] * q[3]) / (gl * ql));
    const float conj = std::fabs((-game[0] * q[0] - game[1] * q[1] - game[2] * q[2] + game[3] * q[3]) / (gl * ql));
    if (same > 0.999f && same >= conj) {
        return 1;
    }
    if (conj > 0.999f) {
        return -1;
    }
    return 0;
}
inline void QuaternionFor(int way, const float rows[16], float out[4]) {
    nativedraw::ToQuaternion(rows, out);
    const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    for (int k = 0; k < 4; ++k) {
        out[k] = l > 0.0f ? out[k] / l : (k == 3 ? 1.0f : 0.0f);
    }
    if (way < 0) {
        out[0] = -out[0];
        out[1] = -out[1];
        out[2] = -out[2];
    }
}

// Whether the game's object follows what is written (bout 240): each image the game's thread
// writes the place and calls TransformChanged. `Wrote` gets, just after that, how far the
// game's own +0x150 is from the place written and whether its transform number moved; `Kept`
// gets, before the next write, how far +0x150 is from the last place written (something else
// moved it between: the physics, an attachment). It follows when every write was taken (the
// number moved, +0x150 within kFollowCm) and nothing moved it between.
inline constexpr float kFollowCm = 1.0f;
struct Follow {
    unsigned writes = 0;
    unsigned stamped = 0;    // the transform number moved
    unsigned landed = 0;     // +0x150 within kFollowCm just after
    float worstAfter = 0.0f;  // cm, just after a write
    float worstBetween = 0.0f;  // cm, before the next write
    void Clear() { *this = Follow(); }
    void Wrote(float distance, bool stampMoved) {
        ++writes;
        stamped += stampMoved ? 1u : 0u;
        const bool ok = std::isfinite(distance) && distance <= kFollowCm;
        landed += ok ? 1u : 0u;
        worstAfter = std::isfinite(distance) ? std::fmax(worstAfter, distance) : 1.0e9f;
    }
    void Kept(float distance) {
        worstBetween = std::isfinite(distance) ? std::fmax(worstBetween, distance) : 1.0e9f;
    }
    bool Follows() const {
        return writes > 0 && stamped == writes && landed == writes && worstBetween <= kFollowCm;
    }
    // A word for the log.
    const char* Verdict() const {
        if (writes == 0) return "nothing written yet";
        if (stamped < writes) return "the game did NOT take every write (its transform number stayed)";
        if (landed < writes) return "its +0x150 did NOT come to the place written";
        if (worstBetween > kFollowCm) return "something moved it between the writes";
        return "it follows the hand";
    }
};

inline float Distance3(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// The hand's pull: how long it takes from `distance` cm (the snap within ForcePull.h kNear,
// else the katana's pull law at `speed` cm/s, as Tanto.h PullSeconds).
inline float ComeSeconds(float distance, float speed) {
    if (std::isfinite(distance) && distance <= weapon::kNear) {
        return weapon::SnapSeconds(distance);
    }
    const float v = std::isfinite(speed) && speed >= 20.0f ? speed : 290.0f;
    const float d = std::isfinite(distance) ? std::fmax(68.0f, std::fmin(170.0f, distance)) : 68.0f;
    return d / v;
}

}  // namespace tsv::foreignweapon
