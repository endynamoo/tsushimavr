// Offline checks for the arrow's aim help (src/game/ArrowAssist.h): who it helps toward, how far
// it turns, and that the pitch is the player's.
//   build\bin\arrow_assist_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/ArrowAssist.h"

using namespace tsv;
namespace aa = tsv::arrowassist;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// An enemy `m` metres away, `deg` degrees to the left of +X, standing on the ground (the
// arrow's start is 150 cm up, his chest 130 up).
void Enemy(float m, float deg, float out[3]) {
    out[0] = m * 100.0f * std::cos(deg * aa::kDegree);
    out[1] = m * 100.0f * std::sin(deg * aa::kDegree);
    out[2] = 0.0f;
}

void TestHelp() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    float places[3][3];
    Enemy(20.0f, 3.0f, places[0]);
    Enemy(20.0f, -20.0f, places[1]);
    Enemy(1.0f, 0.0f, places[2]);  // point blank
    float dir[3] = {1.0f, 0.0f, 0.0f};
    aa::Pick p = aa::Assist(from, dir, places, 3);
    Check("help: the one near the line", p.index == 0 && Near(p.offDeg, 3.0f, 0.2f));
    Check("help: turned onto him (3 deg, under the most)",
          Near(std::atan2(dir[1], dir[0]) / aa::kDegree, 3.0f, 0.2f));
    Check("help: the pitch kept", Near(dir[2], 0.0f, 1e-5f));
    Check("help: still unit", Near(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2], 1.0f, 1e-4f));

    // 7.5 deg off: within the cone (8.6), turned only the most (5.7).
    Enemy(20.0f, -7.5f, places[0]);
    float d2[3] = {1.0f, 0.0f, 0.0f};
    p = aa::Assist(from, d2, places, 1);
    Check("most: 5.7 deg of 7.5", p.index == 0 && Near(p.turnDeg, -aa::kMostTurnDeg, 1e-3f));

    // Outside the cone: nothing.
    Enemy(20.0f, 10.0f, places[0]);
    float d3[3] = {1.0f, 0.0f, 0.0f};
    p = aa::Assist(from, d3, places, 1);
    Check("cone: 10 deg off is left alone", p.index < 0 && d3[0] == 1.0f && d3[1] == 0.0f);

    // Aimed high for the drop: the pitch stays, the heading is helped.
    Enemy(35.0f, 2.0f, places[0]);
    const float up = 8.0f * aa::kDegree;
    float d4[3] = {std::cos(up), 0.0f, std::sin(up)};
    p = aa::Assist(from, d4, places, 1);
    Check("drop: helped across", p.index == 0 && Near(p.turnDeg, 2.0f, 0.2f));
    Check("drop: still aimed high", Near(std::asin(d4[2]) / aa::kDegree, 8.0f, 1e-3f));

    // Aimed into the sky over him: no help.
    const float sky = 40.0f * aa::kDegree;
    float d5[3] = {std::cos(sky), 0.0f, std::sin(sky)};
    p = aa::Assist(from, d5, places, 1);
    Check("sky: not a shot at him", p.index < 0);

    // Too far, and behind.
    Enemy(60.0f, 0.0f, places[0]);
    Enemy(20.0f, 180.0f, places[1]);
    float d6[3] = {1.0f, 0.0f, 0.0f};
    Check("far and behind: nothing", aa::Assist(from, d6, places, 2).index < 0);

    // Two near the line: the nearer to it.
    Enemy(25.0f, 4.0f, places[0]);
    Enemy(15.0f, -1.5f, places[1]);
    float d7[3] = {1.0f, 0.0f, 0.0f};
    Check("two: the nearer the line", aa::Assist(from, d7, places, 2).index == 1);

    // Straight down: no heading.
    float d8[3] = {0.0f, 0.0f, -1.0f};
    Check("down: nothing", aa::Assist(from, d8, places, 2).index < 0);
}

}  // namespace

int main() {
    TestHelp();
    std::printf("arrow_assist_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
