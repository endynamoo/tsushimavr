// Offline checks for getting on the horse by walking or jumping to it (AutoMount.h): the file's
// words, the gate's curve after a dismount, the zone around the saddle, the speeds, and when RT
// is pressed. Run: build\bin\auto_mount_selftest.exe
#include <cmath>
#include <cstdio>

#include "game/AutoMount.h"

namespace {
int g_checks = 0;
int g_failed = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
bool Near(float a, float b, float e = 0.01f) {
    return std::fabs(a - b) <= e;
}

using namespace tsv::automount;

void Root(float out[16], float x, float y, float z) {
    for (int i = 0; i < 16; ++i) out[i] = 0.0f;
    out[0] = out[5] = out[10] = out[15] = 1.0f;
    out[12] = x;
    out[13] = y;
    out[14] = z;
}
void Ends(float out[2][3], float x, float y, float z, float headingDeg) {
    const float a = headingDeg * 3.14159265f / 180.0f;
    // The horse's left is its forward turned a quarter counter-clockwise.
    const float lx = -std::sin(a), ly = std::cos(a);
    out[0][0] = x + lx * kReinsApart * 0.5f;
    out[0][1] = y + ly * kReinsApart * 0.5f;
    out[0][2] = z;
    out[1][0] = x - lx * kReinsApart * 0.5f;
    out[1][1] = y - ly * kReinsApart * 0.5f;
    out[1][2] = z;
}

void TestLocate() {
    float root[16], ends[2][3];
    // The saddle's front 150 cm up, 60 cm to Jin's left; the horse faces +x like him.
    Root(root, 0.0f, 0.0f, 0.0f);
    Ends(ends, 0.0f, 60.0f, 150.0f, 0.0f);
    Place p = Locate(ends, root);
    Check("locate: beside the horse's right: 60 cm to its right, 150 under",
          p.known && Near(p.forward, 0.0f, 0.1f) && Near(p.left, -60.0f, 0.1f) &&
              Near(p.up, -150.0f, 0.1f));
    // Behind: the horse 100 cm ahead of him.
    Ends(ends, 100.0f, 0.0f, 150.0f, 0.0f);
    p = Locate(ends, root);
    Check("locate: behind the horse", p.known && Near(p.forward, -100.0f, 0.1f) &&
                                          Near(p.left, 0.0f, 0.1f));
    // The horse turned 90 degrees (facing +y), he is at its left side.
    Ends(ends, 50.0f, 0.0f, 150.0f, 90.0f);
    p = Locate(ends, root);
    Check("locate: a horse facing +y, Jin 50 cm to -x: its left side", p.known &&
                                                                         Near(p.left, 50.0f, 0.1f) &&
                                                                         Near(p.forward, 0.0f, 0.1f));
    // Jin turned: his root faces +y (rows forward (0,1,0), left (-1,0,0)), the same world.
    float turned[16];
    Root(turned, 0.0f, 0.0f, 0.0f);
    turned[0] = 0.0f; turned[1] = 1.0f;
    turned[4] = -1.0f; turned[5] = 0.0f;
    const Place q = Locate(ends, turned);
    Check("locate: his own heading does not change the place", q.known &&
                                                                 Near(q.left, p.left, 0.1f) &&
                                                                 Near(q.forward, p.forward, 0.1f) &&
                                                                 Near(q.up, p.up, 0.1f));
    float bad[2][3] = {{0, 0, 150}, {0, 60, 150}};
    Check("locate: ends 60 cm apart are not reins", !Locate(bad, root).known);
    float nan[2][3] = {{NAN, 0, 0}, {0, 25.1f, 0}};
    Check("locate: NAN not known", !Locate(nan, root).known);
}

void TestReach() {
    Place p;
    p.known = true;
    p.up = -150.0f;
    p.left = -60.0f;
    Check("reach: 60 cm to the side in a 90 cm zone: inside", Near(Reach(p, 90.0f), 60.0f / 90.0f));
    p.left = -100.0f;
    Check("reach: 100 cm to the side: outside", Reach(p, 90.0f) > 1.0f);
    p.left = 0.0f;
    p.forward = -100.0f;
    Check("reach: 100 cm behind (over the hindquarters): inside", Reach(p, 90.0f) <= 1.0f);
    p.forward = -120.0f;
    Check("reach: 120 cm behind a 90 cm zone: outside (1.2 of it behind)", Reach(p, 90.0f) > 1.0f);
    p.forward = 120.0f;
    Check("reach: 120 cm ahead of the saddle (at the head): outside", Reach(p, 90.0f) > 1.0f);
    p.forward = 50.0f;
    Check("reach: 50 cm ahead: inside", Reach(p, 90.0f) <= 1.0f);
    p.forward = 0.0f;
    p.left = -45.0f;
    Check("reach: linear in the range (the gate's smaller zone is reach <= its scale)",
          Near(Reach(p, 90.0f * 0.6f), Reach(p, 90.0f) / 0.6f));
    p.left = 0.0f;
    p.up = 100.0f;
    Check("reach: a meter over the saddle (falling onto it): inside", Reach(p, 90.0f) <= 1.0f);
    p.up = kAbove + 1.0f;
    Check("reach: too high over it: outside", !(Reach(p, 90.0f) <= 1.0f));
    p.up = -kBelow - 1.0f;
    Check("reach: too far under it (below a ledge): outside", !(Reach(p, 90.0f) <= 1.0f));
    Place unknown;
    Check("reach: not known: outside", !(Reach(unknown, 90.0f) <= 1.0f));
    p.up = -150.0f;
    Check("reach: a zero range: outside", !(Reach(p, 0.0f) <= 1.0f));
}

void TestApproach() {
    const float saddle[3] = {0.0f, 60.0f, 150.0f};  // to his left
    const float toward[3] = {0.0f, 100.0f, 0.0f};
    const float away[3] = {0.0f, -80.0f, 0.0f};
    const float across[3] = {100.0f, 0.0f, 0.0f};
    Check("approach: walking to it", Near(Approach(toward, saddle), 100.0f));
    Check("approach: walking away", Near(Approach(away, saddle), -80.0f));
    Check("approach: walking past", Near(Approach(across, saddle), 0.0f));
    const float over[3] = {0.0f, 0.0f, 150.0f};
    Check("approach: over the saddle: 0", Approach(toward, over) == 0.0f);
}

void TestVelocity() {
    Velocity v;
    const float a[3] = {0, 0, 0};
    Check("velocity: first sample unknown", !v.Update(1.0, a));
    const float b[3] = {10, 0, 0};
    Check("velocity: too soon skipped", !v.Update(1.01, b));
    Check("velocity: 100 cm/s", v.Update(1.1, b) && Near(v.value()[0], 100.0f, 0.5f));
    const float c[3] = {20, 0, 0};
    v.Update(1.2, c);
    Check("velocity: steady 100 cm/s", Near(v.speed(), 100.0f, 0.5f));
    const float d[3] = {20, 0, 0};
    v.Update(1.3, d);
    Check("velocity: stopping slows it, smoothed", v.value()[0] < 100.0f && v.value()[0] > 0.0f);
    Check("velocity: a gap starts again", !v.Update(3.0, d) && !v.known());
}

void TestFacing() {
    const float ahead[3] = {100.0f, 0.0f, 50.0f};
    Check("facing: the saddle straight ahead: cos 1", Near(FacingCos(ahead), 1.0f));
    const float side[3] = {0.0f, 80.0f, 50.0f};
    Check("facing: the saddle to his left: cos 0", Near(FacingCos(side), 0.0f));
    const float behind[3] = {-50.0f, 0.0f, 0.0f};
    Check("facing: behind him: cos -1", Near(FacingCos(behind), -1.0f));
    const float over[3] = {0.5f, 0.0f, 100.0f};
    Check("facing: right over him: not known", std::isnan(FacingCos(over)));
}

// Where he was in the 2026-12-08 logs, against the new 150 cm zone (the old 90 cm one missed them).
void TestLoggedPlaces() {
    Place p;
    p.known = true;
    p.forward = -139.0f;
    p.left = -12.0f;
    p.up = -186.0f;
    Check("logs 13:44:28: 139 behind, 12 beside: outside 90, inside 150",
          Reach(p, 90.0f) > 1.0f && Reach(p, 150.0f) <= 1.0f);
    p.forward = -72.0f;
    p.left = -170.0f;
    p.up = -203.0f;
    Check("logs 14:11:21: 170 beside (the player's RT got on): outside 150 still",
          Reach(p, 150.0f) > 1.0f && Reach(p, 150.0f) < 1.25f);
    p.forward = 10.0f;
    p.left = -89.0f;
    p.up = -189.0f;
    Check("logs 13:44:34: 10 ahead, 89 beside (the one auto mount): well inside 150",
          Reach(p, 150.0f) <= 0.7f);
    p.forward = 99.0f;
    p.left = -109.0f;
    p.up = -192.0f;
    Check("logs 14:11:21: 99 ahead, 109 beside (at the head): just outside",
          Reach(p, 150.0f) > 1.0f && Reach(p, 150.0f) < 1.25f);
    p.forward = 0.0f;
    p.left = -60.0f;
    p.up = -240.0f;
    Check("standing a little downhill (240 under the saddle): inside", Reach(p, 150.0f) <= 1.0f);
}

}  // namespace

int main() {
    TestLocate();
    TestReach();
    TestApproach();
    TestVelocity();
    TestFacing();
    TestLoggedPlaces();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
