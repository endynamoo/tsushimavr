#pragma once

// Reins you grab to ride (reins.txt, off without the file). No game or XR code here, so it is
// tested on its own (tests/reins_selftest.cpp); CameraProbe.cpp measures where the hands are
// on the horse (MeasureReins) and HeadTracking.cpp feeds this and sends the stick
// (TakeReins, SteerByReins).
//
// The reins are a short bar in front of the saddle: two points, one for each hand, a set
// distance ahead of Jin's hips, above them and to each side, in the horse's frame. A grip
// pressed within reach of that bar takes the reins, and they are held until it is let go.
// While either hand holds them, the hands steer and the stick no longer does:
//
//   pull one side back (both hands)   turn to that side (a direct rein, as on a real horse)
//   move the hands to a side          turn to that side (a neck rein; the only steering
//                                     with one hand)
//   pull both back                    slow down, and past `brakeFull` stop (no stick)
//   nothing                           go on at `go` (the stick pushed forward is the
//                                     same, and pushed further it goes faster)
//
// Why the pull and not twisting both hands like handlebars: a controller's roll is noisy
// while it is held loosely and turns with the wrist as the arm moves, but how far back a
// hand is moves only when the player means it, and it is what a rider does. The sideways
// move is added because one hand alone cannot pull "one side".
//
// Each hand's own grab point is its straight: a hand steers by how far it moved from where
// it took the reins, so the anchor need not be exact. The anchor only decides what a press
// takes.
//
// Who wins a grip (priority, highest first):
//   1. what the hand already holds: the drawn sword or its handle (right), the scabbard
//      (left), a gadget, the bow (LT or the left grip). Those hands never take the reins.
//   2. the reins, for a press that starts within `reach` of them while riding, whatever
//      gadget is near (bouts 106 to 108, the owner: a grip pressed at the reins took a kunai
//      and hurt the horse; the kunai lies on the left forearm, by a left hand on them). The left hand
//      takes them whatever the scabbard's anchor says (it took the scabbard there): in the
//      saddle the sword is drawn with the right hand alone (HorseSword.h). Only the right
//      hand gives way, to the hilt, when the press is nearer the hilt than the reins, so that
//      the horse's one-handed draw keeps working.
//   3. a press within `guard` of them (further than `reach`) that is nearer the reins than
//      the hilt (right) and any gadget the hand takes: the reins too.
//   4. everything else (the sword's draw at the hilt, the bow grips, the gadgets), as before.
// A grip that holds the reins reaches nothing else: not the game (LB/RB), the sword, the
// bow, nor the gadgets. One hand is enough (the owner: "Should just be one grip, either
// or"): either one holds and steers them alone, by moving to a side.
//
// Getting on and off with them is ReinMount.h: a grip that took the reins on foot and is
// still held when he is in the saddle holds them (Input::carry) without a new press.
//
// Later (not now): a flick of both hands (mushing) for the gallop. Output::gallop is its
// place: HeadTracking presses the stick click (L3) while it is true, as the game's gallop.
//
// reins.txt (all numbers optional, each out of range keeps its default):
//   <forward cm> <up cm> <half width cm> <reach cm> <pull cm> <side cm> <brake start cm>
//   <brake full cm> <go 0-1> <dead cm> <smooth s> <guard cm>
//
// Tuned after bout 65 (2026-12-03). The hands held the reins 29 to 37 cm ahead of the hips
// and 20 to 25 above them, while the bar was 10 up; and the hilt, in the saddle, was taken
// with the right hand 13 cm ahead and 38 up, only about 23 cm from a hand on the reins. So
// the bar is now where the hands were (36 ahead, 24 up), about 27 cm from the hilt, and a
// press that is nearer to the hilt or the scabbard than to the reins is the sword's
// (Pose::other). The steering was twitchy: 9 cm of one hand sideways gave 41 degrees, and
// 2 to 3 cm of drift flipped it between left, right and straight. Now `dead` cm of drift
// steers nothing, a full turn needs more (25 cm of pull, 30 sideways), the steer is
// smoothed over `smooth` seconds, and a turn ends only below half of what started it.

#include <cmath>

namespace tsv::reins {

struct Config {
    bool on = false;
    float forward = 36.0f;    // the reins ahead of Jin's hips, cm (bout 65: 30)
    float up = 24.0f;         // above them (10)
    float halfWidth = 12.0f;  // each hand's point to the side of the middle (10)
    float reach = 16.0f;      // a press this close to the bar takes them (18)
    float pull = 25.0f;       // one hand this much further back than the other: a full turn (15)
    float side = 30.0f;       // the hands this far to a side: a full turn (20)
    float brakeStart = 10.0f;  // both hands back this far: it starts to slow (8)
    float brakeFull = 22.0f;  // and here it stops (20)
    float go = 1.0f;          // the stick sent forward while held (0: the stick gives speed)
    float dead = 3.0f;        // cm of a hand's drift (sideways, or one pulled) that steers nothing
    float smooth = 0.2f;      // s over which the steer follows the hands (0: at once)
    float guard = 26.0f;      // past `reach`, a press nearer the reins than anything else
};

inline bool Same(const Config& a, const Config& b) {
    return a.on == b.on && a.forward == b.forward && a.up == b.up &&
           a.halfWidth == b.halfWidth && a.reach == b.reach && a.pull == b.pull &&
           a.side == b.side && a.brakeStart == b.brakeStart && a.brakeFull == b.brakeFull &&
           a.go == b.go && a.dead == b.dead && a.smooth == b.smooth && a.guard == b.guard;
}

inline bool In(float v, float low, float high) {
    return std::isfinite(v) && v >= low && v <= high;
}

inline Config Parse(bool exists, const float* n, int count) {
    Config c;
    c.on = exists;
    const auto take = [&](int i, float low, float high, float* to) {
        if (i < count && In(n[i], low, high)) {
            *to = n[i];
        }
    };
    take(0, -20.0f, 80.0f, &c.forward);
    take(1, -40.0f, 60.0f, &c.up);
    take(2, 0.0f, 40.0f, &c.halfWidth);
    take(3, 5.0f, 50.0f, &c.reach);
    take(4, 3.0f, 50.0f, &c.pull);
    take(5, 3.0f, 60.0f, &c.side);
    take(6, 0.0f, 40.0f, &c.brakeStart);
    take(7, 2.0f, 60.0f, &c.brakeFull);
    take(8, 0.0f, 1.0f, &c.go);
    take(9, 0.0f, 15.0f, &c.dead);
    take(10, 0.0f, 1.0f, &c.smooth);
    take(11, 5.0f, 60.0f, &c.guard);
    if (c.guard < c.reach) {
        c.guard = c.reach;
    }
    if (c.brakeFull < c.brakeStart + 2.0f) {
        c.brakeFull = c.brakeStart + 2.0f;
    }
    return c;
}

// Where the hands are, in the horse's frame (x forward, y left, z up, cm), from Jin's root.
struct Pose {
    bool known = false;   // false: nothing is measured (no pose, or old)
    bool riding = false;  // Jin is on the horse
    float hips[3] = {};
    bool valid[2] = {};
    float hand[2][3] = {};  // the controllers' grips, as Jin's hands
    // cm from each hand to where its grip would take something else (the hilt for the
    // right, the scabbard for the left), -1 when nothing is near or known. A press nearer
    // to that than to the reins is not theirs.
    float other[2] = {-1.0f, -1.0f};
    // cm from each hand to the nearest gadget it would take (TorsoGadgets.h), -1 none.
    float gadget[2] = {-1.0f, -1.0f};
    // On foot: cm from each controller to the reins of his horse (ReinMount.h), -1 unknown.
    float foot[2] = {-1.0f, -1.0f};
};

// Turns `in` (Jin's model space: x forward, y left, z up) by `angle` radians counter-clockwise
// about up: with Jin's heading minus the horse's, into the horse's frame.
inline void ToHorse(const float in[3], float angle, float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    out[0] = in[0] * c - in[1] * s;
    out[1] = in[0] * s + in[1] * c;
    out[2] = in[2];
}

// The two rein points: [0] the left hand's, [1] the right's.
inline void Points(const Config& c, const float hips[3], float out[2][3]) {
    for (int side = 0; side < 2; ++side) {
        out[side][0] = hips[0] + c.forward;
        out[side][1] = hips[1] + (side == 0 ? c.halfWidth : -c.halfWidth);
        out[side][2] = hips[2] + c.up;
    }
}

// cm from `p` to the bar between the rein points.
inline float Distance(const Config& c, const float hips[3], const float p[3]) {
    float at[2][3];
    Points(c, hips, at);
    float d[3], v[3];
    float along = 0.0f, length = 0.0f;
    for (int i = 0; i < 3; ++i) {
        d[i] = at[1][i] - at[0][i];
        v[i] = p[i] - at[0][i];
        along += v[i] * d[i];
        length += d[i] * d[i];
    }
    const float t = length > 0.0f ? std::fmax(0.0f, std::fmin(1.0f, along / length)) : 0.0f;
    float sum = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float e = v[i] - d[i] * t;
        sum += e * e;
    }
    return std::sqrt(sum);
}

enum class Event { None, Near, Took, Carried, Busy, Nearer, Gadget, LetGo, Dismounted };
enum class Mode { Free, Go, Left, Right, Slow, Stop };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Free: return "not held";
        case Mode::Go: return "GO (straight)";
        case Mode::Left: return "TURN LEFT";
        case Mode::Right: return "TURN RIGHT";
        case Mode::Slow: return "SLOW";
        case Mode::Stop: return "STOP";
    }
    return "?";
}

struct Input {
    Pose pose;
    bool grip[2] = {};  // the player's grips
    bool busy[2] = {};  // the hand already holds something (see the priority above)
    // The grip took the reins on foot to get on (ReinMount.h) and is still held: in the
    // saddle it holds them without a new press, wherever the hand is.
    bool carry[2] = {};
    float dt = 0.0f;    // s since the last update, for the smoothing (0: none)
};

struct Output {
    bool held[2] = {};
    Event event[2] = {};
    float distance[2] = {-1.0f, -1.0f};  // cm from the bar, -1 not known
    float back[2] = {};   // cm each held hand is back from where it took the reins
    float sideways = 0.0f;  // cm the held hands are to the left of where they took them
    float steer = 0.0f;  // -1 full right to 1 full left (counter-clockwise, as the stick)
    float brake = 0.0f;  // 0 to 1
    Mode mode = Mode::Free;
    bool gallop = false;  // later: the mushing flick presses L3
    bool any() const { return held[0] || held[1]; }
};

inline constexpr float kTurned = 0.15f;  // a steer past this is a turn, for the log
inline constexpr float kStraight = 0.08f;  // and a turn ends below this
inline constexpr float kFullTurn = 1.57079633f;  // a full steer: the stick fully to the side

class Reins {
public:
    const Output& last() const { return out_; }

    Output Update(const Config& c, const Input& in) {
        Output out;
        const bool riding = c.on && in.pose.known && in.pose.riding;
        for (int side = 0; side < 2; ++side) {
            const bool valid = in.pose.known && in.pose.valid[side];
            out.distance[side] =
                valid ? Distance(c, in.pose.hips, in.pose.hand[side]) : -1.0f;
            const bool within = out.distance[side] >= 0.0f && out.distance[side] <= c.reach;
            const bool guarded = out.distance[side] >= 0.0f && out.distance[side] <= c.guard;
            const bool press = in.grip[side] && !gripWas_[side];
            if (held_[side]) {
                if (!riding) {
                    held_[side] = false;
                    out.event[side] = Event::Dismounted;
                } else if (!in.grip[side]) {
                    held_[side] = false;
                    out.event[side] = Event::LetGo;
                } else if (valid) {
                    for (int i = 0; i < 3; ++i) {
                        offset_[side][i] = in.pose.hand[side][i] - grab_[side][i];
                    }
                }
            } else if (riding && valid && in.grip[side] && in.carry[side] && !in.busy[side]) {
                Take(side, in);  // the grip that got him on
                out.event[side] = Event::Carried;
            } else if (riding && press && guarded) {
                // Only the right hand gives way to the hilt (the left takes the reins, not the
                // scabbard: the draw in the saddle is the right hand's alone).
                const float other = side == 1 ? in.pose.other[side] : -1.0f;
                const float gadget = in.pose.gadget[side];
                const float d = out.distance[side];
                if (in.busy[side]) {
                    out.event[side] = Event::Busy;
                } else if (other >= 0.0f && other < d) {
                    out.event[side] = Event::Nearer;  // the hilt takes it
                } else if (!within && gadget >= 0.0f && gadget < d) {
                    out.event[side] = Event::Gadget;  // past the reach: nearest wins
                } else {
                    Take(side, in);
                    out.event[side] = Event::Took;
                }
            } else if (riding && within && !near_[side] && !in.grip[side] && !in.busy[side]) {
                out.event[side] = Event::Near;
            }
            near_[side] = riding && within;
            gripWas_[side] = in.grip[side];
            out.held[side] = held_[side];
        }
        Steer(c, in.dt, &out);
        out_ = out;
        return out;
    }

    // The left stick sent to the game while the reins are held, from the player's own stick
    // (x right, y forward). False when they are not held, or when the player pulls the stick
    // back (backing up, HorseBack.h): then the stick is left as it is.
    static bool Stick(const Config& c, const Output& out, float realX, float realY, float* x,
                      float* y) {
        if (!out.any()) {
            return false;
        }
        const float real = std::hypot(realX, realY);
        if (std::isfinite(real) && realY < -0.5f && std::fabs(realX) < -realY) {
            return false;
        }
        const float forward = std::isfinite(real) && realY > 0.0f ? std::fmin(1.0f, real) : 0.0f;
        const float size = std::fmax(c.go, forward) * (1.0f - out.brake);
        const float angle = out.steer * kFullTurn;
        *x = -std::sin(angle) * size;
        *y = std::cos(angle) * size;
        return true;
    }

private:
    void Take(int side, const Input& in) {
        held_[side] = true;
        for (int i = 0; i < 3; ++i) {
            grab_[side][i] = in.pose.hand[side][i];
            offset_[side][i] = 0.0f;
        }
    }

    static float Clamp(float v) {
        return std::isfinite(v) ? std::fmax(-1.0f, std::fmin(1.0f, v)) : 0.0f;
    }

    // `v` with `dead` taken off toward 0.
    static float Dead(float v, float dead) {
        return v > dead ? v - dead : v < -dead ? v + dead : 0.0f;
    }

    void Steer(const Config& c, float dt, Output* out) {
        if (!out->any()) {
            steer_ = 0.0f;
            mode_ = Mode::Free;
            return;
        }
        float pulled = 0.0f;  // how far back both hands are (the lesser)
        float sideways = 0.0f;
        int hands = 0;
        for (int side = 0; side < 2; ++side) {
            if (held_[side]) {
                out->back[side] = -offset_[side][0];
                sideways += offset_[side][1];
                pulled = hands == 0 ? out->back[side] : std::fmin(pulled, out->back[side]);
                ++hands;
            }
        }
        sideways /= static_cast<float>(hands);
        out->sideways = sideways;
        float steer = Dead(sideways, c.dead) / c.side;
        if (hands == 2) {
            // The left pulled more: left.
            steer += Dead(out->back[0] - out->back[1], c.dead) / c.pull;
        }
        const float target = Clamp(steer);
        const bool smooth = c.smooth > 0.0f && dt > 0.0f && dt <= 0.5f && mode_ != Mode::Free;
        steer_ = smooth ? steer_ + (target - steer_) * (1.0f - std::exp(-dt / c.smooth)) : target;
        out->steer = Clamp(steer_);
        const float span = c.brakeFull - c.brakeStart;
        out->brake = span > 0.0f
                         ? std::fmax(0.0f, std::fmin(1.0f, (pulled - c.brakeStart) / span))
                         : (pulled >= c.brakeFull ? 1.0f : 0.0f);
        // A turn goes on until the steer is nearly straight, so that a little drift
        // does not flip it.
        const float left = mode_ == Mode::Left ? kStraight : kTurned;
        const float right = mode_ == Mode::Right ? kStraight : kTurned;
        out->mode = out->brake >= 1.0f       ? Mode::Stop
                    : out->brake > 0.0f      ? Mode::Slow
                    : out->steer > left      ? Mode::Left
                    : out->steer < -right    ? Mode::Right
                                             : Mode::Go;
        mode_ = out->mode;
    }

    bool held_[2] = {};
    bool gripWas_[2] = {};
    bool near_[2] = {};
    float grab_[2][3] = {};
    float offset_[2][3] = {};
    float steer_ = 0.0f;  // smoothed
    Mode mode_ = Mode::Free;
    Output out_;
};

}  // namespace tsv::reins
