// Offline checks for a weapon's release from the hand (src/game/ThrowRelease.h): the hand's
// real velocity and spin from distinct samples (the AER pair's repeat is no sample), the speed
// at the weapon's centre of mass, and the throw scale. Bout 226: "they float a little
// unrealistically [...] applying force relative to the force of the user's hand."
//
//   build\bin\throw_release_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/NativeDrop.h"
#include "game/ThrowRelease.h"

using namespace tsv;
namespace w = tsv::weapon;
namespace m = tsv::weaponphysics::math;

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

void Frame(const float at[3], float yaw, float out[16]) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float f[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
    std::memcpy(out, f, sizeof(f));
}

// A toss between the hands: an arc at a steady 300 cm/s, sampled at 45 Hz (one sample per
// AER pair), each image at 90 Hz, so every other image repeats the last sample. The fit from
// distinct samples finds the speed within 3%; the 40 ms filter fed every image does not.
void TestSteadyArc() {
    w::HandHistory h;
    nativedrop::HandSpeed filter;
    constexpr float kSpeed = 300.0f, kRadius = 60.0f;
    constexpr double kImage = 1.0 / 90.0;
    float worst = 0.0f, filterWorst = 0.0f;
    float pos[3] = {};
    for (int image = 0; image < 90; ++image) {
        const double t = image * kImage;
        const bool fresh = image % 2 == 0;  // the left eye samples, the right repeats
        const double ts = fresh ? t : (image - 1) * kImage;
        const float a = static_cast<float>(kSpeed / kRadius * ts);
        const float at[3] = {kRadius * std::cos(a), kRadius * std::sin(a), 100.0f};
        float frame[16];
        Frame(at, a, frame);
        const bool added = h.Add(static_cast<uint64_t>(image / 2), ts, frame);
        Check("arc: the repeat is no sample", added == fresh || image == 0);
        filter.Add(at, static_cast<float>(kImage));
        std::memcpy(pos, at, sizeof(pos));
        if (image >= 20) {
            float v[3];
            h.Velocity(v);
            worst = std::fmax(worst, std::fabs(m::Length(v) - kSpeed) / kSpeed);
            filterWorst = std::fmax(filterWorst, std::fabs(m::Length(filter.velocity()) - kSpeed) / kSpeed);
        }
    }
    Check("arc: the hand's fit within 3% at every image", worst < 0.03f);
    Check("arc: the 40 ms filter fed every image is off by more", filterWorst > 0.05f);
    Check("arc: half the images were repeats", h.repeats() >= 40 && h.distinct() == 45);
    float wv[3];
    h.Spin(wv);
    Check("arc: the hand's turn: kSpeed / kRadius rad/s about Z",
          std::fabs(wv[2] - kSpeed / kRadius) < 0.05f * kSpeed / kRadius && std::fabs(wv[0]) < 1e-3f);
}

// A flick still speeding up at the release: the parabola and the peak guard keep up.
void TestFlick() {
    w::HandHistory h;
    constexpr float kAccel = 3000.0f;  // cm/s^2
    double t = 0.0;
    for (int i = 0; i < 6; ++i, t += 1.0 / 45.0) {
        const float x = 0.5f * kAccel * static_cast<float>(t * t);
        const float at[3] = {x, 0.0f, 100.0f};
        float frame[16];
        Frame(at, 0.0f, frame);
        h.Add(static_cast<uint64_t>(i + 1), t, frame);
    }
    const double last = t - 1.0 / 45.0;
    const float truth = kAccel * static_cast<float>(last);
    float v1[3], v2[3];
    h.Velocity(v1, 1);
    h.Velocity(v2, 2);
    Check("flick: the parabola's slope at the release is the speed then",
          std::fabs(m::Length(v2) - truth) < 0.02f * truth);
    Check("flick: the line, with the peak guard, keeps at least 80% of it", m::Length(v1) >= 0.8f * truth);
}

void TestRepeatsAndGaps() {
    w::HandHistory h;
    float frame[16];
    const float a[3] = {0, 0, 100};
    Frame(a, 0.0f, frame);
    Check("add: the first", h.Add(1, 0.0, frame));
    Check("add: the same number again is a repeat", !h.Add(1, 0.011, frame));
    const float b[3] = {1, 0, 100};
    Frame(b, 0.0f, frame);
    Check("add: older is a repeat", !h.Add(2, -0.01, frame));
    Check("add: a new one", h.Add(2, 0.022, frame));
    Check("add: the same place and turn, a new number, is a repeat", !h.Add(3, 0.044, frame));
    float v[3];
    Check("velocity: two samples are enough", h.Velocity(v) && std::fabs(v[0] - 1.0f / 0.022f) < 1.0f);
    const float c[3] = {50, 0, 100};
    Frame(c, 0.0f, frame);
    h.Add(4, 0.5, frame);
    Check("gap: older samples forgotten", h.count() == 1 && !h.Velocity(v));
    Check("add: not rigid is no sample", !h.Add(5, 0.6, nullptr));
}

// The centre of mass: a pure wrist flick (no hand speed) gives w x r; a reverse grip puts the
// centre of mass on the other side of the hand, so the same flick throws it the other way.
void TestCentre() {
    const float v[3] = {0, 0, 0}, wv[3] = {0, 0, 10};  // 10 rad/s about Z
    const float hand[3] = {0, 0, 100};
    const float forward[3] = {30, 0, 100}, reverse[3] = {-30, 0, 100};
    float out[3];
    w::AtPoint(v, wv, hand, forward, out);
    Check("centre: a flick is w x r", std::fabs(out[1] - 300.0f) < 1e-3f && std::fabs(out[0]) < 1e-3f);
    w::AtPoint(v, wv, hand, reverse, out);
    Check("centre: the reverse grip's goes the other way", std::fabs(out[1] + 300.0f) < 1e-3f);
    // The launch: the rigid body adds w x com from the origin, so origin + w x (com - origin)
    // is the centre's speed.
    const float hv[3] = {100, 0, 0};
    const float origin[3] = {5, 0, 100};
    const w::Launch l = w::LaunchFrom(hv, wv, hand, origin, forward, 1.0f);
    float added[3];
    const float r[3] = {forward[0] - origin[0], forward[1] - origin[1], forward[2] - origin[2]};
    m::Cross(l.spin, r, added);
    Check("launch: origin + w x (com - origin) is the centre's",
          std::fabs(l.origin[0] + added[0] - l.com[0]) < 1e-3f &&
              std::fabs(l.origin[1] + added[1] - l.com[1]) < 1e-3f);
    const w::Launch two = w::LaunchFrom(hv, wv, hand, origin, forward, 2.0f);
    Check("scale: linear in the speed", std::fabs(m::Length(two.com) - 2.0f * m::Length(l.com)) < 1e-2f);
    Check("scale: and the spin", std::fabs(two.spin[2] - 20.0f) < 1e-4f);
    Check("scale: out of range is 1", w::ValidThrowScale(9.0f) == 1.0f && w::ValidThrowScale(NAN) == 1.0f &&
                                          w::ValidThrowScale(0.5f) == 0.5f);
}

// W4: the katana's catch glide (NativeDrop.h ForcePull StartGlide) leaves at the flight's
// speed and is in the hand within 0.12 s; the old glide stopped it in mid-air for 0.23 s.
void TestCatchGlide() {
    const float caught[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 100, 1};
    float hand[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 20, 0, 100, 1};
    const float flight[3] = {350.0f, 0.0f, -50.0f};
    nativedrop::ForcePull glide;
    const float seconds = attach::GlideSeconds(20.0f, m::Length(flight));
    Check("glide: starts", glide.StartGlide(caught, flight, seconds));
    float out[16];
    const float dt = 1.0f / 90.0f;
    glide.Update(dt, hand, out);
    const float early = (out[12] - caught[12]) / dt;
    Check("glide: leaves at about its flight's speed, not from a standstill", early > 0.6f * flight[0]);
    int images = 1;
    float slowest = 1.0e9f, last = out[12];
    while (glide.Update(dt, hand, out) && images < 100) {
        slowest = std::fmin(slowest, (out[12] - last) / dt);
        last = out[12];
        ++images;
    }
    Check("glide: in the hand within 0.08 s (the snap)", images * dt <= attach::kGlideMost + dt);
    Check("glide: never goes backward on its way", slowest > -1.0f);
    nativedrop::ForcePull old;
    old.Start(caught, 100.0f, nativedrop::kPullSpeed);  // a pull from beyond reach
    old.Update(dt, hand, out);
    Check("glide: the old pull starts from a standstill", (out[12] - caught[12]) / dt < 0.1f * flight[0]);
    // A normal pull after a glide is a pull again.
    Check("pull: a new pull is no glide", glide.Start(caught, 150.0f, 290.0f) && glide.Update(dt, hand, out) &&
                                              (out[12] - caught[12]) / dt < 0.1f * flight[0]);
}

}  // namespace

void TestDeath() {
    tsv::weapon::DeathEdge e;
    const bool first = e.Update(false), dies = e.Update(true), still = e.Update(true);
    e.Update(false);
    const bool again = e.Update(true);
    Check("death: once as he dies, again after a revive", !first && dies && !still && again);
    char line[200];
    tsv::weapon::DeathList(1, 0, "an enemy's saber", -1, line, sizeof(line));
    Check("death: the list", std::strcmp(line, "the katana (right hand), the tanto (left hand)") == 0);
    tsv::weapon::DeathList(-1, -1, "an enemy's saber", 0, line, sizeof(line));
    Check("death: an enemy's weapon", std::strcmp(line, "an enemy's saber (left hand)") == 0);
    tsv::weapon::DeathList(-1, -1, "", -1, line, sizeof(line));
    Check("death: nothing held", std::strcmp(line, "nothing") == 0);
    tsv::weapon::DeathList(-1, -1, "an enemy's round shield", 0, line, sizeof(line), "an enemy's saber", 1);
    Check("death: an enemy's in each hand",
          std::strcmp(line, "an enemy's round shield (left hand), an enemy's saber (right hand)") == 0);
}

int main() {
    TestDeath();
    TestSteadyArc();
    TestFlick();
    TestRepeatsAndGaps();
    TestCentre();
    TestCatchGlide();
    std::printf("throw_release_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
