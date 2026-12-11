// Offline checks for the jutsu rules (src/game/Jutsu.h): the spells' ids, jutsu.txt, each
// spell's cost and cooldown, the refusals (cooldown, Resolve), Kemuri's smoke bomb first and its
// Resolve when there is none, infinite Resolve, the rules off, the refund; and the seal stance's
// feel: the hum every 0.5 s and the tick half way to a sign.

#include <cmath>
#include <cstdio>
#include <string>

#include "game/Hachiman.h"
#include "game/Jutsu.h"
#include "game/SpiritDog.h"

namespace js = tsv::jutsu;
namespace hm = tsv::jutsu::hachiman;
namespace sd = tsv::jutsu::spiritdog;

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
    Check("ids: hachiman", js::SpellOfId("hachiman", &s) && s == js::Spell::Hachiman);
    Check("ids: unknown", !js::SpellOfId("fury", &s) && !js::SpellOfId("", &s));
    for (int i = 0; i < js::kSpells; ++i) {
        const js::Spell spell = static_cast<js::Spell>(i);
        js::Spell back = js::Spell::Count;
        Check("ids: round trip", js::SpellOfId(js::SpellId(spell), &back) && back == spell);
    }
}

void TestConfig() {
    const js::Config d = js::Parse("");
    Check("config: on by default", d.on && d.badLines == 0);
    Check("config: ghost_host 1 Resolve (its own), no cooldown",
          Near(d.rule(js::Spell::GhostHost).cost, 1.0f) && d.rule(js::Spell::GhostHost).selfPays &&
              Near(d.rule(js::Spell::GhostHost).cooldownS, 0.0f));
    Check("config: chi_homura its own cost, no cooldown",
          Near(d.rule(js::Spell::ChiHomura).cost, 0.0f) && d.rule(js::Spell::ChiHomura).selfPays &&
              Near(d.rule(js::Spell::ChiHomura).cooldownS, 0.0f));
    Check("config: kemuri a smoke bomb or 1 Resolve, no cooldown",
          d.rule(js::Spell::Kemuri).smokeFirst && Near(d.rule(js::Spell::Kemuri).cost, 1.0f) &&
              !d.rule(js::Spell::Kemuri).selfPays && Near(d.rule(js::Spell::Kemuri).cooldownS, 0.0f));
    Check("config: guide free, no cooldown",
          Near(d.rule(js::Spell::Guide).cost, 0.0f) && Near(d.rule(js::Spell::Guide).cooldownS, 0.0f));
    const js::Config c = js::Parse(
        "# jutsu.txt\r\n"
        "cost kemuri 2   # more\n"
        "cooldown ghost_host 5\n"
        "cooldown guide 1\n"
        "cost fury 3\n"       // unknown spell
        "cost kemuri 11\n"    // out of range
        "cooldown kemuri\n"   // no number
        "wobble\n"
        "cooldown chi_homura 0");
    Check("config: words", Near(c.rule(js::Spell::Kemuri).cost, 2.0f) &&
                               Near(c.rule(js::Spell::GhostHost).cooldownS, 5.0f) &&
                               Near(c.rule(js::Spell::Guide).cooldownS, 1.0f) &&
                               Near(c.rule(js::Spell::ChiHomura).cooldownS, 0.0f));
    Check("config: bad lines", c.badLines == 4 && c.firstBad == "cost fury 3");
    Check("config: a bad value keeps the last good", Near(c.rule(js::Spell::Kemuri).cost, 2.0f));
    Check("config: off", !js::Parse("off\n").on);
}

void TestGhostHost() {
    // No cooldowns by default (2026-12-11): cast after cast, Ki the only limit.
    {
        const js::Config none = js::Parse("");
        js::Book n;
        n.Commit(js::Spell::GhostHost, none, 1000);
        Check("ghost: no cooldown by default: again at once",
              n.Decide(js::Spell::GhostHost, none, Have(1001, 2.0f)).refusal == js::Refusal::None &&
                  Near(n.LeftS(js::Spell::GhostHost, 1001), 0.0f));
        Check("ghost: no cooldown, but Ki still limits",
              n.Decide(js::Spell::GhostHost, none, Have(1001, 0.5f)).refusal == js::Refusal::Resolve);
    }
    // A cooldown the player sets (jutsu.txt) still works.
    const js::Config c = js::Parse("cooldown ghost_host 30\n");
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
    const js::Config c = js::Parse("cooldown kemuri 15\n");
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

void TestHachimanRules() {
    Check("fury: no cooldown by default", Near(js::Parse("").rule(js::Spell::Hachiman).cooldownS, 0.0f));
    const js::Config d = js::Parse("cooldown hachiman 60\n");
    Check("fury: 3 Resolve, 60 s set, paid here", Near(d.rule(js::Spell::Hachiman).cost, 3.0f) &&
                                                  Near(d.rule(js::Spell::Hachiman).cooldownS, 60.0f) &&
                                                  !d.rule(js::Spell::Hachiman).selfPays &&
                                                  !d.rule(js::Spell::Hachiman).smokeFirst);
    Check("fury: no flurry key by default", d.flurryKey == 0);
    js::Book b;
    js::Decision x = b.Decide(js::Spell::Hachiman, d, Have(0, 2.9f));
    Check("fury: 2.9 Resolve refused, needs 3", x.refusal == js::Refusal::Resolve && Near(x.need, 3.0f));
    x = b.Decide(js::Spell::Hachiman, d, Have(0, 3.0f, 5));
    Check("fury: 3 Resolve, 3 spent (smoke bombs never pay)",
          x.refusal == js::Refusal::None && x.pay == js::Pay::Resolve && Near(x.resolve, 3.0f));
    b.Commit(js::Spell::Hachiman, d, 1000);
    x = b.Decide(js::Spell::Hachiman, d, Have(60000, 9.0f));
    Check("fury: cooling 59 s later", x.refusal == js::Refusal::Cooldown && Near(x.leftS, 1.0f));
    x = b.Decide(js::Spell::Hachiman, d, Have(61000, 9.0f));
    Check("fury: again after 60 s", x.refusal == js::Refusal::None);
    b.Commit(js::Spell::Hachiman, d, 61000);
    b.Refund(js::Spell::Hachiman);  // no enemy in reach
    Check("fury: refunded with nothing to strike", b.Decide(js::Spell::Hachiman, d, Have(61001, 3.0f)).refusal ==
                                                        js::Refusal::None);
    x = b.Decide(js::Spell::Hachiman, d, Have(61001, 0.0f, 0, true, true));
    Check("fury: infinite Resolve, free", x.refusal == js::Refusal::None && x.pay == js::Pay::Free);
    const js::Config k = js::Parse("key hachiman C35806AF2D079700\nkey kemuri 12\nkey hachiman 0\nkey hachiman zz\n"
                                   "key hachiman 0x1234567890ABCDEF0\n");
    Check("fury: key in hex, only for hachiman, not 0, at most 16 digits",
          k.flurryKey == 0xC35806AF2D079700ull && k.badLines == 4);
    Check("fury: 0x prefix", js::Parse("key hachiman 0x00ff\n").flurryKey == 0xFFull);
    Check("fury: name", std::string(js::SpellName(js::Spell::Hachiman)) == "Hachiman's Fury");
}

hm::Foe F(float dx, float dy, bool ok = true) {
    hm::Foe f;
    f.dx = dx;
    f.dy = dy;
    f.ok = ok;
    return f;
}

void TestHachimanPlan() {
    int order[hm::kMostCuts] = {-1, -1, -1};
    Check("plan: nobody, nothing", hm::Plan(nullptr, 0, order) == 0);
    const hm::Foe far[] = {F(900.0f, 0.0f), F(0.0f, -850.0f)};
    Check("plan: all beyond 8 m, nothing", hm::Plan(far, 2, order) == 0);
    // Jin at 0; A 300 ahead, B 600 ahead, C 200 behind, D down, E far off.
    const hm::Foe foes[] = {F(300.0f, 0.0f), F(600.0f, 0.0f), F(-200.0f, 0.0f), F(100.0f, 0.0f, false),
                            F(5000.0f, 0.0f)};
    const int n = hm::Plan(foes, 5, order);
    Check("plan: three cuts", n == 3);
    Check("plan: nearest first, then nearest to the last", order[0] == 2 && order[1] == 0 && order[2] == 1);
    const hm::Foe two[] = {F(100.0f, 100.0f), F(0.0f, 700.0f)};
    Check("plan: two only", hm::Plan(two, 2, order) == 2 && order[0] == 0 && order[1] == 1);
    // A hop over 8 m from the last ends the chain, though in reach of Jin.
    const hm::Foe hop[] = {F(-700.0f, 0.0f), F(700.0f, 0.0f)};
    Check("plan: a hop over 8 m is not taken", hm::Plan(hop, 2, order) == 1 && order[0] == 0);
    const hm::Foe nan[] = {F(std::nanf(""), 0.0f), F(50.0f, 0.0f)};
    Check("plan: a foe not read is skipped", hm::Plan(nan, 2, order) == 1 && order[0] == 1);
    hm::Foe many[10];
    for (int i = 0; i < 10; ++i) many[i] = F(50.0f * static_cast<float>(i + 1), 0.0f);
    Check("plan: at most three", hm::Plan(many, 10, order) == 3 && order[2] == 2);
}

void TestHachimanChain() {
    hm::StepIn in;
    for (bool& s : in.strikable) s = true;
    hm::Chain c;
    c.Start(3, 1000);
    in.now = 1000;
    hm::StepOut o = c.Step(in);
    Check("chain: the first cut at once", o.act == hm::Act::Cut && o.cut == 0);
    in.dashLive = true;
    in.now = 1400;
    Check("chain: waits while the dash runs", c.Step(in).act == hm::Act::Wait);
    in.dashLive = false;
    in.now = 1500;
    o = c.Step(in);
    Check("chain: the gap after a cut", o.act == hm::Act::Wait);
    in.now = 1650;
    o = c.Step(in);
    Check("chain: then the second", o.act == hm::Act::Cut && o.cut == 1);
    in.strikable[2] = false;  // the third fell meanwhile
    in.now = 1700;
    c.Step(in);  // its dash ended
    in.now = 1900;
    o = c.Step(in);
    Check("chain: a fallen target is skipped", o.act == hm::Act::Skip && o.cut == 2);
    in.now = 1950;
    o = c.Step(in);
    Check("chain: then done", o.act == hm::Act::Done && !c.live() && c.made() == 2 && c.skipped() == 1);
    Check("chain: nothing after", c.Step(in).act == hm::Act::Wait);
    // A dash that hangs is let go at its time.
    c.Start(2, 0);
    in = hm::StepIn{};
    for (bool& s : in.strikable) s = true;
    c.Step(in);
    in.dashLive = true;
    in.now = hm::kCutMostMs + 1;
    o = c.Step(in);
    Check("chain: a hung dash is let go", o.letGo && c.live());
    in.dashLive = false;
    in.now += hm::kGapMs;
    Check("chain: and the next goes", c.Step(in).act == hm::Act::Cut);
    // Mushin's own dash took over: the chain ends, the dash is not let go.
    in.dashLive = true;
    in.dashOurs = false;
    in.now += 10;
    o = c.Step(in);
    Check("chain: taken by Mushin's own dash", o.act == hm::Act::Taken && !o.letGo && !c.live());
    // Its whole time.
    c.Start(3, 0);
    in = hm::StepIn{};
    for (bool& s : in.strikable) s = true;
    c.Step(in);
    in.dashLive = true;
    in.now = hm::kChainMostMs + 1;
    o = c.Step(in);
    Check("chain: its time over", o.act == hm::Act::TimedOut && o.letGo && !c.live());
    c.Start(0, 0);
    Check("chain: no cuts, not live", !c.live() && c.Step(in).act == hm::Act::Wait);
    c.Start(9, 0);
    Check("chain: at most five (an empowered chain)", c.cuts() == hm::kMostCutsEmpowered);
    // The path: the game's flurry only with a key the katana has and the ask ready.
    Check("path: no key, dashes", !hm::TryFlurry(0, true, true));
    Check("path: key not on the katana, dashes", !hm::TryFlurry(0x1234, false, true));
    Check("path: the ask's code not as expected, dashes", !hm::TryFlurry(0x1234, true, false));
    Check("path: all three, the flurry", hm::TryFlurry(0x1234, true, true));
    Check("pulse: rising, at most 1", hm::CutPulse(0) < hm::CutPulse(1) && hm::CutPulse(1) < hm::CutPulse(2) &&
                                          hm::CutPulse(5) <= 1.0f);
}

// Genjutsu (Genjutsu.h): 2 Resolve spent here when it is armed, no cooldown.
void TestGenjutsu() {
    js::Spell s = js::Spell::Count;
    Check("genjutsu: its id", js::SpellOfId("genjutsu", &s) && s == js::Spell::Genjutsu);
    Check("genjutsu: its name", std::string(js::SpellName(js::Spell::Genjutsu)) == "Genjutsu");
    const js::Config d = js::Parse("");
    Check("genjutsu: 2 Resolve, no cooldown, paid here",
          Near(d.rule(js::Spell::Genjutsu).cost, 2.0f) && Near(d.rule(js::Spell::Genjutsu).cooldownS, 0.0f) &&
              !d.rule(js::Spell::Genjutsu).selfPays && !d.rule(js::Spell::Genjutsu).smokeFirst);
    js::Book b;
    Check("genjutsu: 1.5 is not enough",
          b.Decide(js::Spell::Genjutsu, d, Have(0, 1.5f)).refusal == js::Refusal::Resolve);
    const js::Decision x = b.Decide(js::Spell::Genjutsu, d, Have(0, 2.0f));
    Check("genjutsu: 2 casts, 2 paid", x.refusal == js::Refusal::None && x.pay == js::Pay::Resolve &&
                                           Near(x.resolve, 2.0f));
    b.Commit(js::Spell::Genjutsu, d, 0);
    Check("genjutsu: again at once", b.Decide(js::Spell::Genjutsu, d, Have(1, 2.0f)).refusal == js::Refusal::None);
    Check("genjutsu: jutsu.txt's cost", Near(js::Parse("cost genjutsu 1\n").rule(js::Spell::Genjutsu).cost, 1.0f));
}

void TestSpiritDog() {
    js::Spell s = js::Spell::Count;
    Check("dog: its id", js::SpellOfId("spirit_dog", &s) && s == js::Spell::SpiritDog);
    Check("dog: no cooldown by default", Near(js::Parse("").rule(js::Spell::SpiritDog).cooldownS, 0.0f));
    const js::Config d = js::Parse("cooldown spirit_dog 45\n");
    Check("dog: 2 Resolve, 45 s set, paid here", Near(d.rule(js::Spell::SpiritDog).cost, 2.0f) &&
                                                 Near(d.rule(js::Spell::SpiritDog).cooldownS, 45.0f) &&
                                                 !d.rule(js::Spell::SpiritDog).selfPays);
    js::Book b;
    js::Decision x = b.Decide(js::Spell::SpiritDog, d, Have(0, 1.5f));
    Check("dog: 1.5 Resolve refused", x.refusal == js::Refusal::Resolve && Near(x.need, 2.0f));
    x = b.Decide(js::Spell::SpiritDog, d, Have(0, 2.0f));
    Check("dog: 2 Resolve, 2 to pay", x.refusal == js::Refusal::None && x.pay == js::Pay::Resolve &&
                                          Near(x.resolve, 2.0f));
    b.Commit(js::Spell::SpiritDog, d, 0);
    Check("dog: cooling 44 s later", b.Decide(js::Spell::SpiritDog, d, Have(44000, 5.0f)).refusal ==
                                         js::Refusal::Cooldown);
    Check("dog: again at 45 s", b.Decide(js::Spell::SpiritDog, d, Have(45000, 5.0f)).refusal == js::Refusal::None);
    Check("dog: its cooldown is its own", b.Decide(js::Spell::Hachiman, d, Have(1000, 5.0f)).refusal ==
                                              js::Refusal::None);
    const js::Config c = js::Parse("cost spirit_dog 1\ncooldown spirit_dog 10\n");
    Check("dog: jutsu.txt", Near(c.rule(js::Spell::SpiritDog).cost, 1.0f) &&
                                Near(c.rule(js::Spell::SpiritDog).cooldownS, 10.0f) && c.badLines == 0);
    // The kind.
    sd::Candidate none[2];
    Check("pick: nothing seen, nothing", sd::Pick(none, 0) < 0 && sd::Pick(none, 2) < 0);
    sd::Candidate k[5];
    k[0] = sd::Candidate{0x10, 10, true};          // a brute
    k[1] = sd::Candidate{0x20, sd::kOniDog, true};
    k[2] = sd::Candidate{0x30, sd::kWolf, true};
    k[3] = sd::Candidate{0x40, sd::kDog, false};   // not loaded
    k[4] = sd::Candidate{0, sd::kDog, true};       // no kind
    Check("pick: a wolf before an Oni dog, a dog only if it may spawn", sd::Pick(k, 5) == 2);
    k[3].maySpawn = true;
    Check("pick: a dog first", sd::Pick(k, 5) == 3);
    sd::Candidate only[1] = {sd::Candidate{0x50, sd::kOniDog, true}};
    Check("pick: an Oni dog if that is all", sd::Pick(only, 1) == 0);
    sd::Candidate unseen[1] = {sd::Candidate{0x60, -1, true}};
    Check("pick: a kind never seen spawned is not a dog", sd::Pick(unseen, 1) < 0);
    // Its life.
    sd::Life life;
    sd::In in;
    Check("life: idle does nothing", life.Step(in) == sd::Do::Nothing);
    life.Made(1000);
    in.now = 2000;
    Check("life: waits to appear", life.Step(in) == sd::Do::Nothing && life.state() == sd::State::Waiting);
    in.appeared = true;
    in.now = 3000;
    Check("life: appeared: turned", life.Step(in) == sd::Do::Turn && life.state() == sd::State::Out);
    in.appeared = false;
    in.now = 3000 + sd::kOutMs - 1;
    Check("life: out for 20 s", life.Step(in) == sd::Do::Nothing);
    in.now = 3000 + sd::kOutMs;
    Check("life: let go at 20 s", life.Step(in) == sd::Do::Release && life.state() == sd::State::Idle);
    life.Made(0);
    in = sd::In{};
    in.never = true;
    Check("life: never appeared: refunded", life.Step(in) == sd::Do::Refund && life.state() == sd::State::Idle);
    life.Made(0);
    in = sd::In{};
    in.appeared = true;
    life.Step(in);
    in.appeared = false;
    in.died = true;
    in.now = 5000;
    Check("life: it fell: forgotten", life.Step(in) == sd::Do::Gone);
    life.Made(0);
    in = sd::In{};
    in.appeared = true;
    life.Step(in);
    in.appeared = false;
    in.jinDown = true;
    in.now = 100;
    Check("life: Jin down: let go", life.Step(in) == sd::Do::Release);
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
    TestHachimanRules();
    TestHachimanPlan();
    TestHachimanChain();
    TestSpiritDog();
    TestGenjutsu();
    TestFeel();
    std::printf("jutsu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
