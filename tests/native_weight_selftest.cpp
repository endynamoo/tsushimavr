// Offline checks for the weight of the blade (src/game/NativeWeight.h).
//
//   build\bin\native_weight_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "game/NativeWeight.h"

using namespace tsv::nativeweight;
using tsv::nativedraw::ToModel;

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

constexpr float kDegrees = 57.29578f;

// A sword in the world, far from 0 as in the game. Its blade points `pitch` up from level,
// `yaw` around, and it is rolled.
void Sword(float yaw, float pitch, float roll, float out[16]) {
    const float z[3] = {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw),
                        std::sin(pitch)};
    const float x0[3] = {-std::sin(yaw), std::cos(yaw), 0.0f};
    float y0[3];
    Cross(z, x0, y0);
    for (int i = 0; i < 3; ++i) {
        out[i] = x0[i] * std::cos(roll) + y0[i] * std::sin(roll);
        out[4 + i] = y0[i] * std::cos(roll) - x0[i] * std::sin(roll);
        out[8 + i] = z[i];
        out[3 + i * 4] = 0.0f;
    }
    out[12] = -31000.0f;
    out[13] = -56000.0f;
    out[14] = 4800.0f;
    out[15] = 1.0f;
}

float Angle(const float a[3], const float b[3]) {
    float turn[3];
    Between(a, b, turn);
    return std::sqrt(Dot(turn, turn));
}

// A swing: still, then 90 degrees in `swing` seconds, then still again.
float SwingYaw(float time, float swing) {
    const float t = std::max(0.0f, std::min(1.0f, (time - 0.5f) / swing));
    return 1.5707963f * t * t * (3.0f - 2.0f * t);
}

struct Result {
    float most = 0.0f;       // furthest it trailed
    float atEnd = 0.0f;      // just after the swing
    float settle = 0.0f;     // s after the swing until it stays within half a degree
    float past = 0.0f;       // how far it went past the hand
    float handle = 0.0f;     // how far the middle of the grip moved (cm)
    bool rigid = true;
    bool shown = true;
};

Result Run(float rate, float swing, float weight) {
    Blade blade;
    Result r;
    const float dt = 1.0f / rate;
    float lastOff = 0.0f;
    for (float time = 0.0f; time < 3.0f; time += dt) {
        float sword[16], out[16];
        Sword(SwingYaw(time, swing), 0.3f, 0.4f, sword);
        if (!blade.Update(sword, 0.0f, weight, true, dt, out)) {
            r.shown = false;
            continue;
        }
        r.rigid = r.rigid && tsv::nativesword::Rigid(out);
        const float off = Angle(sword + 8, out + 8);
        r.most = std::fmax(r.most, off);
        float a[3], b[3];
        ToModel(kPivot, sword, a);
        ToModel(kPivot, out, b);
        r.handle = std::fmax(r.handle, std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]));
        const float after = time - 0.5f - swing;
        if (after >= 0.0f) {
            if (lastOff == 0.0f) {
                r.atEnd = off;
            }
            lastOff = off + 1.0e-6f;
            if (off > 0.5f / kDegrees) {
                r.settle = after + dt;
            }
            // Positive: the blade is past where the hand points.
            float turn[3];
            Between(sword + 8, out + 8, turn);
            r.past = std::fmax(r.past, turn[2]);
        }
    }
    return r;
}

void TestSwing() {
    for (const float swing : {0.12f, 0.2f, 0.35f, 0.8f}) {
        Result first;
        for (const float rate : {36.0f, 72.0f, 90.0f, 144.0f}) {
            const Result r = Run(rate, swing, 1.0f);
            Check("swing: shown", r.shown);
            Check("swing: rigid", r.rigid);
            Check("swing: the handle stays in the hand", r.handle < 0.02f);
            Check("swing: never trails more than 15 degrees", r.most <= kMost + 0.002f);
            Check("swing: settles", r.settle < 0.5f);
            Check("swing: goes past the hand a little, but not much",
                  r.past < 5.0f / kDegrees);
            if (rate == 144.0f) {
                first = r;
            }
        }
        // The same at any frame rate, apart from which moments are seen.
        for (const float rate : {72.0f, 90.0f}) {
            const Result r = Run(rate, swing, 1.0f);
            Check("swing: the same at any frame rate",
                  std::fabs(r.most - first.most) < 1.5f / kDegrees);
        }
        std::printf("  a 90 degree swing in %.2f s: trails %.1f degrees, past by %.1f, settled "
                    "after %.2f s\n", swing, first.most * kDegrees, first.past * kDegrees,
                    first.settle);
    }
    Check("swing: a fast one trails more than a slow one",
          Run(144.0f, 0.2f, 1.0f).most > 2.0f * Run(144.0f, 1.6f, 1.0f).most);
    Check("swing: a slow one hardly trails", Run(144.0f, 3.0f, 1.0f).most < 4.0f / kDegrees);
}

void TestWeight() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("weight: what makes no sense is normal",
          ValidWeight(-1.0f) == 1.0f && ValidWeight(2.5f) == 1.0f && ValidWeight(nan) == 1.0f);
    Check("weight: the player's own", ValidWeight(0.0f) == 0.0f && ValidWeight(1.5f) == 1.5f);
    const float slow = 0.6f;
    float last = -1.0f;
    for (const float weight : {0.02f, 0.25f, 0.5f, 1.0f, 2.0f}) {
        const Result r = Run(144.0f, slow, weight);
        Check("weight: heavier trails more", r.most >= last - 0.001f);
        Check("weight: still within 15 degrees", r.most <= kMost + 0.002f);
        Check("weight: and steady", r.rigid && r.settle < 1.0f);
        last = r.most;
    }
    Check("weight: off shows it where it is", !Run(144.0f, slow, 0.0f).shown);
}

void TestStill() {
    for (const float yaw : {-3.0f, 0.0f, 1.5707963f, 3.1f}) {
        for (const float pitch : {-1.57f, -0.7f, 0.0f, 0.7f, 1.57f}) {
            Blade blade;
            float sword[16], out[16], worst = 0.0f, place = 0.0f;
            Sword(yaw, pitch, 1.0f, sword);
            for (int i = 0; i < 200; ++i) {
                if (blade.Update(sword, 0.4f, 1.0f, true, 1.0f / 72.0f, out)) {
                    worst = std::fmax(worst, Angle(sword + 8, out + 8));
                    place = std::fmax(place, std::hypot(out[12] - sword[12],
                                                        out[13] - sword[13],
                                                        out[14] - sword[14]));
                }
            }
            Check("still: it is where it is", worst < 0.001f && place < 0.02f);
        }
    }
}

// Turning with the stick turns the whole room, and the sword with it. Walking only moves
// it. Neither is a swing.
void TestRoom() {
    Blade blade;
    float worst = 0.0f;
    for (int i = 0; i < 300; ++i) {
        // Smoothly, and then in a 45 degree snap.
        const float heading = i < 150 ? 0.05f * i : 0.05f * 150 + 0.7853982f;
        float sword[16], out[16];
        Sword(0.7f + heading, 0.4f, 0.2f, sword);
        sword[12] += 5.0f * i;
        if (blade.Update(sword, heading, 1.0f, true, 1.0f / 72.0f, out)) {
            worst = std::fmax(worst, Angle(sword + 8, out + 8));
        }
    }
    Check("room: turning with the stick and walking do not swing it", worst < 0.002f);
    // Rolling the wrist keeps the blade's direction, so it does not either.
    Blade rolled;
    float most = 0.0f;
    for (int i = 0; i < 100; ++i) {
        float sword[16], out[16];
        Sword(0.7f, 0.4f, 0.1f * i, sword);
        if (rolled.Update(sword, 0.0f, 1.0f, true, 1.0f / 72.0f, out)) {
            most = std::fmax(most, Angle(sword, out));
        }
    }
    Check("room: rolling the wrist is not late", most < 0.002f);
}

void TestEase() {
    // Near the scabbard it goes gently to where it really is, even in a swing, and back.
    Blade blade;
    float last = 0.0f, jump = 0.0f, nearBy = 1.0f;
    bool first = true;
    const float dt = 1.0f / 144.0f;
    for (int i = 0; i < 600; ++i) {
        const bool on = i < 200 || i >= 400;
        float sword[16], out[16];
        Sword(0.8f * std::sin(0.05f * i), 0.2f, 0.0f, sword);
        float off = 0.0f;
        if (blade.Update(sword, 0.0f, 1.0f, on, dt, out)) {
            off = Angle(sword + 8, out + 8);
        }
        if (!first) {
            jump = std::fmax(jump, std::fabs(off - last));
        }
        if (i > 240 && i < 400) {
            nearBy = i == 241 ? off : std::fmax(nearBy, off);
        }
        first = false;
        last = off;
    }
    Check("ease: never jumps", jump < 2.5f / kDegrees);
    Check("ease: exactly where it is near the scabbard", nearBy == 0.0f);
}

void TestBad() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    float sword[16], out[16];
    Sword(0.0f, 0.0f, 0.0f, sword);
    for (int kind = 0; kind < 4; ++kind) {
        Blade blade;
        for (int i = 0; i < 40; ++i) {  // swinging
            Sword(0.06f * i, 0.0f, 0.0f, sword);
            blade.Update(sword, 0.0f, 1.0f, true, 1.0f / 72.0f, out);
        }
        Check("bad: it was trailing", blade.trail() > 0.05f);
        float broken[16];
        std::memcpy(broken, sword, sizeof(broken));
        if (kind == 0) {
            broken[8] = nan;
        }
        const bool shown = blade.Update(kind == 0 ? broken : sword, kind == 1 ? nan : 0.0f, 1.0f,
                                        true, kind == 2 ? 2.0f : kind == 3 ? nan : 0.01f, out);
        Check("bad: shown where it is", !shown);
        Check("bad: and it starts again without a swing",
              blade.trail() < 0.001f || !blade.Update(sword, 0.0f, 1.0f, false, 0.01f, out));
        blade.Update(sword, 0.0f, 1.0f, true, 0.01f, out);
        Check("bad: still again", blade.trail() < 0.001f);
    }
    // The other way round between two images: there is no short way, so it just follows.
    Blade blade;
    Sword(0.0f, 0.0f, 0.0f, sword);
    blade.Update(sword, 0.0f, 1.0f, true, 0.01f, out);
    Sword(3.14159265f, 0.0f, 0.0f, sword);
    bool rigid = true;
    float most = 0.0f;
    for (int i = 0; i < 100; ++i) {
        if (blade.Update(sword, 0.0f, 1.0f, true, 0.01f, out)) {
            rigid = rigid && tsv::nativesword::Rigid(out);
            most = std::fmax(most, Angle(sword + 8, out + 8));
        }
    }
    Check("bad: half a turn at once is safe", rigid && most <= kMost + 0.002f);
}

}  // namespace

// Turned quickly and stopped. Returns how far it trailed, and how far it passed the end.
void QuickStop(bool swings, float speed, float rate, float* trailed, float* passed) {
    tsv::nativeweight::Blade blade;
    *trailed = *passed = 0.0f;
    const float dt = 1.0f / rate, end = 1.2f;
    for (float time = 0.0f; time < 2.0f; time += dt) {
        const float a = std::fmin(end, std::fmax(0.0f, (time - 0.5f) * speed));
        const float c = std::cos(a), s = std::sin(a);
        const float m[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1};
        float out[16];
        if (blade.Update(m, 0.0f, 0.5f, true, dt, out, 18.2f, swings)) {
            const float shown = std::atan2(out[8], out[10]);
            *trailed = std::fmax(*trailed, a - shown);
            *passed = std::fmax(*passed, shown - end);
        }
    }
}

void TestNoSwing() {
    float trailed = 0.0f, passed = 0.0f;
    for (const float rate : {60.0f, 72.0f, 144.0f}) {
        for (const float speed : {1.0f, 4.0f, 10.0f, 30.0f}) {
            QuickStop(false, speed, rate, &trailed, &passed);
            Check("no swing: it never passes the end", passed < 0.0005f);
            Check("no swing: it still trails", trailed > 0.015f && trailed < 0.1325f);
        }
    }
    float slow[2], none;
    QuickStop(false, 1.0f, 72.0f, &slow[0], &none);
    QuickStop(true, 1.0f, 72.0f, &slow[1], &none);
    Check("no swing: as far behind as the sword's way", std::fabs(slow[0] - slow[1]) < 0.01f);
    QuickStop(true, 10.0f, 72.0f, &trailed, &passed);
    Check("no swing: the sword's way does pass it", passed > 0.005f);
    // And the sword's way is what it does when nothing is asked for.
    tsv::nativeweight::Blade asked, plain;
    float apart = 0.0f;
    for (int i = 0; i < 100; ++i) {
        const float a = std::fmin(1.2f, std::fmax(0.0f, (i - 30) * 0.14f));
        const float c = std::cos(a), n = std::sin(a);
        const float m[16] = {c, 0, -n, 0, 0, 1, 0, 0, n, 0, c, 0, 0, 0, 0, 1};
        float out[2][16] = {};
        asked.Update(m, 0.0f, 0.5f, true, 1.0f / 72.0f, out[0], 18.2f, true);
        plain.Update(m, 0.0f, 0.5f, true, 1.0f / 72.0f, out[1], 18.2f);
        for (int k = 0; k < 16; ++k) {
            apart = std::fmax(apart, std::fabs(out[0][k] - out[1][k]));
        }
    }
    Check("no swing: the sword swings unless it is turned off", apart == 0.0f);
}

// Both hands are lighter than one, the setting scales both, and 0 is off.
void TestWeightFor() {
    using tsv::nativeweight::WeightFor;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("weight for: 30% less than at first", std::fabs(WeightFor(1.0f, 0.0f) - 0.7f) < 1e-5f);
    Check("weight for: less again with both", std::fabs(WeightFor(1.0f, 1.0f) - 0.42f) < 1e-5f);
    bool falls = true;
    for (float both = 0.1f; both <= 1.0f; both += 0.1f) {
        const float by = WeightFor(1.0f, both - 0.1f) - WeightFor(1.0f, both);
        falls = falls && by > 0.0f && by < 0.05f;
    }
    Check("weight for: changes smoothly", falls);
    Check("weight for: the setting still counts",
          std::fabs(WeightFor(2.0f, 1.0f) - 0.84f) < 1e-5f && WeightFor(0.0f, 0.0f) == 0.0f &&
              WeightFor(0.0f, 1.0f) == 0.0f);
    using tsv::nativeweight::ScabbardWeight;
    Check("weight for: the scabbard has a little, and more with the sword in it",
          ScabbardWeight(1.0f, false) > 0.0f &&
              ScabbardWeight(1.0f, false) < ScabbardWeight(1.0f, true) &&
              ScabbardWeight(1.0f, true) < WeightFor(1.0f, 0.0f) &&
              ScabbardWeight(0.0f, true) == 0.0f &&
              ScabbardWeight(2.0f, true) == 2.0f * ScabbardWeight(1.0f, true));
    Check("weight for: what makes no sense is normal",
          WeightFor(nan, nan) == WeightFor(1.0f, 0.0f) &&
              WeightFor(1.0f, 5.0f) == WeightFor(1.0f, 1.0f) &&
              WeightFor(1.0f, -5.0f) == WeightFor(1.0f, 0.0f));
}

int main() {
    TestNoSwing();
    TestWeightFor();
    TestSwing();
    TestWeight();
    TestStill();
    TestRoom();
    TestEase();
    TestBad();
    std::printf("native_weight: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
