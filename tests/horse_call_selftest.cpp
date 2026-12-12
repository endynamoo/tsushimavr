// Offline checks for the horse call (HorseCall.h). Run: build\bin\horse_call_selftest.exe
#include <cstdio>

#include "game/HorseCall.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
}  // namespace

int main() {
    using namespace tsv::horsecall;
    Config config;
    Caller c;
    Hand hands[2];
    hands[1].mouth = 40.0f;
    hands[1].rest = true;
    Check("a thumb on the rest away from the mouth: nothing", !c.Update(config, hands, 1000));
    hands[1].mouth = 10.0f;
    Check("brought to the mouth with the thumb down: a call", c.Update(config, hands, 1016));
    Check("the button is down", c.Pressed(1100) && c.side() == 1);
    Check("and up after the press", !c.Pressed(1016 + kPressMs));
    Check("held there: no second call", !c.Update(config, hands, 1200));
    hands[1].rest = false;
    c.Update(config, hands, 1300);
    hands[1].rest = true;
    Check("thumb lifted and put down again soon: not yet", !c.Update(config, hands, 1400));
    hands[1].rest = false;
    c.Update(config, hands, 2000);
    hands[1].rest = true;
    Check("again after a while: a call", c.Update(config, hands, 3000));
    // The left hand too.
    Caller l;
    Hand left[2];
    left[0].rest = true;
    left[0].mouth = 9.0f;
    Check("the left hand calls too", l.Update(config, left, 1000) && l.side() == 0);
    // Only at the mouth: the 15 cm edge where fights made calls is out now.
    Caller e;
    Hand edge[2];
    edge[1].rest = true;
    edge[1].mouth = 15.0f;
    Check("15 cm from the mouth: nothing", !e.Update(config, edge, 1000));
    // Never with a grip held, either hand's.
    Caller g;
    Hand grip[2];
    grip[0].rest = true;
    grip[0].mouth = 8.0f;
    grip[1].grip = true;
    Check("the other hand's grip held: nothing", !g.Update(config, grip, 1000));
    grip[1].grip = false;
    grip[0].grip = true;
    Check("its own grip held: nothing", !g.Update(config, grip, 1016));
    grip[0].grip = false;
    Check("grips let go, still at the mouth with the thumb down: a call",
          g.Update(config, grip, 1032));
    // Not known, or off.
    Caller u;
    Hand blind[2];
    blind[0].rest = true;
    Check("a hand that is not tracked: nothing", !u.Update(config, blind, 1000));
    const float off[1] = {0.0f};
    Caller o;
    Check("0 in horse_call.txt: off", !o.Update(Parse(off, 1), left, 1000));
    const float set[2] = {20.0f, 0.0f};
    const Config s = Parse(set, 2);
    Check("horse_call.txt sets the distance and the button",
          s.on && s.mouth == 20.0f && s.button == Button::Up);
    const float bad[2] = {500.0f, 9.0f};
    const Config b = Parse(bad, 2);
    Check("out-of-range numbers keep the defaults", b.mouth == 10.0f && b.button == Button::Left);
    // Controllers without a thumb rest (ThumbSense.h): `rest` is the thumb resting on the stick,
    // so the same rules hold. Walking (the stick pushed) is never "down": no call at the mouth.
    {
        Caller w;
        Hand walk[2];
        walk[0].mouth = 6.0f;
        walk[0].rest = false;  // the thumb on a pushed stick: Between, not down
        Check("stick: walking with the thumb on the stick at the mouth: nothing", !w.Update(config, walk, 1000));
        walk[0].rest = true;  // the stick let go, the thumb still on it: down
        Check("stick: the thumb resting on the stick at the mouth calls", w.Update(config, walk, 1100));
        Caller g;
        Hand held[2];
        held[0].mouth = 6.0f;
        held[0].rest = true;
        held[1].grip = true;  // a grip held still (a sword, a rein): never
        Check("stick: a grip held blocks the call", !g.Update(config, held, 1000) && !g.Update(config, held, 5000));
    }
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
