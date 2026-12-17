// Offline checks for the hand on the kunai (KunaiHand.h, kunai_pose.txt): its words, which pose
// when and its easing, the pose on the joints, and the shipped shapes against the kunai as they are
// held (MultiHold.h KunaiPose for two and three, the hilt's place for one) on a hand of the game's
// proportions: no finger through a handle, each ring between its two fingers. Run:
//   build/bin/kunai_hand_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "game/HiltAnchor.h"
#include "game/KunaiHand.h"

using namespace tsv;
namespace kh = tsv::kunaihand;
namespace mh = tsv::multihold;
using kh::Pose;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// --- A hand of the game's proportions -----------------------------------------------------------
// The skeleton's bind pose, rounded to a millimetre: each finger's bone before it and three joints
// in the hand's own frame (f along the fingers, p out of the palm, t toward the thumb), and its
// hinge there (the right hand's).
constexpr float kJoint[fingers::kFingers][4][3] = {
    {{2.0f, -0.1f, 2.9f}, {9.0f, 0.3f, 4.1f}, {12.4f, 0.6f, 4.9f}, {14.4f, 0.7f, 5.4f}},
    {{2.9f, -0.8f, 1.7f}, {9.4f, -0.2f, 2.0f}, {13.6f, 0.2f, 2.4f}, {16.0f, 0.5f, 2.6f}},
    {{2.6f, -0.8f, -0.2f}, {9.3f, 0.0f, -0.2f}, {12.9f, 0.4f, -0.3f}, {15.6f, 0.7f, -0.5f}},
    {{2.3f, -0.5f, -1.1f}, {8.6f, 0.3f, -2.2f}, {11.6f, 0.7f, -2.6f}, {13.4f, 0.9f, -2.9f}},
    {{0.0f, 0.0f, 0.0f}, {2.3f, 1.2f, 2.9f}, {5.2f, 2.9f, 5.3f}, {7.2f, 4.2f, 6.9f}}};
constexpr float kHinge[fingers::kFingers][3] = {{-0.24f, 0.28f, 0.93f},
                                                {-0.11f, 0.16f, 0.98f},
                                                {0.05f, 0.0f, 1.0f},
                                                {0.17f, -0.12f, 0.98f},
                                                {-0.46f, 0.88f, -0.07f}};

struct Rig {
    std::vector<float> m = std::vector<float>(655 * 16, 0.0f);
    int side = 1;
    float f[3], p[3], t[3], wrist[3] = {31.0f, -12.0f, 118.0f};

    // `turned`: the hand at some angle in the world, not square to it.
    explicit Rig(int s, bool turned = true) : side(s) {
        float rows[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        if (turned) {
            const float axis[3] = {0.48f, -0.6f, 0.64f};
            for (auto& row : rows) {
                float r[3];
                nativespine::RotateAround(axis, 1.1f, row, r);
                std::memcpy(row, r, sizeof(r));
            }
        }
        for (uint32_t j = 0; j < 25; ++j) Put(j, rows, wrist);
        kh::HandFrame(At(0), side, f, p, t);
        const float way = side == 0 ? 1.0f : -1.0f;  // a bone's own X: away from the hand, or toward it
        const float mirror = side == 0 ? -1.0f : 1.0f;
        for (int i = 0; i < fingers::kFingers; ++i) {
            for (int j = i == fingers::kThumb ? 1 : 0; j < 4; ++j) {
                const int a = j < 3 ? j : 2;
                float local[3], at[3], x[3], y[3], z[3];
                for (int k = 0; k < 3; ++k) local[k] = kJoint[i][a + 1][k] - kJoint[i][a][k];
                World(local, x, way);
                World(kHinge[i], y, mirror);
                World(kJoint[i][j], at, 1.0f);
                nativearms::Normalize(x);
                const float d = nativearms::Dot(x, y);
                for (int k = 0; k < 3; ++k) y[k] -= x[k] * d;
                nativearms::Normalize(y);
                nativearms::Cross(x, y, z);
                for (int k = 0; k < 3; ++k) at[k] += wrist[k];
                float own[3][3];
                std::memcpy(own[0], x, sizeof(x));
                std::memcpy(own[1], y, sizeof(y));
                std::memcpy(own[2], z, sizeof(z));
                Put(fingers::kChain[i][j], own, at);
            }
        }
    }
    void World(const float v[3], float out[3], float s) const {
        for (int k = 0; k < 3; ++k) out[k] = s * (v[0] * f[k] + v[1] * p[k] + v[2] * t[k]);
    }
    void Local(const float v[3], float out[3]) const {
        const float d[3] = {v[0] - wrist[0], v[1] - wrist[1], v[2] - wrist[2]};
        out[0] = mh::Dot(d, f);
        out[1] = mh::Dot(d, p);
        out[2] = mh::Dot(d, t);
    }
    float* At(uint32_t joint) { return m.data() + (fingers::kHands[side] + joint) * 16; }
    void Put(uint32_t joint, const float rows[3][3], const float at[3]) {
        float* a = At(joint);
        for (int r = 0; r < 3; ++r) std::memcpy(a + 4 * r, rows[r], 3 * sizeof(float));
        std::memcpy(a + 12, at, 3 * sizeof(float));
        a[15] = 1.0f;
    }
    fingers::Finger Get(int i) {
        fingers::Finger out{};
        Check("read: a finger", fingers::Read(m.data(), side, i, &out));
        return out;
    }
};

// --- The kunai as they are held -----------------------------------------------------------------
// render/GadgetMeshData.h's own kunai: its handle 4.5 cm each way from its 0 and 0.85 thick, its
// ring (1.5 cm round) 6.3 below.
constexpr float kHandleHalf = 4.5f, kHandleRadius = 0.85f, kRingAt = -6.3f;

struct Held {
    float at[3], x[3], z[3];
    void Point(float along, float out[3]) const {
        for (int k = 0; k < 3; ++k) out[k] = at[k] + z[k] * along;
    }
};

// One kunai: where CameraProbe.cpp's HeldPlace has it, on the line of the katana's hilt in that hand.
Held InFist(const Rig& r) {
    const float* kF = r.side == 1 ? hilt::kFingers : hilt::kLeftFingers;
    const float* kT = r.side == 1 ? hilt::kThumb : hilt::kLeftThumb;
    const float* kW = r.side == 1 ? hilt::kWrist : hilt::kLeftWrist;
    const float grip = r.side == 1 ? 1.75f : -12.15f;
    float ns[3], nw[3], axis[3][3];
    nativearms::Cross(kF, kT, ns);
    nativearms::Cross(r.f, r.t, nw);
    nativearms::Normalize(ns);
    nativearms::Normalize(nw);
    for (int e = 0; e < 3; ++e) {
        for (int k = 0; k < 3; ++k) axis[e][k] = r.f[k] * kF[e] + r.t[k] * kT[e] + nw[k] * ns[e];
        nativearms::Normalize(axis[e]);
    }
    Held h{};
    for (int k = 0; k < 3; ++k) {
        h.at[k] = r.wrist[k] - (axis[0][k] * kW[0] + axis[1][k] * kW[1] + axis[2][k] * kW[2]) + axis[2][k] * grip;
        h.x[k] = axis[0][k];
        h.z[k] = axis[2][k];
    }
    return h;
}

std::vector<Held> HeldKunai(Rig& r, int n) {
    std::vector<Held> out;
    if (n == 1) {
        out.push_back(InFist(r));
        return out;
    }
    mh::Hand hand;
    hand.side = r.side;
    std::memcpy(hand.wrist, r.wrist, sizeof(hand.wrist));
    for (int i = 0; i < 4; ++i) std::memcpy(hand.knuckle[i], r.At(fingers::kChain[i][1]) + 12, 3 * sizeof(float));
    for (int i = 0; i < n; ++i) {
        mh::Pose pose;
        Check("kunai: held", mh::KunaiPose(hand, i, n, &pose));
        Held h{};
        std::memcpy(h.at, pose.at, sizeof(h.at));
        std::memcpy(h.x, pose.x, sizeof(h.x));
        std::memcpy(h.z, pose.z, sizeof(h.z));
        out.push_back(h);
    }
    return out;
}

// --- Distances ------------------------------------------------------------------------------------
float SegmentGap(const float a[3], const float b[3], const float c[3], const float d[3]) {
    float least = 1.0e9f;
    for (int i = 0; i <= 24; ++i) {
        const float u = static_cast<float>(i) / 24.0f;
        const float q[3] = {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u};
        least = std::fmin(least, fingers::ToSegment(q, c, d));
    }
    return least;
}
// A finger's bones: 0 and 1 between its joints, 2 to its tip.
void Bone(const fingers::Finger& f, int b, const float** from, const float** to) {
    *from = f.joint[b + 1];
    *to = b == 2 ? f.tip : f.joint[b + 2];
}
// From a finger's skin to a handle's (below 0: through it), its bones from `first` on.
float ToHandle(const fingers::Finger& f, const Held& h, int first = 0) {
    float a[3], b[3], least = 1.0e9f;
    h.Point(-kHandleHalf, a);
    h.Point(kHandleHalf, b);
    for (int i = first; i < 3; ++i) {
        const float *from, *to;
        Bone(f, i, &from, &to);
        least = std::fmin(least, SegmentGap(from, to, a, b));
    }
    return least - fingers::kRadius - kHandleRadius;
}
// From a finger's skin to the blade past the handle: a flat diamond, broad along the kunai's x.
float ToBlade(const fingers::Finger& f, const Held& h) {
    constexpr float kOut[4][2] = {{4.5f, 0.9f}, {7.0f, 1.5f}, {10.0f, 1.4f}, {16.5f, 0.0f}};
    float least = 1.0e9f;
    for (int s = 0; s < 3; ++s) {
        for (int i = 0; i <= 8; ++i) {
            const float z = kOut[s][0] + (kOut[s + 1][0] - kOut[s][0]) * static_cast<float>(i) / 8.0f;
            const float w = kOut[s][1] + (kOut[s + 1][1] - kOut[s][1]) * static_cast<float>(i) / 8.0f;
            for (int j = -4; j <= 4; ++j) {
                const float x = w * static_cast<float>(j) / 4.0f;
                const float thick = 0.25f * (w - std::fabs(x));
                float q[3];
                h.Point(z, q);
                for (int k = 0; k < 3; ++k) q[k] += h.x[k] * x;
                for (int b = 0; b < 3; ++b) {
                    const float *from, *to;
                    Bone(f, b, &from, &to);
                    least = std::fmin(least, fingers::ToSegment(q, from, to) - thick);
                }
            }
        }
    }
    return least - fingers::kRadius;
}
float ToFinger(const fingers::Finger& f, const fingers::Finger& g) {
    float least = 1.0e9f;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            const float *a, *b, *c, *d;
            Bone(f, i, &a, &b);
            Bone(g, j, &c, &d);
            least = std::fmin(least, SegmentGap(a, b, c, d));
        }
    }
    return least - 2.0f * fingers::kRadius;
}

// The worst a finger may dip into a kunai, and the most air where it holds one (cm).
constexpr float kMostIn = 0.1f, kMostAir = 0.35f;

float AngleOf(const float a[3], const float b[3]) {
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, mh::Dot(a, b) / (mh::Len(a) * mh::Len(b))))) / kh::kDegree;
}

void TestWords() {
    const kh::Config d = kh::Parse(true, "");
    Check("words: there is the poses", d.on && !kh::Parse(false, "").on && !kh::Parse(true, "off").on);
    Check("words: the shipped shapes", kh::SameShape(d.shape[0], kh::kDefaults[0]) &&
                                           kh::SameShape(d.shape[4], kh::kDefaults[4]) && d.reachCm == 16.0f &&
                                           d.easeMs == 100.0f && d.grabMs == 80.0f && d.openMs == 50.0f &&
                                           d.releaseMs == 140.0f && d.closeHoldMs == 400.0f);
    const kh::Config c = kh::Parse(true, "hold3_index 12 20 9 -4\nhold3_thumb 10 20 5 30 40\nreach_ring 44\n"
                                         "reach_cm 20\nease_ms 90\ngrab_ms 60\nopen_ms 30\nrelease_ms 200\n"
                                         "close_hold_ms 300\nhold1_little 999 50\n");
    const auto& h3 = c.shape[static_cast<int>(Pose::Hold3)];
    Check("words: a finger", h3.v[0][0] == 12.0f && h3.v[0][1] == 20.0f && h3.v[0][2] == 9.0f && h3.v[0][3] == -4.0f);
    Check("words: the thumb", h3.v[4][0] == 10.0f && h3.v[4][2] == 5.0f && h3.v[4][4] == 40.0f);
    Check("words: a short line keeps the rest", c.shape[0].v[2][0] == 44.0f &&
                                                    c.shape[0].v[2][1] == kh::kDefaults[0].v[2][1]);
    Check("words: out of range left out", c.shape[1].v[3][0] == kh::kDefaults[1].v[3][0] && c.shape[1].v[3][1] == 50.0f);
    Check("words: the other shapes stay", kh::SameShape(c.shape[2], kh::kDefaults[2]));
    Check("words: the times", c.reachCm == 20.0f && c.easeMs == 90.0f && c.grabMs == 60.0f && c.openMs == 30.0f &&
                                  c.releaseMs == 200.0f && c.closeHoldMs == 300.0f);
    Check("words: a change is seen", c != d && d == kh::Parse(true, ""));
}

void TestStates() {
    const kh::Config c = kh::Parse(true, "");
    constexpr float kDt = 0.01f;
    kh::Hand hand;
    kh::Input in;
    const auto run = [&](int images) {
        kh::Output out;
        for (int i = 0; i < images; ++i) out = hand.Update(c, in, kDt);
        return out;
    };
    Check("states: far, the player's own", run(5).weight == 0.0f && run(1).pose == Pose::None);
    in.empty = true;
    in.cm = 30.0f;
    Check("states: 30 cm off, still", run(5).pose == Pose::None);
    in.cm = 14.0f;
    kh::Output out = hand.Update(c, in, kDt);
    Check("states: near: the reach, said once", out.pose == Pose::Reach && out.changed && !run(1).changed);
    Check("states: eased in", out.weight > 0.0f && out.weight < 0.1f);
    out = run(4);
    Check("states: half way after 60 ms or so", out.weight > 0.3f && out.weight < 0.9f);
    Check("states: in after 100 ms", run(6).weight == 1.0f && kh::SameShape(run(1).shape, kh::kDefaults[0]));
    in.cm = 19.0f;
    Check("states: a little farther, still the reach", run(1).pose == Pose::Reach);
    in.cm = 21.0f;
    Check("states: gone, the player's own", run(1).pose == Pose::None && run(12).weight == 0.0f);
    in.cm = 14.0f;
    in.grip = true;
    Check("states: a fist that comes there stays a fist", run(20).pose == Pose::None);
    in.grip = false;
    in.empty = false;
    Check("states: a hand with a sword too", run(5).pose == Pose::None);
    in.empty = true;
    in.hover = -1;
    Check("states: the grip would take the hilt: no reach", run(5).pose == Pose::None);
    in.hover = 0;
    Check("states: or nothing yet", run(5).pose == Pose::None);
    in.hover = 1;
    Check("states: the kunai: the reach", run(1).pose == Pose::Reach);
    in.hover = 0;
    Check("states: the hover lost for a moment keeps it", run(1).pose == Pose::Reach);
    in.hover = -1;
    Check("states: another thing does not", run(1).pose == Pose::None);
    in.hover = 1;
    in.empty = true;
    run(15);
    // The grip there closes on the kunai, before the take.
    in.grip = true;
    out = run(1);
    Check("states: the grip closes the hand", out.pose == Pose::Hold1 && out.closing && out.changed);
    out = run(8);
    Check("states: closed in 80 ms", kh::SameShape(out.shape, kh::kDefaults[1]) && out.weight == 1.0f);
    in.held = 1;
    in.empty = false;
    out = run(1);
    Check("states: taken: held, no jump", out.pose == Pose::Hold1 && !out.closing && out.changed &&
                                              kh::SameShape(out.shape, kh::kDefaults[1]));
    in.held = 2;
    out = run(1);
    Check("states: a second", out.pose == Pose::Hold2 && out.changed && out.weight == 1.0f);
    run(3);
    in.held = 3;  // before that was done
    const kh::Output before = run(0 + 1);
    out = run(1);
    float jump = 0.0f;
    for (int f = 0; f < fingers::kFingers; ++f) {
        for (int k = 0; k < kh::kNumbers; ++k) {
            jump = std::fmax(jump, std::fabs(out.shape.v[f][k] - before.shape.v[f][k]));
        }
    }
    Check("states: a third, from where the fingers are", before.pose == Pose::Hold3 && jump < 12.0f);
    Check("states: three held", kh::SameShape(run(12).shape, kh::kDefaults[3]));
    // Thrown: open, then the player's own.
    in.held = 0;
    in.grip = false;
    in.empty = true;
    in.cm = 60.0f;
    out = run(1);
    Check("states: let go, open", out.pose == Pose::Release && out.changed);
    Check("states: open in 50 ms", kh::SameShape(run(5).shape, kh::kDefaults[4]));
    Check("states: for 140 ms", run(7).pose == Pose::Release && run(4).pose == Pose::None);
    Check("states: and the player's own again", run(12).weight == 0.0f);
    // A grip that takes nothing: the player's fist after close_hold_ms.
    in.cm = 10.0f;
    run(15);
    in.grip = true;
    Check("states: nothing taken yet", run(30).pose == Pose::Hold1);
    Check("states: nothing taken, the player's own fist", run(15).pose == Pose::None && run(12).weight == 0.0f);
    Check("states: and it stays so", run(50).pose == Pose::None);
    in.grip = false;
    Check("states: until let go", run(1).pose == Pose::Reach);
    // The grip after a throw wins over the release at once.
    in.held = 1;
    run(10);
    in.held = 0;
    in.cm = -1.0f;
    run(1);
    in.grip = true;
    Check("states: a grip ends the release", run(1).pose == Pose::None);
    // A held kunai without a reach first comes straight in, and `off` lets go.
    kh::Hand other;
    in.held = 1;
    out = other.Update(c, in, kDt);
    Check("states: straight into the hold", kh::SameShape(out.shape, kh::kDefaults[1]) && out.weight < 0.1f);
    const kh::Config off = kh::Parse(true, "off");
    for (int i = 0; i < 20; ++i) out = other.Update(off, in, kDt);
    Check("states: off", out.pose == Pose::None && out.weight == 0.0f);
    // No time, or no number, moves nothing.
    kh::Hand still;
    still.Update(c, in, std::numeric_limits<float>::quiet_NaN());
    Check("states: no time, no change", still.Update(c, in, 0.0f).weight == 0.0f &&
                                            still.Update(c, in, 5.0f).weight == 0.0f);
}

void TestJoints() {
    for (int side = 0; side < 2; ++side) {
        Rig r(side);
        const std::vector<float> was = r.m;
        Check("joints: no weight, no change", !kh::Apply(r.m.data(), side, kh::kDefaults[1], 0.0f) &&
                                                  !kh::Apply(r.m.data(), side, kh::kDefaults[1], NAN) && r.m == was);
        for (int p = 0; p < kh::kPoses; ++p) {
            // From the rest and from a fist: the same pose, all of it ours at weight 1.
            Rig a(side), b(side);
            float none[fingers::kGripCount] = {};
            fingers::PoseHand(b.m.data(), side, 0.0f, none, 0.0f, 1.0f);
            Check("joints: posed", kh::Apply(a.m.data(), side, kh::kDefaults[p], 1.0f) &&
                                       kh::Apply(b.m.data(), side, kh::kDefaults[p], 1.0f));
            for (int i = 0; i < fingers::kFingers; ++i) {
                const fingers::Finger f = a.Get(i), g = b.Get(i);
                const float apart[3] = {f.tip[0] - g.tip[0], f.tip[1] - g.tip[1], f.tip[2] - g.tip[2]};
                Check("joints: whatever the hand did before", mh::Len(apart) < 0.1f);
                bool bends = true;
                for (int k = i == fingers::kThumb ? 1 : 0; k < 3; ++k) {
                    const float want = kh::kDefaults[p].v[i][i == fingers::kThumb ? k + 2 : k];
                    bends = bends && std::fabs(f.bend[k] / kh::kDegree - want) < 0.5f;
                }
                Check("joints: each joint as far as its word says", bends);
                for (int j = 1; j < 3; ++j) {  // the bones keep their lengths
                    const fingers::Finger o = Rig(side).Get(i);
                    const float* from = f.joint[j];
                    const float now[3] = {f.joint[j + 1][0] - from[0], f.joint[j + 1][1] - from[1], f.joint[j + 1][2] - from[2]};
                    const float old[3] = {o.joint[j + 1][0] - o.joint[j][0], o.joint[j + 1][1] - o.joint[j][1],
                                          o.joint[j + 1][2] - o.joint[j][2]};
                    Check("joints: no bone stretched", std::fabs(mh::Len(now) - mh::Len(old)) < 0.01f);
                }
            }
        }
        // More spread: toward the thumb on either hand. The thumb's `out`: away from the fingers.
        kh::Shape wide = kh::kDefaults[4];
        wide.v[0][3] += 10.0f;
        wide.v[4][0] += 15.0f;
        Rig a(side), b(side);
        kh::Apply(a.m.data(), side, kh::kDefaults[4], 1.0f);
        kh::Apply(b.m.data(), side, wide, 1.0f);
        float at[3], to[3];
        a.Local(a.Get(0).tip, at);
        b.Local(b.Get(0).tip, to);
        Check("joints: the index spread toward the thumb", to[2] > at[2] + 0.8f);
        a.Local(a.Get(4).tip, at);
        b.Local(b.Get(4).tip, to);
        Check("joints: the thumb swung out", to[2] > at[2] + 0.8f);
        // In small steps of weight, no finger jumps.
        float most = 0.0f;
        Rig last(side);
        for (int s = 1; s <= 20; ++s) {
            Rig now(side);
            float none[fingers::kGripCount] = {};
            fingers::PoseHand(now.m.data(), side, 1.0f, none);
            if (s == 1) last = now;
            kh::Apply(now.m.data(), side, kh::kDefaults[1], static_cast<float>(s) / 20.0f);
            for (int i = 0; i < fingers::kFingers; ++i) {
                const fingers::Finger f = now.Get(i), g = last.Get(i);
                const float by[3] = {f.tip[0] - g.tip[0], f.tip[1] - g.tip[1], f.tip[2] - g.tip[2]};
                most = std::fmax(most, mh::Len(by));
            }
            last = now;
        }
        Check("joints: no jump on the way", most < 1.2f);
    }
}

// Five held: the three of Hold3, the 4th between the index finger and the thumb, the 5th along the
// little finger's outside; no finger through either.
void TestFive() {
    for (int side = 0; side < 2; ++side) {
        Rig r(side);
        kh::Apply(r.m.data(), side, kh::kDefaults[static_cast<int>(Pose::Hold3)], 1.0f);
        const std::vector<Held> kunai = HeldKunai(r, 5);
        fingers::Finger f[fingers::kFingers];
        for (int i = 0; i < fingers::kFingers; ++i) f[i] = r.Get(i);
        for (int k = 3; k < 5; ++k) {
            for (int i = 0; i < fingers::kFingers; ++i) {
                Check("five: no finger through a handle or a blade",
                      ToHandle(f[i], kunai[k]) >= -kMostIn && ToBlade(f[i], kunai[k]) >= -kMostIn);
            }
        }
        Check("five: the 4th between the index finger and the thumb",
              ToHandle(f[0], kunai[3]) < kMostAir && ToHandle(f[4], kunai[3]) < 0.6f);
        Check("five: the 5th along the little finger", ToHandle(f[3], kunai[4]) < kMostAir);
    }
}

// The shipped shapes on the kunai as they are held.
void TestHolds() {
    for (int n = 1; n <= 3; ++n) {
        const Pose pose = n == 1 ? Pose::Hold1 : n == 2 ? Pose::Hold2 : Pose::Hold3;
        for (int side = n == 1 ? 1 : 0; side < 2; ++side) {  // one is only ever in the right hand
            Rig r(side);
            const std::vector<Held> before = HeldKunai(r, n);
            kh::Apply(r.m.data(), side, kh::kDefaults[static_cast<int>(pose)], 1.0f);
            const std::vector<Held> kunai = HeldKunai(r, n);
            fingers::Finger f[fingers::kFingers];
            for (int i = 0; i < fingers::kFingers; ++i) f[i] = r.Get(i);
            for (int k = 0; k < n; ++k) {
                const float by[3] = {kunai[k].at[0] - before[k].at[0], kunai[k].at[1] - before[k].at[1],
                                     kunai[k].at[2] - before[k].at[2]};
                Check("holds: the pose does not move a kunai", mh::Len(by) < 0.001f);
                for (int i = 0; i < fingers::kFingers; ++i) {
                    const float handle = ToHandle(f[i], kunai[k]), blade = ToBlade(f[i], kunai[k]);
                    if (handle < -kMostIn || blade < -kMostIn) {
                        std::printf("  %s: the %s is %.2f cm off handle %d, %.2f off its blade\n", kh::PoseName(pose),
                                    kh::FingerName(i), handle, k, blade);
                    }
                    Check("holds: no finger through a handle or a blade", handle >= -kMostIn && blade >= -kMostIn);
                }
            }
            for (int i = 0; i < fingers::kFingers; ++i) {
                for (int j = i + 1; j < fingers::kFingers; ++j) {
                    Check("holds: no finger through another", ToFinger(f[i], f[j]) > -kMostIn);
                }
            }
            if (n == 1) {
                for (int i = 1; i < 4; ++i) {
                    // Round it: over the handle, and the tip under.
                    float tip[3], line[3], at[3];
                    r.Local(f[i].tip, tip);
                    r.Local(kunai[0].at, at);
                    for (int k = 0; k < 3; ++k) line[k] = kunai[0].at[k] + kunai[0].z[k];
                    float way[3];
                    r.Local(line, way);
                    Check("hold1: the tip under the handle", tip[1] > at[1] + 1.2f);
                    for (int b = 0; b < 2; ++b) {
                        const float *from, *to;
                        Bone(f[i], b + 1, &from, &to);
                        float p[3], e[3];
                        kunai[0].Point(-9.0f, p);
                        kunai[0].Point(9.0f, e);
                        Check("hold1: closed on it", SegmentGap(from, to, p, e) - fingers::kRadius - kHandleRadius < kMostAir);
                    }
                }
                Check("hold1: the index on the flat of the blade", ToBlade(f[0], kunai[0]) < kMostAir);
                const float thumb[3] = {f[4].tip[0] - f[4].joint[3][0], f[4].tip[1] - f[4].joint[3][1],
                                        f[4].tip[2] - f[4].joint[3][2]};
                Check("hold1: the thumb on the handle", ToHandle(f[4], kunai[0]) < kMostAir);
                Check("hold1: and along it, toward the blade", AngleOf(thumb, kunai[0].z) < 60.0f);
                continue;
            }
            for (int k = 0; k < n; ++k) {
                // Each kunai squeezed between its two fingers: both touch its handle, one on each side.
                Check("holds: both fingers on the handle", ToHandle(f[k], kunai[k]) < kMostAir &&
                                                               ToHandle(f[k + 1], kunai[k]) < kMostAir);
                float a[3], b[3], at[3], ring[3], ringAt[3];
                r.Local(f[k].tip, a);
                r.Local(f[k + 1].tip, b);
                float beside[3];
                kunai[k].Point(kHandleHalf, beside);
                r.Local(beside, at);
                Check("holds: between them", a[2] > at[2] && b[2] < at[2]);
                // Its ring at the gap: a few millimetres off the middle of the two knuckles, as far
                // across as they are, and just behind them.
                kunai[k].Point(kRingAt, ring);
                r.Local(ring, ringAt);
                r.Local(f[k].joint[1], a);
                r.Local(f[k + 1].joint[1], b);
                Check("holds: the ring between its two fingers", a[2] > ringAt[2] && b[2] < ringAt[2] &&
                                                                     std::fabs(ringAt[2] - 0.5f * (a[2] + b[2])) < 0.6f);
                Check("holds: and at their knuckles", std::fabs(ringAt[0] - 0.5f * (a[0] + b[0])) < 2.5f);
            }
            Check("holds: the thumb across under the first", ToHandle(f[4], kunai[0]) < kMostAir);
        }
    }
    // The reach: an opening a kunai goes into, and no finger in another.
    Rig r(1);
    kh::Apply(r.m.data(), 1, kh::kDefaults[0], 1.0f);
    const fingers::Finger index = r.Get(0), thumb = r.Get(4);
    const float open[3] = {index.tip[0] - thumb.tip[0], index.tip[1] - thumb.tip[1], index.tip[2] - thumb.tip[2]};
    const float air = mh::Len(open) - 2.0f * fingers::kRadius;
    Check("reach: an opening for the handle", air > 2.0f * kHandleRadius && air < 4.0f);
}

}  // namespace

int main() {
    TestWords();
    TestStates();
    TestJoints();
    TestHolds();
    TestFive();
    std::printf("kunai_hand: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
