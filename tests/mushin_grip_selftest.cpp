// Offline checks for Mushin's footing in the focus (src/game/MushinGrip.h; the owner,
// 2026-12-07: "very ice skatey ... more friction ... ramping the momentum and clamping it"): the
// grip on the walk/run's acceleration limit, the sharper turn, the quick stop once the stick is
// let go, the top speed, a whole run with the momentum under it, and mushin.txt's words.
//
//   build\bin\mushin_grip_selftest.exe

#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/Mushin.h"
#include "game/MushinGrip.h"
#include "game/MushinLayers.h"

using namespace tsv::mushingrip;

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

bool Near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) < tolerance; }

void TestGrip() {
    Check("grip: x3 of the game's 2250", Near(GripAccel(2250.0f, 3.0f), 6750.0f));
    Check("grip: 1 leaves the game's", GripAccel(2250.0f, 1.0f) == 2250.0f);
    Check("grip: held to kGripMost", Near(GripAccel(2250.0f, 50.0f), 2250.0f * kGripMost));
    Check("grip: never over kAccelMost", GripAccel(20000.0f, 8.0f) == kAccelMost);
    Check("grip: a value not sane is left", GripAccel(NAN, 3.0f) != GripAccel(NAN, 3.0f) &&
                                                GripAccel(-5.0f, 3.0f) == -5.0f &&
                                                GripAccel(1.0e6f, 3.0f) == 1.0e6f);
    Check("grip: a grip not sane leaves it", GripAccel(2250.0f, NAN) == 2250.0f &&
                                                 GripAccel(2250.0f, 0.5f) == 2250.0f);
}

void TestTurn() {
    // 90 images a second at x0.1: the game's dt 1.1 ms, his clock's 11 ms.
    Check("turn: x2 on his clock", Near(TurnDt(0.011f, 0.0011f, 2.0f), 0.022f, 1e-6f));
    Check("turn: held to kTurnDtMost", TurnDt(0.04f, 0.004f, 4.0f) == kTurnDtMost);
    Check("turn: never shorter than his clock's",
          TurnDt(0.08f, 0.008f, 2.0f) == 0.08f);
    Check("turn: outside the focus the game's is left", TurnDt(0.011f, 0.011f, 2.0f) == 0.011f);
    Check("turn: 1 leaves his clock's", TurnDt(0.011f, 0.0011f, 1.0f) == 0.011f);
    Check("turn: held to kTurnMost", Near(TurnDt(0.002f, 0.0002f, 9.0f), 0.002f * kTurnMost, 1e-6f));
    Check("turn: not sane is left", TurnDt(0.011f, 0.0011f, NAN) == 0.011f);
}

// The game's step at `speed` cm/s for `seconds`, the stick at `stick`; returns the distance made.
float Run(Brake* b, float speed, float seconds, float stick, bool footing = true,
          const Tuning& t = Tuning()) {
    const float dt = 1.0f / 90.0f;
    float made = 0.0f;
    for (float time = 0.0f; time < seconds; time += dt) {
        float step[2] = {speed * dt, 0.0f};
        Step(b, step, dt, stick, footing, t);
        made += std::sqrt(step[0] * step[0] + step[1] * step[1]);
    }
    return made;
}

void TestStop() {
    {
        Brake b;
        const float ran = Run(&b, 600.0f, 1.0f, 1.0f);
        Check("stop: the stick held, nothing braked", Near(ran, 600.0f, 8.0f) && b.braked() == 0);
        // The game slides him on at 600 cm/s for 0.6 s after the stick is let go (its stop clip
        // and the old acceleration lag): about 360 cm. Braked: under 60.
        const float slid = Run(&b, 600.0f, 0.6f, 0.0f);
        std::printf("  stop: slid %.1f cm after the stick was let go (the game's: 360)\n", slid);
        Check("stop: within 60 cm of a 600 cm/s run", slid < 60.0f && slid > 20.0f);
        Check("stop: one stop", b.stops() == 1);
        float step[2] = {600.0f / 90.0f, 0.0f};
        const StepDone d = Step(&b, step, 1.0f / 90.0f, 1.0f, true, Tuning());
        Check("stop: pushed again, at once the game's", d.weight == 1.0f && !b.braking());
    }
    {
        Brake b;
        float last = 1.0f;
        bool falls = true;
        Run(&b, 600.0f, 0.5f, 1.0f);
        for (int i = 0; i < 30; ++i) {
            const float w = b.Update(0.0f, 600.0f, 1.0f / 90.0f, kStopDefault, true);
            falls = falls && w <= last && w > 0.0f;
            last = w;
        }
        Check("stop: the weight eases down, never a jump to 0", falls && last < 0.05f);
    }
    {
        Brake b;
        const float made = Run(&b, 300.0f, 1.0f, 0.0f);
        Check("stop: never from standing (the stick never pushed)", Near(made, 300.0f, 6.0f));
    }
    {
        Brake b;
        Run(&b, 600.0f, 0.5f, 1.0f);
        const float dodge = Run(&b, 700.0f, 0.3f, 0.0f, false);
        Check("stop: a dodge (not his walk/run) is never braked", Near(dodge, 210.0f, 6.0f));
    }
    {
        Brake b;
        Run(&b, 600.0f, 0.5f, 1.0f);
        Run(&b, 600.0f, 1.6f, 0.0f);
        const float after = Run(&b, 600.0f, 0.2f, 0.0f);
        Check("stop: never longer than kBrakeMost", Near(after, 120.0f, 6.0f));
    }
    {
        Brake b;
        Run(&b, 600.0f, 0.5f, 1.0f);
        Run(&b, 20.0f, 0.05f, 0.0f);  // the game has stopped him
        Check("stop: over once the game's step stops", !b.braking());
    }
    {
        Brake b;
        Run(&b, 600.0f, 0.5f, 1.0f);
        const float made = Run(&b, 600.0f, 0.5f, -1.0f);
        Check("stop: the stick not known: nothing", Near(made, 300.0f, 6.0f) && b.stops() == 0);
        Tuning off;
        off.stop = 0.0f;
        Brake c;
        Run(&c, 600.0f, 0.5f, 1.0f, true, off);
        Check("stop: stop 0 is the game's slide", Near(Run(&c, 600.0f, 0.5f, 0.0f, true, off),
                                                       300.0f, 6.0f));
    }
}

void TestTop() {
    Check("top: a 1500 cm/s step held to 900", Near(TopScale(15.0f, 0.01f, 900.0f), 0.6f));
    Check("top: a 600 cm/s step untouched", TopScale(6.0f, 0.01f, 900.0f) == 1.0f);
    Check("top: no dt, untouched", TopScale(6.0f, 0.0f, 900.0f) == 1.0f);
    Brake b;
    float step[2] = {12.0f, 9.0f};  // 15 cm in 10 ms
    const StepDone d = Step(&b, step, 0.01f, 1.0f, true, Tuning());
    Check("top: the step's way is kept", Near(step[0] / step[1], 12.0f / 9.0f));
    Check("top: and its speed is the top", Near(d.speed, 900.0f, 0.5f) &&
                                               Near(std::sqrt(step[0] * step[0] + step[1] * step[1]),
                                                    9.0f, 1e-3f));
    float bad[2] = {NAN, 1.0f};
    Step(&b, bad, 0.01f, 1.0f, true, Tuning());
    Check("top: a step not sane is left", std::isnan(bad[0]) && bad[1] == 1.0f);
}

// A run in the focus: the game's step is his run (350 cm/s) times the momentum, which ramps up
// over its seconds; at cap 3 it would reach 1050 cm/s. The top holds it to 900, the speed never
// jumps from one update to the next, and the stop ends it within a few tens of cm.
void TestWholeRun() {
    tsv::mushinlayers::Momentum m;
    Brake b;
    const Tuning t;
    const float dt = 1.0f / 90.0f;
    float most = 0.0f, biggestChange = 0.0f, last = 0.0f;
    for (int i = 0; i < 90 * 6; ++i) {
        const float k = m.Update(std::array<float, 2>{last * dt, 0.0f}.data(), dt, true, 3.0f, 3.0f);
        float step[2] = {350.0f * k * dt, 0.0f};
        const StepDone d = Step(&b, step, dt, 1.0f, true, t);
        if (i > 0) biggestChange = std::fmax(biggestChange, std::fabs(d.speed - last));
        most = std::fmax(most, d.speed);
        last = d.speed;
    }
    std::printf("  run: most %.0f cm/s, biggest change in one update %.1f cm/s\n", most,
                biggestChange);
    Check("run: the momentum reaches the top", Near(most, t.top, 1.0f));
    Check("run: never over the top", most <= t.top + 0.5f);
    Check("run: the ramp is smooth (under 10 cm/s an update)", biggestChange < 10.0f);
    float slid = 0.0f;
    for (int i = 0; i < 90; ++i) {
        const float k = m.Update(std::array<float, 2>{last * dt, 0.0f}.data(), dt, true, 3.0f, 3.0f);
        float step[2] = {350.0f * k * dt, 0.0f};
        const StepDone d = Step(&b, step, dt, 0.0f, true, t);
        slid += d.speed * dt;
        last = d.speed;
    }
    std::printf("  run: stopped from the top within %.1f cm\n", slid);
    Check("run: a stop from the top within 90 cm", slid < 90.0f);
    Check("run: the momentum is gone a second after the stop", m.factor() < 1.05f);
}

void TestWords() {
    using tsv::mushin::Parse;
    using tsv::mushin::Settings;
    const Settings none = Parse(true, "");
    Check("words: the defaults", none.move.grip == kGripDefault && none.move.turn == kTurnDefault &&
                                     none.move.stop == kStopDefault &&
                                     none.move.top == kTopDefault);
    const Settings s = Parse(true, "slow 0.1\ngrip 4 turn 3\nstop 0.12, top 1200\n");
    Check("words: grip", s.move.grip == 4.0f);
    Check("words: turn", s.move.turn == 3.0f);
    Check("words: stop", Near(s.move.stop, 0.12f));
    Check("words: top", s.move.top == 1200.0f);
    Check("words: others still read", Near(s.slow, 0.1f));
    const Settings out = Parse(true, "grip 20 turn 0.5 stop 3 top 100");
    Check("words: out of range leaves the defaults",
          out.move.grip == kGripDefault && out.move.turn == kTurnDefault &&
              out.move.stop == kStopDefault && out.move.top == kTopDefault);
    const Settings old = Parse(true, "grip 1 turn 1 stop 0");
    Check("words: the game's own footing", old.move.grip == 1.0f && old.move.turn == 1.0f &&
                                               old.move.stop == 0.0f);
    // More words than the old cap of 40: the last still read.
    std::string many;
    for (int i = 0; i < 40; ++i) many += "toggle ";
    many += "slow 0.2 cooldown 5 damage 4 reach 6 wind 0.5 grip 5";
    const Settings lots = Parse(true, many);
    Check("words: read past 40 words", lots.move.grip == 5.0f);
}

}  // namespace

int main() {
    TestGrip();
    TestTurn();
    TestStop();
    TestTop();
    TestWholeRun();
    TestWords();
    std::printf("mushin_grip_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
