// Offline checks for the loose reins of bout 131: the steering curve, the dead zone, the
// recentring and the gallop (ReinSteer.h), and the reins following the hands, the soft reach
// and the rein ends pinned on the horse (ReinFollow.h). Run: build\bin\rein_hands_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "game/ReinFollow.h"
#include "game/ReinSteer.h"

using namespace tsv;
using nativearms::HandTarget;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failures += ok ? 0 : 1;
}

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

float Apart(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

void TestCurve() {
    using reinsteer::Curve;
    Check("curve: nothing in the dead zone", Curve(0.0f, 4.0f, 15.0f) == 0.0f &&
                                                 Curve(3.9f, 4.0f, 15.0f) == 0.0f &&
                                                 Curve(-4.0f, 4.0f, 15.0f) == 0.0f);
    Check("curve: full at 15 cm and past it", Near(Curve(15.0f, 4.0f, 15.0f), 1.0f) &&
                                                  Near(Curve(40.0f, 4.0f, 15.0f), 1.0f) &&
                                                  Near(Curve(-15.0f, 4.0f, 15.0f), -1.0f));
    Check("curve: half way is half", Near(Curve(9.5f, 4.0f, 15.0f), 0.5f));
    Check("curve: in proportion, as a stick (bout 136)",
          Near(Curve(5.0f, 4.0f, 15.0f), 1.0f / 11.0f, 1e-5f));
    bool rising = true;
    float last = 0.0f;
    for (float v = 0.0f; v <= 20.0f; v += 0.25f) {
        const float now = Curve(v, 4.0f, 15.0f);
        rising = rising && now >= last && now <= 1.0f;
        last = now;
    }
    Check("curve: never falls, never past 1", rising);
    Check("curve: odd", Near(Curve(-7.0f, 4.0f, 15.0f), -Curve(7.0f, 4.0f, 15.0f), 1e-6f));
    Check("curve: not a number is 0", Curve(kNan, 4.0f, 15.0f) == 0.0f);
    Check("curve: a full turn at the dead zone's edge is a step", Curve(4.5f, 4.0f, 4.0f) == 1.0f);
}

void TestRecentre() {
    float neutral = 0.0f, offset = 3.0f;
    const float hand = neutral + offset;
    for (int i = 0; i < 90 * 6; ++i) {
        reinsteer::Recentre(&neutral, &offset, true, 1.0f / 90.0f, 6.0f);
    }
    Check("recentre: after its time, about 63% of the way",
          Near(neutral, 3.0f * (1.0f - std::exp(-1.0f)), 0.02f));
    Check("recentre: the hand stays where it is", Near(neutral + offset, hand, 1e-4f));
    float n2 = 0.0f, o2 = 10.0f;
    Check("recentre: not outside the dead zone",
          !reinsteer::Recentre(&n2, &o2, false, 0.1f, 6.0f) && n2 == 0.0f && o2 == 10.0f);
    Check("recentre: not with a time of 0",
          !reinsteer::Recentre(&n2, &o2, true, 0.1f, 0.0f) && n2 == 0.0f);
    Check("recentre: not across a stall",
          !reinsteer::Recentre(&n2, &o2, true, 2.0f, 6.0f) && n2 == 0.0f);
    Check("recentre: not with no time", !reinsteer::Recentre(&n2, &o2, true, 0.0f, 6.0f));
}

void TestSpur() {
    using reinsteer::Spur;
    Check("spur: at the push", Spur(false, 12.0f, 12.0f) && !Spur(false, 11.9f, 12.0f));
    Check("spur: holds above 60%", Spur(true, 7.3f, 12.0f) && !Spur(true, 7.1f, 12.0f));
    Check("spur: 0 is off", !Spur(false, 50.0f, 0.0f) && !Spur(true, 50.0f, 0.0f));
    Check("spur: not a number", !Spur(true, kNan, 12.0f));
}

void TestFlick() {
    reinsteer::Flick f;
    const float dt = 1.0f / 90.0f;
    bool any = false;
    for (int i = 0; i < 90; ++i) {
        any = any || f.Update(0.1f * i, 0.0f, dt, 7.0f);  // 9 cm/s: a slow lean
    }
    Check("flick: a slow move is none", !any);
    int hits = 0;
    float x = 9.0f;
    for (int i = 0; i < 10; ++i) {
        x += 1.0f;  // 90 cm/s for 0.11 s
        hits += f.Update(x, 0.0f, dt, 7.0f) ? 1 : 0;
    }
    Check("flick: a snap forward is one", hits == 1);
    reinsteer::Flick d;
    hits = 0;
    for (int i = 0; i < 10; ++i) {  // 5 cm forward and 6 down in 0.11 s: 5 + 3 = 8
        hits += d.Update(0.5f * i, -0.6f * i, dt, 7.0f) ? 1 : 0;
    }
    Check("flick: down counts half", hits == 1);
    reinsteer::Flick b;
    hits = 0;
    for (int i = 0; i < 10; ++i) {
        hits += b.Update(-1.0f * i, 0.0f, dt, 7.0f) ? 1 : 0;
    }
    Check("flick: a pull back is none", hits == 0);
    reinsteer::Flick o;
    hits = 0;
    for (int i = 0; i < 10; ++i) {
        hits += o.Update(1.0f * i, 0.0f, dt, 0.0f) ? 1 : 0;
    }
    Check("flick: 0 is off", hits == 0);
    Check("flick: no time, no flick", !o.Update(100.0f, 0.0f, 0.0f, 7.0f));
}

void TestRiderFrame() {
    float fx = 0.0f, fz = 0.0f;
    const float ahead[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Check("frame: a head facing -Z", reinsteer::HeadForward(ahead, &fx, &fz) && Near(fx, 0.0f) &&
                                         Near(fz, -1.0f));
    const float stage[3] = {0.1f, 1.2f, -0.3f};  // 10 cm right, 30 ahead, 120 up
    float out[3];
    reinsteer::StageToRider(stage, fx, fz, out);
    Check("frame: forward, left, up in cm", Near(out[0], 30.0f) && Near(out[1], -10.0f) &&
                                                Near(out[2], 120.0f));
    const float s = std::sin(0.7853982f), c = std::cos(0.7853982f);  // 90 degrees left about up
    const float left[4] = {0.0f, s, 0.0f, c};
    reinsteer::HeadForward(left, &fx, &fz);
    const float side[3] = {-0.2f, 1.0f, 0.0f};  // 20 cm toward -X: ahead of that head
    reinsteer::StageToRider(side, fx, fz, out);
    Check("frame: turned with the head it was taken with", Near(out[0], 20.0f) &&
                                                               Near(out[1], 0.0f));
    const float up[4] = {0.7071068f, 0.0f, 0.0f, 0.7071068f};  // straight up
    Check("frame: a head looking straight up: none", !reinsteer::HeadForward(up, &fx, &fz));
}

void TestGripLatch() {
    reinsteer::GripLatch g;
    Check("grip: a light touch is none", !g.Update(0.3f));
    Check("grip: half is a press", g.Update(0.55f));
    g.Update(1.0f);
    Check("grip: still held at 0.6 (bout 139: a steady grip holds)", g.Update(0.6f));
    bool steady = true;
    for (int i = 0; i < 90; ++i) {
        steady = steady && g.Update(i % 2 == 0 ? 0.62f : 0.95f);  // a wobbly squeeze
    }
    Check("grip: a wobbly squeeze above 0.55 holds", steady);
    bool flicker = g.Update(1.0f);
    for (int i = 0; i < 3; ++i) {
        flicker = flicker && g.Update(0.52f);
    }
    Check("grip: a 3-frame dip from 1.0 to 0.52 holds", flicker && g.Update(1.0f));
    for (int i = 0; i < 3; ++i) {
        g.Update(0.52f);
    }
    Check("grip: opened to 0.52 from 1.0 for 4 frames: let go (bout 134)", !g.Update(0.52f));
    Check("grip: and stays let go at 0.6", !g.Update(0.6f));
    Check("grip: squeezed harder again: held", g.Update(0.8f));
    Check("grip: below half: let go at once", !g.Update(0.4f));
    Check("grip: a new press from below half", g.Update(0.65f));
    reinsteer::GripLatch n;
    Check("grip: not a number is open", !n.Update(NAN));
}

void TestClamp() {
    const reinfollow::Reach r;
    const float rest[3] = {20.0f, 12.0f, 90.0f};
    float out[3];
    const float near[3] = {30.0f, 20.0f, 95.0f};
    Check("clamp: within the free reach, the hand as it is",
          reinfollow::SoftClamp(rest, near, r, out) && Apart(out, near) < 1e-4f);
    const float far[3] = {20.0f, 12.0f + 200.0f, 90.0f};
    reinfollow::SoftClamp(rest, far, r, out);
    Check("clamp: far out, never past the most", Apart(out, rest) <= r.most + 1e-3f &&
                                                    Apart(out, rest) > r.free);
    Check("clamp: along the same line", Near(out[0], 20.0f, 1e-3f) && Near(out[2], 90.0f, 1e-3f) &&
                                            out[1] > rest[1]);
    bool smooth = true;
    float last = 0.0f;
    for (float d = 0.0f; d < 100.0f; d += 0.5f) {
        const float at[3] = {rest[0] + d, rest[1], rest[2]};
        reinfollow::SoftClamp(rest, at, r, out);
        const float now = Apart(out, rest);
        smooth = smooth && now >= last && now - last <= 0.5f + 1e-3f;
        last = now;
    }
    Check("clamp: grows smoothly, no jump", smooth);
    const float bad[3] = {kNan, 0.0f, 0.0f};
    Check("clamp: not a number: left alone", !reinfollow::SoftClamp(rest, bad, r, out));

    HandTarget player{}, held{};
    player.wrist[0] = 100.0f;
    player.fingers[0] = 1.0f;
    player.thumb[2] = 1.0f;
    held.wrist[0] = 20.0f;
    held.fingers[1] = 1.0f;
    held.thumb[0] = 1.0f;
    const HandTarget f = reinfollow::Follow(player, held, r);
    Check("follow: the player's turn, his reach", f.fingers[0] == 1.0f && f.thumb[2] == 1.0f &&
                                                     f.wrist[0] > 20.0f + r.free &&
                                                     f.wrist[0] <= 20.0f + r.most + 1e-3f);
}

void TestEndTargets() {
    const float fist[2][3] = {{30.0f, 10.0f, 95.0f}, {32.0f, -14.0f, 96.0f}};
    float ends[2][3], w[2];
    const float both[2] = {1.0f, 0.5f};
    Check("ends: each to its own hand",
          reinfollow::EndTargets(fist, both, ends, w) && Apart(ends[0], fist[0]) < 1e-4f &&
              Apart(ends[1], fist[1]) < 1e-4f && w[0] == 1.0f && w[1] == 0.5f);
    const float right[2] = {0.0f, 1.0f};
    reinfollow::EndTargets(fist, right, ends, w);
    Check("ends: one hand takes only its own rein (bout 136: no double grab)",
          w[0] == 0.0f && w[1] == 1.0f && Apart(ends[1], fist[1]) < 1e-4f);
    const float left[2] = {0.7f, 0.0f};
    reinfollow::EndTargets(fist, left, ends, w);
    Check("ends: the left hand alone too", w[0] == 0.7f && w[1] == 0.0f &&
                                               Apart(ends[0], fist[0]) < 1e-4f);
    const float none[2] = {0.0f, 0.0f};
    Check("ends: no hand, nothing", !reinfollow::EndTargets(fist, none, ends, w) && w[0] == 0.0f);
}

// A rigid joint: turned by `yaw` about up, at (x, y, z).
void Pose(float yaw, float x, float y, float z, float out[16]) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float m[16] = {c, s, 0.0f, 0.0f, -s, c, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, x, y, z, 1.0f};
    std::memcpy(out, m, sizeof(m));
}

void TestPin() {
    std::vector<float> joints(reinanchor::kHorseJoints * 16, 0.0f);
    for (uint32_t j = 0; j < reinanchor::kHorseJoints; ++j) {
        joints[j * 16] = joints[j * 16 + 5] = joints[j * 16 + 10] = joints[j * 16 + 15] = 1.0f;
    }
    float rider[16];
    Pose(0.3f, -31.0f, 4.0f, 90.0f, rider);
    std::memcpy(joints.data() + reinanchor::kRider * 16, rider, sizeof(rider));
    const std::vector<float> before = joints;
    const float ends[2][3] = {{40.0f, 15.0f, 30.0f}, {38.0f, -20.0f, 28.0f}};
    const float full[2] = {1.0f, 1.0f};
    Check("pin: both moved", reinfollow::PinEnds(joints.data(), reinanchor::kHorseJoints, ends,
                                                 full) == 2);
    bool there = true;
    for (int side = 0; side < 2; ++side) {
        float local[3];
        there = there && nativedraw::ToLocal(joints.data() + reinanchor::kEnds[side] * 16 + 12,
                                             rider, local) &&
                Apart(local, ends[side]) < 1e-3f;
    }
    Check("pin: the ends are at the fists, in the rider's frame", there);
    bool rest = true;
    for (size_t i = 0; i < joints.size(); ++i) {
        const uint32_t joint = static_cast<uint32_t>(i / 16);
        const bool end = joint == reinanchor::kEnds[0] || joint == reinanchor::kEnds[1];
        const bool place = i % 16 >= 12 && i % 16 <= 14;
        rest = rest && (end && place ? true : joints[i] == before[i]);
    }
    Check("pin: nothing else changes (not even the ends' turn)", rest);

    std::vector<float> half = before;
    const float some[2] = {0.5f, 0.0f};
    reinfollow::PinEnds(half.data(), reinanchor::kHorseJoints, ends, some);
    float local[3];
    nativedraw::ToLocal(half.data() + reinanchor::kEnds[0] * 16 + 12, rider, local);
    float start[3];
    nativedraw::ToLocal(before.data() + reinanchor::kEnds[0] * 16 + 12, rider, start);
    float mid[3];
    for (int k = 0; k < 3; ++k) {
        mid[k] = 0.5f * (start[k] + ends[0][k]);
    }
    Check("pin: half the weight, half the way", Apart(local, mid) < 1e-3f &&
                                                    half[reinanchor::kEnds[1] * 16 + 12] ==
                                                        before[reinanchor::kEnds[1] * 16 + 12]);

    std::vector<float> other = before;
    Check("pin: another skeleton: nothing",
          reinfollow::PinEnds(other.data(), 123, ends, full) == 0 && other == before);
    const float far[2][3] = {{200.0f, 0.0f, 0.0f}, {kNan, 0.0f, 0.0f}};
    Check("pin: a fist too far or not a number: nothing",
          reinfollow::PinEnds(other.data(), reinanchor::kHorseJoints, far, full) == 0 &&
              other == before);
    other[reinanchor::kRider * 16] = 2.0f;  // stretched
    const std::vector<float> stretched = other;
    Check("pin: a rider that is not rigid: nothing",
          reinfollow::PinEnds(other.data(), reinanchor::kHorseJoints, ends, full) == 0 &&
              other == stretched);
    Check("pin: no joints", reinfollow::PinEnds(nullptr, reinanchor::kHorseJoints, ends, full) == 0);

    // Let go: the ends lie on the neck, toward the bit (bout 138).
    std::vector<float> neck = before;
    for (int side = 0; side < 2; ++side) {
        float* bit = neck.data() + reinfollow::kBits[side] * 16 + 12;
        const float* end = neck.data() + reinanchor::kEnds[side] * 16 + 12;
        bit[0] = end[0] + 100.0f;  // 100 cm ahead, level
        bit[1] = end[1];
        bit[2] = end[2];
    }
    const std::vector<float> origin = neck;
    const float both[2] = {1.0f, 0.0f};
    Check("rest: the free end moves", reinfollow::RestEnds(neck.data(), reinanchor::kHorseJoints,
                                                           both) == 1);
    const float* e = neck.data() + reinanchor::kEnds[0] * 16 + 12;
    const float* s0 = origin.data() + reinanchor::kEnds[0] * 16 + 12;
    Check("rest: 35 cm toward the bit and 6 lower", Near(e[0] - s0[0], 35.0f, 1e-3f) &&
                                                        Near(e[2] - s0[2], -6.0f, 1e-3f));
    Check("rest: the other end is left alone",
          neck[reinanchor::kEnds[1] * 16 + 12] == origin[reinanchor::kEnds[1] * 16 + 12]);
    std::vector<float> odd = before;  // the bit where the end is: not the known horse
    const float one[2] = {1.0f, 1.0f};
    Check("rest: no bit ahead, nothing", reinfollow::RestEnds(odd.data(), reinanchor::kHorseJoints,
                                                              one) == 0 && odd == before);
}

}  // namespace

int main() {
    TestCurve();
    TestRecentre();
    TestSpur();
    TestFlick();
    TestGripLatch();
    TestRiderFrame();
    TestClamp();
    TestEndTargets();
    TestPin();
    std::printf("rein_hands_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
