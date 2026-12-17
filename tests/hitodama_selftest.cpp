// Offline checks for Hitodama, the soul flame (src/game/jutsu/Hitodama.h, docs/JUTSU-TREE.md 2.3):
// hitodama.txt, full health refused, the heal's plan (two hands, II's slain), the heal over its
// time (never past the most, a hit taken while it fills not undone), III's slow mend, the slain
// near, the soul flames' paths and their look; and its synthesized swell (src/game/JutsuSynth.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/JutsuSynth.h"
#include "game/jutsu/Hitodama.h"

namespace hd = tsv::hitodama;
namespace js = tsv::jutsusynth;
namespace flame = tsv::flame;
namespace sparks = tsv::sparks;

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

bool Near(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

double Energy(const std::vector<float>& b, double from, double to, double hz) {
    double re = 0.0, im = 0.0;
    const size_t a = static_cast<size_t>(from * js::kRate), e = static_cast<size_t>(to * js::kRate);
    for (size_t i = a; i < e && i < b.size(); ++i) {
        const double t = static_cast<double>(i) / js::kRate;
        re += b[i] * std::cos(js::kTwoPi * hz * t);
        im += b[i] * std::sin(js::kTwoPi * hz * t);
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(e > a ? e - a : 1);
}

void TestParse() {
    Check("parse: no file, not cast", !hd::Parse(false, "").on);
    const hd::Settings d = hd::Parse(true, "");
    Check("parse: the shipped empty file: the defaults", d.on && Near(d.share, 0.25f) && d.healMs == 1500 &&
                                                            d.rank == 1 && d.look && d.sounds == 1.0f);
    const hd::Settings s = hd::Parse(true, "share 0.3\nseconds 2 # slower\nrank 3\nlook none\nsounds none\n");
    Check("parse: each word", s.on && Near(s.share, 0.3f) && s.healMs == 2000 && s.rank == 3 && !s.look &&
                                  s.sounds == 0.0f && s.badLines == 0);
    const hd::Settings k = hd::Parse(true, "from 100 250\nsize 2\nbright 0.5\nsounds 0.3\nfrom 300 200\n");
    Check("parse: the look's numbers", Near(k.souls.nearCm, 100) && Near(k.souls.farCm, 250) && Near(k.souls.size, 2) &&
                                           Near(k.souls.bright, 0.5f) && Near(k.sounds, 0.3f) && k.badLines == 1);
    Check("parse: off", !hd::Parse(true, "off").on);
    const hd::Settings bad = hd::Parse(true, "share 2\nrank 0\nseconds 9\nheal more\n");
    Check("parse: bad lines counted, the defaults kept", bad.badLines == 4 && Near(bad.share, 0.25f) && bad.rank == 1 &&
                                                             bad.firstBad == "share 2");
}

void TestFull() {
    Check("full: at the most", hd::Full(150.0f, 150.0f));
    Check("full: within half a point", hd::Full(149.6f, 150.0f));
    Check("full: wounded", !hd::Full(140.0f, 150.0f));
    Check("full: not read is not full", !hd::Full(NAN, 150.0f) && !hd::Full(100.0f, 0.0f));
}

void TestPlan() {
    hd::Plan p = hd::PlanFor(150.0f, 1.0f, hd::kShare, 1, 0);
    Check("plan: a quarter of the most", Near(p.points, 37.5f) && p.bonus == 0.0f);
    p = hd::PlanFor(150.0f, hd::kTwoHandPower, hd::kShare, 1, 0);
    Check("plan: two hands 37.5%", Near(p.share, 0.375f) && Near(p.points, 56.25f));
    p = hd::PlanFor(150.0f, 1.0f, hd::kShare, 1, 3);
    Check("plan: the slain count only from II", p.bonus == 0.0f && Near(p.points, 37.5f));
    p = hd::PlanFor(150.0f, 1.0f, hd::kShare, 2, 3);
    Check("plan: II, 8% for each slain", p.slain == 3 && Near(p.bonus, 0.24f) && Near(p.points, 0.49f * 150.0f, 0.05f));
    p = hd::PlanFor(150.0f, 1.0f, hd::kShare, 2, 9);
    Check("plan: II at most 32%", Near(p.bonus, 0.32f));
    Check("plan: never more than all", Near(hd::PlanFor(100.0f, 3.0f, 0.5f, 1, 0).share, 1.0f));
    Check("plan: most not known heals nothing", hd::PlanFor(0.0f, 1.0f, hd::kShare, 1, 0).points == 0.0f);
}

void TestFlow() {
    hd::Flow f;
    bool done = false;
    f.Start(1000, 37.5f, 1500, false);
    Check("flow: nothing at its start", Near(f.Step(1000, 100.0f, 150.0f, &done), 100.0f) && !done && f.Flowing());
    const float half = f.Step(1750, 100.0f, 150.0f, &done);
    Check("flow: half way, half of it", Near(half, 118.75f, 0.05f) && !done);
    const float end = f.Step(2500, half, 150.0f, &done);
    Check("flow: all of it by its end, once", Near(end, 137.5f, 0.05f) && done && !f.Flowing() && !f.Busy());
    Check("flow: nothing more after", Near(f.Step(3000, end, 150.0f, &done), end) && !done);
    Check("flow: what it gave", Near(f.healed(), 37.5f, 0.05f));
    // Never past the most.
    hd::Flow c;
    c.Start(0, 37.5f, 1500, false);
    Check("flow: capped at the most", Near(c.Step(1500, 140.0f, 150.0f, &done), 150.0f) && Near(c.healed(), 10.0f));
    // A hit taken while it fills is not undone: each step adds what is due.
    hd::Flow h;
    h.Start(100, 30.0f, 1000, false);
    const float a = h.Step(600, 100.0f, 150.0f, &done);  // +15
    const float b = h.Step(1100, a - 20.0f, 150.0f, &done);  // hit for 20, then +15
    Check("flow: a hit while it fills stays", Near(a, 115.0f, 0.05f) && Near(b, 110.0f, 0.05f) && done);
    // The dead are not healed.
    hd::Flow z;
    z.Start(0, 30.0f, 1000, false);
    Check("flow: no health, no heal", z.Step(500, 0.0f, 150.0f, &done) == 0.0f);
    // III: then 1% of the most a second for 15 s.
    hd::Flow m;
    m.Start(100, 30.0f, 1000, true);
    float hp = m.Step(1100, 50.0f, 150.0f, &done);
    Check("mend: starts at the heal's end", done && m.Mending() && m.Busy() && !m.Flowing() && Near(hp, 80.0f, 0.05f));
    hp = m.Step(2100, hp, 150.0f, &done);
    Check("mend: 1% a second", Near(hp, 81.5f, 0.05f));
    hp = m.Step(16100, hp, 150.0f, &done);
    Check("mend: 15% in all, then done", Near(hp, 80.0f + 22.5f, 0.1f) && !m.Mending());
    hp = m.Step(20100, hp, 150.0f, &done);
    Check("mend: nothing after", Near(hp, 102.5f, 0.1f));
    hd::Flow s;
    s.Start(0, 30.0f, 1000, true);
    s.Stop();
    Check("flow: stopped", !s.Busy() && Near(s.Step(500, 50.0f, 150.0f, &done), 50.0f));
}

void TestSlain() {
    hd::Slain s;
    const float me[3] = {0.0f, 0.0f, 0.0f};
    const float a[3] = {500.0f, 0.0f, 0.0f}, b[3] = {0.0f, 1400.0f, 50.0f}, far[3] = {2000.0f, 0.0f, 0.0f};
    s.Note(a, 1000);
    s.Note(b, 2000);
    s.Note(far, 3000);
    s.Note(a, 100);  // too old at 31000+
    const float bad[3] = {NAN, 0.0f, 0.0f};
    s.Note(bad, 4000);
    float places[4][3] = {};
    Check("slain: near and recent only", s.Near(me, 30500, hd::kSlainCm, hd::kSlainMs, places, 4) == 2 &&
                                             Near(places[0][0], 500.0f) && Near(places[1][1], 1400.0f));
    Check("slain: later, all too old", s.Near(me, 40000, hd::kSlainCm, hd::kSlainMs) == 0);
    hd::Slain ring;
    for (int i = 0; i < 20; ++i) ring.Note(a, 1000 + static_cast<uint64_t>(i));
    Check("slain: the last 16 kept", ring.Near(me, 2000, hd::kSlainCm, hd::kSlainMs) == hd::kSlainKept);
    ring.Clear();
    Check("slain: cleared", ring.Near(me, 2000, hd::kSlainCm, hd::kSlainMs) == 0);
}

void TestSouls() {
    hd::Soul souls[hd::kMostTongues];
    const float bodies[2][3] = {{1000.0f, 0.0f, 0.0f}, {0.0f, -900.0f, 10.0f}};
    const int n = hd::MakeSouls(hd::kSouls, 0.7f, bodies, 2, souls);
    Check("souls: six and one from each fallen", n == hd::kSouls + 2 && souls[6].body && souls[7].body &&
                                                     Near(souls[7].at[2], 10.0f + hd::kBodyLiftCm));
    bool out = true, height = true, delays = true;
    for (int i = 0; i < hd::kSouls; ++i) {
        const float r = std::sqrt(souls[i].off[0] * souls[i].off[0] + souls[i].off[1] * souls[i].off[1]);
        out = out && r >= hd::kNearCm - 0.5f && r <= hd::kFarCm + 0.5f;
        height = height && souls[i].off[2] >= hd::kLowCm - 0.5f && souls[i].off[2] <= hd::kHighCm + 0.5f;
        if (i > 0) delays = delays && souls[i].delay > souls[i - 1].delay;
    }
    Check("souls: 2 to 4 m out, low to high, one after another", out && height && delays);
    Check("souls: two hands at most 9, the fallen at most 4",
          hd::MakeSouls(20, 0.0f, nullptr, 0, souls) == hd::kMostSouls &&
              hd::MakeSouls(hd::kMostSouls, 0.0f, bodies, 9, souls) <= hd::kMostTongues);
    // Their flight into the chest.
    const float chest[3] = {0.0f, 0.0f, 130.0f};
    const int count = hd::MakeSouls(hd::kSouls, 0.2f, nullptr, 0, souls);
    flame::Tongue t[flame::kTongues];
    Check("flight: none before the cast", hd::SoulTongues(souls, count, 1000, 1500, 900, chest, t) == 0);
    Check("flight: the first starts at once, faded in", hd::SoulTongues(souls, count, 1000, 1500, 1000, chest, t) == 1 &&
                                                            t[0].bright == 0.0f);
    const auto distance = [&](const flame::Tongue& g) {
        const float dx = g.at[0] - chest[0], dy = g.at[1] - chest[1];
        return std::sqrt(dx * dx + dy * dy);
    };
    hd::SoulTongues(souls, count, 1000, 1500, 1400, chest, t);
    const float early = distance(t[0]);
    Check("flight: all on their way, bright", hd::SoulTongues(souls, count, 1000, 1500, 1500, chest, t) == count &&
                                                  t[0].bright > 0.5f && t[0].ember == 0.0f);
    hd::SoulTongues(souls, count, 1000, 1500, 2200, chest, t);
    Check("flight: nearer the chest later", distance(t[0]) < early);
    Check("flight: shrinking as they come", t[0].radius < hd::kSoulRadiusCm);
    Check("flight: all arrived by the heal's end", hd::SoulTongues(souls, count, 1000, 1500, 2500, chest, t) == 0);
    const float bad[3] = {NAN, 0, 0};
    Check("flight: a chest not known draws nothing", hd::SoulTongues(souls, count, 1000, 1500, 1500, bad, t) == 0);
    // The scene: the "spirit" colours.
    const float camera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0.0f, 0.0f, 170.0f, 1};
    flame::Scene scene;
    const int spirit = flame::RampIndex("spirit");
    Check("scene: the spirit colours", spirit >= 0 && hd::Scene(souls, count, 1000, 1500, 1500, camera, &scene) &&
                                           scene.count == count && scene.color[2][2] == flame::kRamps[spirit].color[2][2]);
    Check("scene: none after", !hd::Scene(souls, count, 1000, 1500, 2600, camera, &scene) && scene.count == 0);
}

void TestSound() {
    const std::vector<float> b = js::HitodamaSwell();
    Check("sound hitodama_swell: its length", static_cast<int>(b.size()) == js::Samples(js::LengthOf(js::Sound::HitodamaSwell)));
    Check("sound hitodama_swell: heard, never clipping", js::Peak(b) > 0.2f && js::Peak(b) <= js::kMostPeak);
    Check("sound hitodama_swell: starts and ends in silence", std::fabs(b.front()) < 0.05f && std::fabs(b.back()) < 1e-4f);
    // The glide: low first, high later.
    Check("sound hitodama_swell: rising, low early",
          Energy(b, 0.08, 0.25, 245.0) > 2.0 * Energy(b, 0.08, 0.25, 610.0));
    Check("sound hitodama_swell: rising, high later",
          Energy(b, 1.0, 1.2, 610.0) > 2.0 * Energy(b, 1.0, 1.2, 245.0));
    Check("sound hitodama_swell: the same each time", js::Render(js::Sound::HitodamaSwell) == b);
    Check("sound name", std::strcmp(js::Name(js::Sound::HitodamaSwell), "hitodama_swell") == 0);
}

}  // namespace

int main() {
    TestParse();
    TestFull();
    TestPlan();
    TestFlow();
    TestSlain();
    TestSouls();
    TestSound();
    std::printf("hitodama_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
