// Offline checks for heavy swings (src/game/HeavySwing.h): what is heavy, the latch over a
// stroke, telling again, and what a heavy swing does to health and guards.
//   build\bin\heavy_swing_selftest.exe

#include <cmath>
#include <cstdio>
#include <limits>
#include <string_view>

#include "game/HeavySwing.h"

using namespace tsv;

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

void TestKeys() {
    Check("keys: light and heavy differ", heavy::kLightKey != heavy::kHeavyKey);
    Check("keys: the heavy key for a heavy swing", heavy::KeyFor(true) == heavy::kHeavyKey);
    Check("keys: the light key otherwise", heavy::KeyFor(false) == heavy::kLightKey);
}

void TestJudge() {
    // Both hands: 2,500 cm/s and a whole cut.
    Check("judge: a strong two-hand cut is heavy",
          heavy::Judge(2600.0f, 130.0f, 45.0f, true, false).heavy);
    Check("judge: two hands, too slow",
          heavy::Judge(2400.0f, 160.0f, 50.0f, true, false).why == heavy::Why::Slow);
    Check("judge: two hands, too short",
          heavy::Judge(3000.0f, 100.0f, 50.0f, true, false).why == heavy::Why::Short);
    // One hand: about the fastest tenth, and a long sweep.
    Check("judge: one hand at 2,600 is light (the median cut is 2,418)",
          !heavy::Judge(2600.0f, 170.0f, 50.0f, false, false).heavy);
    Check("judge: one hand at 4,100 with 160 cm is heavy",
          heavy::Judge(4100.0f, 160.0f, 50.0f, false, false).heavy);
    Check("judge: one hand fast but short",
          heavy::Judge(4500.0f, 140.0f, 50.0f, false, false).why == heavy::Why::Short);
    // The wrist, and thrusts.
    Check("judge: a flick of the wrist is never heavy",
          heavy::Judge(5000.0f, 200.0f, 30.0f, true, false).why == heavy::Why::Wrist);
    Check("judge: a thrust is never heavy",
          heavy::Judge(5000.0f, 200.0f, 60.0f, true, true).why == heavy::Why::Thrust);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("judge: not a number is not heavy", !heavy::Judge(nan, nan, nan, true, false).heavy);
    char text[96];
    heavy::Describe(heavy::Judge(4210.0f, 171.0f, 50.0f, true, false), text, sizeof(text));
    Check("judge: described", std::string_view(text).find("both hands") != std::string_view::npos);
}

void TestLatch() {
    heavy::Latch latch;
    Check("latch: a slow start is light", !latch.Update(1, true, 1000.0f, 40.0f, 10.0f, true, false));
    Check("latch: not heavy yet", !latch.HeavyIn(1));
    Check("latch: becomes heavy once", latch.Update(1, true, 2700.0f, 130.0f, 45.0f, true, false));
    Check("latch: heavy now", latch.HeavyIn(1));
    Check("latch: only says so once", !latch.Update(1, true, 3000.0f, 150.0f, 50.0f, true, false));
    Check("latch: stays heavy as the stroke slows",
          !latch.Update(1, true, 500.0f, 150.0f, 50.0f, true, false) && latch.HeavyIn(1));
    // Both hands count once they held the hilt in the stroke.
    heavy::Latch two;
    two.Update(5, true, 1000.0f, 50.0f, 20.0f, true, false);
    Check("latch: both hands are kept for the stroke",
          two.Update(5, true, 2600.0f, 125.0f, 42.0f, false, false));
    // A new stroke starts light.
    Check("latch: a new stroke is light", !latch.Update(2, true, 900.0f, 30.0f, 5.0f, false, false) &&
                                              !latch.HeavyIn(2) && !latch.HeavyIn(1));
    Check("latch: inactive does nothing", !latch.Update(2, false, 5000.0f, 300.0f, 80.0f, true, false));
}

void TestRetell() {
    Check("retell: told light, heavy now, not met", heavy::Retell(true, false, true, false));
    Check("retell: never told", !heavy::Retell(false, false, true, false));
    Check("retell: told heavy already", !heavy::Retell(true, true, true, false));
    Check("retell: not heavy", !heavy::Retell(true, false, false, false));
    Check("retell: already met", !heavy::Retell(true, false, true, true));
}

void TestEffects() {
    // Health: at least 1.25 of a firm cut, never less than as a light one, at least 1.
    Check("health: lifted to the floor", Near(heavy::HealthAmount(10.0f, 20.0f), 25.0f, 1e-4f));
    Check("health: never lowered", Near(heavy::HealthAmount(40.0f, 20.0f), 40.0f, 1e-4f));
    Check("health: at least 1", heavy::HealthAmount(0.0f, 0.0f) >= 1.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("health: not a number", std::isfinite(heavy::HealthAmount(nan, 20.0f)));
    // Guards.
    Check("block: landed takes a quarter", Near(heavy::LandedBlock(100.0f), 25.0f, 1e-4f));
    Check("block: no guard, nothing", heavy::LandedBlock(0.0f) == 0.0f);
    Check("block: stopped takes 0.42", Near(heavy::BlockedWear(100.0f, 10.0f), 42.0f, 1e-4f));
    Check("block: a bigger light wear is kept", Near(heavy::BlockedWear(100.0f, 60.0f), 60.0f, 1e-4f));
    broken::Guard full;
    full.most = 100.0f;
    full.left = 100.0f;
    Check("break: a shield's guard always breaks", heavy::BreaksGuard(true, full, 10.0f));
    broken::Guard none;
    Check("break: nothing to break", !heavy::BreaksGuard(true, none, 50.0f));
}

}  // namespace

int main() {
    TestKeys();
    TestJudge();
    TestLatch();
    TestRetell();
    TestEffects();
    std::printf("heavy_swing_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
