#pragma once

// Reins you grab to ride (reins.txt, off without the file). No game or XR code here, so it is
// tested on its own (tests/reins_selftest.cpp); CameraProbe.cpp measures where the hands are
// on the horse (MeasureReins) and HeadTracking.cpp feeds this and sends the stick
// (TakeReins, SteerByReins).
//
// The reins are a short bar in front of the saddle: two points, one for each hand, a set
// distance ahead of Jin's hips, above them and to each side, in the horse's frame. A grip
// pressed within reach of that bar takes the reins, and they are held until it is let go.
// While either hand holds them, the hands steer (ReinSteer.h; loosened after bout 131):
//
//   move the hands to a side          turn to that side: the middle of the held hands,
//                                     nothing within `dead` cm, a full turn at `side` (15)
//   pull both back                    slow down, and past `brakeFull` stop (no stick);
//                                     held there 0.5 s, or `reverse` cm further, back up
//                                     (the stick pulled back, as HorseBack.h takes it)
//   flick the reins (snap forward     gallop: the stick click (L3) when the horse is not
//   and down), or push both forward   galloping yet; a buzz for each flick that counts
//   past `push`
//   nothing                           go on at `go` (the stick pushed forward is the
//                                     same, and pushed further it goes faster)
//   the left stick to a side          the stick steers as it is: it always wins
//
// No steering by one hand pulled more than the other (bout 131: too hard to steer by), and
// none by how a hand is turned (a loosely held controller's roll is noise).
//
// Each hand's own grab point is its neutral: a hand steers by how far it moved from where
// it took the reins, so the anchor need not be exact, and while the hand is within the dead
// zone the neutral follows it slowly (`recentre` s), so drift never becomes a turn. A hand
// that takes the reins while the other holds them takes the other's offset as its own, so
// the steer does not jump. The anchor only decides what a press takes.
//
// Who wins a grip (priority, highest first):
//   1. what the hand already holds: the drawn sword or its handle (right), the scabbard
//      (left), a gadget, the bow (the left grip holds it, or the player's LT reaches the game:
//      a finger resting on LT that the mod keeps from the game is no bow; bout 239). Those
//      hands never take the reins.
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
// The gallop (bout 134, the owner: "when I do this mushing with my hands it should sprint ...
// it's kind of confusing"; he had clicked L3 a second time to stop the sprint, so the game's
// click toggles it). A flick of the reins (Flick in ReinSteer.h: `flick` cm forward and down
// within 0.15 s) or both hands pushed `push` cm forward is a spur (Output::spur, a buzz).
// It clicks L3 (Output::click) only when the horse is slower than kGalloping, so a second
// spur never stops the gallop; the gallop then holds with no more motion.
//
// reins.txt (all numbers optional, each out of range keeps its default):
//   <forward cm> <up cm> <half width cm> <reach cm> <pull cm, unused> <side cm>
//   <brake start cm> <brake full cm> <go 0-1> <dead cm> <smooth s> <guard cm> <recentre s>
//   <push cm, 0 none> <reverse cm past the stop, 0 never> <flick cm, 0 none>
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
// Bout 131 (2026-12-04), "looser controls ... as easy as possible": the sideways move alone
// steers, saturating at 15 cm on a smooth curve after a 4 cm dead zone, smoothed over 0.35 s,
// and the neutral recentres within the dead zone.
//
// Bout 239 (2026-12-08), "Sometimes the left hand can't even grab the reins": the presses that
// took were 18 to 23 cm from the rope, the left's refused ones 26 to 32 (past `guard`), and the
// left hand never took the left rein. The rope was measured as the physics has it (13 points,
// sagging) while the player reaches for the rein as drawn (its 3 joints a rein: straight lines),
// so the reins are now both (Pose::ropeDrawn), whichever is nearer, and `guard` 26 -> 30 (the
// reach stays 16: the hilt in the saddle is 27 cm from the reins' bar). A press near the reins in the saddle is spared by the fist gate (SparesFistGate), and
// every press that takes nothing is logged with why (Event::Far too).
//
// Bout 234 (2026-12-08), "the motion controls need a complete rework ... natural and simple":
// by default the held reins steer by their motions (ReinGesture.h, `steer gesture` in
// reins.txt): push forward to go at a trot, pull back to slow and stop, move to a side to turn,
// whip the reins for one step faster (trot, canter, gallop), and with no whip the gait settles
// back. `steer old` in reins.txt brings back the rules above (push, flick and `go`).

#include <cmath>

#include "game/ReinGesture.h"
#include "game/ReinSteer.h"

namespace tsv::reins {

struct Config {
    bool on = false;
    float forward = 36.0f;    // the reins ahead of Jin's hips, cm (bout 65: 30)
    float up = 24.0f;         // above them (10)
    float halfWidth = 12.0f;  // each hand's point to the side of the middle (10)
    float reach = 16.0f;      // a press this close to the reins takes them (18)
    float pull = 25.0f;       // unused since bout 131 (was: one hand pulled more, a turn)
    float side = 13.0f;       // the hands this far to a side: a full turn (bout 131: 15)
    float brakeStart = 10.0f;  // both hands back this far: it starts to slow (8)
    float brakeFull = 22.0f;  // and here it stops (20)
    float go = 1.0f;          // the stick sent forward while held (0: the stick gives speed)
    float dead = 2.0f;        // cm of the hands' drift sideways that steers nothing (4)
    float smooth = 0.1f;      // s over which the steer follows the hands (0: at once) (0.35)
    float guard = 30.0f;      // past `reach`, a press nearer the reins than anything else
                              // (bout 239: 26)
    float recentre = 6.0f;    // s for the neutral to follow a hand in the dead zone (0: never)
    float push = 18.0f;       // both hands this far forward: a spur (0: never) (bout 131: 12)
    float reverse = 8.0f;     // pulled this far past `brakeFull`: back up at once (0: never)
    float flick = 12.0f;      // both hands flicked this far in 0.15 s: a spur (0: never) (7)
    reingesture::Config gesture;  // reins.txt's words: steer gesture (the default) or old
};

inline constexpr float kGalloping = 650.0f;  // cm/s: faster than a full stick (420 to 490)
inline constexpr float kReverseHold = 0.5f;  // s held past the stop: back up

inline bool Same(const Config& a, const Config& b) {
    return a.on == b.on && a.forward == b.forward && a.up == b.up &&
           a.halfWidth == b.halfWidth && a.reach == b.reach && a.pull == b.pull &&
           a.side == b.side && a.brakeStart == b.brakeStart && a.brakeFull == b.brakeFull &&
           a.go == b.go && a.dead == b.dead && a.smooth == b.smooth && a.guard == b.guard &&
           a.recentre == b.recentre && a.push == b.push && a.reverse == b.reverse &&
           a.flick == b.flick && reingesture::Same(a.gesture, b.gesture);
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
    take(12, 0.0f, 60.0f, &c.recentre);
    take(13, 0.0f, 40.0f, &c.push);
    take(14, 0.0f, 40.0f, &c.reverse);
    take(15, 0.0f, 30.0f, &c.flick);
    if (c.guard < c.reach) {
        c.guard = c.reach;
    }
    if (c.side < c.dead + 2.0f) {
        c.side = c.dead + 2.0f;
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
    // The reins as they are seen (bout 139, the owner reached where the rein is and was 24 to
    // 30 cm from the bar): each one from its hand end to the bit, in the horse's frame. A press
    // near either line takes them too.
    bool rein = false;
    float reinEnd[2][3] = {};
    float reinBit[2][3] = {};
    // The free reins as drawn (ReinFree.h, auto_grab off): each rope, bit first, in the horse's
    // frame. When known, only they are the reins: a press near them takes them, the bar no more.
    static constexpr int kRopeMost = 20;
    bool rope = false;
    int ropePoints[2] = {0, 0};
    float ropeLine[2][kRopeMost][3] = {};
    // And each rein as it is drawn (its joints, bit first: straight between them, where the
    // player sees it; bout 239), in the horse's frame. 0 points: not known.
    static constexpr int kDrawnMost = 8;
    int drawnPoints[2] = {0, 0};
    float ropeDrawn[2][kDrawnMost][3] = {};
};

// cm from `p` to the segment from `a` to `b`.
inline float SegmentDistance(const float p[3], const float a[3], const float b[3]) {
    float d[3], v[3];
    float along = 0.0f, length = 0.0f;
    for (int i = 0; i < 3; ++i) {
        d[i] = b[i] - a[i];
        v[i] = p[i] - a[i];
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

// cm from `p` to the reins: the bar, or either rein as it is seen, whichever is nearer. With
// the free reins known, only they: each rein's rope and its drawn line. `side` (when given): the
// rein nearest, 0 left, 1 right, -1 the bar.
inline float ReinDistance(const Config& c, const Pose& pose, const float p[3], int* side = nullptr) {
    if (side) {
        *side = -1;
    }
    if (pose.rope) {
        float d = -1.0f;
        const auto line = [&](const float (*pts)[3], int n, int most, int r) {
            for (int i = 0; i + 1 < n && i + 1 < most; ++i) {
                const float s = SegmentDistance(p, pts[i], pts[i + 1]);
                if (std::isfinite(s) && (d < 0.0f || s < d)) {
                    d = s;
                    if (side) {
                        *side = r;
                    }
                }
            }
        };
        for (int r = 0; r < 2; ++r) {
            line(pose.ropeLine[r], pose.ropePoints[r], Pose::kRopeMost, r);
            line(pose.ropeDrawn[r], pose.drawnPoints[r], Pose::kDrawnMost, r);
        }
        if (d >= 0.0f) {
            return d;
        }
    }
    float d = Distance(c, pose.hips, p);
    if (pose.rein) {
        for (int r = 0; r < 2; ++r) {
            const float s = SegmentDistance(p, pose.reinEnd[r], pose.reinBit[r]);
            if (std::isfinite(s) && s < d) {
                d = s;
                if (side) {
                    *side = r;
                }
            }
        }
    }
    return d;
}

// Far: a press in the saddle too far from the reins to take them (past `guard` and the shield),
// logged so that a press that takes nothing always says why (bout 239).
enum class Event { None, Near, Took, Carried, Busy, Nearer, Gadget, LetGo, Dismounted, Shielded, Far };
enum class Mode { Free, Go, Left, Right, Slow, Stop, Back };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Free: return "not held";
        case Mode::Go: return "GO (straight)";
        case Mode::Left: return "TURN LEFT";
        case Mode::Right: return "TURN RIGHT";
        case Mode::Slow: return "SLOW";
        case Mode::Stop: return "STOP";
        case Mode::Back: return "BACK UP";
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
    float speed = -1.0f;  // the horse's speed, cm/s (-1: not known), for the gallop's click
    // The controllers in the player's own frame (ReinSteer.h StageToRider, cm), for steering
    // (bout 136). Without it, the horse's frame (Pose::hand) is used.
    bool stageValid[2] = {};
    float stage[2][3] = {};
};

// Where a hand is for steering: the player's frame when known, else the horse's.
inline const float* SteerAt(const Input& in, int side) {
    return in.stageValid[side] ? in.stage[side] : in.pose.hand[side];
}
inline bool SteerKnown(const Input& in, int side) {
    return in.stageValid[side] || (in.pose.known && in.pose.valid[side]);
}

struct Output {
    bool held[2] = {};
    bool shield[2] = {};  // a press near the reins, not taken: kept from the sword (bout 137)
    Event event[2] = {};
    float distance[2] = {-1.0f, -1.0f};  // cm from the reins, -1 not known
    int nearest[2] = {-1, -1};           // the rein nearest each hand: 0 left, 1 right, -1 the bar
    float back[2] = {};   // cm each held hand is back from where it took the reins
    float sideways = 0.0f;  // cm the held hands are to the left of where they took them
    float steer = 0.0f;  // -1 full right to 1 full left (counter-clockwise, as the stick)
    float brake = 0.0f;  // 0 to 1
    Mode mode = Mode::Free;
    bool gallop = false;  // both hands pushed forward past `push`
    float forward = 0.0f;  // cm both held hands are pushed forward (the lesser)
    bool spur = false;    // a flick or a push counted now: a buzz
    bool flicked = false;  // that spur was a flick
    bool click = false;   // and the horse was not galloping: click L3 (the game's gallop)
    bool reverse = false;  // pulled past the stop: the stick back (backing up)
    // steer gesture (ReinGesture.h): the gait, why it changed, and the L3 click's reason.
    bool gestureOn = false;
    reingesture::Output gesture;
    reingesture::GaitPress::Click press = reingesture::GaitPress::Click::None;
    bool any() const { return held[0] || held[1]; }
};

inline constexpr float kTurned = 0.15f;  // a steer past this is a turn, for the log
inline constexpr float kStraight = 0.08f;  // and a turn ends below this
inline constexpr float kFullTurn = 1.57079633f;  // a full steer: the stick fully to the side
// In the saddle the hilt takes a press only this near it, and nearer than the reins; a press
// within the guard and kShield more of the reins reaches neither the sword nor the scabbard.
inline constexpr float kHiltMounted = 12.0f;
inline constexpr float kShield = 14.0f;

// The fist gate (FistGate.h) keeps an empty hand's grip from every grab once its trigger is
// squeezed (a fist forming): a rider closing his whole hand round a rein squeezes both (bout 239,
// "sometimes the left hand can't even grab the reins"). In the saddle a hand within the reins'
// guard and shield is not a free fist: its grip reaches the reins (Reins.h then decides, and the
// sword is still kept from it). Not on foot, not with the reins off.
inline bool SparesFistGate(const Config& c, const Pose& pose, int side) {
    if (!c.on || !pose.known || !pose.riding || side < 0 || side > 1 || !pose.valid[side]) {
        return false;
    }
    const float d = ReinDistance(c, pose, pose.hand[side]);
    return d >= 0.0f && d <= c.guard + kShield;
}
inline constexpr float kStickWins = 0.35f;  // the left stick this far to a side steers itself

class Reins {
public:
    const Output& last() const { return out_; }

    Output Update(const Config& c, const Input& in) {
        Output out;
        const bool riding = c.on && in.pose.known && in.pose.riding;
        for (int side = 0; side < 2; ++side) {
            const bool valid = in.pose.known && in.pose.valid[side];
            out.distance[side] =
                valid ? ReinDistance(c, in.pose, in.pose.hand[side], &out.nearest[side]) : -1.0f;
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
                } else if (SteerKnown(in, side)) {
                    const float* at = SteerAt(in, side);
                    for (int i = 0; i < 3; ++i) {
                        offset_[side][i] = at[i] - grab_[side][i];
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
                } else if (other >= 0.0f && other < d && other <= kHiltMounted) {
                    out.event[side] = Event::Nearer;  // the hilt takes it
                } else if (!within && gadget >= 0.0f && gadget < d) {
                    out.event[side] = Event::Gadget;  // past the reach: nearest wins
                } else {
                    Take(side, in);
                    out.event[side] = Event::Took;
                }
            } else if (riding && press && !in.busy[side] && out.distance[side] >= 0.0f &&
                       out.distance[side] <= c.guard + kShield) {
                // Bout 137 (the owner: "I went to grab the rein with my left hand and I also
                // grabbed my sword too; make it harder"): a press this near the reins is kept
                // from the sword and the scabbard unless the hand is right at them, or a gadget
                // is nearer.
                const float other = in.pose.other[side];
                const float gadget = in.pose.gadget[side];
                const float d = out.distance[side];
                if (other >= 0.0f && other <= kHiltMounted && other < d) {
                    out.event[side] = Event::Nearer;  // the hilt (or scabbard) takes it
                } else if (gadget >= 0.0f && gadget < d) {
                    out.event[side] = Event::Gadget;
                } else {
                    shield_[side] = true;
                    out.event[side] = Event::Shielded;
                }
            } else if (riding && press && valid && out.distance[side] >= 0.0f) {
                // Bout 239: every press in the saddle that takes nothing says why.
                out.event[side] = in.busy[side] ? Event::Busy : Event::Far;
            } else if (riding && within && !near_[side] && !in.grip[side] && !in.busy[side]) {
                out.event[side] = Event::Near;
            }
            if (!in.grip[side] || held_[side]) {
                shield_[side] = false;
            }
            out.shield[side] = shield_[side];
            near_[side] = riding && within;
            gripWas_[side] = in.grip[side];
            out.held[side] = held_[side];
        }
        Steer(c, in.dt, in.speed, &out);
        out_ = out;
        return out;
    }

    // The left stick sent to the game while the reins are held, from the player's own stick
    // (x right, y forward). False when they are not held, when the player pulls the stick
    // back (backing up, HorseBack.h), or pushes it to a side (the stick always wins): then
    // the stick is left as it is.
    static bool Stick(const Config& c, const Output& out, float realX, float realY, float* x,
                      float* y) {
        if (!out.any()) {
            return false;
        }
        const float real = std::hypot(realX, realY);
        if (std::isfinite(real) && realY < -0.5f && std::fabs(realX) < -realY) {
            return false;
        }
        if (std::isfinite(realX) && std::fabs(realX) > kStickWins) {
            return false;
        }
        if (out.gestureOn) {
            reingesture::Stick(out.gesture, x, y);
            // The player's own stick pushed further forward still goes faster.
            const float forward =
                std::isfinite(real) && realY > 0.0f && !out.reverse ? std::fmin(1.0f, real) : 0.0f;
            const float size = std::hypot(*x, *y);
            if (forward > size) {
                const float angle = out.steer * kFullTurn;
                *x = -std::sin(angle) * forward;
                *y = std::cos(angle) * forward;
            }
            return true;
        }
        if (out.reverse) {  // pulled past the stop: back up, straight (HorseBack.h)
            *x = 0.0f;
            *y = -1.0f;
            return true;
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
        // With the other hand on them, this one starts where the other has moved to, so the
        // steer (their middle) does not jump.
        const bool other = held_[1 - side];
        const float* at = SteerAt(in, side);
        for (int i = 0; i < 3; ++i) {
            offset_[side][i] = other ? offset_[1 - side][i] : 0.0f;
            grab_[side][i] = at[i] - offset_[side][i];
        }
    }

    static float Clamp(float v) {
        return std::isfinite(v) ? std::fmax(-1.0f, std::fmin(1.0f, v)) : 0.0f;
    }

    void Steer(const Config& c, float dt, float speed, Output* out) {
        if (!out->any()) {
            steer_ = 0.0f;
            mode_ = Mode::Free;
            gallop_ = false;
            reverse_ = false;
            stopped_ = 0.0f;
            flick_.Reset();
            if (c.gesture.on) {
                reingesture::Input none;
                out->gestureOn = true;
                out->gesture = gesture_.Update(c.gesture, none);
            } else {
                gesture_.Reset();
            }
            press_.Reset();
            return;
        }
        if (c.gesture.on) {
            GestureSteer(c, dt, speed, out);
            return;
        }
        gesture_.Reset();
        press_.Reset();
        // Drift: a hand within the dead zone takes its neutral slowly along with it.
        for (int side = 0; side < 2; ++side) {
            if (held_[side]) {
                float* o = offset_[side];
                float* g = grab_[side];
                reinsteer::Recentre(&g[1], &o[1], std::fabs(o[1]) < c.dead, dt, c.recentre);
                const bool calm = o[0] > -c.brakeStart && (!(c.push > 0.0f) || o[0] < c.push);
                reinsteer::Recentre(&g[0], &o[0], calm, dt, c.recentre);
            }
        }
        float pulled = 0.0f;  // how far back both hands are (the lesser)
        float pushed = 0.0f;  // and forward
        float sideways = 0.0f;
        float middle[2] = {0.0f, 0.0f};  // the held hands' middle, forward and up, for the flick
        int hands = 0;
        for (int side = 0; side < 2; ++side) {
            if (held_[side]) {
                out->back[side] = -offset_[side][0];
                sideways += offset_[side][1];
                middle[0] += grab_[side][0] + offset_[side][0];
                middle[1] += grab_[side][2] + offset_[side][2];
                pulled = hands == 0 ? out->back[side] : std::fmin(pulled, out->back[side]);
                pushed = hands == 0 ? -out->back[side] : std::fmin(pushed, -out->back[side]);
                ++hands;
            }
        }
        sideways /= static_cast<float>(hands);
        out->sideways = sideways;
        if (hands != hands_) {  // another hand: its middle jumps, which is no flick
            flick_.Reset();
            hands_ = hands;
        }
        out->forward = pushed;
        const float target = Clamp(reinsteer::Curve(sideways, c.dead, c.side));
        const bool smooth = c.smooth > 0.0f && dt > 0.0f && dt <= 0.5f && mode_ != Mode::Free;
        steer_ = smooth ? steer_ + (target - steer_) * (1.0f - std::exp(-dt / c.smooth)) : target;
        out->steer = Clamp(steer_);
        const float span = c.brakeFull - c.brakeStart;
        out->brake = span > 0.0f
                         ? std::fmax(0.0f, std::fmin(1.0f, (pulled - c.brakeStart) / span))
                         : (pulled >= c.brakeFull ? 1.0f : 0.0f);
        // Backing up: past the stop for kReverseHold, or `reverse` cm further at once; it goes
        // on until the hands come back near the stop.
        stopped_ = out->brake >= 1.0f && dt > 0.0f && dt <= 0.5f ? stopped_ + dt
                   : out->brake >= 1.0f                          ? stopped_
                                                                 : 0.0f;
        if (!(c.reverse > 0.0f)) {
            reverse_ = false;
        } else if (reverse_) {
            reverse_ = pulled >= c.brakeFull - 4.0f;
        } else {
            reverse_ = out->brake >= 1.0f &&
                       (stopped_ >= kReverseHold || pulled >= c.brakeFull + c.reverse);
        }
        out->reverse = reverse_;
        // Spurs: a flick of the reins, or both hands pushed forward (its rising edge).
        const bool was = gallop_;
        gallop_ = out->brake <= 0.0f && reinsteer::Spur(gallop_, pushed, c.push);
        out->gallop = gallop_;
        // Bout 136 ("it shouldn't mush that easily"): both hands, and not while steering.
        const bool flicked = flick_.Update(middle[0] / hands, middle[1] / hands, dt, c.flick);
        out->flicked = flicked && hands == 2 && out->brake <= 0.0f && std::fabs(target) < 0.3f;
        out->spur = out->flicked || (gallop_ && !was);
        out->click = out->spur && !(speed >= kGalloping);
        // A turn goes on until the steer is nearly straight, so that a little drift
        // does not flip it.
        const float left = mode_ == Mode::Left ? kStraight : kTurned;
        const float right = mode_ == Mode::Right ? kStraight : kTurned;
        out->mode = reverse_                 ? Mode::Back
                    : out->brake >= 1.0f     ? Mode::Stop
                    : out->brake > 0.0f      ? Mode::Slow
                    : out->steer > left      ? Mode::Left
                    : out->steer < -right    ? Mode::Right
                                             : Mode::Go;
        mode_ = out->mode;
    }

    // steer gesture: the hands' motions (ReinGesture.h) and the L3 clicks (GaitPress).
    void GestureSteer(const Config& c, float dt, float speed, Output* out) {
        const reingesture::Config& g = c.gesture;
        // Drift: a hand at rest takes its neutral slowly along with it (as above).
        for (int side = 0; side < 2; ++side) {
            if (held_[side]) {
                float* o = offset_[side];
                float* at = grab_[side];
                reinsteer::Recentre(&at[1], &o[1], std::fabs(o[1]) < g.dead, dt, c.recentre);
                const bool calm = o[0] > -g.pull && o[0] < 0.5f * g.push;
                reinsteer::Recentre(&at[0], &o[0], calm, dt, c.recentre);
            }
        }
        reingesture::Input in;
        in.dt = dt;
        in.speed = speed;
        for (int side = 0; side < 2; ++side) {
            in.held[side] = held_[side];
            for (int i = 0; i < 3; ++i) {
                in.off[side][i] = offset_[side][i];
                in.at[side][i] = grab_[side][i] + offset_[side][i];
            }
            out->back[side] = held_[side] ? -offset_[side][0] : 0.0f;
        }
        const reingesture::Output o = gesture_.Update(g, in);
        out->gestureOn = true;
        out->gesture = o;
        out->sideways = o.sideways;
        out->forward = o.forward;
        out->steer = o.steer;
        out->brake = o.brake;
        out->reverse = o.reverse;
        out->gallop = o.gait == reingesture::Gait::Gallop;
        out->spur = o.whip;
        out->flicked = o.whip;
        out->press = press_.Update(out->gallop, speed, dt);
        out->click = out->press != reingesture::GaitPress::Click::None;
        const float left = mode_ == Mode::Left ? kStraight : kTurned;
        const float right = mode_ == Mode::Right ? kStraight : kTurned;
        out->mode = o.reverse                            ? Mode::Back
                    : o.gait == reingesture::Gait::Stand ? Mode::Stop
                    : o.brake > 0.0f                     ? Mode::Slow
                    : out->steer > left                  ? Mode::Left
                    : out->steer < -right                ? Mode::Right
                                                         : Mode::Go;
        mode_ = out->mode;
    }

    reingesture::Gesture gesture_;
    reingesture::GaitPress press_;
    bool held_[2] = {};
    bool gripWas_[2] = {};
    bool shield_[2] = {};
    bool near_[2] = {};
    float grab_[2][3] = {};
    float offset_[2][3] = {};
    float steer_ = 0.0f;  // smoothed
    bool gallop_ = false;
    bool reverse_ = false;
    float stopped_ = 0.0f;  // s held past the stop
    int hands_ = 0;
    reinsteer::Flick flick_;
    Mode mode_ = Mode::Free;
    Output out_;
};

}  // namespace tsv::reins
