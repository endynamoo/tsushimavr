// Offline checks for the attack cooldown after a block (src/game/BlockCooldown.h) and the held
// stroke (Swing.h Spend).

#include <cmath>
#include <cstdio>
#include <string>

#include "game/BlockCooldown.h"
#include "game/Swing.h"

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

void TestParse() {
    using blockcooldown::Parse;
    Check("parse: no file text is the default", Parse("") == blockcooldown::kDefaultMs);
    Check("parse: the default is the owner's 50 ms", blockcooldown::kDefaultMs == 50);
    Check("parse: other words leave the default", Parse("on\nsomething 7\n") == 50);
    Check("parse: a number", Parse("block_cooldown 400") == 400);
    Check("parse: 0 is none", Parse("block_cooldown 0\n") == 0);
    Check("parse: with =", Parse("block_cooldown=120") == 120);
    Check("parse: with a colon", Parse("block_cooldown: 75") == 75);
    Check("parse: any case", Parse("BLOCK_COOLDOWN 60") == 60);
    Check("parse: among other lines", Parse("on\r\nblock_cooldown 30\r\nmore 2\r\n") == 30);
    Check("parse: rounded", Parse("block_cooldown 49.6") == 50);
    Check("parse: at most kMostMs", Parse("block_cooldown 99999") == blockcooldown::kMostMs);
    Check("parse: never below 0", Parse("block_cooldown -5") == 0);
    Check("parse: no number keeps the default", Parse("block_cooldown fast") == 50);
    Check("parse: the word alone keeps the default", Parse("block_cooldown") == 50);
    Check("parse: a longer word is not it", Parse("my_block_cooldown 10") == 50 &&
                                                Parse("block_cooldowns 10") == 50);
    Check("parse: the last one counts", Parse("block_cooldown 10 block_cooldown 20") == 20);
}

void TestHolds() {
    using blockcooldown::Holds;
    uint64_t since = 0;
    Check("holds: nothing before any guard", !Holds(5000, 0, 50, &since) && since == ~0ull);
    Check("holds: at the guard itself", Holds(1000, 1000, 50, &since) && since == 0);
    Check("holds: a poke 30 ms after a block", Holds(1030, 1000, 50, &since) && since == 30);
    Check("holds: 49 ms after", Holds(1049, 1000, 50));
    Check("holds: not at 50 ms (the counter-cut lands)", !Holds(1050, 1000, 50, &since) && since == 50);
    Check("holds: not long after", !Holds(9000, 1000, 50));
    Check("holds: 0 is none", !Holds(1000, 1000, 0) && !Holds(1010, 1000, 0));
    Check("holds: the 400 ms the owner first asked", Holds(1399, 1000, 400) && !Holds(1400, 1000, 400));
    // Another thread noted the guard after this clock was read: just now.
    Check("holds: a guard noted after the clock", Holds(990, 1000, 50, &since) && since == 0);
    Check("holds: the newest guard restarts it", Holds(1080, 1060, 50) && !Holds(1080, 1000, 50));
}

void TestCount() {
    blockcooldown::Count c;
    Check("count: the first call starts the clock", !c.Due(1000));
    c.Add();
    c.Add();
    Check("count: not before 10 s", !c.Due(10999) && c.held() == 2);
    Check("count: due at 10 s", c.Due(11000));
    Check("count: taken", c.Take(11000) == 2 && c.held() == 0);
    Check("count: nothing held, nothing said", !c.Due(30000));
    c.Add();
    Check("count: one more is said", c.Due(30000) && c.Take(30000) == 1);
}

// A blade that turns round its hilt, as in swing_selftest. The tip is 85 cm out.
struct Blade {
    swing::Swing swing;
    float angle = 0.0f;
    float points[swing::kPoints][3] = {};
    void Move(float tip, int updates) {
        constexpr float kDt = 1.0f / 90.0f;
        for (int n = 0; n < updates; ++n) {
            angle += tip * kDt / 85.0f;
            for (int i = 0; i < swing::kPoints; ++i) {
                const float r = 5.0f + 10.0f * static_cast<float>(i);
                points[i][0] = r * std::cos(angle);
                points[i][1] = r * std::sin(angle);
                points[i][2] = 100.0f;
            }
            swing.Update(points, kDt);
        }
    }
};

void TestSpend() {
    constexpr int kTip = swing::kPoints - 1;
    Blade b;
    b.Move(0.0f, 4);
    b.swing.Spend();
    Check("spend: nothing to spend without a stroke", !b.swing.spent());
    b.Move(600.0f, 12);
    Check("spend: a stroke", b.swing.active() && b.swing.number() == 1 && b.swing.MayMeet(7, kTip));
    b.swing.Spend();  // it touched someone just after a block
    Check("spend: the held stroke hits nobody more",
          b.swing.spent() && !b.swing.MayMeet(7, kTip) && !b.swing.MayMeet(8, kTip) &&
              !b.swing.Hit(7, kTip) && !b.swing.Guarded(8, kTip));
    b.Move(600.0f, 6);
    Check("spend: all through that stroke", b.swing.number() == 1 && !b.swing.MayMeet(7, kTip));
    b.Move(110.0f, 8);
    Check("spend: the stroke ends", !b.swing.active());
    b.Move(600.0f, 12);
    Check("spend: the next stroke (the counter-cut) hits as ever",
          b.swing.number() == 2 && !b.swing.spent() && b.swing.MayMeet(7, kTip) &&
              b.swing.Hit(7, kTip));
}

}  // namespace

int main() {
    TestParse();
    TestHolds();
    TestCount();
    TestSpend();
    std::printf("block_cooldown_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
