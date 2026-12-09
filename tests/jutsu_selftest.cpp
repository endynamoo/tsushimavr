// Offline checks for the jutsu rules (src/game/Jutsu.h): the spells' ids, jutsu.txt, each
// spell's cost and cooldown, the refusals (cooldown, Resolve), Kemuri's smoke bomb first and its
// Resolve when there is none, infinite Resolve, the rules off, the refund; and the seal stance's
// feel: the hum every 0.5 s and the tick half way to a sign.

#include <cmath>
#include <cstdio>
#include <string>

#include "game/Jutsu.h"

namespace js = tsv::jutsu;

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

js::Situation Have(uint64_t now, float resolve, int smoke = 0, bool known = true, bool free = false) {
    js::Situation in;
    in.now = now;
    in.resolve = resolve;
    in.resolveKnown = known;
    in.smokeBombs = smoke;
    in.free = free;
    return in;
}

void TestIds() {
    js::Spell s = js::Spell::Count;
    Check("ids: ghost_host", js::SpellOfId("ghost_host", &s) && s == js::Spell::GhostHost);
    Check("ids: chi_homura", js::SpellOfId("chi_homura", &s) && s == js::Spell::ChiHomura);
    Check("ids: kemuri", js::SpellOfId("kemuri", &s) && s == js::Spell::Kemuri);
    Check("ids: guide", js::SpellOfId("guide", &s) && s == js::Spell::Guide);
    Check("ids: unknown", !js::SpellOfId("hachiman", &s) && !js::SpellOfId("", &s));
    for (int i = 0; i < js::kSpells; ++i) {
        const js::Spell spell = static_cast<js::Spell>(i);
        js::Spell back = js::Spell::Count;
        Check("ids: round trip", js::SpellOfId(js::SpellId(spell), &back) && back == spell);
    }
}

void TestConfig() {
    const js::Config d = js::Parse("");
    Check("config: on by default", d.on && d.badLines == 0);
    Check("config: ghost_host 1 Resolve (its own), 30 s",
          Near(d.rule(js::Spell::GhostHost).cost, 1.0f) && d.rule(js::Spell::GhostHost).selfPays &&
              Near(d.rule(js::Spell::GhostHost).cooldownS, 30.0f));
    Check("config: chi_homura its own cost, 30 s",
          Near(d.rule(js::Spell::ChiHomura).cost, 0.0f) && d.rule(js::Spell::ChiHomura).selfPays &&
              Near(d.rule(js::Spell::ChiHomura).cooldownS, 30.0f));
    Check("config: kemuri a smoke bomb or 1 Resolve, 15 s",
          d.rule(js::Spell::Kemuri).smokeFirst && Near(d.rule(js::Spell::Kemuri).cost, 1.0f) &&
              !d.rule(js::Spell::Kemuri).selfPays && Near(d.rule(js::Spell::Kemuri).cooldownS, 15.0f));
    Check("config: guide free, no cooldown",
          Near(d.rule(js::Spell::Guide).cost, 0.0f) && Near(d.rule(js::Spell::Guide).cooldownS, 0.0f));
    const js::Config c = js::Parse(
        "# jutsu.txt\r\n"
        "cost kemuri 2   # more\n"
        "cooldown ghost_host 5\n"
        "cooldown guide 1\n"
        "cost hachiman 3\n"   // unknown spell
        "cost kemuri 11\n"    // out of range
        "cooldown kemuri\n"   // no number
        "wobble\n"
        "cooldown chi_homura 0");
    Check("config: words", Near(c.rule(js::Spell::Kemuri).cost, 2.0f) &&
                               Near(c.rule(js::Spell::GhostHost).cooldownS, 5.0f) &&
                               Near(c.rule(js::Spell::Guide).cooldownS, 1.0f) &&
                               Near(c.rule(js::Spell::ChiHomura).cooldownS, 0.0f));
    Check("config: bad lines", c.badLines == 4 && c.firstBad == "cost hachiman 3");
    Check("config: a bad value keeps the last good", Near(c.rule(js::Spell::Kemuri).cost, 2.0f));
    Check("config: off", !js::Parse("off\n").on);
}

void TestGhostHost() {
    const js::Config c = js::Parse("");
    js::Book b;
    js::Decision d = b.Decide(js::Spell::GhostHost, c, Have(1000, 2.0f));
    Check("ghost: 2 Resolve, cast, its own pays", d.refusal == js::Refusal::None && d.pay == js::Pay::Effect &&
                                                       Near(d.resolve, 0.0f));
    b.Commit(js::Spell::GhostHost, c, 1000);
    d = b.Decide(js::Spell::GhostHost, c, Have(11000, 2.0f));
    Check("ghost: 10 s later, cooling down", d.refusal == js::Refusal::Cooldown && Near(d.leftS, 20.0f));
    d = b.Decide(js::Spell::GhostHost, c, Have(31000, 2.0f));
    Check("ghost: 30 s later, again", d.refusal == js::Refusal::None);
    d = b.Decide(js::Spell::GhostHost, c, Have(31000, 0.5f));
    Check("ghost: half a Resolve, refused", d.refusal == js::Refusal::Resolve && Near(d.need, 1.0f));
    d = b.Decide(js::Spell::GhostHost, c, Have(31000, 0.9995f));
    Check("ghost: a hair under 1 counts as 1", d.refusal == js::Refusal::None);
    d = b.Decide(js::Spell::GhostHost, c, Have(31000, 0.0f, 0, false));
    Check("ghost: Resolve not known, free", d.refusal == js::Refusal::None && d.pay == js::Pay::NotKnown);
    d = b.Decide(js::Spell::GhostHost, c, Have(31000, 0.0f, 0, true, true));
    Check("ghost: infinite Resolve, free", d.refusal == js::Refusal::None && d.pay == js::Pay::Free);
    // The cooldown comes first.
    b.Commit(js::Spell::GhostHost, c, 40000);
    d = b.Decide(js::Spell::GhostHost, c, Have(41000, 0.0f));
    Check("ghost: cooling and no Resolve says cooling", d.refusal == js::Refusal::Cooldown);
    // The refund clears it.
    b.Refund(js::Spell::GhostHost);
    d = b.Decide(js::Spell::GhostHost, c, Have(41000, 3.0f));
    Check("ghost: refunded, again at once", d.refusal == js::Refusal::None && Near(b.LeftS(js::Spell::GhostHost, 41000), 0.0f));
}

void TestKemuri() {
    const js::Config c = js::Parse("");
    js::Book b;
    js::Decision d = b.Decide(js::Spell::Kemuri, c, Have(0, 0.0f, 3));
    Check("kemuri: a smoke bomb pays first", d.refusal == js::Refusal::None && d.pay == js::Pay::SmokeBomb);
    d = b.Decide(js::Spell::Kemuri, c, Have(0, 2.0f, 0));
    Check("kemuri: none: 1 Resolve, spent here", d.refusal == js::Refusal::None && d.pay == js::Pay::Resolve &&
                                                     Near(d.resolve, 1.0f));
    d = b.Decide(js::Spell::Kemuri, c, Have(0, 0.4f, 0));
    Check("kemuri: no bomb, no Resolve: refused", d.refusal == js::Refusal::Resolve);
    d = b.Decide(js::Spell::Kemuri, c, Have(0, 0.4f, -1));
    Check("kemuri: bombs not known: Resolve decides", d.refusal == js::Refusal::Resolve);
    d = b.Decide(js::Spell::Kemuri, c, Have(0, 0.0f, 0, true, true));
    Check("kemuri: no bomb, infinite Resolve: free", d.refusal == js::Refusal::None && d.pay == js::Pay::Free);
    b.Commit(js::Spell::Kemuri, c, 5000);
    d = b.Decide(js::Spell::Kemuri, c, Have(19000, 5.0f, 5));
    Check("kemuri: 15 s cooldown", d.refusal == js::Refusal::Cooldown && Near(d.leftS, 1.0f));
    d = b.Decide(js::Spell::Kemuri, c, Have(20000, 5.0f, 5));
    Check("kemuri: after 15 s, again", d.refusal == js::Refusal::None);
    // One spell's cooldown is its own.
    d = b.Decide(js::Spell::GhostHost, c, Have(6000, 5.0f));
    Check("kemuri: the others are not cooling", d.refusal == js::Refusal::None);
}

void TestGuideAndOff() {
    const js::Config c = js::Parse("");
    js::Book b;
    for (int i = 0; i < 3; ++i) {
        const js::Decision d = b.Decide(js::Spell::Guide, c, Have(100, 0.0f));
        Check("guide: always, free", d.refusal == js::Refusal::None && d.pay == js::Pay::Nothing);
        b.Commit(js::Spell::Guide, c, 100);
    }
    const js::Decision chi = b.Decide(js::Spell::ChiHomura, c, Have(100, 0.0f));
    Check("chi: no cost here (its own gate decides)", chi.refusal == js::Refusal::None && chi.pay == js::Pay::Nothing);
    const js::Config off = js::Parse("off\n");
    js::Book o;
    js::Decision d = o.Decide(js::Spell::GhostHost, off, Have(0, 0.0f));
    Check("off: no cost", d.refusal == js::Refusal::None && d.pay == js::Pay::Nothing);
    o.Commit(js::Spell::GhostHost, off, 0);
    d = o.Decide(js::Spell::GhostHost, off, Have(1, 0.0f));
    Check("off: no cooldown", d.refusal == js::Refusal::None);
    Check("names", std::string(js::RefusalName(js::Refusal::Resolve)) == "not enough Resolve" &&
                       std::string(js::PayName(js::Pay::SmokeBomb)) == "one smoke bomb" &&
                       std::string(js::SpellName(js::Spell::Kemuri)) == "Kemuri");
    js::Book never;
    Check("count: nothing", never.Decide(js::Spell::Count, c, Have(0, 0.0f)).refusal == js::Refusal::None);
}

void TestFeel() {
    js::Feel f;
    js::FeelIn in;
    in.stance = true;
    in.dt = 1.0f / 90.0f;
    int hums = 0;
    for (int i = 0; i < 100; ++i) hums += f.Update(in).hum ? 1 : 0;  // 1.1 s
    Check("feel: a hum every 0.5 s", hums == 2);
    // A hand tipping: the tick at 45 (step 90), once.
    int ticks = 0;
    for (float deg = 0.0f; deg <= 90.0f; deg += 5.0f) {
        in.turn[1] = deg;
        ticks += f.Update(in).half[1] ? 1 : 0;
    }
    Check("feel: one tick on the way to 90", ticks == 1);
    in.turn[1] = 42.0f;
    Check("feel: back a little, no new tick", !f.Update(in).half[1]);
    in.turn[1] = 50.0f;
    Check("feel: and forward again, none", !f.Update(in).half[1]);
    in.turn[1] = 30.0f;
    f.Update(in);
    in.turn[1] = 46.0f;
    Check("feel: back under 37, then over 45: a tick", f.Update(in).half[1]);
    in.turn[0] = -60.0f;
    in.turn[1] = 46.0f;
    js::FeelOut o = f.Update(in);
    Check("feel: either hand, either way", o.half[0] && !o.half[1]);
    in.step = 45.0f;
    in.turn[0] = 0.0f;
    f.Update(in);
    in.turn[0] = 23.0f;
    Check("feel: half of a step of 45", f.Update(in).half[0]);
    // The stance ends: everything starts again.
    in.stance = false;
    o = f.Update(in);
    Check("feel: out of the stance, nothing", !o.hum && !o.half[0] && !o.half[1]);
    in.stance = true;
    in.turn[0] = 23.0f;
    Check("feel: a new stance re-arms", f.Update(in).half[0]);
    in.turn[0] = NAN;
    Check("feel: not a number, no tick", !f.Update(in).half[0]);
    // A long hitch is not many hums.
    js::Feel g;
    js::FeelIn hitch;
    hitch.stance = true;
    hitch.dt = 3.0f;
    hums = 0;
    for (int i = 0; i < 5; ++i) hums += g.Update(hitch).hum ? 1 : 0;
    Check("feel: a hitch is not many hums", hums == 1);
}

}  // namespace

int main() {
    TestIds();
    TestConfig();
    TestGhostHost();
    TestKemuri();
    TestGuideAndOff();
    TestFeel();
    std::printf("jutsu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
