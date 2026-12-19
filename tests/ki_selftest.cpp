// Offline checks for Ki (src/game/Ki.h): the pool (pay, refund, drain to zero, keys = floor, the
// cooldown, free), the gains and the regen's ceiling, the floor after a load, ki.txt's words,
// the out-of-combat clock and the texts the player reads.
//
//   build\bin\ki_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/Ki.h"

using namespace tsv::ki;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

void TestDefaults() {
    const Config c;
    Check("defaults: on", c.on && !c.free);
    Check("defaults: 5 keys, start 3, floor 2", Near(c.most, 5) && Near(c.start, 3) && Near(c.floor, 2));
    Check("defaults: whole keys", Near(c.cost(Ability::Mushin).ki, 1) && Near(c.cost(Ability::KageKubi).ki, 1) &&
                                      Near(c.cost(Ability::GhostHost).ki, 2) && Near(c.cost(Ability::Genjutsu).ki, 2) &&
                                      Near(c.cost(Ability::Raiken).ki, 1) && Near(c.cost(Ability::Kanashibari).ki, 1));
    // The onryō's arts (docs/JUTSU-TREE.md 0): 1 each, Ikazuchi and Tsukumo 2.
    for (Ability a : {Ability::Urami, Ability::Sumigakure, Ability::Gofu, Ability::Hitodama, Ability::Onibi,
                      Ability::Kagefumi, Ability::Reigan, Ability::Nukegara, Ability::Shijima}) {
        Check((std::string("defaults: 1 key: ") + AbilityId(a)).c_str(), Near(c.cost(a).ki, 1));
    }
    Check("defaults: Ikazuchi and Tsukumo 2", Near(c.cost(Ability::Ikazuchi).ki, 2) && Near(c.cost(Ability::Tsukumo).ki, 2));
    Check("defaults: Iai 1 a kill (2026-12-18: the flash's chain)", Near(c.cost(Ability::Iai).ki, 1));
    Check("defaults: gadgets pay, 1 each, a kunai a fifth",
          c.gadgets && Near(c.cost(Ability::Arrow).ki, 1) && Near(c.cost(Ability::Smoke).ki, 1) &&
              Near(c.cost(Ability::Bomb).ki, 1) && Near(c.cost(Ability::Gourd).ki, 1) &&
              Near(c.cost(Ability::Kunai).ki, 0.2f));
    Check("defaults: gains", Near(c.gain(Source::PerfectParry), 0.5f) && Near(c.gain(Source::PerfectDodge), 0.4f) &&
                                 Near(c.gain(Source::Parry), 0.1f) && Near(c.gain(Source::Kill), 0.25f));
    Check("defaults: regen 0.05 to 1 key", Near(c.regen(), 0.05f) && Near(c.regenTo, 1.0f));
    Check("defaults: Mushin costs once, nothing a cut (a toggle by the kick)",
          Near(c.mushinDrain, 0) && Near(c.mushinSwing, 0.0f));
    Check("defaults: no Ki cooldowns (stage 1)", c.cost(Ability::Hachiman).cooldownMs == 0);
    Pool p;
    Check("defaults: the pool starts at `start`", Near(p.Have(), 3) && p.Keys() == 3);
}

// The rows' ids: each reads back, each has a name, and the four replaced spells' old ids (a player's
// ki.txt) are the arts that took their places.
void TestIds() {
    for (int i = 0; i < kAbilities; ++i) {
        const Ability a = static_cast<Ability>(i);
        Ability back = Ability::Count;
        Check((std::string("ids: round trip: ") + AbilityId(a)).c_str(),
              AbilityOfId(AbilityId(a), &back) && back == a && std::strcmp(AbilityName(a), "?") != 0);
    }
    const struct {
        const char* old;
        Ability now;
    } olds[] = {{"chi_homura", Ability::Urami}, {"kemuri", Ability::Sumigakure}, {"hachiman", Ability::Ikazuchi},
                {"spirit_dog", Ability::Tsukumo}};
    for (const auto& o : olds) {
        Ability a = Ability::Count;
        Check((std::string("ids: old ") + o.old).c_str(), AbilityOfId(o.old, &a) && a == o.now);
    }
    const Config c = Parse("cost chi_homura 2\ncost urami 3\ncooldown kemuri 4\n");
    Check("ids: an old and a new id are one row", Near(c.cost(Ability::Urami).ki, 3) && c.badLines == 0 &&
                                                      c.cost(Ability::Sumigakure).cooldownMs == 4000);
}

void TestKeys() {
    Check("keys: floor", KeysOf(2.7f) == 2 && KeysOf(0.0f) == 0 && KeysOf(-1.0f) == 0);
    Check("keys: 0.9999 is a key", KeysOf(0.9999f) == 1 && KeysOf(2.9995f) == 3);
    Check("keys: part", Near(PartOf(2.25f), 0.25f) && Near(PartOf(3.0f), 0.0f));
}

void TestPay() {
    Pool p;
    Config c;
    c.start = 2.0f;
    p.Configure(c, true);
    Ask ask;
    Check("pay: 1 of 2", p.Pay(Ability::ChiHomura, 1000, -1.0f, &ask) && ask.ok && Near(p.Have(), 1));
    Check("pay: ikazuchi 2 of 1 refused", !p.Pay(Ability::Ikazuchi, 1000, -1.0f, &ask) &&
                                              ask.why == Refusal::NotEnough && Near(ask.need, 2) &&
                                              Near(ask.have, 1) && Near(p.Have(), 1));
    Check("pay: can pay asks the same", !p.CanPay(Ability::Hachiman, 1000).ok &&
                                            p.CanPay(Ability::KageKubi, 1000).ok);
    Check("pay: refund", Near(p.Refund(Ability::ChiHomura), 1) && Near(p.Have(), 2));
    Check("pay: refund twice gives nothing", Near(p.Refund(Ability::ChiHomura), 0) && Near(p.Have(), 2));
    Check("pay: refund of a refused pay gives nothing", Near(p.Refund(Ability::Hachiman), 0));
    Check("pay: an amount given", p.Pay(Ability::Kemuri, 1000, 0.5f) && Near(p.Have(), 1.5f));
    // A float sum just under a key still pays a key.
    Config d;
    d.start = 0.9995f;
    p.Configure(d, true);
    Check("pay: 0.9995 pays 1", p.Pay(Ability::KageKubi, 1000) && p.Have() <= 0.0f);
    // A cost of 0 always goes.
    Check("pay: cost 0 at 0", p.Pay(Ability::Iai, 1000, 0.0f) && Near(p.Have(), 0));
}

// The extra slot (2026-12-18, the challenge's grant for the Iai chain): one more than `most` while
// given, filled; taken away, Ki over `most` trimmed.
void TestExtraMost() {
    Pool p;
    Config c;
    c.most = 5.0f;
    c.start = 3.0f;
    p.Configure(c, true);
    Check("extra: none at first", Near(p.Most(), 5) && Near(p.ExtraMost(), 0));
    Check("extra: one more slot", Near(p.SetExtraMost(1.0f), 0) && Near(p.Most(), 6));
    Check("extra: filled to it", Near(p.Fill(), 3) && Near(p.Have(), 6));
    Check("extra: a gain stops at it", Near(p.Earn(Source::Kill), 0) && Near(p.Have(), 6));
    Check("extra: a new ki.txt keeps it", (p.Configure(c, false), Near(p.Have(), 6) && Near(p.Most(), 6)));
    Check("extra: paid from it", p.Pay(Ability::Iai, 1000) && Near(p.Have(), 5));
    Check("extra: taken away, nothing over most", Near(p.SetExtraMost(0.0f), 0) && Near(p.Have(), 5) && Near(p.Most(), 5));
    p.SetExtraMost(1.0f);
    p.Fill();
    Check("extra: taken away full, trimmed", Near(p.SetExtraMost(0.0f), 1) && Near(p.Have(), 5));
    Check("extra: not a number is none", (p.SetExtraMost(NAN), Near(p.Most(), 5)));
}

// ki levels (docs/KI-LEVELS.md 6): the worn gear's Ki slots over `most`, beside the extra slot.
void TestGearMost() {
    Pool p;
    Config c;
    c.start = 5.0f;
    p.Configure(c, true);
    Check("gear: none at first", Near(p.GearMost(), 0) && Near(p.Most(), 5));
    Check("gear: one slot", Near(p.SetGearMost(1.0f), 0) && Near(p.Most(), 6) && Near(p.Have(), 5));
    Check("gear: filled to it", Near(p.Fill(), 1) && Near(p.Have(), 6));
    Check("gear: at most 2", (p.SetGearMost(5.0f), Near(p.GearMost(), 2) && Near(p.Most(), 7)));
    Check("gear: with the extra slot too", (p.SetExtraMost(1.0f), Near(p.Most(), 8)));
    Check("gear: a new ki.txt keeps it", (p.Configure(c, false), Near(p.Most(), 8)));
    p.SetExtraMost(0.0f);
    p.Fill();
    Check("gear: taken off full, trimmed", Near(p.SetGearMost(0.0f), 2) && Near(p.Have(), 5) && Near(p.Most(), 5));
    Check("gear: not a number is none", (p.SetGearMost(NAN), Near(p.Most(), 5)));
    Check("gear: below 0 is none", (p.SetGearMost(-1.0f), Near(p.GearMost(), 0)));
}

void TestCooldown() {
    Pool p;
    Config c;
    c.start = 5.0f;
    c.costs[static_cast<int>(Ability::KageKubi)].cooldownMs = 4000;
    p.Configure(c, true);
    Check("cooldown: first", p.Pay(Ability::KageKubi, 10000));
    Ask ask;
    Check("cooldown: refused", !p.Pay(Ability::KageKubi, 11000, -1.0f, &ask) &&
                                   ask.why == Refusal::Cooldown && ask.leftMs == 3000);
    Check("cooldown: another ability goes", p.Pay(Ability::ChiHomura, 11000));
    Check("cooldown: over", p.Pay(Ability::KageKubi, 14000));
    p.Refund(Ability::KageKubi);
    Check("cooldown: a refund clears it", p.Pay(Ability::KageKubi, 14001));
}

void TestDrain() {
    Pool p;
    Config c;
    c.start = 1.0f;
    p.Configure(c, true);
    float took = 0.0f;
    for (int i = 0; i < 9; ++i) took += p.Drain(Ability::Mushin, 0.1f);
    Check("drain: steps", Near(took, 0.9f) && Near(p.Have(), 0.1f));
    Check("drain: to zero, no further", Near(p.Drain(Ability::Mushin, 0.5f), 0.1f) && Near(p.Have(), 0));
    Check("drain: nothing at zero", Near(p.Drain(Ability::GhostHost, 0.25f), 0));
    Check("drain: nothing asked", Near(p.Drain(Ability::GhostHost, 0.0f), 0) && Near(p.Drain(Ability::GhostHost, -1.0f), 0));
}

void TestFree() {
    Pool p;
    Config c = Parse("free\nstart 0");
    p.Configure(c, true);
    Check("free: parsed", c.free && Near(c.start, 0));
    Check("free: hachiman at 0", p.Pay(Ability::Hachiman, 1) && Near(p.Have(), 0));
    Check("free: the drain takes nothing", Near(p.Drain(Ability::Mushin, 0.3f), 0.3f) && Near(p.Have(), 0));
    Check("free: nothing to refund", Near(p.Refund(Ability::Hachiman), 0));
}

void TestEarn() {
    Pool p;
    Config c;
    c.start = 0.0f;
    p.Configure(c, true);
    p.Earn(Source::PerfectParry);
    p.Earn(Source::Kill);
    Check("earn: a perfect parry and a kill", Near(p.Have(), 0.75f) && p.Keys() == 0);
    p.Earn(Source::Kill);
    Check("earn: a key", p.Keys() == 1);
    for (int i = 0; i < 40; ++i) p.Earn(Source::PerfectParry);
    Check("earn: capped at most", Near(p.Have(), 5) && Near(p.Earn(Source::Kill), 0));
    const uint32_t v = p.Version();
    p.Earn(Source::Kill);
    Check("earn: full changes nothing", p.Version() == v);
}

void TestRegenAndFloor() {
    Pool p;
    Config c;
    c.start = 0.0f;
    p.Configure(c, true);
    p.Regen(10000);  // 10 s at 0.05
    Check("regen: 0.5 in 10 s", Near(p.Have(), 0.5f));
    p.Regen(60000);
    Check("regen: up to 1 key only", Near(p.Have(), 1.0f));
    p.Earn(Source::PerfectParry);
    p.Regen(60000);
    Check("regen: never takes away", Near(p.Have(), 1.5f));
    Check("floor: raised to 2", Near(p.Floor(), 0.5f) && Near(p.Have(), 2.0f));
    p.Earn(Source::PerfectParry);
    p.Earn(Source::PerfectParry);
    Check("floor: more is kept", Near(p.Floor(), 0) && Near(p.Have(), 3.0f));
    Config smaller;
    smaller.most = 2.0f;
    p.Configure(smaller, false);
    Check("configure: kept but under most", Near(p.Have(), 2.0f));
}

// The koiguchi's boost (2026-12-18): in combat, the hilt pushed up, Ki fills at regen x
// koiguchi_regen, up to the most; nothing out of combat or with Jin down.
void TestKoiguchi() {
    Pool p;
    Config c;
    c.start = 1.0f;
    p.Configure(c, true);
    Check("koiguchi: x2 by default", Near(c.koiguchiRegen, 2.0f));
    p.KoiguchiRegen(10000);  // 10 s at 0.1
    Check("koiguchi: 1 Ki in 10 s", Near(p.Have(), 2.0f));
    p.KoiguchiRegen(600000);
    Check("koiguchi: up to the most, past regen_to", Near(p.Have(), 5.0f));
    Config none;
    none.koiguchiRegen = 0.0f;
    none.start = 1.0f;
    Pool q;
    q.Configure(none, true);
    Check("koiguchi: 0 adds nothing", Near(q.KoiguchiRegen(10000), 0.0f) && Near(q.Have(), 1.0f));

    KoiguchiBoost b;
    BoostOut o = b.Update(1000, true, false, false);
    Check("boost: out of combat: nothing", !o.on && !o.began);
    o = b.Update(1100, true, true, false);
    Check("boost: in combat with the hilt up: begins", o.on && o.began && b.since() == 1100);
    o = b.Update(1200, true, true, false);
    Check("boost: goes on, begun once", o.on && !o.began);
    o = b.Update(2000, false, true, false);
    Check("boost: the hilt down: 1 s more", o.on);
    o = b.Update(2201, false, true, false);
    Check("boost: ... then ends", !o.on && o.ended);
    o = b.Update(3000, false, true, false);
    Check("boost: no hilt, no boost", !o.on && !o.ended);
    b.Update(4000, true, true, false);
    o = b.Update(4100, true, true, true);
    Check("boost: Jin down ends it", !o.on && o.ended);
    b.Update(5000, true, true, false);
    o = b.Update(5100, true, false, false);
    Check("boost: combat over ends it", !o.on && o.ended);
    // A flick: up for one look, then the window.
    KoiguchiBoost f;
    o = f.Update(6000, true, true, false);
    Check("boost: a flick begins it", o.began);
    o = f.Update(6900, false, true, false);
    Check("boost: a flick lasts the window", o.on);

    Check("parse: koiguchi_regen", Near(Parse("koiguchi_regen 3").koiguchiRegen, 3.0f) &&
                                       Near(Parse("koiguchi_regen 0").koiguchiRegen, 0.0f));
    const Config bad = Parse("koiguchi_regen 50");
    Check("parse: koiguchi_regen out of range", Near(bad.koiguchiRegen, 2.0f) && bad.badLines == 1);
}

void TestCalm() {
    Calm calm;
    const uint64_t t = 100000;
    Check("calm: not at the first look", !calm.Update(t, false, 10000));
    Check("calm: not yet", !calm.Update(t + 9000, false, 10000));
    Check("calm: after 10 s", calm.Update(t + 10000, false, 10000));
    Check("calm: combat", !calm.Update(t + 11000, true, 10000));
    Check("calm: the clock again", !calm.Update(t + 15000, false, 10000) && calm.Update(t + 21000, false, 10000));
}

void TestParse() {
    Config c = Parse("");
    Check("parse: empty is the defaults", c.on && !c.free && c.badLines == 0 && Near(c.most, 5));
    c = Parse("off");
    Check("parse: off", !c.on);
    c = Parse("OFF # the old path\n");
    Check("parse: any case, a comment", !c.on && c.badLines == 0);
    c = Parse("most 7\nstart 4\nfloor 1\nregen 0.1\nregen_to 2\ncalm 5\n");
    Check("parse: numbers", Near(c.most, 7) && Near(c.start, 4) && Near(c.floor, 1) && Near(c.regen(), 0.1f) &&
                                Near(c.regenTo, 2) && c.calmMs == 5000 && c.badLines == 0);
    c = Parse("cost hachiman 2\ncost chi_homura 0.5\ncooldown kage_kubi 3.5\ngain kill 0.5\n");
    Check("parse: the tables", Near(c.cost(Ability::Hachiman).ki, 2) && Near(c.cost(Ability::ChiHomura).ki, 0.5f) &&
                                   c.cost(Ability::KageKubi).cooldownMs == 3500 && Near(c.gain(Source::Kill), 0.5f));
    c = Parse("mushin_drain 3\nmushin_swing 0.35");
    Check("parse: Mushin", Near(c.mushinDrain, 3) && Near(c.mushinSwing, 0.35f));
    c = Parse("gadgets ammo");
    Check("parse: the old ammunition", c.on && !c.gadgets && c.badLines == 0);
    c = Parse("gadgets ammo\ngadgets ki");
    Check("parse: Ki again", c.gadgets && c.badLines == 0);
    c = Parse("cost arrow 0\ncost kunai 0.5\ncost smoke 2\ncost bomb 3\ncost gourd 1.5");
    Check("parse: the gadgets' prices", Near(c.cost(Ability::Arrow).ki, 0) && Near(c.cost(Ability::Kunai).ki, 0.5f) &&
                                            Near(c.cost(Ability::Smoke).ki, 2) && Near(c.cost(Ability::Bomb).ki, 3) &&
                                            Near(c.cost(Ability::Gourd).ki, 1.5f) && c.badLines == 0);
    c = Parse("gadgets\ngadgets free\ncooldown arrow 2");
    Check("parse: a gadget has no cooldown, and only the two words", c.badLines == 3 && c.gadgets &&
                                                                         c.cost(Ability::Arrow).cooldownMs == 0);
    c = Parse("most 99\ncost nobody 1\ngain regen 1\nloud\ncost hachiman\n");
    Check("parse: bad lines kept out", c.badLines == 5 && Near(c.most, 5) && c.firstBad == "most 99" &&
                                           Near(c.regen(), 0.05f));
    c = Parse("most 3\nstart 5\nfloor 4");
    Check("parse: start and floor under most", Near(c.start, 3) && Near(c.floor, 3));
    c = Parse("start 2\r\nfree\r\n");
    Check("parse: CRLF", Near(c.start, 2) && c.free);
}

void TestTexts() {
    char text[128];
    MeterText(2.6f, 5.0f, text, sizeof(text));
    Check("meter: keys and the bar", std::strcmp(text, "Ki [##---] 2/5, next 60%") == 0);
    MeterText(3.0f, 5.0f, text, sizeof(text));
    Check("meter: whole", std::strcmp(text, "Ki [###--] 3/5") == 0);
    MeterText(5.0f, 5.0f, text, sizeof(text));
    Check("meter: full", std::strcmp(text, "Ki [#####] 5/5") == 0);
    Ask ask;
    ask.ok = false;
    ask.why = Refusal::NotEnough;
    ask.have = 0.9f;
    ask.need = 1.0f;
    RefuseText("Chi-Homura", ask, text, sizeof(text));
    Check("refuse: the owner's case", std::strcmp(text, "Chi-Homura: 1 Ki, you have 0 (+0.9)") == 0);
    ask.have = 1.0f;
    ask.need = 3.0f;
    RefuseText("Hachiman's Fury", ask, text, sizeof(text));
    Check("refuse: keys", std::strcmp(text, "Hachiman's Fury: 3 Ki, you have 1") == 0);
    ask.have = 0.1f;
    ask.need = 0.2f;
    RefuseText("Kunai", ask, text, sizeof(text));
    Check("refuse: a fifth", std::strcmp(text, "Kunai: 0.2 Ki, you have 0 (+0.1)") == 0);
    ask.why = Refusal::Cooldown;
    ask.leftMs = 4200;
    RefuseText("Chi-Homura", ask, text, sizeof(text));
    Check("refuse: cooldown", std::strcmp(text, "Chi-Homura: 4.2 s") == 0);
    ask.why = Refusal::NoTarget;  // Kage-Kubi with the tanto in the hand (2026-12-11)
    RefuseText("Kage-Kubi", ask, text, sizeof(text));
    Check("refuse: no target", std::strcmp(text, "Kage-Kubi: no target in front") == 0 &&
                                   std::strcmp(RefusalName(Refusal::NoTarget), "no target in front") == 0);
    ask.why = Refusal::Seen;  // Kage-Kubi's enemies all aware, none in its smoke (2026-12-16)
    RefuseText("Kage-Kubi", ask, text, sizeof(text));
    Check("refuse: seen", std::strcmp(text, "Kage-Kubi: they see you") == 0 &&
                              std::strcmp(RefusalName(Refusal::Seen), "the enemies in front are aware") == 0);
    ask.why = Refusal::NotEnough;
    ask.have = 0.9f;
    ask.need = 1.0f;
    RefuseLine("Chi-Homura", ask, 5.0f, text, sizeof(text));
    Check("refuse: the log line",
          std::strcmp(text, "ki: Chi-Homura REFUSED: not enough Ki (have 0.90, need 1, keys 0/5)") == 0);
}

void TestReadout() {
    Readout r;
    char text[96];
    ReadoutIn in;
    in.now = 1000;
    in.have = 2.0f;
    ReadoutOut out = r.Update(in, text, sizeof(text));
    Check("readout: nothing to say", !out.show);
    in.now = 1100;
    in.changed = true;
    out = r.Update(in, text, sizeof(text));
    Check("readout: a change shows it", out.show && out.began && out.redraw &&
                                            std::strcmp(text, "Ki [##---] 2/5") == 0);
    in.changed = false;
    in.now = 1200;
    out = r.Update(in, text, sizeof(text));
    Check("readout: the same text not drawn again at once", out.show && !out.redraw);
    in.now = 3200;
    out = r.Update(in, text, sizeof(text));
    Check("readout: gone after the linger", !out.show && out.ended);
    in.now = 4000;
    in.refusal = "Chi-Homura: 1 key, you have 0";
    out = r.Update(in, text, sizeof(text));
    Check("readout: a refusal over the meter", out.show && std::strcmp(text, "Chi-Homura: 1 key, you have 0") == 0);
    in.refusal = nullptr;
    in.now = 5600;
    out = r.Update(in, text, sizeof(text));
    Check("readout: then the meter", out.show && std::strncmp(text, "Ki [", 4) == 0);
    in.now = 20000;
    in.running = true;
    in.keyGained = true;
    in.have = 3.0f;
    out = r.Update(in, text, sizeof(text));
    Check("readout: running, +key", out.show && std::strcmp(text, "Ki [###--] 3/5  +1 Ki") == 0);
}

}  // namespace

int main() {
    TestExtraMost();
    TestGearMost();
    TestDefaults();
    TestIds();
    TestKeys();
    TestPay();
    TestCooldown();
    TestDrain();
    TestFree();
    TestEarn();
    TestRegenAndFloor();
    TestKoiguchi();
    TestCalm();
    TestParse();
    TestTexts();
    TestReadout();
    std::printf("ki_selftest: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
