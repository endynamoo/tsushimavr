// Offline checks for the punch assist (src/game/PunchAssist.h): the closure's tiers and shares,
// the magnet's volume, its pick (near, heading toward him, in reach), the ray through him, the
// peak velocity, "in reach in front", and hand_to_hand.txt's words for them (Unarmed.h).
//
//   build\bin\punch_assist_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/PunchAssist.h"
#include "game/Unarmed.h"

namespace pa = tsv::punchassist;

namespace {

int g_checks = 0;
int g_failed = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

bool Near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

void TestTiers() {
    const pa::Settings s;
    Check("tier: none, one, both", pa::Tier(false, false) == 0 && pa::Tier(true, false) == 1 &&
                                       pa::Tier(false, true) == 1 && pa::Tier(true, true) == 2);
    Check("tier: only both is the critical", pa::Critical(2) && !pa::Critical(1) && !pa::Critical(0));
    Check("tier: 1/3, 2/3, whole", Near(pa::Share(s, 0), 1.0f / 3.0f) &&
                                       Near(pa::Share(s, 1), 2.0f / 3.0f) && Near(pa::Share(s, 2), 1.0f));
}

void TestRadius() {
    pa::Settings s;
    Check("radius: three times its first volume by default (the owner: \"like 300%\")",
          Near(s.assist, 3.0f) && Near(pa::Radius(s, 1100.0f), 3.0f * (pa::kBaseRadius + pa::kSpeedRadius)));
    s.assist = 9.0f;
    Check("radius: at most kMostAssist times", Near(pa::Radius(s, 1100.0f),
                                                    pa::kMostAssist * (pa::kBaseRadius + pa::kSpeedRadius)));
    s.assist = 1.0f;
    Check("radius: grows with speed", pa::Radius(s, 300.0f) < pa::Radius(s, 1100.0f) &&
                                          Near(pa::Radius(s, 1100.0f), pa::kBaseRadius + pa::kSpeedRadius) &&
                                          Near(pa::Radius(s, 5000.0f), pa::Radius(s, 1100.0f)));
    s.assist = 0.0f;
    Check("radius: assist 0 is none", pa::Radius(s, 1100.0f) == 0.0f);
    s.assist = 0.5f;
    Check("radius: half the assist, half the volume",
          Near(pa::Radius(s, 1100.0f), 0.5f * (pa::kBaseRadius + pa::kSpeedRadius)));
}

void TestChoose() {
    pa::Settings s;
    s.assist = 1.0f;  // the first volume: these distances were set for it
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    const float feet[3] = {90.0f, 0.0f, 0.0f};
    pa::Body bodies[2] = {pa::BodyAt(0xA, feet, nullptr), {}};
    const float fist[3] = {65.0f, 0.0f, 130.0f};  // 25 cm short of his chest
    const float toward[3] = {1.0f, 0.0f, 0.0f};
    const float away[3] = {-1.0f, 0.0f, 0.0f};
    pa::Pick p = pa::Choose(s, fist, toward, jin, 900.0f, bodies, 1);
    Check("choose: a fast punch 25 cm short lands", p.index == 0 && Near(p.gap, 25.0f, 0.1f) &&
                                                        Near(p.point[0], 90.0f) && Near(p.point[2], 130.0f));
    Check("choose: a slow one is not drawn in", pa::Choose(s, fist, toward, jin, 200.0f, bodies, 1).index < 0);
    Check("choose: pulled back away from him, no",
          pa::Choose(s, fist, away, jin, 900.0f, bodies, 1).index < 0);
    const float far[3] = {20.0f, 0.0f, 130.0f};  // 70 cm short
    Check("choose: too far from his body, no", pa::Choose(s, far, toward, jin, 1100.0f, bodies, 1).index < 0);
    const float high[3] = {75.0f, 0.0f, 175.0f};  // over his head: the line's top is 165
    p = pa::Choose(s, high, toward, jin, 1100.0f, bodies, 1);
    Check("choose: the head is the line's top", p.index == 0 && Near(p.point[2], pa::kHeadUp));
    const float neck[3] = {90.0f, 0.0f, 150.0f};
    bodies[1] = pa::BodyAt(0xB, feet, neck);
    bodies[1].feet[0] = 80.0f;
    bodies[1].top[0] = 80.0f;
    p = pa::Choose(s, fist, toward, jin, 900.0f, bodies, 2);
    Check("choose: the nearest of two", p.index == 1 && Near(p.gap, 15.0f, 0.1f));
    const float farJin[3] = {-200.0f, 0.0f, 0.0f};
    Check("choose: out of assist_reach of Jin, no",
          pa::Choose(s, fist, toward, farJin, 900.0f, bodies, 2).index < 0);
    const float on[3] = {90.0f, 0.0f, 130.0f};
    Check("choose: on him, any heading", pa::Choose(s, on, away, jin, 900.0f, bodies, 1).index == 0);
    const pa::Settings strong;  // the default: three times the volume
    Check("choose: three times the magnet, a fast punch 70 cm short lands",
          pa::Choose(strong, far, toward, jin, 1100.0f, bodies, 1).index == 0);
}

void TestRayAndSpeed() {
    const float fist[3] = {60.0f, 0.0f, 130.0f};
    const float point[3] = {90.0f, 0.0f, 130.0f};
    const float way[3] = {0.0f, 1.0f, 0.0f};
    float from[3], to[3];
    Check("ray: through him", pa::RayThrough(fist, point, way, 30.0f, from, to) && Near(from[0], 50.0f) &&
                                  Near(to[0], 120.0f) && Near(to[2], 130.0f));
    Check("ray: on his line, along the punch",
          pa::RayThrough(point, point, way, 30.0f, from, to) && Near(to[1], 30.0f));
    const float none[3] = {};
    Check("ray: no way at all", !pa::RayThrough(point, point, none, 30.0f, from, to));
    float v[3] = {100.0f, 0.0f, 0.0f}, out[3];
    pa::PeakVelocity(v, 800.0f, out);
    Check("peak: the punch's way at its peak", Near(out[0], 800.0f) && Near(out[1], 0.0f));
    pa::PeakVelocity(v, 50.0f, out);
    Check("peak: never slower than it was", Near(out[0], 100.0f));
}

void TestInFront() {
    const pa::Settings s;
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    const float forward[3] = {1.0f, 0.0f, 0.0f};
    const float ahead[3] = {100.0f, 20.0f, 0.0f};
    const float behind[3] = {-100.0f, 0.0f, 0.0f};
    const float far[3] = {300.0f, 0.0f, 0.0f};
    pa::Body b[3] = {pa::BodyAt(1, behind, nullptr), pa::BodyAt(2, far, nullptr),
                     pa::BodyAt(3, ahead, nullptr)};
    Check("front: one ahead in reach", pa::InReachInFront(s, jin, forward, b, 3));
    Check("front: behind or too far is not", !pa::InReachInFront(s, jin, forward, b, 2));
    Check("front: nobody", !pa::InReachInFront(s, jin, forward, nullptr, 0));
}

void TestWords() {
    const tsv::unarmed::Config plain = tsv::unarmed::Parse(true, "");
    Check("words: the defaults", Near(plain.assist.assist, 3.0f) && Near(plain.assist.reach, 130.0f) &&
                                     Near(plain.assist.speed, 300.0f) &&
                                     Near(plain.assist.none, 1.0f / 3.0f) && Near(plain.assist.one, 2.0f / 3.0f));
    const tsv::unarmed::Config c = tsv::unarmed::Parse(
        true, "assist 0.5\nassist_reach 1.6\nassist_speed 450\nopen_hand 0.25 0.5\n");
    Check("words: assist, assist_reach (m), assist_speed",
          Near(c.assist.assist, 0.5f) && Near(c.assist.reach, 160.0f) && Near(c.assist.speed, 450.0f));
    Check("words: open_hand", Near(c.assist.none, 0.25f) && Near(c.assist.one, 0.5f));
    const tsv::unarmed::Config one = tsv::unarmed::Parse(true, "open_hand 0.1");
    Check("words: one open_hand keeps the second", Near(one.assist.none, 0.1f) &&
                                                       Near(one.assist.one, 2.0f / 3.0f));
    const tsv::unarmed::Config three = tsv::unarmed::Parse(true, "assist 3");
    Check("words: assist up to 4", Near(three.assist.assist, 3.0f));
    const tsv::unarmed::Config bad = tsv::unarmed::Parse(true, "assist 5 assist_reach 9 open_hand -1");
    Check("words: out of range is ignored", Near(bad.assist.assist, 3.0f) &&
                                                Near(bad.assist.reach, 130.0f) &&
                                                Near(bad.assist.none, 1.0f / 3.0f));
    tsv::unarmed::PunchSwing swing;
    swing.Update(400.0f, plain);
    swing.Update(900.0f, plain);
    swing.Update(300.0f, plain);
    Check("swing: its peak is kept through the punch", Near(swing.peak(), 900.0f) && swing.hits() == 0);
    swing.Hit(7);
    Check("swing: a hit counted", swing.hits() == 1);
    swing.Update(0.0f, plain);
    Check("swing: a new punch starts from nothing", swing.peak() == 0.0f && swing.hits() == 0);
}

}  // namespace

int main() {
    TestTiers();
    TestRadius();
    TestChoose();
    TestRayAndSpeed();
    TestInFront();
    TestWords();
    std::printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    return g_failed == 0 ? 0 : 1;
}
