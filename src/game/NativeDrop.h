#pragma once

// A katana or scabbard that has been let go: it falls, lies where it landed, and can be
// picked up again. No game or Windows code here, so it can be tested on its own.
//
// Everything is in the game's world (cm, z up). His carried objects follow his joints, so
// the caller turns the place into his space again for every image: then it stays where it
// is when he walks away. While it falls it asks for three rays straight down: under its
// bottom, middle and top, where it would lie. Without an answer, the floor is the height of
// his feet when it was let go.
//
// weapon_physics.txt (on unless it says `off`, 2026-12-06): it is a real rigid body instead
// (WeaponPhysics.h), with its spin, bounces, walls and settling, and the same API here: the
// callers ask, answer and update as before, and Drop takes the hand's spin and the switch.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/ForcePull.h"
#include "game/HandAttach.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"
#include "game/WeaponPhysics.h"

namespace tsv::nativedrop {

inline constexpr uintptr_t kClockOffset = 0x149EDF4;  // the game's clock, 1440 a second
inline constexpr float kGravity = 981.0f;      // cm/s^2
inline constexpr float kMostSpeed = 1200.0f;   // cm/s, so a bad sample cannot lose it
inline constexpr float kThickness = 3.0f;      // cm above the floor when it lies there
inline constexpr float kReach = 45.0f;         // cm from a hand to its line
inline constexpr float kPullReach = 250.0f;    // the same for a force pull (ForcePull.h kReachDefault)
inline constexpr float kPullSpeed = 290.0f;    // cm/s (twice 145, as the player asked)
inline constexpr float kRealisticSpeed = 500.0f;  // nearly in the hand already

// A nearer or further pull takes as long as one from here: 0.23 to 0.59 s at 290 cm/s.
inline constexpr float kPullNear = 68.0f;
inline constexpr float kPullFar = 170.0f;

// The default unless it is from 20 to 1000. Written so that NAN is the default too.
inline float ValidPullSpeed(float speed) {
    return speed >= 20.0f && speed <= 1000.0f ? speed : kPullSpeed;
}

// How near a hand has to be to pick something up: the same for everything.
inline float PickUpReach(bool realistic) { return realistic ? kReach : kPullReach; }

// The part of an object that can be taken hold of, along its own Z (cm, RE-NOTES.md).
struct Part {
    float from;
    float to;
};
inline constexpr Part kHandle{-23.7f, 0.0f};
inline constexpr Part kScabbardBody{-15.4f, 88.5f};

// How far a point is from the part of an object at `place` that can be held (cm, the same
// space as both). Very far when anything cannot be read.
inline float PartDistance(const float place[16], const float point[3], const Part& part) {
    if (!std::isfinite(point[0]) || !std::isfinite(point[1]) || !std::isfinite(point[2])) {
        return 1.0e9f;
    }
    float local[3];
    if (!nativedraw::ToLocal(point, place, local)) {
        return 1.0e9f;
    }
    const float z = std::fmax(part.from, std::fmin(part.to, local[2]));
    return std::hypot(local[0], local[1], local[2] - z);
}

// The way from a point to the nearest place on that part, as a unit vector; false if they
// are on each other or anything cannot be read.
inline bool PartWay(const float place[16], const float point[3], const Part& part,
                    float way[3]) {
    float local[3];
    if (!std::isfinite(point[0]) || !std::isfinite(point[1]) || !std::isfinite(point[2]) ||
        !nativedraw::ToLocal(point, place, local)) {
        return false;
    }
    const float closest[3] = {0.0f, 0.0f, std::fmax(part.from, std::fmin(part.to, local[2]))};
    float at[3];
    nativedraw::ToModel(closest, place, at);
    const float d[3] = {at[0] - point[0], at[1] - point[1], at[2] - point[2]};
    const float size = std::hypot(d[0], d[1], d[2]);
    if (!(size > 1.0e-3f)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        way[i] = d[i] / size;
    }
    return true;
}

// How well `way` (a unit vector) points from `point` at any place on that part: the largest
// cosine between it and the way to a place on the part, or below -1 if anything cannot be
// read. A force pull aims at the whole thing, not only its handle (bout 234: the player points
// at a sword lying 1.5 to 2 m off, and its handle alone was 50 to 70 degrees off the pointing
// ray in eight refused presses; the blade is up to 85 cm from the handle). Sampled at
// kAimSamples places from end to end, so it is exact at the ends and within a degree or so
// between them at a metre or more.
inline constexpr int kAimSamples = 17;
inline float PartAim(const float place[16], const float point[3], const Part& part,
                     const float way[3]) {
    float local[3];
    if (!std::isfinite(point[0]) || !std::isfinite(point[1]) || !std::isfinite(point[2]) ||
        !std::isfinite(way[0]) || !std::isfinite(way[1]) || !std::isfinite(way[2]) ||
        !nativedraw::ToLocal(point, place, local)) {
        return -2.0f;
    }
    float best = -2.0f;
    for (int i = 0; i < kAimSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kAimSamples - 1);
        const float z = part.from + (part.to - part.from) * t;
        const float on[3] = {0.0f, 0.0f, z};
        float at[3];
        nativedraw::ToModel(on, place, at);
        const float d[3] = {at[0] - point[0], at[1] - point[1], at[2] - point[2]};
        const float size = std::hypot(d[0], d[1], d[2]);
        if (!(size > 1.0e-3f)) {
            return 1.0f;  // the hand is on it
        }
        best = std::fmax(best, (way[0] * d[0] + way[1] * d[1] + way[2] * d[2]) / size);
    }
    return best;
}

// All of an object along its Z, about where it balances, and whether its far end is a
// point that can stick in the ground.
struct Body {
    Part all;
    float balance;
    bool point;
    bool curved = true;  // the katana's curve toward its +Y; the tanto is straight
    // weapon_physics.txt (WeaponPhysics.h MakeShape): kg (0: 1.1 kg a metre), and its guard's
    // radius in cm (0: none, as a scabbard).
    float mass = 0.0f;
    float guard = 0.0f;
};
inline constexpr Body kKatana{{-23.7f, 85.6f}, 12.0f, true, true, 1.2f, 3.8f};
inline constexpr Body kScabbard{{-15.4f, 88.5f}, 36.5f, false, true, 0.5f, 0.0f};

// A point sticks in when it goes into the ground at least this fast, and within 45
// degrees of straight in. Or when it was already in the ground, and let go slowly.
inline constexpr float kStickCos = weaponphysics::kStickCos;
// A death's drop turns point-down this often (Fallen::PointDown; the owner, 2026-12-03).
inline constexpr float kDeathPointDownChance = 1.0f / 3.0f;
inline constexpr float kStickSpeed = weaponphysics::kStickSpeed;  // cm/s into the ground: it goes in least
inline constexpr float kStickFast = weaponphysics::kStickFast;    // and most
inline constexpr float kStickLeast = weaponphysics::kStickLeast;  // cm in, along the point
inline constexpr float kStickMost = weaponphysics::kStickMost;
inline constexpr float kPlantLeast = 3.0f;     // cm in the ground when it was let go
inline constexpr float kPlantMost = 30.0f;
inline constexpr float kPlantSpeed = 150.0f;   // cm/s at most, any way
inline constexpr float kMostLate = 0.08f;      // s: an answer later than this is too late
inline constexpr float kTipNear = 40.0f;       // cm: how far from the ray it can be used

inline constexpr float kEndGap = 3.0f;       // cm from each end to its ray
inline constexpr float kRayUp = 20.0f;       // a ray starts this far above, and 1 cm more
                                             // for each cm along (a 45 degree slope)
inline constexpr float kRayDown = 2000.0f;   // cm down from there
inline constexpr float kAnswerWait = weaponphysics::kAnswerWait;  // s without an answer, then
                                                                  // his feet's height
inline constexpr float kMostRise = 1.19f;    // it lies at 50 degrees at most

// The game's surface types, in the order of its table of names (+0x17B6AC0; WeaponPhysics.h
// has the table). A blade lies down on water and hard things, and can stick in everything
// else, and in what is not known.
using weaponphysics::kNoSurface;
using weaponphysics::kSurfaceCount;
using weaponphysics::kSurfaces;
using weaponphysics::SurfaceName;
inline bool CanStick(int surface) { return weaponphysics::CanStickIn(surface); }

// Where the rays straight down start, and the object's height then. The first three are
// where it would lie. The last is at its point, if it could stick in.
//
// weapon_physics.txt: the first four look down under its points (the fourth under its tip as
// before), and rays 4 to 10 look along the paths of its points (`sweep`, from `from` to `to`,
// through people as GroundRay.h CastSolid; WeaponPhysics.h Shape::sweep). `level` is each
// point's height when asked.
inline constexpr int kRays = 4 + weaponphysics::Shape::kSweeps;
inline constexpr int kTip = 3;
inline constexpr int kFirstSweep = 4;
struct GroundAsk {
    float from[kRays][3];
    bool use[kRays];
    float z;
    float to[kRays][3];
    bool sweep[kRays];
    float level[kRays];
};

struct GroundAnswer {
    bool hit[kRays];
    float height[kRays];
    float normal[kRays][3];
    int surface[kRays];
    float at[kRays][3];  // where it hit (a down ray: under `from`, at `height`)
};

// A line along the ground: its height at the object's origin, and how much it rises for
// each cm. It rests on the two points that would hold it up, and goes under none.
struct RestLine {
    float height = 0.0f;
    float rise = 0.0f;
};
inline bool FindRest(const float at[3], const GroundAnswer& ground, float balance,
                     RestLine* out) {
    int known[3];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        if (ground.hit[i] && std::isfinite(ground.height[i])) {
            known[count++] = i;
        }
    }
    if (count == 0) {
        return false;
    }
    const float* h = ground.height;
    int a = known[0];
    int b = known[count - 1];
    if (count == 3) {
        const float straight = h[0] + (h[2] - h[0]) * (at[1] - at[0]) / (at[2] - at[0]);
        if (h[1] > straight) {  // a hump: it tips over the middle, to its heavier side
            a = balance < at[1] ? 0 : 1;
            b = a + 1;
        }
    }
    float rise = a == b ? 0.0f : (h[b] - h[a]) / (at[b] - at[a]);
    rise = std::fmax(-kMostRise, std::fmin(kMostRise, rise));
    float height = -1.0e30f;
    for (int i = 0; i < count; ++i) {
        height = std::fmax(height, h[known[i]] - rise * at[known[i]]);
    }
    *out = {height, rise};
    return true;
}

class Fallen {
public:
    bool active() const { return active_; }
    bool resting() const { return active_ && resting_; }
    const float* place() const { return place_; }
    bool answered() const { return answered_; }  // by the rays
    const RestLine& line() const { return line_; }
    bool stuck() const { return stuck_; }
    bool inWall() const { return stuck_ && physics_ && rigid_.stats().wall; }  // a tree, a wall
    float depth() const { return depth_; }  // cm in the ground, along its point
    // Under its point if that was known, or else under its middle or an end.
    int surface() const {
        if (physics_) {
            return rigid_.stats().surface;
        }
        return tipKnown_ ? tipSurface_ : surface_;
    }
    // weapon_physics.txt: a rigid body (WeaponPhysics.h), with its numbers for the log.
    bool physics() const { return physics_; }
    const weaponphysics::Rigid& rigid() const { return rigid_; }
    bool TakeBounce(weaponphysics::Bounce* out) { return physics_ && rigid_.TakeBounce(out); }
    // How fast it flies now (cm/s, the world's): for a catch that keeps its speed.
    void Velocity(float out[3]) const {
        const float* v = physics_ ? rigid_.velocity() : velocity_;
        for (int i = 0; i < 3; ++i) {
            out[i] = active_ && !resting_ ? v[i] : 0.0f;
        }
    }

    // Turns it point-down as it falls, over `seconds`, leaning by (`leanX`, `leanY`) (a
    // share of straight down). A death's drop, now and then (the owner, 2026-12-03: "fake
    // it and give it a predefined chance"): the point then goes in where the ground allows.
    void PointDown(float seconds, float leanX, float leanY) {
        if (!active_ || resting_) {
            return;
        }
        std::memcpy(turnFrom_, place_, sizeof(turnFrom_));
        std::memcpy(turnTo_, place_, sizeof(turnTo_));
        float z[3] = {leanX, leanY, -1.0f};
        const float zl = std::hypot(z[0], z[1], z[2]);
        for (float& v : z) {
            v /= zl;
        }
        float x[3] = {place_[0], place_[1], place_[2]};
        const float along = Dot(x, z);
        for (int i = 0; i < 3; ++i) {
            x[i] -= z[i] * along;
        }
        float xl = std::hypot(x[0], x[1], x[2]);
        if (!(xl > 1.0e-3f)) {
            x[0] = 1.0f;
            x[1] = x[2] = 0.0f;
            xl = 1.0f;
        }
        for (float& v : x) {
            v /= xl;
        }
        const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2],
                            z[0] * x[1] - z[1] * x[0]};
        for (int i = 0; i < 3; ++i) {
            turnTo_[i] = x[i];
            turnTo_[4 + i] = y[i];
            turnTo_[8 + i] = z[i];
        }
        if (physics_) {
            rigid_.TurnTo(turnTo_, seconds);
            return;
        }
        turn_ = 0.0f;
        turnTime_ = std::fmax(0.05f, seconds);
    }
    bool turning() const {
        return physics_ ? rigid_.turning() : turnTime_ > 0.0f && turn_ < 1.0f;
    }

    // weapon_physics.txt: as Drop below, as a rigid body with the hand's `spin` (rad/s, the
    // world's; null: none). With the switch off, the old drop.
    bool Drop(const float place[16], const float velocity[3], const float spin[3], float floor,
              const Body& body, const weaponphysics::Config& config) {
        if (!Drop(place, velocity, floor, body)) {
            return false;
        }
        if (!config.on) {
            return true;
        }
        const weaponphysics::Shape shape = weaponphysics::MakeShape(
            body.all.from, body.all.to, body.balance, body.curved, body.mass, body.guard);
        physics_ = rigid_.Start(place, velocity, spin, shape, floor, config);
        rigid_.SetPoint(body.point);
        return true;
    }

    // False, and nothing changes, unless everything can be read. The speed is limited.
    bool Drop(const float place[16], const float velocity[3], float floor,
              const Body& body = kKatana) {
        if (!nativesword::Rigid(place) || !std::isfinite(floor) ||
            !std::isfinite(velocity[0]) || !std::isfinite(velocity[1]) ||
            !std::isfinite(velocity[2])) {
            return false;
        }
        std::memcpy(place_, place, sizeof(place_));
        const float speed = std::hypot(velocity[0], velocity[1], velocity[2]);
        for (int i = 0; i < 3; ++i) {
            velocity_[i] = velocity[i] * (speed > kMostSpeed ? kMostSpeed / speed : 1.0f);
        }
        floor_ = floor;
        body_ = body;
        line_ = {floor, 0.0f};
        up_[0] = up_[1] = 0.0f;
        up_[2] = 1.0f;
        answered_ = false;
        seen_ = place_[14];
        age_ = 0.0f;
        std::memcpy(start_, place_, sizeof(start_));
        slow_ = speed <= kPlantSpeed;
        turn_ = 1.0f;
        turnTime_ = 0.0f;
        tipKnown_ = false;
        tipSurface_ = surface_ = kNoSurface;
        physics_ = false;
        rigid_.Clear();
        tipAsked_ = false;
        missed_ = false;
        stuck_ = false;
        depth_ = 0.0f;
        active_ = true;
        resting_ = false;
        lying_ = 0.0f;
        return true;
    }

    // Which rays it needs now. False once it has landed.
    bool Ask(GroundAsk* ask) const {
        if (!active_ || lying_ > 0.0f || stuck_ || (physics_ && resting_)) {
            return false;
        }
        for (int i = 0; i < kRays; ++i) {
            ask->use[i] = ask->sweep[i] = false;
            ask->level[i] = place_[14];
            for (int k = 0; k < 3; ++k) {
                ask->from[i][k] = ask->to[i][k] = place_[12 + k];
            }
        }
        if (physics_) {
            return PhysicsAsk(ask);
        }
        float along[2], at[3];
        Heading(place_, along);
        Points(at);
        for (int i = 0; i < 3; ++i) {
            ask->from[i][0] = place_[12] + along[0] * at[i];
            ask->from[i][1] = place_[13] + along[1] * at[i];
            // From its height at the last answer, if that is higher. Then it cannot get
            // under the ground while it waits for the next one.
            ask->from[i][2] = std::fmax(seen_, place_[14]) + kRayUp + std::fabs(at[i]);
            ask->use[i] = true;
        }
        // Its point is below its origin whenever it could stick in.
        float tip[3], into[3];
        Tip(place_, tip, into);
        ask->from[kTip][0] = tip[0];
        ask->from[kTip][1] = tip[1];
        ask->from[kTip][2] = std::fmax(seen_, place_[14]) + kRayUp;
        ask->use[kTip] = body_.point && into[2] < 0.0f;
        ask->z = place_[14];
        return true;
    }

    // The answer to one of its own questions. Without a hit, what it knew stays.
    void Answer(const GroundAsk& ask, const GroundAnswer& ground) {
        float at[3];
        Points(at);
        RestLine line;
        if (!active_ || lying_ > 0.0f || stuck_) {
            return;
        }
        if (physics_) {
            PhysicsAnswer(ask, ground);
            return;
        }
        const float* n = ground.normal[kTip];
        tipKnown_ = ask.use[kTip] && ground.hit[kTip] &&
                    std::isfinite(ground.height[kTip]) && std::isfinite(n[0]) &&
                    std::isfinite(n[1]) && n[2] > 0.5f && n[2] < 1.01f;  // not a wall
        if (tipKnown_) {
            tipAt_[0] = ask.from[kTip][0];
            tipAt_[1] = ask.from[kTip][1];
            tipAt_[2] = ground.height[kTip];
            std::memcpy(tipUp_, n, sizeof(tipUp_));
            tipSurface_ = ground.surface[kTip];
            if (!tipAsked_ && Plant()) {
                return;
            }
            tipAsked_ = true;
        }
        if (!FindRest(at, ground, body_.balance, &line)) {
            return;
        }
        line_ = line;
        surface_ = ground.surface[ground.hit[1] ? 1 : ground.hit[0] ? 0 : 2];
        answered_ = true;
        seen_ = ask.z;
        float up[3] = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 3; ++i) {
            const float* n = ground.normal[i];
            if (ground.hit[i] && std::isfinite(n[0]) && std::isfinite(n[1]) && n[2] > 0.5f &&
                n[2] < 1.01f) {  // not a wall
                for (int k = 0; k < 3; ++k) {
                    up[k] += n[k];
                }
            }
        }
        const float size = std::hypot(up[0], up[1], up[2]);
        for (int k = 0; k < 3; ++k) {
            up_[k] = size > 0.5f ? up[k] / size : k == 2 ? 1.0f : 0.0f;
        }
    }

    void Clear() { *this = Fallen(); }

    // equipment.txt (docs/EQUIPMENT-PERSISTENCE.md): a thing that lay at `place` (the world's,
    // as place() gives it) when the game saved, put back there at rest: no fall, no rays (it
    // lay on the ground then), stuck `depth` cm in as it was. Everything that works on a thing
    // that rests works on it (the pick-up, the force pull, MoveTo). False, and nothing changes,
    // unless the place is a frame.
    bool Rest(const float place[16], const Body& body, bool stuck, float depth, int surface) {
        if (!nativesword::Rigid(place) || !std::isfinite(depth)) {
            return false;
        }
        Clear();
        std::memcpy(place_, place, sizeof(place_));
        std::memcpy(landed_, place, sizeof(landed_));
        std::memcpy(flat_, place, sizeof(flat_));
        std::memcpy(start_, place, sizeof(start_));
        body_ = body;
        floor_ = place[14];
        line_ = {place[14], 0.0f};
        seen_ = place[14];
        answered_ = true;
        lying_ = 1.0f;
        turn_ = 1.0f;
        stuck_ = stuck;
        depth_ = stuck ? std::fmax(0.0f, depth) : 0.0f;
        slide_ = 1.0f;
        tipAsked_ = true;
        missed_ = true;
        surface_ = surface;
        tipSurface_ = surface;
        active_ = true;
        resting_ = true;
        return true;
    }

    // Puts a thing that rests at `to` (its origin), turned as it lies (LooseRescue.h: out of
    // the ground). It still rests and stays loose. False, and nothing changes, unless it rests.
    bool MoveTo(const float to[3]) {
        if (!active_ || !resting_ || !std::isfinite(to[0]) || !std::isfinite(to[1]) ||
            !std::isfinite(to[2])) {
            return false;
        }
        const float rise = std::isfinite(place_[14]) ? to[2] - place_[14] : 0.0f;
        for (int i = 0; i < 3; ++i) {
            place_[12 + i] = to[i];
            landed_[12 + i] = flat_[12 + i] = to[i];
            velocity_[i] = 0.0f;
        }
        floor_ = to[2];
        line_.height = std::isfinite(line_.height) ? line_.height + rise : to[2];
        seen_ = to[2];
        return true;
    }

    void Update(float dt) {
        if (!active_ || resting_ || !(dt > 0.0f)) {
            return;
        }
        if (physics_) {
            rigid_.Update(dt);
            rigid_.Place(place_);
            stuck_ = rigid_.stuck();
            depth_ = rigid_.depth();
            resting_ = rigid_.asleep();
            answered_ = answered_ || rigid_.groundKnown();
            if (resting_) {  // its slope, for the log
                const float flat = std::hypot(place_[8], place_[9]);
                line_.rise = flat > 1.0e-3f ? place_[10] / flat : 0.0f;
                line_.height = place_[14];
            }
            return;
        }
        // In short steps, so that a long image cannot fall through the floor.
        for (float left = std::fmin(dt, 0.25f); left > 1.0e-5f && !resting_;) {
            const float step = std::fmin(left, 0.005f);
            left -= step;
            Step(step);
        }
    }

    // How far a point is from the part of it that can be held.
    float Distance(const float point[3], const Part& part) const {
        return active_ ? PartDistance(place_, point, part) : 1.0e9f;
    }

private:
    // weapon_physics.txt: rays straight down under three of its points and its tip, and along
    // the paths of its points (unless `walls 0`).
    bool PhysicsAsk(GroundAsk* ask) const {
        const weaponphysics::Shape& shape = rigid_.shape();
        const int down[kFirstSweep] = {shape.down[0], shape.down[1], shape.down[2], shape.tip};
        for (int k = 0; k < kFirstSweep; ++k) {
            float p[3];
            rigid_.PointAt(down[k], p);
            ask->from[k][0] = p[0];
            ask->from[k][1] = p[1];
            ask->from[k][2] = p[2] + kRayUp;
            ask->level[k] = p[2];
            ask->use[k] = true;
        }
        if (rigid_.config().walls) {
            for (int k = 0; k < kRays - kFirstSweep; ++k) {
                const int i = kFirstSweep + k;
                ask->use[i] = ask->sweep[i] =
                    rigid_.Path(shape.sweep[k], shape.part[k], ask->from[i], ask->to[i]);
            }
        }
        ask->z = place_[14];
        return true;
    }

    void PhysicsAnswer(const GroundAsk& ask, const GroundAnswer& ground) {
        const float* tn = ground.normal[kTip];
        tipKnown_ = ask.use[kTip] && ground.hit[kTip] && std::isfinite(ground.height[kTip]) &&
                    std::isfinite(tn[0]) && std::isfinite(tn[1]) && tn[2] > 0.5f && tn[2] < 1.01f;
        if (tipKnown_) {
            tipAt_[0] = ask.from[kTip][0];
            tipAt_[1] = ask.from[kTip][1];
            tipAt_[2] = ground.height[kTip];
            std::memcpy(tipUp_, tn, sizeof(tipUp_));
            tipSurface_ = ground.surface[kTip];
            if (!tipAsked_ && body_.point && Plant()) {
                rigid_.Freeze(place_, depth_);
                return;
            }
        }
        // Ground no higher than a point was, but by how far it could have sunk in since: not
        // a ledge over it (a point in the ground already is pushed out by the others' planes).
        const float allow = 4.0f + rigid_.speed() * 0.05f;
        tipAsked_ = tipAsked_ || tipKnown_;
        for (int k = 0; k < kFirstSweep; ++k) {
            if (!ask.use[k]) {
                continue;
            }
            const float* n = ground.normal[k];
            const bool ok = ground.hit[k] && std::isfinite(ground.height[k]) &&
                            std::isfinite(n[0]) && std::isfinite(n[1]) && std::isfinite(n[2]) &&
                            n[2] > 0.1f && ground.surface[k] != 8 &&  // not a Body
                            ground.height[k] <= ask.level[k] + allow;
            if (ok) {
                const float at[3] = {ask.from[k][0], ask.from[k][1], ground.height[k]};
                rigid_.SetGround(k, at, n, ground.surface[k]);
                answered_ = true;
            } else {
                rigid_.SetGround(k, nullptr, nullptr, kNoSurface);
            }
        }
        for (int i = kFirstSweep; i < kRays; ++i) {
            if (ask.use[i] && ask.sweep[i] && ground.hit[i] && ground.surface[i] != 8) {
                rigid_.AddSweep(ground.at[i], ground.normal[i], ground.surface[i]);
            }
        }
        seen_ = ask.z;
    }

    // Its point, and the way it goes in. The blade is curved, toward its +Y.
    void Tip(const float place[16], float at[3], float into[3]) const {
        const float end = body_.all.to;
        if (!body_.curved) {
            const float local[3] = {0.0f, 0.0f, end};
            nativedraw::ToModel(local, place, at);
            for (int i = 0; i < 3; ++i) {
                into[i] = place[8 + i];
            }
            return;
        }
        const float past = end - nativedraw::kLevel;
        const float local[3] = {0.0f, nativedraw::CurveY(end, nativedraw::kCurve), end};
        const float lean =
            past / std::sqrt(nativedraw::kCurve * nativedraw::kCurve - past * past);
        const float size = std::hypot(1.0f, lean);
        nativedraw::ToModel(local, place, at);
        for (int i = 0; i < 3; ++i) {
            into[i] = (lean * place[4 + i] + place[8 + i]) / size;
        }
    }

    static float Dot(const float a[3], const float b[3]) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }

    // How far a point is out of the ground at its tip's ray. False if that is too far away.
    bool Above(const float point[3], float* out) const {
        if (!tipKnown_ ||
            std::hypot(point[0] - tipAt_[0], point[1] - tipAt_[1]) > kTipNear) {
            return false;
        }
        const float to[3] = {point[0] - tipAt_[0], point[1] - tipAt_[1],
                             point[2] - tipAt_[2]};
        *out = Dot(to, tipUp_);
        return true;
    }


    // Pushed into the ground by hand, and let go there: it stays exactly there.
    bool Plant() {
        float tip[3], into[3], above = 0.0f;
        Tip(start_, tip, into);
        const float straight = -Dot(into, tipUp_);
        if (!slow_ || straight < kStickCos || !CanStick(tipSurface_) ||
            !Above(tip, &above)) {
            return false;
        }
        const float depth = -above / straight;
        if (depth < kPlantLeast || depth > kPlantMost) {
            return false;
        }
        std::memcpy(place_, start_, sizeof(place_));
        depth_ = depth;
        stuck_ = resting_ = true;
        return true;
    }

    // Point first and fast enough: goes back to where it touched the ground, and in.
    bool Stick() {
        float tip[3], into[3], above = 0.0f;
        Tip(place_, tip, into);
        if (!body_.point || missed_ || !Above(tip, &above) || above > 0.0f) {
            return false;
        }
        // Only its speed when it touched the ground counts. It has one chance: it gets
        // faster below the ground, and must not stick there instead.
        missed_ = true;
        const float now = -Dot(velocity_, tipUp_);
        const float pull = kGravity * tipUp_[2];
        const float square = now * now + 2.0f * pull * above;  // above is 0 or less
        if (!(now > 0.0f) || !(square > 0.0f) || -Dot(into, tipUp_) < kStickCos ||
            !CanStick(tipSurface_)) {
            return false;
        }
        const float speed = std::sqrt(square);
        const float back = (now - speed) / pull;  // s since it touched the ground
        if (speed < kStickSpeed || back > kMostLate) {
            return false;
        }
        const float share =
            std::fmin(1.0f, (speed - kStickSpeed) / (kStickFast - kStickSpeed));
        depth_ = kStickLeast + (kStickMost - kStickLeast) * share;
        for (int i = 0; i < 3; ++i) {
            place_[12 + i] -= velocity_[i] * back;
            if (i == 2) {
                place_[14] -= 0.5f * kGravity * back * back;
            }
            slideFrom_[i] = place_[12 + i];
            slideWay_[i] = into[i];
            velocity_[i] = 0.0f;
        }
        slideTime_ = std::fmax(0.03f, 2.0f * depth_ / speed);  // slows down evenly
        slide_ = 0.0f;
        stuck_ = true;
        return true;
    }

    void Step(float dt) {
        if (stuck_) {
            slide_ = std::fmin(1.0f, slide_ + dt / slideTime_);
            const float in = depth_ * (1.0f - (1.0f - slide_) * (1.0f - slide_));
            for (int i = 0; i < 3; ++i) {
                place_[12 + i] = slideFrom_[i] + slideWay_[i] * in;
            }
            resting_ = slide_ >= 1.0f;
            return;
        }
        if (turning()) {  // PointDown: its turn, the place kept
            turn_ = std::fmin(1.0f, turn_ + dt / turnTime_);
            const float share = 1.0f - (1.0f - turn_) * (1.0f - turn_);
            const float at[3] = {place_[12], place_[13], place_[14]};
            nativedraw::Blend(turnFrom_, turnTo_, share, place_);
            place_[12] = at[0];
            place_[13] = at[1];
            place_[14] = at[2];
            // Its point must not reach the ground half turned (one chance to stick): the
            // rest of the turn then happens at once.
            float tip[3], into[3], above = 0.0f;
            Tip(place_, tip, into);
            if (turn_ < 1.0f && Above(tip, &above) && above <= 2.0f) {
                std::memcpy(place_, turnTo_, 12 * sizeof(float));
                turn_ = 1.0f;
            }
        }
        float flat[16];
        LieDown(flat);
        const float floor = flat[14];
        const bool ready = answered_ || age_ >= kAnswerWait || lying_ > 0.0f;
        age_ += dt;
        if (!ready || place_[14] > floor) {
            velocity_[2] -= kGravity * dt;
            for (int i = 0; i < 3; ++i) {
                place_[12 + i] += velocity_[i] * dt;
            }
        }
        if (lying_ == 0.0f && Stick()) {
            return;
        }
        if (lying_ > 0.0f || (ready && place_[14] <= floor)) {  // landed, and lies down
            if (lying_ == 0.0f) {
                place_[14] = floor;
                velocity_[0] = velocity_[1] = velocity_[2] = 0.0f;
                std::memcpy(landed_, place_, sizeof(landed_));
                LieDown(flat_);
            }
            lying_ = std::fmin(1.0f, lying_ + dt / 0.25f);
            nativedraw::Blend(landed_, flat_, lying_, place_);
            resting_ = lying_ >= 1.0f;
        }
    }

    // Where its three rays are along it.
    void Points(float at[3]) const {
        at[0] = body_.all.from + kEndGap;
        at[2] = body_.all.to - kEndGap;
        at[1] = 0.5f * (at[0] + at[2]);
    }

    // Which way it would lie, seen from above.
    static void Heading(const float from[16], float out[2]) {
        float size = std::hypot(from[8], from[9]);
        if (size > 0.1f) {
            out[0] = from[8] / size;
            out[1] = from[9] / size;
            return;
        }
        // Standing on its tip or handle: falls the way it faces.
        size = std::hypot(from[0], from[1]);
        out[0] = from[0] / size;
        out[1] = from[1] / size;
    }

    // The same place and direction, with the blade along the ground.
    void LieDown(float out[16]) const {
        std::memcpy(out, place_, 16 * sizeof(float));
        float along[2];
        Heading(place_, along);
        const float size = std::hypot(1.0f, line_.rise);
        const float z[3] = {along[0] / size, along[1] / size, line_.rise / size};
        // X is the widest side: out of the ground or into it, whichever is nearer, so it
        // lies on its side.
        const float dot = up_[0] * z[0] + up_[1] * z[1] + up_[2] * z[2];
        float x[3] = {up_[0] - dot * z[0], up_[1] - dot * z[1], up_[2] - dot * z[2]};
        const float length = std::hypot(x[0], x[1], x[2]);
        const float side = place_[2] < 0.0f ? -1.0f : 1.0f;
        const float lift = kThickness / std::fmax(0.5f, x[2] / length);
        for (float& v : x) {
            v *= side / length;
        }
        const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2],
                            z[0] * x[1] - z[1] * x[0]};
        for (int i = 0; i < 3; ++i) {
            out[i] = x[i];
            out[4 + i] = y[i];
            out[8 + i] = z[i];
        }
        out[14] = line_.height + lift;
    }

    bool active_ = false;
    bool resting_ = false;
    float turnFrom_[16] = {};  // PointDown: from, to, how far (0 to 1) and over how long
    float turnTo_[16] = {};
    float turn_ = 1.0f;
    float turnTime_ = 0.0f;
    float place_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float landed_[16] = {};
    float flat_[16] = {};
    float velocity_[3] = {};
    float floor_ = 0.0f;
    float lying_ = 0.0f;
    Body body_ = kKatana;
    RestLine line_;
    float up_[3] = {0.0f, 0.0f, 1.0f};  // out of the ground
    bool answered_ = false;
    float seen_ = 0.0f;  // its height when it asked what was last answered
    float age_ = 0.0f;
    float start_[16] = {};  // where it was let go
    bool slow_ = false;     // and how
    bool tipKnown_ = false;
    bool tipAsked_ = false;  // Plant has had its one chance
    bool missed_ = false;    // and so has Stick
    float tipAt_[3] = {};    // on the ground, under its point
    float tipUp_[3] = {0.0f, 0.0f, 1.0f};
    int tipSurface_ = kNoSurface;
    int surface_ = kNoSurface;
    bool stuck_ = false;
    float depth_ = 0.0f;
    float slide_ = 0.0f;
    float slideTime_ = 0.03f;
    float slideFrom_[3] = {};
    float slideWay_[3] = {};
    bool physics_ = false;  // weapon_physics.txt
    weaponphysics::Rigid rigid_;
};

// How fast a hand has moved over its last 0.1 s, for a throw.
class HandSpeed {
public:
    void Add(const float point[3], float dt) {
        if (!(dt > 0.0f && dt <= 0.1f) || !std::isfinite(point[0]) ||
            !std::isfinite(point[1]) || !std::isfinite(point[2])) {
            *this = HandSpeed();  // a gap: the old places say nothing about its speed now
            return;
        }
        if (!known_) {
            std::memcpy(last_, point, sizeof(last_));
            known_ = true;
            return;
        }
        const float share = 1.0f - std::exp(-dt / 0.04f);
        for (int i = 0; i < 3; ++i) {
            velocity_[i] += ((point[i] - last_[i]) / dt - velocity_[i]) * share;
            last_[i] = point[i];
        }
    }
    const float* velocity() const { return velocity_; }

private:
    bool known_ = false;
    float last_[3] = {};
    float velocity_[3] = {};
};

// Brings it from where it was to the hand, smoothly. The hand can move meanwhile.
class ForcePull {
public:
    bool active() const { return active_; }

    // A catch (the weapon system, ThrowRelease.h W4): from where it was caught at its flight's
    // `velocity`, along a Hermite curve that leaves at that speed and arrives in the hand in
    // `seconds` (HandAttach.h GlideSeconds), so it never stops in mid-air.
    bool StartGlide(const float from[16], const float velocity[3], float seconds) {
        if (!glide_.Start(from, seconds, velocity)) {
            return false;
        }
        gliding_ = true;
        active_ = true;
        return true;
    }

    bool Start(const float from[16], float distance, float speed) {
        if (!nativesword::Rigid(from) || !std::isfinite(distance)) {
            return false;
        }
        std::memcpy(from_, from, sizeof(from_));
        // Within reach it snaps in (ForcePull.h SnapSeconds); beyond, the pull's law.
        seconds_ = distance <= kReach
                       ? weapon::SnapSeconds(distance)
                       : std::fmax(kPullNear, std::fmin(kPullFar, distance)) / ValidPullSpeed(speed);
        time_ = 0.0f;
        gliding_ = false;
        active_ = true;
        return true;
    }

    // Where it is now, on its way to `hand`. False, and `out` untouched, when it is there.
    bool Update(float dt, const float hand[16], float out[16]) {
        if (!active_) {
            return false;
        }
        if (gliding_) {
            if (!glide_.Update(dt, hand, out)) {
                active_ = gliding_ = false;
                return false;
            }
            return true;
        }
        time_ += dt > 0.0f ? dt : 0.0f;
        if (time_ >= seconds_ ||
            !nativedraw::Blend(from_, hand, nativedraw::SmoothStep(0.0f, seconds_, time_), out)) {
            active_ = false;
            return false;
        }
        return true;
    }

private:
    bool active_ = false;
    float from_[16] = {};
    float seconds_ = kPullNear / kPullSpeed;
    float time_ = 0.0f;
    bool gliding_ = false;
    attach::Blend glide_;
};

enum class Moved {
    No,
    Travelled,
    Loaded,
};

// Tells fast travel from dying and from loading a save. All of them restart the game's
// clock (headset, 2026-11-30: 121 after a fast travel and 82 after what was probably a
// death), so the player's own steps decide: START in play opens the map, and Y on it
// travels. This is from ONE real fast travel, so it is temporary. The game has a
// FastTravel restart flag (0x10, see 0x8320A0), but where it is kept was not found.
class TravelWatch {
public:
    // Call it for every image in play. Times are in ms: `start` and `y` are the last
    // presses, or 0.
    Moved Update(int32_t clock, uint64_t now, uint64_t start, uint64_t y) {
        Moved moved = Moved::No;
        if (known_ && clock < clock_) {
            const bool map = start != 0 && start + kBefore >= last_ && start <= last_ + kAfter;
            moved = map && y > start && y <= now ? Moved::Travelled : Moved::Loaded;
        }
        known_ = true;
        clock_ = clock;
        last_ = now;
        return moved;
    }

private:
    static constexpr uint64_t kBefore = 1500;  // START to the last image in play
    static constexpr uint64_t kAfter = 1000;
    bool known_ = false;
    int32_t clock_ = 0;
    uint64_t last_ = 0;
};

}  // namespace tsv::nativedrop
