// Offline checks for the menus' grips (src/xr/MenuGrip.h): a weapon held into a menu is still held
// after it, a hand that held nothing gains nothing, and the player's own release still drops.
//
//   build\bin\menu_grip_selftest.exe

#include <cstdio>

#include "xr/MenuGrip.h"

using tsv::menugrip::Keep;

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

struct Run {
    Keep keep;
    bool out[2] = {};
    void Step(bool menu, bool left, bool right) {
        const bool player[2] = {left, right};
        keep.Update(menu, player, out);
    }
};

void TestHeldThrough() {
    // Bout of 14:31:09: the right hand holds the tanto; the menu opens (its pad neutral).
    Run r;
    r.Step(false, false, true);
    Check("held: the player's grip", r.out[1] && !r.out[0]);
    r.Step(true, false, false);
    Check("menu: still held (the menu's neutral pad is not a release)", r.out[1] && !r.out[0]);
    for (int i = 0; i < 30; ++i) r.Step(true, false, false);
    Check("menu: held all through", r.out[1] && !r.out[0]);
    // Closed, the player's hand relaxed: still held until the grip is next squeezed.
    r.Step(false, false, false);
    Check("after: still held, not squeezed yet", r.out[1] && r.keep.kept(1));
    r.Step(false, false, true);
    Check("after: squeezed: the player's again", r.out[1] && !r.keep.kept(1));
    r.Step(false, false, false);
    Check("after: then a release drops", !r.out[1]);
}

void TestSqueezedThrough() {
    Run r;
    r.Step(false, true, false);
    r.Step(true, false, false);
    r.Step(false, true, false);  // the player kept squeezing: his at once
    Check("squeezed through: the player's at once", r.out[0] && !r.keep.kept(0));
    r.Step(false, false, false);
    Check("squeezed through: let go drops", !r.out[0]);
}

void TestEmptyHand() {
    Run r;
    r.Step(false, false, false);
    r.Step(true, true, true);  // squeezing in the menu: nothing for the mod
    Check("empty: a grip in the menu takes nothing", !r.out[0] && !r.out[1]);
    r.Step(false, false, false);
    Check("empty: nothing after", !r.out[0] && !r.out[1]);
    r.Step(false, true, false);
    Check("empty: a press after the menu is a press", r.out[0]);
}

void TestNoPressFromKeep() {
    // A kept grip turning into the player's never goes false in between: no new press.
    Run r;
    r.Step(false, false, true);
    r.Step(true, false, false);
    bool falls = false;
    r.Step(false, false, false);
    falls = falls || !r.out[1];
    r.Step(false, false, true);
    falls = falls || !r.out[1];
    Check("keep: no let-go between the kept grip and the player's", !falls);
}

}  // namespace

int main() {
    TestHeldThrough();
    TestSqueezedThrough();
    TestEmptyHand();
    TestNoPressFromKeep();
    std::printf("menu_grip_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
