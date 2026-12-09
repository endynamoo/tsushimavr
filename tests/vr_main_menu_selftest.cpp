// Offline checks for the VR main menu (docs/VR-MAIN-MENU.md): the realm's constants and its CPU
// colour (render/MenuRealm.h).
//
//   build/bin/vr_main_menu_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/MenuRealm.h"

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

bool Near(float a, float b, float eps = 1.0e-4f) { return std::fabs(a - b) <= eps; }

// --- The realm ----------------------------------------------------------------------------

namespace mr = tsv::menurealm;

mr::Constants Eye(const float q[4], float floorY = -1.6f) {
    const float at[3] = {0.0f, 0.0f, 0.0f};
    mr::Anchor anchor;  // at the origin, facing -Z
    return mr::Pack(at, q, -1.0f, 1.0f, 1.0f, -1.0f, floorY, anchor, 3.0f, 1.0f);
}

float Light(const mr::cpu::Rgb& c) { return c.r + c.g + c.b; }

void TestRealmPack() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const mr::Constants c = Eye(identity);
    Check("realm: identity: right is +X", Near(c.right[0], 1.0f) && Near(c.right[1], 0.0f) && Near(c.right[2], 0.0f));
    Check("realm: identity: up is +Y", Near(c.up[1], 1.0f));
    Check("realm: identity: back is +Z", Near(c.back[2], 1.0f));
    Check("realm: the pillar 25 m ahead (-Z)", Near(c.pillarX, 0.0f) && Near(c.pillarZ, -mr::kPillarAhead));
    // A quarter turn left (about +Y): forward becomes -X, back +X.
    const float s = std::sqrt(0.5f);
    const float left[4] = {0.0f, s, 0.0f, s};
    const mr::Constants l = Eye(left);
    Check("realm: turned left: back is +X", Near(l.back[0], 1.0f, 1e-3f) && Near(l.back[2], 0.0f, 1e-3f));
    Check("realm: turned left: right is -Z", Near(l.right[2], -1.0f, 1e-3f));
    // A quaternion not of unit length is normalised.
    const float big[4] = {0.0f, 0.0f, 0.0f, 3.0f};
    Check("realm: the orientation is normalised", Near(Eye(big).back[2], 1.0f));
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("realm: no orientation: straight ahead", Near(Eye(zero).back[2], 1.0f));
    Check("realm: the constants are the shader's 24 floats", sizeof(mr::Constants) == 24 * sizeof(float));
}

void TestRealmDirection() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const mr::Constants c = Eye(identity);
    float d[3];
    mr::cpu::Direction(c, 0.5f, 0.5f, d);
    Check("realm: the middle pixel looks ahead (-Z)", Near(d[2], -1.0f) && Near(d[0], 0.0f) && Near(d[1], 0.0f));
    mr::cpu::Direction(c, 0.5f, 0.0f, d);
    Check("realm: the top row looks up", d[1] > 0.6f);
    mr::cpu::Direction(c, 0.0f, 0.5f, d);
    Check("realm: the left column looks left", d[0] < -0.6f);
}

void TestRealmColours() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    // Looking up (pitch +80 degrees about X): the sky overhead is near black.
    const float a = 80.0f * 3.14159265f / 180.0f;
    const float upQ[4] = {std::sin(a / 2.0f), 0.0f, 0.0f, std::cos(a / 2.0f)};
    const mr::cpu::Rgb sky = mr::cpu::Shade(Eye(upQ), 0.5f, 0.5f);
    Check("realm: overhead is dark", Light(sky) < 0.05f);
    // Straight ahead at the horizon: the pillar is there, bright red.
    const mr::cpu::Rgb ahead = mr::cpu::Shade(Eye(identity), 0.5f, 0.5f);
    Check("realm: the pillar ahead is bright", ahead.r > 0.5f);
    Check("realm: the pillar is red", ahead.r > 3.0f * ahead.g && ahead.r > 3.0f * ahead.b);
    // Behind (turned round): the horizon haze, no pillar.
    const float backQ[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    const mr::cpu::Rgb behind = mr::cpu::Shade(Eye(backQ), 0.5f, 0.5f);
    Check("realm: behind is dimmer than the pillar", Light(behind) < Light(ahead));
    // Looking down (pitch -60): the ground, dark red.
    const float b = -60.0f * 3.14159265f / 180.0f;
    const float downQ[4] = {std::sin(b / 2.0f), 0.0f, 0.0f, std::cos(b / 2.0f)};
    const mr::cpu::Rgb ground = mr::cpu::Shade(Eye(downQ), 0.5f, 0.5f);
    Check("realm: the ground is reddish", ground.r >= ground.g && ground.r >= ground.b);
    Check("realm: the ground is not bright", Light(ground) < 1.0f);
    // Every pixel of a coarse grid, from a few headings: finite, never negative.
    bool finite = true;
    int flakes = 0;
    const float turns[3][4] = {{0, 0, 0, 1}, {0, 1, 0, 0}, {std::sin(a / 2.0f), 0, 0, std::cos(a / 2.0f)}};
    for (const auto& q : turns) {
        const mr::Constants c = Eye(q);
        for (int y = 0; y <= 40; ++y) {
            for (int x = 0; x <= 40; ++x) {
                const mr::cpu::Rgb p = mr::cpu::Shade(c, x / 40.0f, y / 40.0f);
                finite = finite && std::isfinite(p.r) && std::isfinite(p.g) && std::isfinite(p.b) && p.r >= 0.0f &&
                         p.g >= 0.0f && p.b >= 0.0f;
                if (p.r > 0.3f && p.r < 0.9f && p.g > 0.05f) ++flakes;
            }
        }
    }
    Check("realm: every pixel finite and not negative", finite);
    Check("realm: some paper flakes are seen", flakes > 0);
    // The eye under the floor (a bad floor): no ground, no fault.
    const mr::cpu::Rgb under = mr::cpu::Shade(Eye(downQ, 0.5f), 0.5f, 0.5f);
    Check("realm: an eye under the floor is still finite", std::isfinite(Light(under)));
}

}  // namespace

int main() {
    TestRealmPack();
    TestRealmDirection();
    TestRealmColours();
    std::printf("vr_main_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
