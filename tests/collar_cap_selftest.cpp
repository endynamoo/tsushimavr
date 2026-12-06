// Offline checks for the cap over Jin's neck opening (src/game/CollarCap.h,
// docs/LEAN-AND-BODY.md).
//
//   build\bin\collar_cap_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/CollarCap.h"
#include "render/GadgetMeshData.h"

using namespace tsv::collarcap;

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
    const Settings d = Parse("");
    Check("default off (bout 186)", !d.on);
    Check("default size", Near(d.radius, 7.5f) && Near(d.height, 3.0f), d.radius);
    Check("default place", Near(d.up, 1.0f) && Near(d.forward, 0.0f), d.up);
    const Settings s = Parse("RADIUS=9 # wider\nheight: 2\nup 3\nforward -2\n");
    Check("parse", Near(s.radius, 9.0f) && Near(s.height, 2.0f) && Near(s.up, 3.0f) &&
                       Near(s.forward, -2.0f));
    Check("off", !Parse("off\n").on && !Parse("off 1").on && Parse("off 0").on);
    const Settings bad = Parse("radius 900\nheight -1\nup nan\nforward 40\n");
    Check("clamped", Near(bad.radius, 20.0f) && Near(bad.height, 0.5f) && Near(bad.up, -15.0f) &&
                         Near(bad.forward, 15.0f));
}

void TestPlace() {
    Settings s;
    s.radius = 8.0f;
    s.height = 3.0f;
    s.up = 2.0f;
    s.forward = 1.0f;
    // His chest turned: forward +Y, left -X, up +Z.
    const float neck[3] = {10.0f, 20.0f, 145.0f};
    const float forward[3] = {0.0f, 1.0f, 0.0f};
    const float left[3] = {-1.0f, 0.0f, 0.0f};
    const float up[3] = {0.0f, 0.0f, 1.0f};
    float o[3], x[3], y[3], z[3];
    Check("placed", Place(s, neck, forward, left, up, o, x, y, z));
    Check("origin", Near(o[0], 10.0f) && Near(o[1], 21.0f) && Near(o[2], 147.0f), o[1]);
    Check("across", Near(x[1], 8.0f) && Near(y[0], -8.0f) && Near(x[0], 0.0f), x[1]);
    Check("flat", Near(z[2], 3.0f) && Near(z[0], 0.0f) && Near(z[1], 0.0f), z[2]);
    const float bad[3] = {0.0f, 0.0f, 0.0f};
    Check("no axes", !Place(s, neck, bad, left, up, o, x, y, z));
    const float nan[3] = {NAN, 0.0f, 0.0f};
    Check("no neck", !Place(s, nan, forward, left, up, o, x, y, z));
}

void TestShape() {
    namespace gm = tsv::gadgetmesh;
    std::vector<gm::Vertex> v;
    gm::Range r[gm::kShapes];
    gm::Build(&v, r);
    Check("cap built", r[gm::kCollarCap].count > 0 && r[gm::kCollarCap].count % 3 == 0);
    Check("cap seen", !gm::IsOccluder(gm::kCollarCap));
    Check("occluders", gm::IsOccluder(gm::kOccluderBall) && gm::IsOccluder(gm::kOccluderTube) &&
                           !gm::IsOccluder(gm::kGourd));
    float most = 0.0f, darkest = 1.0f;
    for (uint32_t i = r[gm::kCollarCap].first; i < r[gm::kCollarCap].first + r[gm::kCollarCap].count;
         ++i) {
        most = std::fmax(most, std::sqrt(v[i].p[0] * v[i].p[0] + v[i].p[1] * v[i].p[1] +
                                         v[i].p[2] * v[i].p[2]));
        darkest = std::fmin(darkest, v[i].c[0]);
    }
    Check("unit ball", Near(most, 1.0f, 1.0e-3f), most);
    Check("dark", darkest < 0.2f, darkest);
    // Seen from above (the eye 20 cm over it), its top faces the eye and shows.
    gm::Placed placed;
    placed.shape = gm::kCollarCap;
    placed.origin[2] = 145.0f;
    placed.x[0] = placed.y[1] = 7.5f;
    placed.z[2] = 3.0f;
    placed.x[1] = placed.x[2] = placed.y[0] = placed.y[2] = placed.z[0] = placed.z[1] = 0.0f;
    const float camera[16] = {0.5f, 0.0f, -0.866f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                              0.866f, 0.0f, 0.5f, 0.0f, -10.0f, 0.0f, 165.0f, 1.0f};
    gm::Instance shown;
    Check("projected", gm::Project(placed, camera, 1.4f, 1.4f, 1.0f, &shown));
    Check("opaque", Near(shown.tint[3], 1.0f), shown.tint[3]);
}

}  // namespace

int main() {
    TestSettings();
    TestPlace();
    TestShape();
    std::printf("collar_cap_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
