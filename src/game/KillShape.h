#pragma once

// How a man killed by the player's own blade dies (docs/OWN-KILLS.md, 2026-12-22). The owner, 2026-12-17,
// on the perfect parry's and dodge's kills: they should vary, "alot of different ones", and later "we have
// to research how to make more" than the game's own list.
//
// RagdollGame.cpp plays it on deaths by the player's own blade (ragdoll.txt `acts`, on by default, and
// `act <word>` to force one). Pure: no game or Windows code (kill_shape_selftest runs every act through the
// real solver).
//
// The idea. A corpse's whole pose is already the mod's to write, for as long as he lies there
// (RagdollGame.cpp). Today the solver's joint drives follow the game's own death clip while they fade, and
// the throw carries him off: one kind of death. Here the drives follow a pose of OURS instead: an "act"
// (he folds over the blow, sinks to his knees, goes over stiff, turns with the cut ...), chosen from where
// and how the blade met him. The solver still does the falling, so the ground, the blow's push and his
// stance at that moment change every one.
//
// Nothing of the game's is in it. An act is a few joint angles typed here, in the ragdoll's own anatomical
// frames (Ragdoll.h BodyDef), measured from a man standing straight; no skeleton, no joint number, no clip.
// It begins from however he stood when he died.
//
// No force holds him up or carries him: the pelvis' PLACE is never driven, only its turn (a torque that
// fades), so an act cannot float him.

#include <cmath>
#include <cstdint>
#include <string>

#include "game/Ragdoll.h"

namespace tsv::killshape {

using ragdoll::AxisAngle;
using ragdoll::Clamp;
using ragdoll::Conj;
using ragdoll::Config;
using ragdoll::Cross;
using ragdoll::Dot;
using ragdoll::Finite;
using ragdoll::FromBasis;
using ragdoll::kBodies;
using ragdoll::kBodyDefs;
using ragdoll::kDeg;
using ragdoll::kPi;
using ragdoll::kRoles;
using ragdoll::Length;
using ragdoll::Nlerp;
using ragdoll::Normalized;
using ragdoll::Pose;
using ragdoll::Quat;
using ragdoll::Ragdoll;
using ragdoll::Unit;
using ragdoll::V3;
using ragdoll::Vec3;

// --- The blow, in his own terms --------------------------------------------------------------------

enum class Zone : uint8_t { Head, Chest, Belly, Legs };
inline constexpr int kZones = 4;
enum class Stroke : uint8_t { Thrust, Across, Down, Up };
inline constexpr int kStrokes = 4;

inline const char* ZoneName(Zone z) {
    switch (z) {
        case Zone::Head: return "the head or neck";
        case Zone::Chest: return "the chest";
        case Zone::Belly: return "the belly";
        case Zone::Legs: return "the legs";
    }
    return "?";
}
inline const char* StrokeName(Stroke s) {
    switch (s) {
        case Stroke::Thrust: return "a thrust";
        case Stroke::Across: return "a cut across";
        case Stroke::Down: return "a downward cut";
        case Stroke::Up: return "a rising cut";
    }
    return "?";
}

struct Met {
    bool known = false;
    Zone zone = Zone::Chest;
    Stroke stroke = Stroke::Across;
    bool behind = false;  // the player stands behind him
    int side = 1;         // the way he is driven: 1 to his left, -1 to his right
    // What the same blow took off him (Dismember.h, before the ragdoll has him).
    bool headless = false;
    bool legless = false;
};

inline constexpr float kSteep = 0.7f;       // the blade's way at least this far down (or up): Down, Up
inline constexpr float kFlatShare = 0.3f;   // the sideways part of its way that names the side he is driven to
inline constexpr float kOffMiddle = 0.05f;  // m: else the contact this far off his middle does (away from it)

// His upright frame: X up, Y his front on the ground, Z his left (Ragdoll.h's trunk frame).
inline bool UprightOf(const Pose& p, Quat* out) {
    const Vec3 across = (p.bone[ragdoll::kUpperArmL].p - p.bone[ragdoll::kUpperArmR].p) +
                        (p.bone[ragdoll::kThighL].p - p.bone[ragdoll::kThighR].p);
    const Vec3 flat = V3(across.x, across.y, 0.0f);
    if (!Finite(flat) || Length(flat) < 0.05f) return false;
    const Vec3 up = V3(0, 0, 1), left = Unit(flat);
    *out = FromBasis(up, Cross(left, up), left);
    return true;
}

// Where and how the blade met him. `at`, `velocity`: the contact and the blade's motion there; `striker`:
// where the player stands; all in the pose's frame (m).
inline Met ReadBlow(const Pose& p, Vec3 at, Vec3 velocity, bool thrust, Vec3 striker) {
    Met m;
    Quat upright;
    if (!UprightOf(p, &upright) || !Finite(at) || !Finite(velocity) || !Finite(striker)) return m;
    m.known = true;
    // The nearest bone, as segments between his joints.
    struct Line { int a, b; Zone zone; };
    static constexpr Line kLines[] = {
        {ragdoll::kNeck, ragdoll::kHead, Zone::Head},          {ragdoll::kChest, ragdoll::kNeck, Zone::Chest},
        {ragdoll::kPelvis, ragdoll::kChest, Zone::Belly},      {ragdoll::kUpperArmL, ragdoll::kForearmL, Zone::Chest},
        {ragdoll::kUpperArmR, ragdoll::kForearmR, Zone::Chest}, {ragdoll::kThighL, ragdoll::kShinL, Zone::Legs},
        {ragdoll::kShinL, ragdoll::kFootL, Zone::Legs},        {ragdoll::kThighR, ragdoll::kShinR, Zone::Legs},
        {ragdoll::kShinR, ragdoll::kFootR, Zone::Legs}};
    float best = 1e30f;
    for (const Line& l : kLines) {
        const Vec3 a = p.bone[l.a].p, d = p.bone[l.b].p - a;
        const float l2 = Dot(d, d);
        const float t = l2 > 1e-9f ? Clamp(Dot(at - a, d) / l2, 0.0f, 1.0f) : 0.0f;
        const float away = Length(at - (a + d * t));
        if (away < best) {
            best = away;
            m.zone = l.zone;
        }
    }
    const Vec3 way = ragdoll::Unrotate(upright, Unit(velocity, Vec3{}));  // x up, y his front, z his left
    m.stroke = thrust ? Stroke::Thrust : way.x <= -kSteep ? Stroke::Down : way.x >= kSteep ? Stroke::Up : Stroke::Across;
    const Vec3 middle = p.bone[ragdoll::kChest].p;
    const Vec3 off = ragdoll::Unrotate(upright, at - middle);
    if (std::fabs(way.z) >= kFlatShare) m.side = way.z > 0.0f ? 1 : -1;
    else if (std::fabs(off.z) >= kOffMiddle) m.side = off.z > 0.0f ? -1 : 1;
    m.behind = ragdoll::Unrotate(upright, striker - middle).y < 0.0f;
    return m;
}

// --- The acts ----------------------------------------------------------------------------------------

// A whole pose as angles (degrees), 0 a man standing straight with his arms down. Written for a man driven
// to his LEFT; mirrored for the other side.
struct Trunk { float nod, tilt, twist; };        // forward, to his left, turning to his left
struct Arm { float raise, out, in, elbow; };     // forward, away from him (below 0 across him), turned in, bent
struct Leg { float hip, out, knee; };            // thigh forward, away from the other, bent
struct Shape {
    Trunk pelvis;  // against the ground and the way he faced (the others: against the part they hang on)
    Trunk belly, chest, head;
    Arm armL, armR;
    Leg legL, legR;
};
struct Key {
    float at;  // s of the world's clock: he is there (the solver allowing) by then
    Shape shape;
};

enum class Act : uint8_t { Kneel, Fold, Sit, Arch, Timber, Turn, Reach, Give };
inline constexpr int kActs = 8;

inline constexpr uint8_t Bit(Zone z) { return static_cast<uint8_t>(1u << static_cast<int>(z)); }
inline constexpr uint8_t Bit(Stroke s) { return static_cast<uint8_t>(1u << static_cast<int>(s)); }
inline constexpr uint8_t kAnyStroke = 15;
inline constexpr uint8_t kFront = 1, kBack = 2;  // the player's place about him

struct ActDef {
    Act act;
    const char* word;  // ragdoll.txt `act <word>`
    const char* name;
    uint8_t zones, strokes, from;
    bool heavy;            // a brute may die so
    float length;          // s: the drives are off from here, he is limp
    float strength;        // of the solver's k0
    float tauTrunk, tauNeck, tauArms, tauLegs;  // s: how fast each part's strength leaves him
    float turn, turnTau;   // N m/rad and s: the torque that tips or turns him
    float thrown, spun, pushed;  // of the death's throw, spin and push at the point (RagdollAlive.h Kick)
    int keys;
    Key key[3];
};

inline constexpr Arm kSlack{5, 5, 0, 15};
inline constexpr Arm kClutch{25, -10, 65, 95};  // the hand on the belly
inline constexpr Arm kFlung{55, 50, 0, 20};

inline constexpr ActDef kActDefs[kActs] = {
    // He sinks to his knees, stays there a moment with his head hanging, then goes over forward.
    {Act::Kneel, "kneel", "sinks to his knees", 15, kAnyStroke, kFront | kBack, true, 1.45f, 1.6f, 1.6f, 0.5f, 0.4f, 1.6f,
     1500, 0.55f, 0.08f, 0.0f, 0.35f, 3,
     {{0.28f, {{4, 0, 0}, {8, 3, 0}, {8, 3, 0}, {15, 0, 0}, kClutch, kSlack, {45, 4, 95}, {30, 4, 85}}},
      {0.60f, {{6, 0, 0}, {10, 0, 0}, {14, 0, 0}, {40, 8, 0}, kClutch, kSlack, {8, 6, 95}, {4, 6, 95}}},
      {1.40f, {{65, 10, 0}, {25, 0, 0}, {20, 0, 0}, {35, 15, 0}, kSlack, kSlack, {20, 6, 80}, {10, 6, 70}}}}},
    // He doubles over the blade, both hands to the wound, and pitches forward.
    {Act::Fold, "fold", "folds over the blow", Bit(Zone::Belly) | Bit(Zone::Chest), Bit(Stroke::Thrust) | Bit(Stroke::Across) | Bit(Stroke::Up),
     kFront, true, 1.0f, 1.5f, 1.0f, 0.5f, 0.7f, 0.5f, 1800, 0.45f, 0.15f, 0.2f, 0.6f, 2,
     {{0.25f, {{15, 0, 0}, {38, 0, 0}, {35, 0, 0}, {35, 0, 0}, kClutch, kClutch, {40, 4, 30}, {35, 4, 30}}},
      {0.80f, {{75, 12, 0}, {38, 5, 0}, {35, 5, 0}, {30, 0, 0}, kClutch, kClutch, {80, 4, 85}, {65, 4, 75}}}}},
    // His legs go from under him: he sits down hard and lies back.
    {Act::Sit, "sit", "sits down and lies back", Bit(Zone::Chest) | Bit(Zone::Belly) | Bit(Zone::Head), Bit(Stroke::Thrust) | Bit(Stroke::Down),
     kFront, true, 0.95f, 1.4f, 0.8f, 0.4f, 0.3f, 0.7f, 1600, 0.40f, 0.35f, 0.2f, 0.5f, 2,
     {{0.32f, {{-12, 0, 0}, {25, 0, 0}, {15, 0, 0}, {25, 0, 0}, kClutch, {-15, 25, 0, 20}, {90, 10, 85}, {80, 10, 70}}},
      {0.85f, {{-70, 10, 0}, {0, 0, 0}, {0, 0, 0}, {-10, 25, 0}, {20, 40, 0, 30}, {10, 50, 0, 20}, {60, 15, 70}, {15, 15, 20}}}}},
    // His chest is driven up and back, his arms fly out, and he goes down on his back.
    {Act::Arch, "arch", "arches back", Bit(Zone::Chest) | Bit(Zone::Head) | Bit(Zone::Belly), Bit(Stroke::Up) | Bit(Stroke::Thrust) | Bit(Stroke::Across),
     kFront, false, 0.75f, 1.5f, 0.7f, 0.4f, 0.4f, 0.4f, 2200, 0.35f, 0.60f, 0.4f, 0.7f, 2,
     {{0.22f, {{-20, 6, 8}, {-18, 0, 6}, {-18, 0, 8}, {-38, 0, 0}, kFlung, kFlung, {-5, 6, 20}, {15, 6, 35}}},
      {0.60f, {{-80, 10, 15}, {-12, 0, 0}, {-12, 0, 0}, {-20, 0, 0}, {80, 60, 0, 25}, {60, 60, 0, 30}, {25, 10, 50}, {5, 10, 20}}}}},
    // Dead on his feet: he goes over stiff, away from the blow.
    {Act::Timber, "timber", "goes over stiff", Bit(Zone::Head), kAnyStroke, kFront | kBack, true, 0.95f, 2.2f, 1.5f, 0.6f, 0.9f, 1.5f,
     2600, 0.60f, 0.12f, 0.1f, 0.3f, 2,
     {{0.18f, {{-4, 2, 0}, {0, 0, 0}, {0, 0, 0}, {-15, 6, 0}, {4, 8, 0, 25}, {4, 8, 0, 25}, {0, 3, 4}, {0, 3, 4}}},
      {0.95f, {{-88, 10, 0}, {0, 0, 0}, {0, 0, 0}, {-10, 10, 0}, {4, 12, 0, 20}, {4, 12, 0, 20}, {0, 4, 4}, {0, 4, 6}}}}},
    // The cut takes him round: he turns with it, his arm flung out, and falls across himself.
    {Act::Turn, "turn", "turns with the cut", Bit(Zone::Chest) | Bit(Zone::Head) | Bit(Zone::Belly), Bit(Stroke::Across) | Bit(Stroke::Down),
     kFront | kBack, false, 0.95f, 1.4f, 0.9f, 0.5f, 0.5f, 0.5f, 1400, 0.45f, 0.30f, 0.7f, 0.4f, 3,
     {{0.26f, {{5, 8, 40}, {0, 0, 12}, {0, 0, 12}, {0, 0, 35}, {25, 35, 0, 35}, kClutch, {10, 5, 25}, {5, 5, 25}}},
      {0.55f, {{12, 14, 125}, {5, 8, 15}, {5, 8, 15}, {15, 15, 20}, {30, 40, 0, 35}, kClutch, {30, 5, 55}, {5, 5, 50}}},
      {0.90f, {{70, 25, 170}, {10, 8, 0}, {10, 8, 0}, {15, 20, 0}, kSlack, kClutch, {30, 5, 60}, {15, 5, 50}}}}},
    // Struck from behind: his chest is thrown forward, his hands reach out, his knees go, he falls on his
    // hands (arms held out over his head would be the end of a 2 m rod: the ground met them at 10 m/s).
    {Act::Reach, "reach", "reaches out and falls", Bit(Zone::Chest) | Bit(Zone::Belly) | Bit(Zone::Head), kAnyStroke, kBack, false, 0.95f, 1.5f,
     0.9f, 0.4f, 0.6f, 0.6f, 1300, 0.45f, 0.22f, 0.3f, 0.35f, 2,
     {{0.20f, {{-6, 0, 6}, {-18, 0, 5}, {-18, 0, 5}, {-30, 0, 0}, {80, 20, 0, 35}, {60, 25, 0, 55}, {22, 4, 50}, {-2, 4, 42}}},
      {0.90f, {{75, 5, 10}, {0, 0, 0}, {0, 0, 0}, {-10, 20, 0}, {50, 20, 0, 80}, {40, 25, 0, 85}, {18, 5, 62}, {0, 5, 48}}}}},
    // The struck leg gives: he drops to that knee and rolls over that side, an arm out to catch himself.
    {Act::Give, "give", "drops on the struck leg", Bit(Zone::Legs) | Bit(Zone::Belly), kAnyStroke, kFront | kBack, true, 1.0f, 1.4f, 0.9f, 0.5f,
     0.6f, 0.8f, 1500, 0.45f, 0.12f, 0.3f, 0.7f, 2,
     {{0.26f, {{12, 14, 0}, {15, -6, 0}, {10, -6, 0}, {10, -10, 0}, {25, 45, 0, 25}, kSlack, {25, 5, 110}, {45, 12, 60}}},
      {0.85f, {{30, 75, 0}, {15, 10, 0}, {10, 10, 0}, {10, 15, 0}, {50, 60, 0, 50}, kClutch, {40, 5, 95}, {40, 10, 60}}}}},
};
inline const ActDef& Def(Act a) { return kActDefs[static_cast<int>(a)]; }
// The act of a word, or -1.
inline int ActOf(const std::string& word) {
    for (const ActDef& d : kActDefs) {
        if (word == d.word) return static_cast<int>(d.act);
    }
    return -1;
}

inline bool Suits(const ActDef& d, const Met& m, bool heavy) {
    if (heavy && !d.heavy) return false;
    if (!m.known) return d.act == Act::Kneel;
    // A lost leg: he cannot kneel on it, spin on it or stand stiff on it; he drops where it was. A lost head:
    // the two deaths that read as a beheading. A lost arm changes nothing (the arm is not drawn).
    if (m.legless) return d.act == Act::Give;
    if (m.headless) return d.act == Act::Kneel || d.act == Act::Timber;
    return (d.zones & Bit(m.zone)) && (d.strokes & Bit(m.stroke)) && (d.from & (m.behind ? kBack : kFront));
}

// --- The choice ---------------------------------------------------------------------------------------

// What is played: the act, and what makes two of the same act differ besides his stance and the blow.
struct Plan {
    bool on = false;
    Act act = Act::Kneel;
    int side = 1;         // the act is mirrored for -1
    bool behind = false;
    float tempo = 1.0f;   // the act's times x this
    float depth = 1.0f;   // its angles x this
    bool otherHand = false;  // the arms change places (which hand goes to the wound)
    int suited = 0;          // how many acts suited the blow (for the log)
    bool forced = false;     // ragdoll.txt `act`
};

// The choice: of the acts that suit the blow, one not among the last two (when there are three or more; not
// the last when there are two). Deterministic from its seed. Not thread safe: RagdollGame.cpp locks it (the
// pose jobs run on several threads). `force`: that act whatever the blow (0 and up; a test session's).
class Picker {
public:
    explicit Picker(uint32_t seed = 0x9E3779B9u) : state_(seed ? seed : 1u) {}
    Plan Next(const Met& m, bool heavy, int force = -1) {
        int fit[kActs], n = 0;
        for (int i = 0; i < kActs; ++i) {
            if (Suits(kActDefs[i], m, heavy)) fit[n++] = i;
        }
        Plan p;
        if (n == 0) return p;  // cannot be: Kneel suits every known blow and an unknown one
        int left = n;
        const int barred = n >= 3 ? 2 : n - 1;
        for (int b = 0; b < barred; ++b) {
            for (int i = 0; i < left; ++i) {
                if (fit[i] == last_[b]) {
                    fit[i] = fit[--left];
                    break;
                }
            }
        }
        p.on = true;
        p.suited = n;
        p.forced = force >= 0 && force < kActs;
        const uint32_t roll = Roll();
        p.act = p.forced ? static_cast<Act>(force) : static_cast<Act>(fit[roll % static_cast<uint32_t>(left)]);
        p.side = m.side < 0 ? -1 : 1;
        p.behind = m.behind;
        p.tempo = (heavy ? 1.2f : 1.0f) * (0.88f + 0.26f * Part());
        p.depth = 0.85f + 0.2f * Part();
        p.otherHand = Part() < 0.5f;
        last_[1] = last_[0];
        last_[0] = static_cast<int>(p.act);
        return p;
    }

private:
    uint32_t Roll() {  // xorshift32
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_ >> 3;
    }
    float Part() { return static_cast<float>(Roll() % 1000u) / 999.0f; }
    uint32_t state_;
    int last_[2] = {-1, -1};
};

// --- The solver's side -----------------------------------------------------------------------------------

// The most any part of him moves or spins against his hips when the blow has gone in. The blow's push is
// made for a whole man: on a head (6 kg) or an arm (2 kg) alone it was 8 m/s and more, the solver's cap.
inline constexpr float kMostKick = 3.5f;   // m/s
inline constexpr float kMostTwist = 9.0f;  // rad/s

// Once, after Init and the blow's pushes.
inline void Calm(Ragdoll* rd) {
    if (!rd || !rd->ready()) return;
    const Vec3 hips = rd->body(0).v;
    for (int b = 0; b < kBodies; ++b) {
        Ragdoll::Body& body = rd->body(b);
        const Vec3 v = body.v - hips;
        const float speed = Length(v), spin = Length(body.w);
        if (speed > kMostKick) body.v = hips + v * (kMostKick / speed);
        if (spin > kMostTwist) body.w = body.w * (kMostTwist / spin);
    }
}

// The death's tuning with the act's strengths. Give it to Ragdoll::Init.
inline Config ConfigFor(const Config& base, const Plan& p) {
    Config c = base;
    if (!p.on) return c;
    const ActDef& d = Def(p.act);
    c.fade = true;
    c.strength = d.strength;
    c.tauTrunk = d.tauTrunk * p.tempo;
    c.tauNeck = d.tauNeck * p.tempo;
    c.tauArms = d.tauArms * p.tempo;
    c.tauLegs = d.tauLegs * p.tempo;
    c.limp = d.length * p.tempo;
    c.jointDamping = base.jointDamping * 3.0f;  // muscles, not springs: he does not bounce into the pose
    c.rootStiffness = 0.0f;  // never his place: nothing holds him up
    c.rootTurnStiffness = d.turn;
    c.rootTau = d.turnTau * p.tempo;
    return c;
}

inline Shape Mirrored(const Shape& s) {
    const auto trunk = [](Trunk t) { return Trunk{t.nod, -t.tilt, -t.twist}; };
    return {trunk(s.pelvis), trunk(s.belly), trunk(s.chest), trunk(s.head), s.armR, s.armL, s.legR, s.legL};
}

// The body's frame against the part it hangs on (the pelvis: against his upright frame) for a shape.
inline Quat LocalOf(const Shape& s, int body) {
    const Vec3 X = V3(1, 0, 0), Y = V3(0, 1, 0), Z = V3(0, 0, 1);
    const auto trunk = [&](Trunk t) {
        return AxisAngle(X, t.twist * kDeg) * AxisAngle(Z, t.nod * kDeg) * AxisAngle(Y, -t.tilt * kDeg);
    };
    const auto upperArm = [&](Arm a, float left) {
        return AxisAngle(Y, kPi) * AxisAngle(Z, a.raise * kDeg) * AxisAngle(Y, left * a.out * kDeg) *
               AxisAngle(X, left * a.in * kDeg);
    };
    const auto thigh = [&](Leg l, float left) {
        return AxisAngle(Z, kPi) * AxisAngle(Z, -l.hip * kDeg) * AxisAngle(Y, -left * l.out * kDeg);
    };
    switch (body) {
        case ragdoll::kBPelvis: return trunk(s.pelvis);
        case ragdoll::kBAbdomen: return trunk(s.belly);
        case ragdoll::kBChest: return trunk(s.chest);
        case ragdoll::kBHead: return trunk(s.head);
        case ragdoll::kBUpperArmL: return upperArm(s.armL, 1.0f);
        case ragdoll::kBUpperArmR: return upperArm(s.armR, -1.0f);
        case ragdoll::kBForearmL: return AxisAngle(Z, s.armL.elbow * kDeg);
        case ragdoll::kBForearmR: return AxisAngle(Z, s.armR.elbow * kDeg);
        case ragdoll::kBThighL: return thigh(s.legL, 1.0f);
        case ragdoll::kBThighR: return thigh(s.legR, -1.0f);
        case ragdoll::kBShinL: return AxisAngle(Z, s.legL.knee * kDeg);
        case ragdoll::kBShinR: return AxisAngle(Z, s.legR.knee * kDeg);
        default: return Quat{};
    }
}

// How fast the pose he is pulled to may turn a joint (rad/s of the world's clock). A key only says where he
// ends up: from arms held high the same key asked a forearm to cross half a circle in 0.16 s, which threw it
// at the solver's 9 m/s cap.
// The spine's joints are slow ones: they add up (hips, belly, chest), and the arms are whipped at their end.
inline float MostTurn(int body) {
    switch (body) {
        case ragdoll::kBPelvis: return 5.0f;
        case ragdoll::kBAbdomen:
        case ragdoll::kBChest: return 2.5f;
        case ragdoll::kBHead: return 4.0f;
        default: return kBodyDefs[body].group == ragdoll::Group::Legs ? 7.0f : 3.5f;
    }
}

// The act running on one body. Begin once, right after Ragdoll::Init and before the blow's pushes; then
// Targets into Ragdoll::SetTargets on every pose job (where the game's clip goes until `limp` today). Once
// Over they are the pose he has, so what is left of the turning torque pulls at nothing.
class Player {
public:
    bool Begin(const Plan& plan, const Pose& start, const Ragdoll& rd) {
        plan_ = plan;
        plan_.on = plan.on && rd.ready() && UprightOf(start, &upright_);
        if (!plan_.on) return false;
        const ActDef& d = Def(plan_.act);
        // On his knees the forward leg is the one bent deeper at the hip, whichever way the blow drove him:
        // in a fighting stance the other choice tips him over before both knees are down.
        const float ahead = ragdoll::Unrotate(upright_, start.bone[ragdoll::kFootL].p - start.bone[ragdoll::kFootR].p).y;
        const bool swapLegs = plan_.act == Act::Kneel && std::fabs(ahead) > 0.05f && (ahead > 0.0f) != (plan_.side > 0);
        for (int k = 0; k < d.keys; ++k) {
            Shape s = d.key[k].shape;
            if (plan_.act == Act::Timber && plan_.behind) s.pelvis.nod = -s.pelvis.nod;  // away from the blow
            if (plan_.otherHand) {
                const Arm was = s.armL;
                s.armL = s.armR;
                s.armR = was;
            }
            if (plan_.side < 0) s = Mirrored(s);
            if (swapLegs) {
                const Leg was = s.legL;
                s.legL = s.legR;
                s.legR = was;
            }
            for (int b = 0; b < kBodies; ++b) {
                // The depth takes the angle from standing straight; the way the limb hangs is not scaled.
                const Quat straight = LocalOf(Shape{}, b);
                const Quat turned = Conj(straight) * LocalOf(s, b);
                const Vec3 r = ragdoll::RotationVector(turned) * plan_.depth;
                key_[k][b] = Normalized(straight * AxisAngle(r, Length(r)));
            }
        }
        start_[0] = Normalized(Conj(upright_) * rd.body(0).q);
        for (int b = 1; b < kBodies; ++b) {
            start_[b] = Normalized(Conj(rd.body(kBodyDefs[b].parent).q) * rd.body(b).q);
        }
        for (int b = 0; b < kBodies; ++b) now_[b] = start_[b];
        last_ = 0.0f;
        return true;
    }
    bool on() const { return plan_.on; }
    const Plan& plan() const { return plan_; }
    bool Over(float t) const { return !plan_.on || !(t < Def(plan_.act).length * plan_.tempo); }

    // The pose the drives pull to, `t` s of the world's clock after the death. False: not running, or a bad t.
    bool Targets(const Ragdoll& rd, float t, Pose* out) {
        if (!plan_.on || !std::isfinite(t)) return false;
        const ActDef& d = Def(plan_.act);
        const float u = Clamp(t / plan_.tempo, 0.0f, 60.0f);
        int k = 0;
        while (k < d.keys - 1 && u >= d.key[k].at) ++k;
        const float from = k > 0 ? d.key[k - 1].at : 0.0f;
        float w = Clamp((u - from) / (d.key[k].at - from), 0.0f, 1.0f);
        w = w * w * (3.0f - 2.0f * w);
        Pose p;
        rd.GetPose(&p);  // the places (not driven) and the carried joints
        if (Over(t)) {
            *out = p;
            return true;
        }
        const float dt = Clamp(t - last_, 0.0f, 0.1f);
        last_ = t;
        Quat world[kBodies];
        for (int b = 0; b < kBodies; ++b) {
            const Quat want = Nlerp(k > 0 ? key_[k - 1][b] : start_[b], key_[k][b], w);
            const Vec3 turn = ragdoll::RotationVector(Normalized(Conj(now_[b]) * want));
            const float angle = Length(turn), most = MostTurn(b) * dt;
            now_[b] = angle > most ? Normalized(now_[b] * AxisAngle(turn, most)) : want;
            world[b] = Normalized((b == 0 ? upright_ : world[kBodyDefs[b].parent]) * now_[b]);
            p.bone[kBodyDefs[b].joint].q = Normalized(world[b] * Conj(rd.body(b).qOff));
        }
        *out = p;
        return true;
    }

private:
    Plan plan_;
    Quat upright_;
    Quat start_[kBodies];
    Quat now_[kBodies];   // the pose asked last (MostTurn)
    float last_ = 0.0f;
    Quat key_[3][kBodies];
};

}  // namespace tsv::killshape
