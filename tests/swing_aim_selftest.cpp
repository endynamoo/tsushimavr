// Offline checks for SwingAim.h: which way a swing goes, seen from Jin.
#include <cstdio>

#include "game/SwingAim.h"

using namespace tsv::swingaim;

namespace {
int g_failed = 0;

void Expect(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    g_failed += ok ? 0 : 1;
}

Aim Swing(float dx, float dy, float dz, const float forward[2], bool twoHands = false,
          float speed = 1000.0f, bool thrust = false) {
    const float from[3] = {100.0f, 200.0f, 150.0f};
    const float to[3] = {from[0] + dx, from[1] + dy, from[2] + dz};
    return Classify(from, to, forward, twoHands, speed, thrust);
}
}  // namespace

int main() {
    const float north[2] = {0.0f, 1.0f};  // Jin faces +y; his right is +x
    Expect(Swing(60, 0, 0, north).way == Way::ToRight, "facing north, east is to his right");
    Expect(Swing(-60, 0, 0, north).way == Way::ToLeft, "west is to his left");
    Expect(Swing(0, 0, -60, north).way == Way::Down, "a drop is overhead");
    Expect(Swing(0, 0, 60, north).way == Way::Up, "a rise is rising");
    Expect(Swing(-40, 0, -40, north).way == Way::DownLeft, "a diagonal down and left");
    Expect(Swing(40, 0, 40, north).way == Way::UpRight, "a diagonal up and right");
    Expect(Swing(5, 60, 2, north).way == Way::Thrust, "straight ahead is a thrust");
    Expect(Swing(30, 25, 0, north).way == Way::ToRight, "a cut with some reach is still a cut");
    Expect(Swing(5, 5, 0, north).way == Way::None, "too short to tell");
    Expect(Swing(60, 0, 0, north, false, 900.0f, true).way == Way::Thrust,
           "the swing tracker's thrust wins");

    const float east[2] = {2.0f, 0.0f};  // not unit; Jin faces +x, his right is -y
    Expect(Swing(0, -60, 0, east).way == Way::ToRight, "facing east, south is to his right");
    Expect(Swing(0, 60, 0, east).way == Way::ToLeft, "facing east, north is to his left");

    Expect(Swing(60, 0, 0, north, true, 2600.0f).heavy, "fast with both hands is heavy");
    Expect(!Swing(60, 0, 0, north, false, 4000.0f).heavy, "one hand is never heavy");
    Expect(!Swing(60, 0, 0, north, true, 1500.0f).heavy, "slow with both hands is light");

    const float none[2] = {0.0f, 0.0f};
    Expect(Swing(60, 0, 0, none).way == Way::None, "no facing, no way");

    std::printf("%s\n", g_failed ? "SOME FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
