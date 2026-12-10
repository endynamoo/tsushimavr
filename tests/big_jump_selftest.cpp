// Offline checks for the big jump (src/game/BigJump.h): jump.txt, the launch and double jump
// arithmetic, the double jump's gate on A, the fall level's clamp, and the hook places' bytes.
//
//   build\bin\big_jump_selftest.exe

#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/BigJump.h"

using namespace tsv::bigjump;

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

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

void TestFile() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("file: no file is off", !s.on && !s.Changes() && bad == 0);
    s = Parse("on\n", true, &bad);
    Check("file: on is the shipped jump", s.on && Near(s.height, 2.5f) && s.dbl &&
                                              Near(s.doubleHeight, 1.0f) && !s.fallDamage &&
                                              s.Changes() && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file is on", s.on && Near(s.height, 2.5f) && bad == 0);
    s = Parse("off\n", true, &bad);
    Check("file: off", !s.on && !s.Changes() && bad == 0);
    s = Parse("height 3\r\ndouble off\ndouble_height 1.5\nfall_damage on # back\n", true, &bad);
    Check("file: the words", s.on && Near(s.height, 3.0f) && !s.dbl && Near(s.doubleHeight, 1.5f) &&
                                 s.fallDamage && bad == 0);
    s = Parse("height 50 double_height 0.01\n", true, &bad);
    Check("file: heights held", Near(s.height, kMostHeight) && Near(s.doubleHeight, kLeastHeight) &&
                                    bad == 0);
    s = Parse("height x double maybe fall_damage\njump\n", true, &bad);
    Check("file: words not understood are counted", s.on && Near(s.height, 2.5f) && s.dbl &&
                                                        !s.fallDamage && bad == 4);
    s = Parse("height 1 double off fall_damage on carry 0 boost 1\n", true, &bad);
    Check("file: the game's own, on", s.on && !s.Changes());
    Check("describe: off", Describe(Parse("", false, nullptr)).find("off") == 0);
    Check("describe: on", Describe(Parse("on", true, nullptr)).find("fall damage OFF") != std::string::npos);
}

void TestArithmetic() {
    // A ballistic flight: x2.5 the height is x sqrt(2.5) the launch.
    const float g = 2000.0f;
    const float vz = 600.0f;
    const float scaled = ScaleLaunch(vz, 2.5f);
    Check("launch: x sqrt(2.5)", Near(scaled, vz * std::sqrt(2.5f), 0.01f));
    Check("launch: x2.5 the apex", Near(Apex(scaled, g), 2.5f * Apex(vz, g), 0.1f));
    Check("launch: a downward or zero launch is left", ScaleLaunch(-100.0f, 2.5f) == -100.0f &&
                                                           ScaleLaunch(0.0f, 2.5f) == 0.0f);
    Check("launch: NaN left", std::isnan(ScaleLaunch(NAN, 2.5f)));
    Check("launch: x1 unchanged", Near(ScaleLaunch(vz, 1.0f), vz));
    Check("double: a game jump's speed", Near(DoubleSpeed(vz, 1.0f, 999.0f), vz));
    Check("double: x2 the height", Near(Apex(DoubleSpeed(vz, 2.0f, 0.0f), g), 2.0f * Apex(vz, g), 0.1f));
    Check("double: no launch seen: the fallback", Near(DoubleSpeed(0.0f, 1.0f, 640.0f), 640.0f) &&
                                                      Near(DoubleSpeed(NAN, 1.0f, 640.0f), 640.0f));
    Check("apex: none for a fall", Apex(-50.0f, g) == 0.0f && Apex(100.0f, 0.0f) == 0.0f);
}

void TestSpeed() {
    Settings s = Parse("on carry 0.5 boost 2\n", true, nullptr);
    Check("speed: words", Near(s.carry, 0.5f) && Near(s.boost, 2.0f));
    s = Parse("carry 3 boost 0.2 carry -1\n", true, nullptr);
    Check("speed: held to 0..1 and 1..3", Near(s.carry, 1.0f) && Near(s.boost, 1.0f));
    s = Parse("on", true, nullptr);
    Check("speed: shipped carry 1, boost 1.25", Near(s.carry, 1.0f) && Near(s.boost, 1.25f));
    // A run at 600 (the log's), the game's launch at 450: held at 600 x1.25.
    Check("hold: a running jump", Near(LaunchHold(600.0f, 450.0f, 1.0f, 1.25f), 750.0f));
    Check("hold: the launch faster than the ground", Near(LaunchHold(600.0f, 800.0f, 1.0f, 1.25f), 1000.0f));
    Check("hold: the arm sprint's stretch carried", Near(LaunchHold(900.0f, 450.0f, 1.0f, 1.25f), 1125.0f));
    Check("hold: a standing jump is the game's", LaunchHold(50.0f, 30.0f, 1.0f, 1.25f) == 0.0f);
    Check("hold: carry 0 is the game's", LaunchHold(600.0f, 450.0f, 0.0f, 1.25f) == 0.0f);
    Check("hold: capped", LaunchHold(5000.0f, 0.0f, 1.0f, 3.0f) == kMostSpeed);
    float v[2] = {300.0f, 400.0f};  // 500 cm/s
    float hold = 750.0f;
    Check("hold: bled-off speed put back along the way he flies",
          HoldSpeed(v, &hold) && Near(Horizontal(v), 750.0f, 0.1f) && Near(v[0] / v[1], 0.75f));
    float fast[2] = {800.0f, 0.0f};
    hold = 750.0f;
    Check("hold: faster than the hold: left", !HoldSpeed(fast, &hold) && fast[0] == 800.0f);
    float wall[2] = {100.0f, 0.0f};
    hold = 750.0f;
    Check("hold: a wall lowers the hold", !HoldSpeed(wall, &hold) && Near(hold, 100.0f) && wall[0] == 100.0f);
    Check("double: adds the boost again", Near(DoubleHold(700.0f, 750.0f, 1.25f), 937.5f));
    Check("double: standing still keeps the hold", DoubleHold(20.0f, 0.0f, 1.25f) == 0.0f);
    SpeedMeter m;
    for (int i = 0; i <= 60; ++i) m.Note(6.0f * i, 0.0f, i / 100.0, true);  // 600 cm/s
    Check("meter: the ground speed", Near(m.speed(), 600.0f, 5.0f));
    for (int i = 61; i <= 90; ++i) m.Note(6.0f * 60, 0.0f, i / 100.0, false);
    Check("meter: kept through the flight", Near(m.speed(), 600.0f, 5.0f));
}

void TestGate() {
    DoubleGate gate;
    GateIn in;
    in.allowed = true;
    in.inAir = false;
    in.jumpId = 0;
    in.sinceLaunch = 1.0f;  // well after the take-off, near the top (TestDoubleTiming: the timing)
    // The first press starts the game's jump: on the ground, it goes to the game.
    in.a = true;
    GateOut out = gate.Update(in);
    Check("gate: a press on the ground goes to the game", out.aToGame && !out.ask);
    in.a = false;
    gate.Update(in);
    // In the air in jump 1: the press is the double jump, kept from the game while held.
    in.inAir = true;
    in.jumpId = 1;
    gate.Update(in);  // the take-off, A up
    in.a = true;
    out = gate.Update(in);
    Check("gate: a press in the air asks the double jump", out.ask && !out.aToGame);
    out = gate.Update(in);
    Check("gate: held, still kept from the game, asked once", !out.ask && !out.aToGame);
    in.a = false;
    out = gate.Update(in);
    Check("gate: let go", !out.ask && !out.aToGame && !gate.taking());
    // A third press in the same jump: the game's (one double jump a jump).
    in.a = true;
    out = gate.Update(in);
    Check("gate: one double jump a jump", !out.ask && out.aToGame);
    in.a = false;
    gate.Update(in);
    // The next jump: again.
    in.jumpId = 2;
    gate.Update(in);
    in.a = true;
    out = gate.Update(in);
    Check("gate: a new jump, a new double jump", out.ask && !out.aToGame);
    in.a = false;
    gate.Update(in);
    // Not allowed (Mushin, a game move, off): the game's.
    in.jumpId = 3;
    in.allowed = false;
    in.a = true;
    out = gate.Update(in);
    Check("gate: not allowed: the game's", !out.ask && out.aToGame);
    in.a = false;
    gate.Update(in);
    // No jump seen yet (id 0): the game's.
    DoubleGate fresh;
    GateIn none;
    none.allowed = true;
    none.inAir = true;
    none.sinceLaunch = 1.0f;
    none.a = true;
    out = fresh.Update(none);
    Check("gate: no launch seen: the game's", !out.ask && out.aToGame);
    // Already held when the flight starts: no edge, no ask.
    DoubleGate held;
    GateIn h;
    h.allowed = true;
    h.a = true;
    held.Update(h);
    h.inAir = true;
    h.jumpId = 5;
    h.sinceLaunch = 1.0f;
    out = held.Update(h);
    Check("gate: the jump's own press held into the air asks nothing", !out.ask && out.aToGame);
}

// A table as the game's: 0 under 4 m, 1 to 8 m, 2 to 15 m, 3 (kills) above.
int Table(float drop) {
    if (drop >= 1500.0f) return 3;
    if (drop >= 800.0f) return 2;
    if (drop >= 400.0f) return 1;
    return 0;
}

// One that skips a level: 0, then 4 (kills) from 10 m.
int Skipping(float drop) { return drop >= 1000.0f ? 4 : 0; }

// The owner's bouts of 17:53 (the coordinator's read of the log): one frame of the gate at `t` s
// after the take-off of jump `id`, A as held, rising at `vz`.
GateOut At(DoubleGate& g, uint32_t id, float t, bool a, float vz) {
    GateIn in;
    in.allowed = true;
    in.inAir = true;
    in.jumpId = id;
    in.sinceLaunch = t;
    in.a = a;
    in.vz = vz;
    return g.Update(in);
}

void TestDoubleTiming() {
    // 17:53:37.570 take-off, a press 61 ms after (the jump's own press bounced): not yet; the
    // later presses get it.
    DoubleGate g;
    At(g, 7, 0.00f, true, 700.0f);   // the jump's own press, held into the air
    At(g, 7, 0.03f, false, 690.0f);  // a bounce
    GateOut o = At(g, 7, 0.061f, true, 660.0f);
    Check("timing: 61 ms after take-off: not yet, the game's (a ledge grab)",
          !o.ask && o.aToGame && o.notYet == NotYet::TooSoon);
    At(g, 7, 0.10f, false, 600.0f);
    o = At(g, 7, 0.224f, true, 150.0f);  // 37.794: a fresh press near the top
    Check("timing: the next press near the top gets it", o.ask && o.notYet == NotYet::None);
    // 17:53:17.534, a press 111 ms after: not yet; the one at 18.279 (0.745 s, falling) gets it.
    DoubleGate h;
    At(h, 9, 0.0f, false, 750.0f);
    o = At(h, 9, 0.111f, true, 560.0f);
    Check("timing: 111 ms after take-off: not yet", !o.ask && o.notYet == NotYet::TooSoon);
    At(h, 9, 0.2f, false, 400.0f);
    o = At(h, 9, 0.745f, true, -400.0f);
    Check("timing: falling at 0.745 s: the double jump", o.ask);
    // 17:53:21.158 take-off, the press at 21.664 (0.506 s), near the top (180 cm up): good.
    DoubleGate k;
    At(k, 11, 0.0f, true, 780.0f);
    At(k, 11, 0.2f, false, 400.0f);
    o = At(k, 11, 0.506f, true, 60.0f);
    Check("timing: near the top at 0.506 s: the double jump", o.ask);
    // Held from the take-off and never let go: no press, no ask.
    DoubleGate n;
    At(n, 12, 0.0f, true, 780.0f);
    o = At(n, 12, 0.5f, true, 50.0f);
    Check("timing: the jump's own press held: nothing", !o.ask);
    // A press when the take-off happens in the same frame (the id changes with A down).
    DoubleGate m;
    At(m, 13, 0.4f, false, -100.0f);
    o = At(m, 14, 0.4f, true, -100.0f);
    Check("timing: a press on a new take-off's frame is not let go", !o.ask && o.notYet == NotYet::NotLetGo);
    // Late but still rising fast: not yet, then near the top it counts.
    DoubleGate r;
    At(r, 15, 0.0f, false, 900.0f);
    o = At(r, 15, 0.25f, true, 400.0f);
    Check("timing: rising fast: not yet", !o.ask && o.notYet == NotYet::Rising);
    At(r, 15, 0.3f, false, 300.0f);
    o = At(r, 15, 0.4f, true, 200.0f);
    Check("timing: then near the top: yes", o.ask);
    Settings s = Parse("double_after 0.3 double_rise 100\n", true, nullptr);
    Check("timing: words", Near(s.doubleAfter, 0.3f) && Near(s.doubleRise, 100.0f));
}

void TestAim() {
    Check("aim: double_aim words", Parse("on", true, nullptr).aimGaze &&
                                       !Parse("double_aim flight", true, nullptr).aimGaze);
    float f[2];
    GazeForward(0.0f, f);
    Check("aim: heading 0 is +x (the root heading's frame)", Near(f[0], 1.0f) && Near(f[1], 0.0f));
    // The frame pinned (live 18:38, 73-74 deg off): a view whose forward row is the run's way
    // gives NativeSpine's GazeHeading atan2(-left.x, left.y) equal to the run's heading: no turn.
    {
        const float run[2] = {-300.0f, -520.0f};  // the run, any way round
        const float a = std::atan2(run[1], run[0]);
        const float forward[2] = {std::cos(a), std::sin(a)};
        const float left[2] = {-forward[1], forward[0]};  // up x forward
        const float gaze = std::atan2(-left[0], left[1]);
        Check("aim: gaze straight along the run: a 0 deg turn", AimTurn(run, gaze) < 1e-3f);
        float o[2];
        AimDirection(run, gaze, 1.0f, o);
        Check("aim: and the turn's end is the run's way", Near(o[0], forward[0]) && Near(o[1], forward[1]));
        Check("aim: 10 deg off is under the least turn", AimTurn(run, gaze + 0.1745f) < kAimLeast);
        Check("aim: 30 deg off turns", AimTurn(run, gaze - 0.5236f) > kAimLeast);
        Check("aim: standing has no turn", AimTurn(std::array<float, 2>{0.0f, 0.0f}.data(), gaze) == 0.0f);
    }
    const float from[2] = {0.0f, 600.0f};  // flying along +y
    float out[2];
    AimDirection(from, 0.0f, 0.0f, out);
    Check("aim: the start is the way he flew", Near(out[0], 0.0f) && Near(out[1], 1.0f));
    AimDirection(from, 0.0f, 1.0f, out);
    Check("aim: the end is the gaze", Near(out[0], 1.0f) && Near(out[1], 0.0f));
    AimDirection(from, 0.0f, 0.5f, out);
    Check("aim: half way, 45 degrees", Near(out[0], std::sqrt(0.5f)) && Near(out[1], std::sqrt(0.5f)));
    const float back[2] = {-600.0f, 0.0f};  // straight away from the gaze: turns, no zero
    AimDirection(back, 0.0f, 0.5f, out);
    Check("aim: turning round never passes through nothing", Near(Horizontal(out), 1.0f));
    const float still[2] = {0.0f, 0.0f};
    AimDirection(still, 3.14159265f / 2.0f, 0.2f, out);
    Check("aim: standing: the gaze at once", Near(out[0], 0.0f, 1e-3f) && Near(out[1], 1.0f));
}

void TestFallLevel() {
    Check("fall: a small drop as it is", SafeFallLevel(Table, 300.0f) == 0);
    Check("fall: a hard landing as it is", SafeFallLevel(Table, 1000.0f) == 2);
    Check("fall: a deadly drop held at the hardest landing", SafeFallLevel(Table, 5000.0f) == 2);
    Check("fall: just deadly held too", SafeFallLevel(Table, 1500.0f) == 2);
    Check("fall: a table with no level between: the one under", SafeFallLevel(Skipping, 3000.0f) == 0);
    Check("fall: NaN left", SafeFallLevel(Table, NAN) == 0);
    Check("fall: every drop deadly: left",
          SafeFallLevel([](float) { return 3; }, 100.0f) == 3);
}

void TestPlaces() {
    bool distinct = true;
    for (int i = 0; i < kPlaceCount; ++i) {
        for (int j = i + 1; j < kPlaceCount; ++j) {
            distinct = distinct && kPlaces[i].at != kPlaces[j].at && kPlaces[i].site != kPlaces[j].site;
        }
    }
    Check("places: five, distinct", kPlaceCount == 5 && distinct);
    // The mid hooks take at least 5 bytes from where they sit: each place's first bytes are its
    // whole instructions (no jump lands inside them; docs/JUMP.md).
    Check("places: the launch begins mov rax, [r14]", kPlaces[1].bytes[0] == 0x49 && kPlaces[1].bytes[2] == 0x06);
    Check("places: the flight is the call to +0xC1B450",
          kPlaces[2].bytes[0] == 0xE8 &&
              kPlaces[2].at + 5 + static_cast<int32_t>(kPlaces[2].bytes[1] | kPlaces[2].bytes[2] << 8 |
                                                     kPlaces[2].bytes[3] << 16 |
                                                     static_cast<uint32_t>(kPlaces[2].bytes[4]) << 24) ==
                  0xC1B450);
}

}  // namespace

int main() {
    TestFile();
    TestArithmetic();
    TestSpeed();
    TestGate();
    TestDoubleTiming();
    TestAim();
    TestFallLevel();
    TestPlaces();
    std::printf("big_jump_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
