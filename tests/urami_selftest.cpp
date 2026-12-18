// Offline checks for Urami, the onryō's blade empowerment (src/game/Urami.h; docs/JUTSU-TREE.md
// 2.3): urami.txt, Chi-Homura's settings as Urami's, the marks and the burst, Ki for a burst, hits to
// kill while lit, the flare, the hum, and the II and III upgrades' pure parts.
//
//   build\bin\urami_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/Urami.h"

namespace ur = tsv::urami;
namespace hk = tsv::hitskill;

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

bool Near(double a, double b, double within) { return std::fabs(a - b) <= within; }

void TestSettings() {
    const ur::Settings none = ur::Parse(false, "");
    Check("file: none is the old Chi-Homura", !none.on);
    const ur::Settings empty = ur::Parse(true, "");
    Check("file: empty is Urami with its defaults",
          empty.on && empty.marks == 3 && Near(empty.burstKi, 0.1, 1e-6) && Near(empty.burstStrikes, 1.0, 1e-6) &&
              empty.less == 1 && empty.toughLeast == 4 && empty.stun && Near(empty.markLifeS, 30.0, 1e-6) &&
              !empty.aura && empty.hum && empty.rank == 1 && Near(empty.tatariCm, 300.0, 1e-3) && empty.badLines == 0);
    Check("file: `off`", !ur::Parse(true, "off\n").on && ur::Parse(true, "on\n").on);
    const ur::Settings s = ur::Parse(true,
                                     "marks 4\nburst_ki 0.25\nburst_strikes 2\nless 2\ntough_least 5\nstun 0\n"
                                     "mark_life 12\naura 1\nhum 0\nrank 2\ntatari 4.5   # a comment\nMARKS=5\n");
    Check("file: every word", s.on && s.marks == 5 && Near(s.burstKi, 0.25, 1e-6) && Near(s.burstStrikes, 2.0, 1e-6) &&
                                  s.less == 2 && s.toughLeast == 5 && !s.stun && Near(s.markLifeS, 12.0, 1e-6) && s.aura &&
                                  !s.hum && s.rank == 2 && Near(s.tatariCm, 450.0, 1e-3) && s.badLines == 0);
    const ur::Settings bad = ur::Parse(true, "marks 9\nmarks 2.5\nburst_ki -1\nless 4\nrank 0\nstun maybe\nloud\n");
    Check("file: out of range or unknown: the defaults kept, counted", bad.on && bad.marks == 3 &&
                                                                            Near(bad.burstKi, 0.1, 1e-6) && bad.less == 1 &&
                                                                            bad.rank == 1 && bad.stun && bad.badLines == 7 &&
                                                                            bad.firstBad == "marks 9");
    Check("file: the same text, the same settings", ur::Parse(true, "marks 4\n") == ur::Parse(true, "marks 4\n") &&
                                                      !(ur::Parse(true, "marks 4\n") == ur::Parse(true, "marks 5\n")));
}

void TestChiHomura() {
    tsv::chihomura::Settings chi;
    chi.steal = 0.25f;
    chi.auraFx = 7;
    chi.fxAura = 6;
    chi.aura.Add(0x1234);
    chi.drainFx = 3;
    const tsv::chihomura::Settings off = ur::AdjustChi(chi, ur::Parse(false, ""));
    Check("chi-homura: off leaves it as it was", off.steal == 0.25f && off.auraFx == 7 && off.fxAura == 6 &&
                                                     off.aura.count == 1 && off.drainFx == 3 && off.drain == chi.drain);
    const tsv::chihomura::Settings u = ur::AdjustChi(chi, ur::Parse(true, ""));
    Check("chi-homura: Urami heals nothing (Hitodama II has the life steal)", u.steal == 0.0f && u.drain == 0 &&
                                                                                  u.drainFx == -1);
    Check("chi-homura: the blade only, no aura", u.auraFx == -1 && u.fxAura == 0 && u.aura.count == 0);
    Check("chi-homura: the blade's fire and colour kept", u.bladeFx == chi.bladeFx && u.fxColor == chi.fxColor &&
                                                            u.fxPoints == chi.fxPoints && u.cost == chi.cost);
    const tsv::chihomura::Settings withAura = ur::AdjustChi(chi, ur::Parse(true, "aura 1\n"));
    Check("chi-homura: `aura 1` keeps the fire round the body", withAura.auraFx == 7 && withAura.fxAura == 6 &&
                                                                  withAura.steal == 0.0f);
}

void TestMarks() {
    Check("burst at: 3 marks, 2 with two hands", ur::BurstAt(3, 1.0f) == 3 && ur::BurstAt(3, 1.5f) == 2);
    Check("burst at: never under 1, never over the marks", ur::BurstAt(2, 4.0f) == 1 && ur::BurstAt(4, 0.5f) == 4 &&
                                                              ur::BurstAt(3, NAN) == 3 && ur::BurstAt(0, 1.0f) == 1);
    ur::Marks m;
    const uint64_t life = 30000;
    const uintptr_t a = 0x1000, b = 0x2000;
    ur::CutOut o = m.Land(a, 1000, 3, life);
    Check("marks: the first cut marks", o.cut == ur::Cut::Marked && o.marks == 1);
    o = m.Land(b, 1100, 3, life);
    Check("marks: each enemy his own", o.cut == ur::Cut::Marked && o.marks == 1 && m.CountOf(a, 1100, life) == 1);
    o = m.Land(a, 1200, 3, life);
    Check("marks: the second", o.cut == ur::Cut::Marked && o.marks == 2 && m.Carrying(1200, life) == 2);
    o = m.Land(a, 1300, 3, life);
    Check("marks: the third bursts, the marks spent", o.cut == ur::Cut::Burst && o.marks == 0 && m.CountOf(a, 1300, life) == 0);
    o = m.Land(a, 1400, 3, life);
    Check("marks: and he is marked again after", o.cut == ur::Cut::Marked && o.marks == 1);
    // A mark fades.
    o = m.Land(b, 1100 + life + 1, 3, life);
    Check("marks: a faded mark starts again at one", o.cut == ur::Cut::Marked && o.marks == 1);
    Check("marks: faded ones not counted", m.CountOf(a, 1400 + life + 1, life) == 0);
    // Two hands: two marks burst.
    ur::Marks two;
    two.Land(a, 0, 2, life);
    Check("marks: two hands burst at the second", two.Land(a, 10, 2, life).cut == ur::Cut::Burst);
    // A burst at 1 (two hands, `marks 2`): every cut.
    Check("marks: a burst at one is every cut", two.Land(b, 20, 1, life).cut == ur::Cut::Burst);
    // More enemies than slots: the stalest goes.
    ur::Marks full;
    for (int i = 0; i < ur::kMostMarked; ++i) full.Land(0x100 + i, 100 + i, 3, life);
    full.Land(0x9999, 500, 3, life);
    Check("marks: full, the stalest is let go", full.CountOf(0x100, 500, life) == 0 && full.CountOf(0x9999, 500, life) == 1 &&
                                                  full.CountOf(0x101, 500, life) == 1);
    Check("marks: nobody is no one", full.Land(0, 600, 3, life).cut == ur::Cut::None);
    // II: a given mark never bursts.
    ur::Marks gift;
    Check("tatari: a mark given", gift.Give(a, 0, 3, life) == 1 && gift.Give(a, 1, 3, life) == 2 &&
                                      gift.Give(a, 2, 3, life) == 2);
    Check("tatari: then a cut bursts him", gift.Land(a, 3, 3, life).cut == ur::Cut::Burst);
    full.Clear();
    Check("marks: cleared", full.Carrying(600, life) == 0);
}

void TestBurst() {
    Check("burst: one strike more is twice the strike", Near(ur::BurstAmount(-20.0f, 1.0f), -40.0f, 1e-4));
    Check("burst: two more, three times", Near(ur::BurstAmount(-20.0f, 2.0f), -60.0f, 1e-4));
    Check("burst: at most three more", Near(ur::BurstAmount(-10.0f, 9.0f), -40.0f, 1e-4));
    Check("burst: a heal, nothing, the killing blow, nonsense: as they were",
          ur::BurstAmount(5.0f, 1.0f) == 5.0f && ur::BurstAmount(0.0f, 1.0f) == 0.0f &&
              ur::BurstAmount(-3.4e38f, 1.0f) == -3.4e38f && std::isnan(ur::BurstAmount(NAN, 1.0f)) &&
              ur::BurstAmount(-20.0f, 0.0f) == -20.0f);
    ur::BurstPay p = ur::DecideBurst(2.0f, true, false, 0.1f);
    Check("ki: enough pays", p.burst && p.pay && !p.out);
    p = ur::DecideBurst(0.1f, true, false, 0.1f);
    Check("ki: exactly enough pays", p.burst && p.pay && !p.out);
    p = ur::DecideBurst(0.05f, true, false, 0.1f);
    Check("ki: too little: no burst, it goes out", !p.burst && !p.pay && p.out);
    p = ur::DecideBurst(0.0f, true, true, 0.1f);
    Check("ki: free bursts, pays nothing", p.burst && !p.pay && !p.out);
    p = ur::DecideBurst(0.0f, false, false, 0.1f);
    Check("ki: not known bursts, pays nothing", p.burst && !p.pay && !p.out);
    p = ur::DecideBurst(0.0f, true, false, 0.0f);
    Check("ki: burst_ki 0 is free", p.burst && !p.pay && !p.out);
}

void TestHits() {
    Check("hits: normal 5 -> 4", ur::HitsWhileLit(5, hk::Kind::Normal, 1, 4) == 4);
    Check("hits: brute 6 -> 5, oni 8 -> 7", ur::HitsWhileLit(6, hk::Kind::Brute, 1, 4) == 5 &&
                                                ur::HitsWhileLit(8, hk::Kind::Oni, 1, 4) == 7);
    Check("hits: elite 8 -> 7, boss 6 -> 5", ur::HitsWhileLit(8, hk::Kind::Elite, 1, 4) == 7 &&
                                                ur::HitsWhileLit(6, hk::Kind::Boss, 1, 4) == 5);
    Check("hits: elites and bosses never under 4", ur::HitsWhileLit(5, hk::Kind::Boss, 3, 4) == 4 &&
                                                     ur::HitsWhileLit(4, hk::Kind::Elite, 1, 4) == 4);
    Check("hits: one already under 4 keeps his own", ur::HitsWhileLit(3, hk::Kind::Boss, 1, 4) == 3);
    Check("hits: a normal one never under 1", ur::HitsWhileLit(2, hk::Kind::Normal, 3, 4) == 1 &&
                                                 ur::HitsWhileLit(1, hk::Kind::Normal, 1, 4) == 1);
    Check("hits: less 0 changes nothing", ur::HitsWhileLit(5, hk::Kind::Normal, 0, 4) == 5);
    // With the defaults of damage.txt: every class one fewer, the tough ones at 4 or more.
    const hk::Config c;
    bool all = true;
    for (int k = 0; k < hk::kKinds; ++k) {
        const hk::Kind kind = static_cast<hk::Kind>(k);
        const int lit = ur::HitsWhileLit(c.hits[k], kind, 1, 4);
        all = all && lit == c.hits[k] - 1 && lit >= 1;
        if (kind == hk::Kind::Elite || kind == hk::Kind::Boss) all = all && lit >= 4;
    }
    Check("hits: damage.txt's defaults each one fewer", all);
}

void TestLookAndSound() {
    Check("flare: 1 at rest", ur::FlareAt(5000, 0, 0) == 1.0f);
    Check("flare: up at a burst, then back", ur::FlareAt(1000, 1000, 0) > 2.4f && ur::FlareAt(3000, 1000, 0) < 1.01f);
    Check("flare: a mark a little", ur::FlareAt(1000, 0, 1000) > 1.3f && ur::FlareAt(1000, 0, 1000) < 1.4f);
    Check("flare: at most 2.5", ur::FlareAt(1000, 1000, 1000) <= ur::kFlareMost);
    ur::Hum h = ur::HumFor(false, true, true, 500.0f);
    Check("hum: nothing while not lit", h.hum == 0.0f && h.whine == 0.0f);
    h = ur::HumFor(true, false, true, 500.0f);
    Check("hum: nothing with `hum 0`", h.hum == 0.0f && h.whine == 0.0f);
    h = ur::HumFor(true, true, false, 500.0f);
    Check("hum: low with the blade put away, no whine", Near(h.hum, ur::kHumSheathed, 1e-6) && h.whine == 0.0f);
    h = ur::HumFor(true, true, true, 0.0f);
    Check("hum: full in the hand, the whine faint at rest", h.hum == 1.0f && Near(h.whine, ur::kWhineRest, 1e-6));
    const ur::Hum mid = ur::HumFor(true, true, true, 450.0f);
    const ur::Hum fast = ur::HumFor(true, true, true, 2000.0f);
    Check("hum: the whine rises with the swing", mid.whine > h.whine && fast.whine > mid.whine && fast.whine == 1.0f);
    Check("hum: a hand not tracked is at rest", ur::HumFor(true, true, true, 9000.0f).whine == h.whine &&
                                                  ur::HumFor(true, true, true, NAN).whine == h.whine);
}

void TestUpgrades() {
    const ur::Foe foes[4] = {{0x10, {100.0f, 0.0f}}, {0x20, {250.0f, 0.0f}}, {0x30, {50.0f, 40.0f}}, {0, {0.0f, 0.0f}}};
    const float from[2] = {0.0f, 0.0f};
    Check("tatari: the nearest other within reach", ur::Nearest(from, foes, 4, 0x30, 300.0f) == 0);
    Check("tatari: not the struck one", ur::Nearest(from, foes, 4, 0x99, 300.0f) == 2);
    Check("tatari: none within reach", ur::Nearest(from, foes, 4, 0x99, 30.0f) == -1);
    Check("onryo-giri: one mark from bursting", ur::OnryogiriReady(2, 3) && !ur::OnryogiriReady(1, 3) &&
                                                   !ur::OnryogiriReady(1, 1) && ur::OnryogiriReady(1, 2));
    Check("onryo-giri: a normal enemy dies", ur::OnryogiriAmount(hk::Kind::Normal, 120.0f, -20.0f) <= -120.0f);
    Check("onryo-giri: an elite or a boss loses a third", Near(ur::OnryogiriAmount(hk::Kind::Boss, 300.0f, -20.0f), -100.0f, 1e-3) &&
                                                             Near(ur::OnryogiriAmount(hk::Kind::Elite, 300.0f, -150.0f), -150.0f, 1e-3));
    Check("onryo-giri: not known: as it was", ur::OnryogiriAmount(hk::Kind::Normal, NAN, -20.0f) == -20.0f);
}

// The marks listed and forgotten, and their fires.
void TestFires() {
    ur::Marks m;
    m.Land(0x10, 1000, 3, 30000);
    m.Land(0x20, 1000, 3, 30000);
    m.Land(0x20, 1100, 3, 30000);
    uintptr_t who[4] = {};
    int count[4] = {};
    Check("list: both, with their marks", m.List(1200, 30000, who, count, 4) == 2 && who[0] == 0x10 && count[0] == 1 &&
                                               who[1] == 0x20 && count[1] == 2);
    Check("list: no more than asked for", m.List(1200, 30000, who, count, 1) == 1);
    Check("list: faded marks are not in it", m.List(40000, 30000, who, count, 4) == 0);
    m.Forget(0x20);
    Check("forget: a dead enemy's marks go, another's stay",
          m.CountOf(0x20, 1200, 30000) == 0 && m.CountOf(0x10, 1200, 30000) == 1);
    m.Forget(0);
    const ur::MarkFire none = ur::MarkTongue(0, 3, -1.0f), one = ur::MarkTongue(1, 3, -1.0f),
                       two = ur::MarkTongue(2, 3, -1.0f);
    Check("fire: none without a mark", !(none.bright > 0.0f));
    Check("fire: bigger with the second mark", one.bright > 0.0f && two.radius > one.radius && two.height > one.height);
    Check("fire: at 2 marks a burst the one mark is the full one",
          Near(ur::MarkTongue(1, 2, -1.0f).height, two.height, 1e-4));
    const ur::MarkFire burst = ur::MarkTongue(0, 3, 0.0f), late = ur::MarkTongue(0, 3, 300.0f);
    Check("fire: a burst is big, and dies down", burst.height > 2.0f * two.height && late.height < burst.height &&
                                                     late.bright < burst.bright && late.bright > 0.0f);
    Check("fire: a burst is over in time", !(ur::MarkTongue(0, 3, ur::kBurstFireMs).bright > 0.0f));
}

}  // namespace

// The burst when THREE ENEMIES are marked (the owner, 2026-12-18), one word from the first rule.
void TestSpread() {
    using namespace tsv::urami;
    Check("spread: the default", Parse(true, "").spread);
    Check("spread: burst each is the first rule", !Parse(true, "burst each\n").spread && Parse(true, "burst spread\n").spread);
    Check("spread: a bad word is said", Parse(true, "burst sometimes\n").badLines == 1);
    Marks m;
    const uint64_t life = 30000;
    m.Land(1, 1000, kMarksMost + 100, life);
    m.Land(1, 1100, kMarksMost + 100, life);  // the same one again: still one enemy
    Check("spread: one enemy cut twice is one marked", m.Carrying(1200, life) == 1);
    m.Land(2, 1300, kMarksMost + 100, life);
    m.Land(3, 1400, kMarksMost + 100, life);
    Check("spread: three enemies marked", m.Carrying(1500, life) == 3);
    Check("spread: and none of them burst on his own", m.CountOf(1, 1500, life) == 2 && m.CountOf(3, 1500, life) == 1);
}

int main() {
    TestSpread();
    TestSettings();
    TestChiHomura();
    TestMarks();
    TestBurst();
    TestHits();
    TestLookAndSound();
    TestUpgrades();
    TestFires();
    std::printf("urami_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
