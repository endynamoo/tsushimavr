// Offline checks for the big jump (src/game/BigJump.h): jump.txt, the launch and double jump
// arithmetic, the double jump's gate on A, the fall level's clamp, and the hook places' bytes.
//
//   build\bin\big_jump_selftest.exe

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
    s = Parse("height 1 double off fall_damage on\n", true, &bad);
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

void TestGate() {
    DoubleGate gate;
    GateIn in;
    in.allowed = true;
    in.inAir = false;
    in.jumpId = 0;
    // The first press starts the game's jump: on the ground, it goes to the game.
    in.a = true;
    GateOut out = gate.Update(in);
    Check("gate: a press on the ground goes to the game", out.aToGame && !out.ask);
    in.a = false;
    gate.Update(in);
    // In the air in jump 1: the press is the double jump, kept from the game while held.
    in.inAir = true;
    in.jumpId = 1;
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
    TestGate();
    TestFallLevel();
    TestPlaces();
    std::printf("big_jump_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
