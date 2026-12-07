// Offline checks for L3 through the weapon system's one arbitration point
// (src/game/ThumbPress.h): the katana class's slide-up (verified in the headset, 2026-12-07)
// sees every L3 press that no listed skill blocks, and the routing is today's exactly.
//
//   build\bin\thumb_press_selftest.exe

#include <cstdio>

#include "game/ThumbPress.h"

using namespace tsv;
namespace w = tsv::weapon;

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

w::L3Claims Katana(bool scabbard) {
    w::L3Claims c;
    c.down = true;
    c.weapon = w::kKatanaClass;
    c.scabbardHeld = scabbard;
    return c;
}

// The regression: a katana with its scabbard in the left grip, L3, no skill in a state that
// takes L3: the slide-up, and it is the taker.
void TestSlideUp() {
    const w::L3Route r = w::RouteL3(Katana(true));
    Check("slide-up: L3 with the katana's scabbard held gives the slide-up", r.slideUp);
    Check("slide-up: it is the taker", r.taker == w::L3User::SlideUp);
    Check("slide-up: the miss mark still sees it (as before)", r.missMark);
    const w::L3Route loose = w::RouteL3(Katana(false));
    Check("slide-up: NativeDraw still sees L3 without the scabbard (it gates on its hold)",
          loose.slideUp && loose.taker == w::L3User::MissMark);
    w::L3Claims up = Katana(true);
    up.down = false;
    const w::L3Route none = w::RouteL3(up);
    Check("slide-up: no press, nothing", !none.slideUp && !none.missMark && none.taker == w::L3User::Game);
}

// The class decides, not the code path: the tanto has no slide-up; a new katana-class weapon
// gets it.
void TestClass() {
    w::L3Claims c = Katana(true);
    c.weapon = w::kTantoClass;
    Check("class: the tanto has no slide-up", !w::RouteL3(c).slideUp);
    c.weapon = w::WeaponClass{"a second katana", true};
    Check("class: any katana-class weapon has it", w::RouteL3(c).slideUp);
}

// The skills: they take the press from the miss mark, never from the slide-up (they push the
// hilt up themselves).
void TestSkills() {
    w::L3Claims c = Katana(true);
    c.standoffKick = true;
    w::L3Route r = w::RouteL3(c);
    Check("standoff: the taker", r.taker == w::L3User::StandoffKick);
    Check("standoff: the slide-up still sees it", r.slideUp);
    Check("standoff: no miss mark", !r.missMark);
    c.standoffKick = false;
    c.mushinKick = true;
    r = w::RouteL3(c);
    Check("mushin: the taker", r.taker == w::L3User::MushinKick && r.slideUp && !r.missMark);
    c.standoffKick = true;
    Check("both kicks: the standoff's first", w::RouteL3(c).taker == w::L3User::StandoffKick);
    // The pad's thread asks with no weapon: the miss mark as before.
    w::L3Claims pad;
    pad.down = true;
    r = w::RouteL3(pad);
    Check("pad: no skill: the miss mark", r.missMark && r.taker == w::L3User::MissMark && !r.slideUp);
    pad.mushinKick = true;
    Check("pad: Mushin's kick: no miss mark", !w::RouteL3(pad).missMark);
}

// The table: every consumer listed once, in priority order, and none of today's blocks the
// slide-up. A new skill that must keep L3 from the slide-up has to say so here.
void TestTable() {
    bool ordered = true, once = true, blocks = false;
    for (int i = 0; i < w::kConsumerCount; ++i) {
        if (i > 0 && w::kConsumers[i].priority <= w::kConsumers[i - 1].priority) {
            ordered = false;
        }
        for (int j = i + 1; j < w::kConsumerCount; ++j) {
            once = once && w::kConsumers[i].user != w::kConsumers[j].user;
        }
        blocks = blocks || w::kConsumers[i].blocksSlideUp;
    }
    Check("table: in priority order", ordered);
    Check("table: each consumer once", once);
    Check("table: no consumer today keeps a press from the katana's slide-up", !blocks);
    Check("table: five consumers (a new one is a decision: update this test)", w::kConsumerCount == 5);
    Check("names", w::L3UserName(w::L3User::SlideUp)[0] != '?');
}

}  // namespace

int main() {
    TestSlideUp();
    TestClass();
    TestSkills();
    TestTable();
    std::printf("thumb_press_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
