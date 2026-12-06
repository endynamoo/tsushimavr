// Offline checks for the view cone cull of Jin's own body (src/game/BodyCull.h,
// docs/BODY-CULL-PLAN.md).
//
//   build\bin\body_cull_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/BodyCull.h"

using namespace tsv::bodycull;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

bool Near(float a, float b, float tolerance = 1.0e-3f) { return std::fabs(a - b) <= tolerance; }

void TestSettings() {
    const Settings none;
    Check("off without the file", !none.on);
    const Settings d = Parse("");
    Check("on with the file", d.on);
    Check("defaults", Near(d.angle, 40.0f) && Near(d.length, 70.0f) && Near(d.nearCm, 16.5f) &&
                          Near(d.part, 6.0f) && Near(d.showMore, 3.0f));
    Check("default sets", d.sets == 4 && Wanted(d, 17) && Wanted(d, 493) && Wanted(d, 495) &&
                              Wanted(d, 540) && Wanted(d, 590) && !Wanted(d, 12) &&
                              !Wanted(d, 600));
    Check("hands never", !Wanted(d, 520) && !Wanted(d, 570) && !Wanted(d, 499));
    Check("off", !Parse("off 1\n").on && !Parse("on 0").on && Parse("off 0").on);
    const Settings s = Parse("ANGLE=30\nlength: 50 # short\njoints 600-602, 639\nnear 12\n");
    Check("parse", Near(s.angle, 30.0f) && Near(s.length, 50.0f) && Near(s.nearCm, 12.0f));
    Check("own sets", s.sets == 2 && Wanted(s, 600) && Wanted(s, 602) && Wanted(s, 639) &&
                          !Wanted(s, 17) && !Wanted(s, 603));
    const Settings two = Parse("joints 17-20\njoints 30\n");
    Check("sets add up", two.sets == 2 && Wanted(two, 20) && Wanted(two, 30) && !Wanted(two, 25));
    const Settings bad = Parse("angle 400\nlength -3\npart nan\njoints 5000\n");
    Check("clamped", Near(bad.angle, 80.0f) && Near(bad.length, 5.0f) && Near(bad.part, 0.0f) &&
                         bad.sets == 0);
}

void TestCone() {
    Settings s = Parse("");
    const float f[3] = {1.0f, 0.0f, 0.0f};
    const float ahead[3] = {40.0f, 0.0f, 0.0f};
    Check("ahead", InCone(ahead, f, s, 0.0f));
    const float face[3] = {8.0f, 0.0f, -2.0f};  // nearer than the near plane, part and all
    Check("face left to the near plane", !InCone(face, f, s, 6.0f));
    const float nose[3] = {12.0f, 0.0f, 0.0f};  // its part may reach past it
    Check("part past the near plane", InCone(nose, f, s, 6.0f));
    const float behind[3] = {-20.0f, 0.0f, 0.0f};
    Check("behind", !InCone(behind, f, s, 6.0f));
    const float far[3] = {90.0f, 0.0f, 0.0f};
    Check("past the end", !InCone(far, f, s, 6.0f));
    // 40 degrees at 30 cm: 25.2 cm sideways.
    const float edgeIn[3] = {30.0f, 24.0f, 0.0f};
    const float edgeOut[3] = {30.0f, 33.0f, 0.0f};
    Check("edge in", InCone(edgeIn, f, s, 0.0f));
    Check("edge out", !InCone(edgeOut, f, s, 6.0f));
    Check("edge with the part", InCone(edgeOut, f, s, 8.0f));
    // Looking down at a shoulder pad.
    const float down[3] = {0.5f, 0.0f, -0.8660254f};
    const float pad[3] = {10.0f, 18.0f, -25.0f};
    Check("pad below, looking down", InCone(pad, down, s, 6.0f));
    const float level[3] = {1.0f, 0.0f, 0.0f};
    Check("pad below, looking ahead", !InCone(pad, level, s, 6.0f));
}

void TestApply() {
    Settings s = Parse("joints 20-22\n");
    std::vector<float> joints(30 * 16, 0.0f);
    for (int j = 0; j < 30; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = 40.0f;  // all ahead
    }
    joints[21 * 16 + 12] = -30.0f;  // behind the eye
    Cull cull;
    const float eye[3] = {0.0f, 0.0f, 0.0f};
    const float f[3] = {1.0f, 0.0f, 0.0f};
    Check("applied", cull.Apply(joints.data(), 30, eye, f, s));
    Check("two hidden", cull.count() == 2 && cull.hidden(20) && cull.hidden(22) &&
                            !cull.hidden(21) && !cull.hidden(10), static_cast<float>(cull.count()));
    Check("shrunk", Near(joints[20 * 16 + 0], kShrink) && Near(joints[10 * 16 + 0], 1.0f));
    Check("kept where it is", Near(joints[20 * 16 + 12], 40.0f));
    // Just outside the edge: stays hidden (show_more), then shows further out.
    for (int j = 0; j < 30; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = 1.0f;
    }
    joints[20 * 16 + 13] = std::tan(40.0f * 0.0174532925f) * 40.0f + 6.0f + 1.5f;
    cull.Apply(joints.data(), 30, eye, f, s);
    Check("holds at the edge", cull.hidden(20));
    joints[20 * 16 + 13] += 5.0f;
    cull.Apply(joints.data(), 30, eye, f, s);
    Check("shows further out", !cull.hidden(20));
    const float bad[3] = {0.0f, 0.0f, 0.0f};
    Check("no forward", !cull.Apply(joints.data(), 30, eye, bad, s) && cull.count() == 0);
}

}  // namespace

int main() {
    TestSettings();
    TestCone();
    TestApply();
    std::printf("body_cull_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
