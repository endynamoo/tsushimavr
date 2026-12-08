#pragma once

// The free reins (2026-12-08; research and design in
// build/housekeeping/captures/REINS-FREE-2026-12-08.md). The owner: "when you mount the horse,
// your hands don't automatically grab the reins ... grab whichever side of the rein you want
// with either hand, or one hand in the middle ... make sure its physics is not broken".
//
// What put his hands on the reins: the game poses the rein (its own 13-joint skeleton job,
// ReinRope.h) with each hand end in his posed palm (the rider-driven tack, LRein 0x10 and
// RRein 0x20), every image, whatever his hand does. The mod already poses his arms from the
// controllers in the saddle, so the reins were the only thing still glued to him. Where the
// game keeps that switch at run time is not known, so the rein is posed over the game's: each
// image of the rein job, every rein is ours.
//
// Each rein is a rope of kNodes points from its bit, `length` cm long, simulated in the rein
// job's model space (the horse's root: the horse's own run and turn move the rope with it, no
// whip-round), with gravity along the world's down, position-based (Verlet) at a fixed step:
//   - the bit is the game's (the horse's head moves it);
//   - a rein no hand holds hangs from its bit to its rest joint (the saddle front, j2 and j8);
//     a let-go rein's end goes back there over about `settle` s, along the rope (no jump); a
//     held rein's end stays there while the rein past the hand is slack, and lifts off when the
//     hand pulls that part taut;
//   - a held rein: each grab spot (any spot, any hand, either rein; one hand on both, two hands
//     on one) is pinned at palm * offset, the offset taken at the press from where the rope
//     was (so no pop) and eased to within `reach` of the palm over `blendIn` s;
//   - the rope never stretches: a hand further from the bit (or from the grab before it) than
//     the rope between them first slides the rein through the fist (the grab spot moves toward
//     the hand end), and past the hand end the spot stops on the line to the hand (the rein
//     leaves the fist: `taut`);
//   - the rope lies on the horse's neck (a chain of capsules on its neck joints), not in it;
//   - each image's targets are eased across its steps; the speed is capped; a rope that goes
//     non-finite or far is started again from the game's pose, and a (re)start blends from the
//     game's pose over kBlendStart s, so getting on, off and a new horse never pop.
// The job's joints of each rein (rope left/right in reins.txt) are put on the rope at the
// spacing the game had when the rope started.
//
// No game code here: tested in tests/rein_free_selftest.cpp. CameraProbe.cpp (RopeHoldImage)
// reads the rein job, the horse's neck and his palms, and writes the joints.

#include <cmath>
#include <cstring>

#include "game/ReinRope.h"

namespace tsv::reinfree {

using rope::kHands;
using rope::kMostLinks;
using rope::kReins;

inline constexpr int kNodes = 13;                // points of one rope (12 segments)
inline constexpr int kShape = kNodes + 2 * kHands;  // and the grabs between them (an entry
                                                    // and an exit a hand), as drawn
inline constexpr float kStep = 1.0f / 120.0f;    // s
inline constexpr int kMostSteps = 8;             // per image; a longer gap is dropped
inline constexpr int kRounds = 32;               // constraint rounds per step
inline constexpr float kGravity = 980.0f;        // cm/s^2
inline constexpr float kKeep = 0.97f;            // of the speed kept each step (leather, air)
inline constexpr float kMostSpeed = 800.0f;      // cm/s, any point, in the horse's frame
inline constexpr int kNeckMost = 8;
inline constexpr float kAutoScale = 1.2f;        // auto length: this times bit-to-rest
inline constexpr float kShortest = 40.0f, kLongest = 250.0f;
inline constexpr float kBlendStart = 0.4f;       // s, the game's pose to ours at a (re)start
inline constexpr int kPreRoll = 150;             // steps the rope hangs before it is shown
inline constexpr float kResetFar = 1.6f;         // a point this many lengths off the bit: restart
inline constexpr float kNeckMostR = 16.0f;       // cm, the auto neck at most
inline constexpr float kHangSpeed = 80.0f;       // cm/s, the most a free end goes to its rest
inline constexpr float kTautShare = 0.995f;      // of the rope a taut span is laid at
inline constexpr float kSlip = 1.03f;            // a rein slides through the fist this much past
inline constexpr float kLift = 0.999f;           // a held rein's tail this taut lifts its end
inline constexpr float kRelay = 0.9f;            // and this slack lays it back on the saddle
// The fist (rope::Config::fist, bout 234). The axis a held rope runs along through the right
// hand's fist, in its palm frame (the left mirrored: both negated). Both from where the game's
// own grip holds the katana's hilt (HiltAnchor.h kWrist, kFingers, kThumb: 1,075 samples): the
// hilt's middle is 8 to 9 cm from the hand joint, and its axis runs across the curled fingers.
inline constexpr float kFistAxis[3] = {-0.73f, -0.06f, 0.68f};
inline constexpr float kFistIn = 0.25f;          // s, at least, for the spot to ease into the fist
inline constexpr float kArcSpeed = 400.0f;       // cm/s, a drawn joint easing into a fist, most
inline constexpr float kArcBack = 50.0f;         // cm/s, and going back along the rope after
inline constexpr float kJointIn = 0.5f;          // s for a drawn joint to ease into a fist
inline constexpr float kRelease = 0.2f;          // s the drawn rein eases from its held shape
inline constexpr float kAimFull = 0.3f;          // cos: the fist's axis is used fully past this
inline constexpr float kBothApart = 1.0f;        // cm: both reins in one fist, each this off its middle

struct Input {
    float pts[kReins][kMostLinks][3] = {};  // the game's pose of each rein's chain, bit first
    int links[kReins] = {0, 0};
    float rest[kReins][3] = {};             // where a free rein's hand end hangs
    bool restOk[kReins] = {false, false};
    float down[3] = {0.0f, 0.0f, -1.0f};    // the world's down in the rein's model space (unit)
    float neck[kNeckMost][3] = {};          // the horse's neck joints, body to head
    int neckCount = 0;
    float palm[kHands][16] = {};            // his posed palms, the rein's model space
    bool palmOk[kHands] = {false, false};
    bool held[kHands] = {false, false};     // the grip holds the reins (Reins.h)
    float dt = 0.0f;                        // s since the last image
};

struct Grip {
    bool on = false;
    float s = 0.0f;           // cm from the bit along the rope
    float local0[3] = {};     // the spot in the palm frame at the press
    float local[3] = {};      // eased to within reach
    float age = 0.0f;         // s since the press
    float cm = 0.0f;          // the spot's distance from the palm at the press
    float last[3] = {};       // last image's target, for easing across the steps
    bool lastOk = false;
    float fist[3] = {};       // the fist's middle in the palm frame (rope::Config::fist)
    float axis[3] = {};       // the fist's axis in the palm frame, toward the rope's hand end
    float w = 0.0f;           // how far the spot has eased into the fist (0 to 1)
    // The rope through the fist (rope through): half the fist's width, and where the rope was
    // that far before and after the spot at the press (palm frame), eased onto the axis.
    float half = 0.0f;
    float entry0[3] = {};
    float exit0[3] = {};
    float lastPair[2][3] = {};  // last image's entry and exit targets
    bool drawn = false;       // the spot was found on the rein as drawn (its joints), not the rope
    float found = -1.0f;      // cm from the hand (fist or palm) to the rein where it was found
};

struct Hand {
    bool held = false;
    Grip rein[kReins];
};

struct Output {
    bool write[kReins] = {false, false};
    float pts[kReins][kMostLinks][3] = {};
    float line[kReins][kShape][3] = {};   // the rope as it is, for a grip to find (cm, model)
    int lineCount[kReins] = {0, 0};
    bool lineOk[kReins] = {false, false};
    float length[kReins] = {0.0f, 0.0f};
    float taut[kReins] = {1.0f, 1.0f};    // the most a hand was past the rope (1: never)
    float slid[kReins] = {0.0f, 0.0f};    // cm the grab spots slid toward the hand end
    int grabs[kReins] = {0, 0};
    float hang[kReins] = {-1.0f, -1.0f};  // cm from the free end to its rest
    bool lying[kReins] = {false, false};  // its hand end lies at the saddle front
    float blend[kReins] = {0.0f, 0.0f};
    float neck[kReins] = {0.0f, 0.0f};    // cm, the neck's radius in use
    bool reset[kReins] = {false, false};
    bool took[kHands] = {false, false};
    // A grip that holds the reins (Reins.h) but took no rope this image: 1 his palm is not seen,
    // 2 no rope is going (or none was found). 0: none.
    int refused[kHands] = {0, 0};
    bool letGo[kHands] = {false, false};
    int steps = 0;
    // A drawn joint at a grab (the fist): the rope's direction there along the fist's axis, by
    // `aimShare` (0: the chain's own direction). `atGrab` is the hand on it, -1 none.
    float aim[kReins][kMostLinks][3] = {};
    float aimShare[kReins][kMostLinks] = {};
    int atGrab[kReins][kMostLinks] = {};
    int role[kReins][kMostLinks] = {};       // PlaceJoints': 1 entry, 2 exit, 3 middle, 0 none
    float fistOff[kHands] = {-1.0f, -1.0f};  // cm from the fist's middle to the rope, -1 none
    // The most two drawn joints are apart along a held rein next to a hand (cm, -1 none held):
    // the rope through a fist is drawn between joints this close.
    float nearHand[kReins] = {-1.0f, -1.0f};
};

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

inline float Smooth(float t) {
    t = Clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The point `arc` cm along a polyline (clamped to its ends).
inline void AlongArc(const float pts[][3], int n, float arc, float out[3]) {
    if (n <= 0) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    if (n == 1 || !(arc > 0.0f)) {
        std::memcpy(out, pts[0], 3 * sizeof(float));
        return;
    }
    float run = 0.0f;
    for (int i = 0; i + 1 < n; ++i) {
        const float l = rope::Apart(pts[i], pts[i + 1]);
        if (run + l >= arc && l > 1.0e-6f) {
            rope::Lerp3(pts[i], pts[i + 1], (arc - run) / l, out);
            return;
        }
        run += l;
    }
    std::memcpy(out, pts[n - 1], 3 * sizeof(float));
}

// The nearest point of the chain of capsules' axis (`neck`, n points) to p, and its distance.
inline float NearestOnNeck(const float neck[][3], int n, const float p[3], float at[3]) {
    float best = -1.0f;
    for (int i = 0; i + 1 < n; ++i) {
        float q[3];
        const rope::Spot s = rope::Closest(neck + i, 2, p);
        if (s.seg < 0) {
            continue;
        }
        std::memcpy(q, s.at, sizeof(q));
        if (best < 0.0f || s.cm < best) {
            best = s.cm;
            std::memcpy(at, q, sizeof(q));
        }
    }
    return best;
}

// The spot of a curve (a polyline, `arcs` its points' places along the rope, cm from the bit)
// nearest `p`: its place along the rope, not the nearest point's. seg -1 when it has none.
struct CurveSpot {
    int seg = -1;
    float arc = 0.0f;
    float cm = -1.0f;
    float at[3] = {};
};
inline CurveSpot NearestOnCurve(const float pts[][3], const float arcs[], int n, const float p[3]) {
    CurveSpot out;
    if (n < 2 || !rope::Finite3(p)) {
        return out;
    }
    const rope::Spot s = rope::Closest(pts, n, p);
    if (s.seg < 0 || !std::isfinite(s.cm)) {
        return out;
    }
    out.seg = s.seg;
    out.arc = arcs[s.seg] + s.t * (arcs[s.seg + 1] - arcs[s.seg]);
    out.cm = s.cm;
    std::memcpy(out.at, s.at, sizeof(out.at));
    return out;
}

// A grip pulled further from the one before it (or the bit, at `prevS`) than the rope between
// them (`need` cm, straight): its middle `s` slides along the rope toward the hand end so that
// its entry (`half` before it) has the rope it needs, a little more (kSlip); never back, never
// past `cap`.
inline float SlideGrip(float prevS, float need, float s, float half, float cap) {
    const float want = prevS + need * kSlip + half;
    return Clamp(want, s, cap > s ? cap : s);
}

// Where a rein's drawn joints go along the rope (cm from the bit), with `k` grips on it (their
// middles `s`, bit first, and their hands). Joint 0 is the bit. With `half` > 0 and two joints
// a grip to spare, each grip has two: its entry (s - half) and its exit (s + half), so the rope
// runs straight through the fist between two joints; with fewer, each grip has one, at its
// middle (the grips nearest the hand end first when there are more grips than joints). The
// joints left over are spread along the rope where it is longest between two of them (from the
// bit, between the grips and past the last: the tail, its last joint at the rope's end), so the
// joints near the hands are close (2 * half apart) and none is wasted. With no grip: the
// game's spacing (`frac`). `atGrab`: the hand at each joint, -1 none; `role`: 1 entry, 2 exit,
// 3 the middle, 0 none.
inline void PlaceJoints(int n, float L, const float frac[], int k, const float s[],
                        const int hand[], float half, float arcs[], int atGrab[], int role[]) {
    for (int j = 0; j < n; ++j) {
        arcs[j] = frac[j] * L;
        atGrab[j] = -1;
        role[j] = 0;
    }
    const int slots = n - 1;
    if (k <= 0 || slots <= 0 || !(L > 0.0f)) {
        return;
    }
    constexpr int kMost = rope::kMostLinks;
    float at[kMost];
    int who[kMost], what[kMost];
    int count = 0;
    const bool pair = half > 0.0f && slots >= 2 * k;
    const int first = slots >= k ? 0 : k - slots;  // too few joints: the last grips have them
    for (int i = first; i < k && count < kMost; ++i) {
        if (pair) {
            at[count] = s[i] - half;
            who[count] = hand[i];
            what[count++] = 1;
            at[count] = s[i] + half;
            who[count] = hand[i];
            what[count++] = 2;
        } else {
            at[count] = s[i];
            who[count] = hand[i];
            what[count++] = 3;
        }
    }
    // The spans: 0 from the bit to the first anchor, i between anchors i-1 and i (none inside a
    // grip's own entry and exit), `count` the tail. Each extra joint goes where the rope is
    // longest a joint.
    int extra[kMost + 1] = {};
    float span[kMost + 1];
    bool open[kMost + 1];
    for (int i = 0; i <= count; ++i) {
        const float a = i == 0 ? 0.0f : at[i - 1];
        const float b = i == count ? L : at[i];
        span[i] = b - a;
        open[i] = span[i] > 1.0f && !(i > 0 && i < count && what[i - 1] == 1 && what[i] == 2);
    }
    for (int left = slots - count; left > 0; --left) {
        int best = -1;
        float most = 0.0f;
        for (int i = 0; i <= count; ++i) {
            const float each = span[i] / static_cast<float>(extra[i] + 1);
            if (open[i] && (best < 0 || each > most)) {
                best = i;
                most = each;
            }
        }
        if (best < 0) {
            break;
        }
        ++extra[best];
    }
    int j = 1;
    for (int i = 0; i <= count && j < n; ++i) {
        const float a = i == 0 ? 0.0f : at[i - 1];
        for (int e = 1; e <= extra[i] && j < n; ++e) {
            // Inner spans split evenly; the tail's last joint is the rope's end.
            const float share = i == count ? static_cast<float>(e) / extra[i]
                                           : static_cast<float>(e) / (extra[i] + 1);
            arcs[j++] = a + span[i] * share;
        }
        if (i < count && j < n) {
            arcs[j] = at[i];
            atGrab[j] = who[i];
            role[j] = what[i];
            ++j;
        }
    }
    // A joint that found no place (none should): the rope's end.
    for (; j < n; ++j) {
        arcs[j] = L;
    }
    for (j = 1; j < n; ++j) {
        arcs[j] = Clamp(arcs[j], arcs[j - 1], L);
    }
}

class FreeRope {
public:
    void Reset() { *this = FreeRope{}; }
    const Hand& hand(int h) const { return hands_[h]; }
    bool ready(int r) const { return s_[r].ready; }
    float length(int r) const { return s_[r].L; }
    // The rope's point `s` cm from the bit (along its shape: its points and its grabs).
    void At(int r, float s, float out[3]) const {
        const Strand& st = s_[r];
        const int n = st.shapeN;
        if (n <= 0) {
            out[0] = out[1] = out[2] = 0.0f;
            return;
        }
        for (int i = 0; i + 1 < n; ++i) {
            if (s <= st.arc[i + 1] || i + 2 == n) {
                const float span = st.arc[i + 1] - st.arc[i];
                const float t = span > 1.0e-6f ? Clamp((s - st.arc[i]) / span, 0.0f, 1.0f) : 0.0f;
                rope::Lerp3(st.shape[i], st.shape[i + 1], t, out);
                return;
            }
        }
        std::memcpy(out, st.shape[0], 3 * sizeof(float));
    }
    // The rope as it is: its points and its grabs, bit first, and each one's cm from the bit.
    const float (*shape(int r) const)[3] { return s_[r].shape; }
    const float* shapeArc(int r) const { return s_[r].arc; }
    int shapeCount(int r) const { return s_[r].shapeN; }
    // Where each drawn joint is along the rope (cm from the bit), as last drawn.
    const float* jointArcs(int r) const { return s_[r].jointArc; }

    Output Update(const rope::Config& c, const Input& in) {
        Output out;
        const float dt = std::isfinite(in.dt) && in.dt > 0.0f ? (in.dt < 0.1f ? in.dt : 0.1f) : 0.0f;
        // Start the ropes that are not going, from the game's pose (shown as it is this image).
        bool started[kReins] = {false, false};
        for (int r = 0; r < kReins; ++r) {
            if (!s_[r].ready) {
                started[r] = Start(c, in, r);
            }
        }
        // The presses and the let-gos.
        for (int h = 0; h < kHands; ++h) {
            Hand& hand = hands_[h];
            if (in.held[h] && !hand.held) {
                // A grip that holds the reins (Reins.h) and has no rope yet: it takes one now,
                // or says why not (and tries again next image).
                if (!in.palmOk[h]) {
                    out.refused[h] = 1;
                } else if (Take(c, in.palm[h], h, &hand)) {
                    out.took[h] = true;
                } else {
                    out.refused[h] = 2;
                }
            } else if (!in.held[h] && hand.held) {
                for (int r = 0; r < kReins; ++r) {
                    Strand& st = s_[r];
                    if (hand.rein[r].on && st.shownOk) {
                        // The rope bent at the fist is a chord without it: ease from the shape
                        // as it was shown, so the let-go never pops.
                        std::memcpy(st.from, st.shown, sizeof(st.from));
                        st.release = kRelease;
                    }
                }
                hand = Hand{};
                out.letGo[h] = true;
            }
            for (int r = 0; r < kReins; ++r) {
                Grip& g = hand.rein[r];
                if (!g.on) {
                    continue;
                }
                g.age += dt;
                if (c.fist) {
                    // Into the middle of the fist, smoothly, from where the rope was.
                    const float in = std::fmax(c.blendIn, kFistIn);
                    g.w = Smooth(g.age / in);
                    rope::Lerp3(g.local0, g.fist, g.w, g.local);
                    continue;
                }
                g.w = 0.0f;
                const float l = rope::Len(g.local0);
                const float keep = l > c.reach && l > 1.0e-4f ? c.reach / l : 1.0f;
                const float t = c.blendIn > 0.0f ? Smooth(g.age / c.blendIn) : 1.0f;
                const float k = 1.0f + (keep - 1.0f) * t;
                for (int i = 0; i < 3; ++i) {
                    g.local[i] = g.local0[i] * k;
                }
            }
        }
        // This image's targets for each rope: each grip's middle, or (rope through) its entry
        // and its exit on the fist's axis, `half` before and after the middle.
        struct Pin {
            float s = 0.0f;
            float half = 0.0f;
            float from[2][3] = {};
            float to[2][3] = {};
            Grip* grip = nullptr;
        };
        Pin pins[kReins][kHands];
        int pinCount[kReins] = {0, 0};
        // The rope gives a little before it leaves a fist pulled too far (rope give).
        const float give = std::isfinite(c.give) ? Clamp(c.give, 1.0f, 1.3f) : 1.0f;
        float bitTo[kReins][3] = {}, bitFrom[kReins][3] = {}, restTo[kReins][3] = {};
        float hangFrom[kReins][3] = {};
        bool hasRest[kReins] = {false, false};
        for (int r = 0; r < kReins; ++r) {
            Strand& st = s_[r];
            if (!st.ready) {
                continue;
            }
            std::memcpy(bitTo[r], in.pts[r][0], sizeof(bitTo[r]));
            std::memcpy(bitFrom[r], st.bitOk ? st.bit : bitTo[r], sizeof(bitFrom[r]));
            std::memcpy(st.bit, bitTo[r], sizeof(st.bit));
            st.bitOk = true;
            for (int h = 0; h < kHands; ++h) {
                Grip& g = hands_[h].rein[r];
                if (!g.on || !in.palmOk[h]) {
                    if (g.on) {
                        g.lastOk = false;  // no palm this image: the grab waits
                    }
                    continue;
                }
                Pin& p = pins[r][pinCount[r]++];
                p.grip = &g;
                p.s = g.s;
                p.half = g.half;
                if (g.half > 0.0f) {
                    float entry[3], exit[3];
                    for (int a = 0; a < 3; ++a) {
                        const float e = g.fist[a] - g.axis[a] * g.half;
                        const float x = g.fist[a] + g.axis[a] * g.half;
                        entry[a] = g.entry0[a] + (e - g.entry0[a]) * g.w;
                        exit[a] = g.exit0[a] + (x - g.exit0[a]) * g.w;
                    }
                    rope::Transform(in.palm[h], entry, p.to[0]);
                    rope::Transform(in.palm[h], exit, p.to[1]);
                } else {
                    rope::Transform(in.palm[h], g.local, p.to[0]);
                    std::memcpy(p.to[1], p.to[0], sizeof(p.to[1]));
                }
            }
            // By their place along the rope, bit first.
            Pin* list = pins[r];
            for (int i = 1; i < pinCount[r]; ++i) {
                for (int k = i; k > 0 && list[k].s < list[k - 1].s; --k) {
                    const Pin t = list[k];
                    list[k] = list[k - 1];
                    list[k - 1] = t;
                }
            }
            // The rope never stretches: slide through the fist, then stop short of the hand.
            const float* prev = bitTo[r];
            float prevS = 0.0f;
            for (int i = 0; i < pinCount[r]; ++i) {
                Pin& p = list[i];
                const float need = rope::Apart(p.to[0], prev);
                float avail = p.s - p.half - prevS;
                if (need > avail) {
                    const float cap = (i + 1 < pinCount[r] ? list[i + 1].s - list[i + 1].half - 1.0f
                                                           : st.L) -
                                      p.half;
                    // It slips a little more than it must, so the rope is not pulled straight.
                    const float slide = SlideGrip(prevS, need, p.s, p.half, cap);
                    if (slide > p.s) {
                        out.slid[r] += slide - p.s;
                        p.s = slide;
                        p.grip->s = slide;
                        avail = p.s - p.half - prevS;
                    }
                }
                if (need > kTautShare * give * avail) {
                    if (need > give * avail + 1.0e-4f) {
                        out.taut[r] = std::fmax(
                            out.taut[r], avail > 1.0e-3f ? need / (give * avail) : 99.0f);
                    }
                    // The grip (its entry and exit together) stops short of the hand.
                    const float k = need > 1.0e-6f ? kTautShare * give * avail / need : 0.0f;
                    float shift[3];
                    for (int a = 0; a < 3; ++a) {
                        shift[a] = prev[a] + (p.to[0][a] - prev[a]) * k - p.to[0][a];
                    }
                    for (int e = 0; e < 2; ++e) {
                        for (int a = 0; a < 3; ++a) {
                            p.to[e][a] += shift[a];
                        }
                    }
                }
                Grip& g = *p.grip;
                for (int e = 0; e < 2; ++e) {
                    std::memcpy(p.from[e], g.lastOk ? g.lastPair[e] : p.to[e], sizeof(p.from[e]));
                    std::memcpy(g.lastPair[e], p.to[e], sizeof(g.lastPair[e]));
                }
                std::memcpy(g.last, p.to[0], sizeof(g.last));
                g.lastOk = true;
                prev = p.to[1];
                prevS = p.s + p.half;
            }
            // A free end hangs at its rest, never further than the rope reaches.
            if (in.restOk[r] && rope::Finite3(in.rest[r])) {
                hasRest[r] = true;
                const float d = rope::Apart(in.rest[r], bitTo[r]);
                const float most = st.L * 0.98f;
                const float k = d > most ? most / d : 1.0f;
                for (int a = 0; a < 3; ++a) {
                    restTo[r][a] = bitTo[r][a] + (in.rest[r][a] - bitTo[r][a]) * k;
                }
            }
            // The free end: held where it was, and carried to its rest along a smooth path.
            // Held, the end stays on the saddle while the rein past the last grab is slack, and
            // lifts off once the hand pulls that part taut (it stretched last image, or cannot
            // reach); it lies back down once the hand is well within reach of the saddle again.
            bool lies = hasRest[r];
            if (lies && pinCount[r] > 0) {
                const Pin& last = list[pinCount[r] - 1];
                const float tail = st.L - last.s - last.half;
                const float d = rope::Apart(last.to[1], restTo[r]);
                lies = st.hangOk ? d < kLift * tail && !st.tailTaut : d < kRelay * tail;
            }
            if (!lies) {
                st.hangOk = false;
            } else {
                if (!st.hangOk) {
                    std::memcpy(st.hang, st.p[kNodes - 1], sizeof(st.hang));
                    st.hangOk = true;
                }
                std::memcpy(hangFrom[r], st.hang, sizeof(hangFrom[r]));
                const float d = rope::Apart(restTo[r], st.hang);
                const float speed =
                    std::fmin(kHangSpeed, c.settle > 0.0f ? 5.0f * d / c.settle : kHangSpeed);
                const float step = std::fmin(d, std::fmax(speed, 2.0f) * dt);
                if (d > 1.0e-5f) {
                    for (int a = 0; a < 3; ++a) {
                        st.hang[a] += (restTo[r][a] - st.hang[a]) * (step / d);
                    }
                }
            }
            if (st.neckR < 0.0f) {
                st.neckR = NeckRadius(c, in, r);
            }
            out.grabs[r] = pinCount[r];
            out.lying[r] = st.hangOk;
        }
        // The steps: the image's time in even steps of at most kStep (no 1-1-2 judder), each with
        // its share of the image's move. No time (the other eye's image): no step.
        int steps = dt > 0.0f ? static_cast<int>(std::ceil(dt / kStep - 1.0e-3f)) : 0;
        steps = steps < 1 && dt > 0.0f ? 1 : steps > kMostSteps ? kMostSteps : steps;
        const float h = steps > 0 ? dt / static_cast<float>(steps) : 0.0f;
        out.steps = steps;
        for (int r = 0; r < kReins; ++r) {
            Strand& st = s_[r];
            if (!st.ready) {
                continue;
            }
            for (int k = 0; k < steps; ++k) {
                const float f = static_cast<float>(k + 1) / static_cast<float>(steps);
                float bit[3];
                rope::Lerp3(bitFrom[r], bitTo[r], f, bit);
                Target targets[2 * kHands];
                int count = 0;
                for (int i = 0; i < pinCount[r]; ++i) {
                    const Pin& p = pins[r][i];
                    const int ends = p.half > 0.0f ? 2 : 1;
                    for (int e = 0; e < ends; ++e) {
                        Target& t = targets[count++];
                        t.s = ends == 2 ? (e == 0 ? p.s - p.half : p.s + p.half) : p.s;
                        rope::Lerp3(p.from[e], p.to[e], f, t.at);
                    }
                }
                float hang[3];
                if (st.hangOk) {
                    rope::Lerp3(hangFrom[r], st.hang, f, hang);
                }
                Step(st, in, bit, targets, count, st.hangOk ? hang : nullptr, h);
            }
            // A rope that went wrong starts again from the game's pose.
            bool sane = true;
            for (int i = 0; i < kNodes && sane; ++i) {
                sane = rope::Finite3(st.p[i]) && rope::Finite3(st.q[i]) &&
                       rope::Apart(st.p[i], bitTo[r]) <= kResetFar * st.L;
            }
            if (!sane) {
                st = Strand{};
                out.reset[r] = true;
                for (Hand& hand : hands_) {
                    hand.rein[r].lastOk = false;
                }
                Start(c, in, r);
                continue;
            }
            if (!started[r]) {
                st.blend = std::fmin(1.0f, st.blend + dt / kBlendStart);
            }
            // Is the rein past the last grab pulled long against its end on the saddle?
            st.tailTaut = false;
            if (st.hangOk && pinCount[r] > 0 && steps > 0) {
                const float last = pins[r][pinCount[r] - 1].s + pins[r][pinCount[r] - 1].half;
                float arc = 0.0f;
                for (int i = 0; i + 1 < st.shapeN; ++i) {
                    if (st.arc[i] >= last - 1.0e-3f) {
                        arc += rope::Apart(st.shape[i], st.shape[i + 1]);
                    }
                }
                st.tailTaut = arc > 1.01f * (st.L - last);
            }
        }
        // The joints on the rope, blended from the game's pose after a start.
        for (int r = 0; r < kReins; ++r) {
            const Strand& st = s_[r];
            const int n = in.links[r];
            for (int j = 0; j < n && j < kMostLinks; ++j) {
                std::memcpy(out.pts[r][j], in.pts[r][j], 3 * sizeof(float));
            }
            for (int j = 0; j < kMostLinks; ++j) {
                out.atGrab[r][j] = -1;
            }
            if (!st.ready || n < 2 || n != st.links) {
                continue;
            }
            float arcs[kMostLinks];
            JointArcs(c, r, n, dt, arcs, out.atGrab[r], out.role[r]);
            bool finite = true;
            for (int j = 0; j < n; ++j) {
                float at[3];
                if (j == 0) {
                    std::memcpy(at, st.p[0], sizeof(at));
                } else {
                    At(r, arcs[j], at);
                }
                rope::Lerp3(in.pts[r][j], at, Smooth(st.blend), out.pts[r][j]);
                finite = finite && rope::Finite3(out.pts[r][j]);
            }
            if (!finite) {
                for (int j = 0; j < n; ++j) {
                    std::memcpy(out.pts[r][j], in.pts[r][j], 3 * sizeof(float));
                }
                continue;
            }
            {
                Strand& sr = s_[r];
                if (sr.release > 0.0f) {
                    sr.release = std::fmax(0.0f, sr.release - dt);
                    const float f = Smooth(1.0f - sr.release / kRelease);
                    for (int j = 0; j < n; ++j) {
                        float at[3];
                        rope::Lerp3(sr.from[j], out.pts[r][j], f, at);
                        std::memcpy(out.pts[r][j], at, sizeof(at));
                    }
                }
                std::memcpy(sr.shown, out.pts[r], sizeof(sr.shown));
                sr.shownOk = true;
            }
            out.write[r] = true;
            // The drawn joints either side of each fist, along the rope.
            for (int h = 0; h < kHands; ++h) {
                const Grip& g = hands_[h].rein[r];
                if (!g.on) {
                    continue;
                }
                for (int j = 0; j + 1 < n; ++j) {
                    if (arcs[j] <= g.s + 1.0e-3f && g.s <= arcs[j + 1] + 1.0e-3f) {
                        out.nearHand[r] = std::fmax(out.nearHand[r], arcs[j + 1] - arcs[j]);
                        break;
                    }
                }
            }
            // A joint at a fist: the rope through it along the fist's axis.
            for (int j = 1; j + 1 < n; ++j) {
                const int h = out.atGrab[r][j];
                if (h < 0 || !c.fist || !in.palmOk[h]) {
                    continue;
                }
                const Grip& g = hands_[h].rein[r];
                float o[3], tip[3], axis[3], chain[3];
                const float zero[3] = {0.0f, 0.0f, 0.0f};
                rope::Transform(in.palm[h], zero, o);
                rope::Transform(in.palm[h], g.axis, tip);
                for (int a = 0; a < 3; ++a) {
                    axis[a] = tip[a] - o[a];
                    chain[a] = out.pts[r][j + 1][a] - out.pts[r][j][a];
                }
                const float la = rope::Len(axis), lc = rope::Len(chain);
                if (!(la > 1.0e-4f) || !(lc > 1.0e-4f) || !std::isfinite(la + lc)) {
                    continue;
                }
                const float cosine = rope::Dot(axis, chain) / (la * lc);
                const float share = g.w * Smooth(cosine / kAimFull) * Smooth(st.blend);
                for (int a = 0; a < 3; ++a) {
                    out.aim[r][j][a] = axis[a] / la;
                }
                out.aimShare[r][j] = share;
            }
            std::memcpy(out.line[r], st.shape, sizeof(out.line[r]));
            out.lineCount[r] = st.shapeN;
            out.lineOk[r] = st.shapeN >= 2;
            out.length[r] = st.L;
            out.blend[r] = st.blend;
            out.neck[r] = st.neckR > 0.0f ? st.neckR : 0.0f;
            if (hasRest[r] && pinCount[r] == 0) {
                out.hang[r] = rope::Apart(st.p[kNodes - 1], restTo[r]);
            }
        }
        // How far each fist is from its rope (the hand off the rope, for the log and the tests).
        for (int h = 0; h < kHands; ++h) {
            for (int r = 0; r < kReins; ++r) {
                const Grip& g = hands_[h].rein[r];
                if (!g.on || !in.palmOk[h] || !s_[r].ready || !c.fist) {
                    continue;
                }
                float fist[3];
                rope::Transform(in.palm[h], g.fist, fist);
                const float d = rope::Closest(s_[r].shape, s_[r].shapeN, fist).cm;
                if (std::isfinite(d) && d >= 0.0f) {
                    out.fistOff[h] = out.fistOff[h] < 0.0f ? d : std::fmax(out.fistOff[h], d);
                }
            }
        }
        return out;
    }

    // The arcs (cm from the bit) the rein's joints are drawn at: the game's spacing, but a held
    // rein has its joints at each fist (PlaceJoints: with rope through an entry and an exit, so
    // the drawn rope runs straight through the hand; else one in the middle), the rest spread
    // along the rope, so its mesh never bends at a hand and the hand is never off the drawn rein.
    // A joint eases to its place over kJointIn s from the take and moves along the rope at most
    // kArcSpeed (kArcBack going back): no pop at a take or a let-go. `atGrab`: the hand at each
    // joint, or -1; `role`: PlaceJoints'.
    void JointArcs(const rope::Config& c, int r, int n, float dt, float arcs[kMostLinks],
                   int atGrab[kMostLinks], int role[kMostLinks]) {
        Strand& st = s_[r];
        float free[kMostLinks];
        float target[kMostLinks];
        bool exact[kMostLinks] = {};
        for (int j = 0; j < n; ++j) {
            free[j] = st.frac[j] * st.L;
            target[j] = free[j];
            atGrab[j] = -1;
            role[j] = 0;
        }
        if (c.fist) {
            // The grips on this rein, by their place along it.
            int who[kHands];
            float at[kHands];
            int k = 0;
            float half = 0.0f;
            for (int h = 0; h < kHands; ++h) {
                const Grip& g = hands_[h].rein[r];
                if (g.on) {
                    who[k] = h;
                    at[k++] = g.s;
                    half = std::fmax(half, g.half);
                }
            }
            if (k == 2 && at[1] < at[0]) {
                const int t = who[0];
                who[0] = who[1];
                who[1] = t;
                const float u = at[0];
                at[0] = at[1];
                at[1] = u;
            }
            float placed[kMostLinks];
            PlaceJoints(n, st.L, st.frac, k, at, who, half, placed, atGrab, role);
            for (int j = 1; j < n; ++j) {
                if (atGrab[j] >= 0) {
                    // An anchor eases there from its free place, then stays at the fist.
                    const float w = Smooth(hands_[atGrab[j]].rein[r].age / kJointIn);
                    target[j] = w >= 1.0f ? placed[j] : free[j] + (placed[j] - free[j]) * w;
                    exact[j] = w >= 1.0f;
                } else {
                    target[j] = placed[j];
                }
            }
            // In order along the rope, 1 cm apart at least (the anchors as placed).
            for (int j = 1; j < n; ++j) {
                if (atGrab[j] < 0) {
                    target[j] = Clamp(target[j], target[j - 1] + (j + 1 < n ? 1.0f : 0.0f), st.L);
                }
            }
        }
        if (!st.arcOk) {
            for (int j = 0; j < n; ++j) {
                st.jointArc[j] = target[j];
            }
            st.arcOk = true;
        }
        for (int j = 0; j < n; ++j) {
            const float most = (atGrab[j] >= 0 ? kArcSpeed : kArcBack) * dt;
            const float d = target[j] - st.jointArc[j];
            st.jointArc[j] = exact[j] ? target[j] : st.jointArc[j] + Clamp(d, -most, most);
            arcs[j] = Clamp(st.jointArc[j], 0.0f, st.L);
        }
    }

private:
    struct Strand {
        bool ready = false;
        int links = 0;
        float L = 0.0f, seg = 0.0f;
        float p[kNodes][3] = {};
        float q[kNodes][3] = {};
        float frac[kMostLinks] = {};
        float h = 0.0f;        // the last step's length, s
        bool tailTaut = false; // held, the part past the hand was stretched against the saddle
        float shape[kShape][3] = {};  // the points and the grabs between them, after the last step
        float arc[kShape] = {};
        int shapeN = 0;
        float hang[3] = {};    // where the free end is held now, on its way to the rest
        bool hangOk = false;
        float blend = 0.0f;
        float neckR = -1.0f;
        float bit[3] = {};
        bool bitOk = false;
        float jointArc[kMostLinks] = {};  // where each joint is drawn along the rope, cm
        bool arcOk = false;
        float shown[kMostLinks][3] = {};  // the joints as last written
        bool shownOk = false;
        float from[kMostLinks][3] = {};   // and as they were at a let-go
        float release = 0.0f;             // s left of the ease from them

    };
    struct Target {
        float s = 0.0f;
        float at[3] = {};
    };

    // The rope `r` from the game's pose: false when it cannot start (the next image tries).
    bool Start(const rope::Config& c, const Input& in, int r) {
        Strand& st = s_[r];
        st = Strand{};
        const int n = in.links[r];
        if (n < 2 || n > kMostLinks) {
            return false;
        }
        for (int j = 0; j < n; ++j) {
            if (!rope::Finite3(in.pts[r][j])) {
                return false;
            }
        }
        const float game = rope::ChainLength(in.pts[r], n);
        float L = c.length;
        if (!(L > 0.0f)) {
            const bool rest = in.restOk[r] && rope::Finite3(in.rest[r]);
            L = kAutoScale * (rest ? rope::Apart(in.pts[r][0], in.rest[r]) : game);
        }
        st.L = Clamp(L, kShortest, kLongest);
        st.seg = st.L / static_cast<float>(kNodes - 1);
        st.links = n;
        // The joints' places along the rope: the game's spacing now.
        float run = 0.0f;
        st.frac[0] = 0.0f;
        for (int j = 1; j < n; ++j) {
            run += rope::Apart(in.pts[r][j - 1], in.pts[r][j]);
            st.frac[j] = game > 1.0e-3f ? run / game : static_cast<float>(j) / (n - 1);
        }
        st.frac[n - 1] = 1.0f;
        for (int j = 1; j + 1 < n; ++j) {
            const float lo = st.frac[j - 1] + 0.02f;
            st.frac[j] = Clamp(st.frac[j], lo < 0.05f ? 0.05f : lo, 0.95f);
        }
        // The points along the game's rein, as far as it goes.
        for (int i = 0; i < kNodes; ++i) {
            AlongArc(in.pts[r], n, game * static_cast<float>(i) / (kNodes - 1), st.p[i]);
            std::memcpy(st.q[i], st.p[i], sizeof(st.q[i]));
        }
        PlainShape(st);
        std::memcpy(st.bit, in.pts[r][0], sizeof(st.bit));
        st.bitOk = true;
        st.neckR = NeckRadius(c, in, r);
        // It hangs (from the bit to its rest, or free) before it is shown: the blend from the
        // game's pose is then between two still poses.
        const bool rest = in.restOk[r] && rope::Finite3(in.rest[r]);
        if (rest) {
            const float d = rope::Apart(in.rest[r], in.pts[r][0]);
            const float k = d > st.L * 0.98f ? st.L * 0.98f / d : 1.0f;
            for (int a = 0; a < 3; ++a) {
                st.hang[a] = in.pts[r][0][a] + (in.rest[r][a] - in.pts[r][0][a]) * k;
            }
            st.hangOk = true;
        }
        for (int k = 0; k < kPreRoll; ++k) {
            Step(st, in, in.pts[r][0], nullptr, 0, rest ? st.hang : nullptr, kStep);
        }
        bool sane = true;
        for (int i = 0; i < kNodes; ++i) {
            sane = sane && rope::Finite3(st.p[i]);
        }
        if (!sane) {
            st = Strand{};
            return false;
        }
        st.ready = true;
        return true;
    }

    // The neck's radius: as set, or (auto) a little inside the bit and the rest, so neither
    // pinned end is ever inside it. -1 while the neck is not seen (auto tries again).
    float NeckRadius(const rope::Config& c, const Input& in, int r) const {
        if (c.neck == 0.0f) {
            return 0.0f;
        }
        if (in.neckCount < 2) {
            return c.neck > 0.0f ? 0.0f : -1.0f;
        }
        if (c.neck > 0.0f) {
            return c.neck;
        }
        float at[3];
        float d = NearestOnNeck(in.neck, in.neckCount, in.pts[r][0], at);
        if (in.restOk[r] && rope::Finite3(in.rest[r])) {
            const float e = NearestOnNeck(in.neck, in.neckCount, in.rest[r], at);
            d = d < 0.0f ? e : e < 0.0f ? d : std::fmin(d, e);
        }
        if (!(d > 0.0f)) {
            return 0.0f;
        }
        const float rad = std::fmin(kNeckMostR, 0.85f * d);
        return rad >= 3.0f ? rad : 0.0f;
    }

    // A press: the rein nearest the hand at its nearest spot (the closest point along the
    // curve, as an arc-length place, not the nearest joint); both reins when the other is about
    // as near, or the hand is between them (one hand in the middle). The hand is its fist's
    // middle (rope fist; else the palm), and each rein is both the rope and the rein as drawn
    // (its joints: what the player sees and reaches for), whichever is nearer.
    bool Take(const rope::Config& c, const float palm[16], int side, Hand* hand) const {
        float inverse[16];
        if (!rope::Finite16(palm) || !rope::Inverse(palm, inverse)) {
            return false;
        }
        const float mirror = side == 0 ? -1.0f : 1.0f;
        float at[3] = {palm[12], palm[13], palm[14]};
        if (c.fist) {
            const float fist[3] = {mirror * c.fistAt[0], mirror * c.fistAt[1],
                                   mirror * c.fistAt[2]};
            rope::Transform(palm, fist, at);
        }
        CurveSpot spots[kReins];
        bool drawn[kReins] = {false, false};
        int best = -1;
        for (int r = 0; r < kReins; ++r) {
            const Strand& st = s_[r];
            if (!st.ready) {
                continue;
            }
            spots[r] = NearestOnCurve(st.shape, st.arc, st.shapeN, at);
            if (st.shownOk && st.arcOk && st.links >= 2) {
                const CurveSpot d = NearestOnCurve(st.shown, st.jointArc, st.links, at);
                if (d.seg >= 0 && (spots[r].seg < 0 || d.cm < spots[r].cm)) {
                    spots[r] = d;
                    drawn[r] = true;
                }
            }
            if (spots[r].seg >= 0 && (best < 0 || spots[r].cm < spots[best].cm)) {
                best = r;
            }
        }
        if (best < 0) {
            return false;
        }
        bool take[kReins] = {false, false};
        take[best] = true;
        const int other = 1 - best;
        if (s_[other].ready && spots[other].seg >= 0) {
            float mid[3];
            rope::Lerp3(spots[0].at, spots[1].at, 0.5f, mid);
            const float gap = rope::Apart(spots[0].at, spots[1].at);
            const bool asNear = spots[other].cm <= spots[best].cm + c.both;
            const bool between = gap <= 4.0f * c.reach &&
                                 rope::Apart(at, mid) <= std::fmax(c.both, 0.25f * gap);
            take[other] = asNear || between;
        }
        Hand h;
        const bool through = c.fist && c.through && std::isfinite(c.throughCm);
        for (int r = 0; r < kReins; ++r) {
            if (!take[r]) {
                continue;
            }
            const Strand& st = s_[r];
            Grip& g = h.rein[r];
            g.on = true;
            g.drawn = drawn[r];
            g.found = spots[r].cm;
            g.half = through ? 0.5f * Clamp(c.throughCm, 4.0f, 20.0f) : 0.0f;
            if (g.half > 0.0f && st.L < 4.0f * g.half) {
                g.half = 0.25f * st.L;  // a very short rope: the fist no wider than a quarter
            }
            const float lo = std::fmax(0.5f * st.seg, g.half + 1.0f);
            g.s = Clamp(spots[r].arc, lo, st.L - g.half);
            // Another hand's grip on this rein already: not inside its fist.
            const Grip& o = hands_[1 - side].rein[r];
            if (o.on) {
                const float gap = o.half + g.half + 1.0f;
                if (std::fabs(g.s - o.s) < gap) {
                    const float up = o.s + gap, down = o.s - gap;
                    g.s = (g.s >= o.s && up <= st.L - g.half) || down < lo ? up : down;
                    g.s = Clamp(g.s, lo, st.L - g.half);
                }
            }
            float spot[3];
            At(r, g.s, spot);
            g.cm = rope::Apart(spot, at);
            rope::Transform(inverse, spot, g.local0);
            std::memcpy(g.local, g.local0, sizeof(g.local));
            float entry[3], exit[3];
            At(r, g.s - g.half, entry);
            At(r, g.s + g.half, exit);
            rope::Transform(inverse, entry, g.entry0);
            rope::Transform(inverse, exit, g.exit0);
            // The fist: its middle and its axis (the left hand's mirrored), the axis turned
            // toward the rope's hand end as the rope runs through the hand now.
            float before[3], after[3], b[3], a[3];
            At(r, std::fmax(0.0f, g.s - 2.0f), before);
            At(r, std::fmin(st.L, g.s + 2.0f), after);
            rope::Transform(inverse, before, b);
            rope::Transform(inverse, after, a);
            float along = 0.0f;
            for (int k = 0; k < 3; ++k) {
                g.fist[k] = mirror * c.fistAt[k];
                g.axis[k] = mirror * kFistAxis[k];
                along += (a[k] - b[k]) * g.axis[k];
            }
            if (along < 0.0f) {
                for (float& v : g.axis) {
                    v = -v;
                }
            }
            h.held = true;
        }
        if (!h.held) {
            return false;
        }
        // Both reins in one fist: side by side across it, 1 cm each way, not one in the other.
        if (take[0] && take[1] && c.fist) {
            const float up[3] = {0.0f, 0.0f, 1.0f};
            float across[3];
            rope::Cross(h.rein[0].axis, up, across);
            const float l = rope::Len(across);
            if (l > 1.0e-3f) {
                for (int r = 0; r < kReins; ++r) {
                    const float sign = r == 0 ? 1.0f : -1.0f;
                    for (int k = 0; k < 3; ++k) {
                        h.rein[r].fist[k] += sign * kBothApart * across[k] / l;
                    }
                }
            }
        }
        *hand = h;
        return true;
    }

    // One step of `h` s of one rope (time-corrected Verlet: the speed is kept across steps of
    // another length).
    void Step(Strand& st, const Input& in, const float bit[3], const Target* targets, int count,
              const float* rest, float h) const {
        if (!(h > 0.0f)) {
            return;
        }
        const float ratio = st.h > 0.0f ? Clamp(h / st.h, 0.25f, 4.0f) : 1.0f;
        const float keep = std::pow(kKeep, h / kStep) * ratio;
        st.h = h;
        float down[3] = {in.down[0], in.down[1], in.down[2]};
        const float dl = rope::Len(down);
        if (dl > 1.0e-4f && std::isfinite(dl)) {
            for (float& v : down) {
                v /= dl;
            }
        } else {
            down[0] = down[1] = 0.0f;
            down[2] = -1.0f;
        }
        const float most = kMostSpeed * h;
        for (int i = 1; i < kNodes; ++i) {
            float v[3];
            for (int a = 0; a < 3; ++a) {
                v[a] = (st.p[i][a] - st.q[i][a]) * keep;
            }
            const float l = rope::Len(v);
            if (l > most) {
                for (float& a : v) {
                    a *= most / l;
                }
            }
            std::memcpy(st.q[i], st.p[i], sizeof(st.q[i]));
            for (int a = 0; a < 3; ++a) {
                st.p[i][a] += v[a] + down[a] * kGravity * h * h;
            }
        }
        std::memcpy(st.p[0], bit, sizeof(st.p[0]));
        std::memcpy(st.q[0], bit, sizeof(st.q[0]));
        // The chain to solve: every point of the rope, and each grab as a fixed point of its own
        // between them (on a point when it is one), so a grab never pulls on the points around
        // it by more than their own segment. Fixed: the bit, the grabs, a free end at its rest.
        constexpr int kMost = kShape;
        float extra[2 * kHands][3];
        float* at[kMost];
        float arc[kMost];
        bool fixed[kMost];
        int n = 0, g = 0;
        for (int k = 0; k < kNodes && n < kMost; ++k) {
            const float ak = static_cast<float>(k) * st.seg;
            for (; g < count && targets[g].s < ak - 1.0e-3f * st.seg && n < kMost; ++g) {
                std::memcpy(extra[g], targets[g].at, sizeof(extra[g]));
                at[n] = extra[g];
                arc[n] = targets[g].s;
                fixed[n] = true;
                ++n;
            }
            at[n] = st.p[k];
            arc[n] = ak;
            fixed[n] = k == 0;
            for (; g < count && targets[g].s <= ak + 1.0e-3f * st.seg; ++g) {
                std::memcpy(st.p[k], targets[g].at, sizeof(st.p[k]));  // a grab on this point
                fixed[n] = true;
            }
            if (k == kNodes - 1 && rest && !fixed[n]) {
                std::memcpy(st.p[k], rest, sizeof(st.p[k]));
                fixed[n] = true;
            }
            ++n;
        }
        for (int round = 0; round < kRounds; ++round) {
            // The neck in the first half of the rounds only, so the rope's length has the last
            // word over it (pulled tight across the neck it may sink a little, never stretch).
            if (round < kRounds / 2 && st.neckR > 0.0f && in.neckCount >= 2) {
                for (int i = 0; i < n; ++i) {
                    if (fixed[i]) {
                        continue;
                    }
                    float* p = at[i];
                    float c[3];
                    const float d = NearestOnNeck(in.neck, in.neckCount, p, c);
                    if (!(d >= 0.0f) || d >= st.neckR) {
                        continue;
                    }
                    if (d > 1.0e-4f) {
                        for (int x = 0; x < 3; ++x) {
                            p[x] = c[x] + (p[x] - c[x]) * (st.neckR / d);
                        }
                    } else {
                        for (int x = 0; x < 3; ++x) {
                            p[x] = c[x] - down[x] * st.neckR;
                        }
                    }
                }
            }
            // The segments, swept from the bit and from the end in turn.
            for (int m = 0; m + 1 < n; ++m) {
                const int i = (round & 1) ? n - 2 - m : m;
                const float wa = fixed[i] ? 0.0f : 1.0f;
                const float wb = fixed[i + 1] ? 0.0f : 1.0f;
                if (wa + wb <= 0.0f) {
                    continue;
                }
                float* a = at[i];
                float* b = at[i + 1];
                const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
                const float l = rope::Len(d);
                if (!(l > 1.0e-6f)) {
                    continue;
                }
                const float k = (l - (arc[i + 1] - arc[i])) / l / (wa + wb);
                for (int x = 0; x < 3; ++x) {
                    a[x] += wa * k * d[x];
                    b[x] -= wb * k * d[x];
                }
            }
        }
        std::memcpy(st.p[0], bit, sizeof(st.p[0]));
        st.shapeN = n < kShape ? n : kShape;
        for (int i = 0; i < st.shapeN; ++i) {
            std::memcpy(st.shape[i], at[i], sizeof(st.shape[i]));
            st.arc[i] = arc[i];
        }
    }

    // The shape with no grabs: the points.
    static void PlainShape(Strand& st) {
        for (int k = 0; k < kNodes; ++k) {
            std::memcpy(st.shape[k], st.p[k], sizeof(st.shape[k]));
            st.arc[k] = static_cast<float>(k) * st.seg;
        }
        st.shapeN = kNodes;
    }

    Strand s_[kReins];
    Hand hands_[kHands];
};

}  // namespace tsv::reinfree
