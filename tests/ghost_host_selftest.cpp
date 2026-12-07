// Offline checks for Ghost Host (src/game/GhostHost.h): its switch file's words, the ghost's
// anchor in front of each enemy, the echo hit's amount, when a swing echoes (once, at its end),
// the cast's Resolve check, the drain, and its end.

#include <cmath>
#include <cstdio>

#include "game/GhostHost.h"

namespace gh = tsv::ghosthost;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

void TestParse() {
    const gh::Config none = gh::Parse(false, "");
    Check("parse: on with no file", none.on && !none.dry && !none.resolveProbe);
    Check("parse: defaults", Near(none.echo, 0.6f) && Near(none.time, 20.0f) && Near(none.range, 15.0f) &&
                                 none.most == 6 && Near(none.cost, 1.0f) && Near(none.perHit, 0.10f) &&
                                 Near(none.perTaken, 0.25f) && Near(none.anchor, 130.0f));
    Check("parse: off", !gh::Parse(true, "off\n").on);
    const gh::Config c = gh::Parse(true,
                                   "dry   # P2\r\n"
                                   "resolve probe\n"
                                   "echo 0.8\n"
                                   "time 30\n"
                                   "range 10\n"
                                   "most 4\n"
                                   "cost 0.5\n"
                                   "per hit 0.2\n"
                                   "per taken 0.3\n"
                                   "speed 900\n"
                                   "anchor 150\n");
    Check("parse: words", c.on && c.dry && c.resolveProbe && Near(c.echo, 0.8f) && Near(c.time, 30.0f) &&
                              Near(c.range, 10.0f) && c.most == 4 && Near(c.cost, 0.5f) &&
                              Near(c.perHit, 0.2f) && Near(c.perTaken, 0.3f) && Near(c.speed, 900.0f) &&
                              Near(c.anchor, 150.0f) && c.badLines == 0);
    const gh::Config bad = gh::Parse(true, "most 2.5\nmost 99\necho -1\nwobble\nper nothing 1\n");
    Check("parse: bad lines counted, defaults kept", bad.badLines == 5 && bad.most == 6 && Near(bad.echo, 0.6f));
}

void TestAnchor() {
    const float jin[2] = {0.0f, 0.0f};
    const float foe[2] = {500.0f, 0.0f};
    float a[2];
    Check("anchor: 1.3 m in front of him, toward Jin", gh::Anchor(jin, foe, 130.0f, a) &&
                                                          Near(a[0], 370.0f) && Near(a[1], 0.0f));
    const float near[2] = {120.0f, 0.0f};
    Check("anchor: Jin nearer: half way", gh::Anchor(jin, near, 130.0f, a) && Near(a[0], 60.0f));
    const float close[2] = {50.0f, 0.0f};
    Check("anchor: very near: 40 cm at least, never past Jin",
          gh::Anchor(jin, close, 130.0f, a) && a[0] >= 0.0f && a[0] <= 50.0f);
    Check("anchor: at one place, none", !gh::Anchor(jin, jin, 130.0f, a));
}

void TestAmount() {
    Check("amount: 0.6 of a katana's 25", Near(gh::EchoAmount(25.0f, 0.6f), 15.0f));
    Check("amount: the weapon's not read: a katana's", Near(gh::EchoAmount(NAN, 0.6f), 15.0f));
    Check("amount: echo 0", gh::EchoAmount(30.0f, 0.0f) == 0.0f);
}

void TestEcho() {
    gh::EchoTimer t;
    uint64_t now = 1000;
    Check("echo: no swing", t.Update(0, false, false, now) == 0);
    // Swing 1: active, too slow, then qualified, then it stops: echoed once at the stop.
    Check("echo: slow is nothing", t.Update(1, true, false, now += 10) == 0);
    Check("echo: qualified, not yet", t.Update(1, true, true, now += 10) == 0);
    Check("echo: still swinging", t.Update(1, true, true, now += 100) == 0);
    Check("echo: it stops: swing 1", t.Update(1, false, false, now += 10) == 1);
    Check("echo: once", t.Update(1, false, false, now += 10) == 0 && t.Update(1, true, true, now += 10) == 0);
    // Swing 2: qualified, and swing 3 starts before 2 stops: 2 echoes then.
    t.Update(2, true, true, now += 10);
    Check("echo: the next swing starts: the last echoes", t.Update(3, true, false, now += 10) == 2);
    // Swing 3: qualified and held on: echoed after the wait.
    t.Update(3, true, true, now += 10);
    Check("echo: held on, not before the wait", t.Update(3, true, true, now += 300) == 0);
    Check("echo: after it", t.Update(3, true, true, now += 60) == 3);
    Check("echo: and not again at its end", t.Update(3, false, false, now += 10) == 0);
    // Swing 4: never qualified: nothing.
    t.Update(4, true, false, now += 10);
    Check("echo: a flick is nothing", t.Update(4, false, false, now += 10) == 0 && t.Update(5, true, false, now += 10) == 0);
    // Skip: the spell began in swing 6.
    t.Skip(6);
    Check("echo: a skipped swing is nothing", t.Update(6, true, true, now += 10) == 0 &&
                                                 t.Update(6, false, false, now += 500) == 0);
    t.Update(7, true, true, now += 10);
    Check("echo: the next is", t.Update(7, false, false, now += 10) == 7);
}

void TestRules() {
    gh::Config c;
    Check("cast: enough Resolve", gh::MayCast(c, true, 1.0f, false));
    Check("cast: not enough", !gh::MayCast(c, true, 0.9f, false));
    Check("cast: not known: allowed", gh::MayCast(c, false, 0.0f, false));
    Check("cast: free", gh::MayCast(c, true, 0.0f, true));
    gh::Config dry = c;
    dry.dry = true;
    Check("cast: dry never needs it", gh::MayCast(dry, true, 0.0f, false));
    gh::Config off = c;
    off.on = false;
    Check("cast: off, never", !gh::MayCast(off, true, 3.0f, false));
    Check("drain: 4 hits and 1 taken", Near(gh::Drain(c, 4, 1), 0.65f));
    gh::World w;
    w.resolveKnown = true;
    w.resolve = 2.0f;
    w.foes = 3;
    Check("end: none", gh::EndNow(c, w, 1000) == gh::End::None);
    Check("end: time", gh::EndNow(c, w, 20000) == gh::End::Time);
    gh::World spent = w;
    spent.resolve = 0.0f;
    Check("end: Resolve spent", gh::EndNow(c, spent, 1000) == gh::End::Resolve);
    spent.free = true;
    Check("end: free Resolve never ends it", gh::EndNow(c, spent, 1000) == gh::End::None);
    gh::World down = w;
    down.down = true;
    Check("end: down", gh::EndNow(c, down, 10) == gh::End::Down);
    gh::World riding = w;
    riding.riding = true;
    Check("end: riding", gh::EndNow(c, riding, 10) == gh::End::Riding);
    gh::World none = w;
    none.foes = 0;
    Check("end: no foes, after a moment", gh::EndNow(c, none, 500) == gh::End::None &&
                                             gh::EndNow(c, none, 2000) == gh::End::NoFoes);
    Check("end: off", gh::EndNow(off, w, 10) == gh::End::Off);
}

}  // namespace

int main() {
    TestParse();
    TestAnchor();
    TestAmount();
    TestEcho();
    TestRules();
    std::printf("ghost_host_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
