// Offline checks for Gofu, the ward (src/game/jutsu/Gofu.h, docs/JUTSU-TREE.md 2.3): gofu.txt, the
// talismans a cast raises, one hit's many damage steps taken as one, the heavy hit, the break, the
// fade, the drop and the refresh, Kaeshi's stagger and Kekkai's stub, the talismans' look and their
// burst; its synthesized sounds (src/game/JutsuSynth.h); and the new arts' registration stub
// (src/game/jutsu/ArtStub.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/JutsuSynth.h"
#include "game/jutsu/ArtStub.h"
#include "game/jutsu/Gofu.h"

namespace gf = tsv::gofu;
namespace js = tsv::jutsusynth;
namespace as = tsv::jutsu::artstub;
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

double Rms(const std::vector<float>& b, double from, double to) {
    double sum = 0.0;
    size_t n = 0;
    for (size_t i = static_cast<size_t>(from * js::kRate); i < static_cast<size_t>(to * js::kRate) && i < b.size(); ++i) {
        sum += static_cast<double>(b[i]) * b[i];
        ++n;
    }
    return n ? std::sqrt(sum / static_cast<double>(n)) : 0.0;
}

void TestParse() {
    const gf::Settings none = gf::Parse(false, "");
    Check("parse: no file, not cast", !none.on);
    const gf::Settings d = gf::Parse(true, "");
    Check("parse: the shipped empty file: the defaults", d.on && d.talismans == 3 && d.upMs == 20000 &&
                                                            Near(d.heavyShare, 0.4f) && Near(d.cost, 1.0f) &&
                                                            d.rank == 1 && d.look && d.sounds && d.badLines == 0);
    const gf::Settings s = gf::Parse(true, "talismans 4\nseconds 30 # longer\nheavy 0.5\ncost 2\nrank 2\nlook none\nsounds none\n");
    Check("parse: each word", s.on && s.talismans == 4 && s.upMs == 30000 && Near(s.heavyShare, 0.5f) &&
                                  Near(s.cost, 2.0f) && s.rank == 2 && !s.look && !s.sounds && s.badLines == 0);
    Check("parse: off", !gf::Parse(true, "off\n").on);
    const gf::Settings bad = gf::Parse(true, "talismans 6\nrank 4\nseconds 2\nheavy 0\ntalismans 2.5\nlook fancy\n");
    Check("parse: out of range and unknown lines counted, the defaults kept",
          bad.badLines == 6 && bad.talismans == 3 && bad.rank == 1 && bad.upMs == 20000 && bad.firstBad == "talismans 6");
}

void TestTalismansFor() {
    Check("talismans: one hand 3", gf::TalismansFor(3, 1.0f) == 3);
    Check("talismans: two hands 5", gf::TalismansFor(3, gf::kTwoHandPower) == 5);
    Check("talismans: never past 5", gf::TalismansFor(5, gf::kTwoHandPower) == 5);
    Check("talismans: one, two hands 2", gf::TalismansFor(1, gf::kTwoHandPower) == 2);
    Check("talismans: a bad power is 1", gf::TalismansFor(3, NAN) == 3 && gf::TalismansFor(3, -1.0f) == 3);
}

// One hit as the game sends it: the same damage every frame (33 ms) for `ms`.
gf::Step Hit(gf::Ward* w, float damage, float most, uint64_t at, uint64_t ms, int* steps, gf::Step* first,
             int rank = 1) {
    gf::Step last;
    *steps = 0;
    for (uint64_t t = at; t <= at + ms; t += 33) {
        last = w->OnDamage(damage, most, t, gf::kHeavyShare, rank);
        if (t == at) *first = last;
        if (last.took != gf::Took::Pass) ++*steps;
    }
    return last;
}

void TestWard() {
    gf::Ward w;
    Check("ward: none at first", !w.Up() && !w.Absorbing(0));
    Check("ward: a raise", w.Raise(1000, 3, 20000) == 0 && w.Up() && w.left() == 3 && w.count() == 3);
    int steps = 0;
    gf::Step first;
    gf::Step last = Hit(&w, 37.5f, 150.0f, 1100, 630, &steps, &first);
    Check("ward: one hit's 20 steps take one talisman", first.took == gf::Took::NewHit && first.burned == 1 &&
                                                            first.left == 2 && !first.heavy && !first.broke &&
                                                            last.took == gf::Took::SameHit && steps == 20 && w.left() == 2);
    // A second hit after a gap.
    last = Hit(&w, 37.5f, 150.0f, 2100, 300, &steps, &first);
    Check("ward: the next hit after a gap, another", first.took == gf::Took::NewHit && w.left() == 1);
    // A heavy hit (62.5 of 150: over 40%) with one left: it burns the last and breaks it, and every
    // step of that hit is still taken.
    last = Hit(&w, 62.5f, 150.0f, 3100, 600, &steps, &first);
    Check("ward: the heavy hit breaks it", first.took == gf::Took::NewHit && first.heavy && first.burned == 1 &&
                                               first.broke && !w.Up() && w.end() == gf::End::Broke && w.downAt() == 3100);
    Check("ward: the breaking hit's steps all taken", last.took == gf::Took::SameHit && steps == 19);
    Check("ward: absorbing while that hit runs, then not", w.Absorbing(3700 + 100) && !w.Absorbing(3700 + 300));
    Check("ward: a later hit passes", w.OnDamage(30.0f, 150.0f, 5000, gf::kHeavyShare, 1).took == gf::Took::Pass);

    // A heavy hit with three: two burned.
    gf::Ward h;
    h.Raise(0, 3, 20000);
    const gf::Step heavy = h.OnDamage(62.5f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("ward: a heavy hit burns two", heavy.burned == 2 && heavy.left == 1 && !heavy.broke && h.burnAt(2) == 100 &&
                                             h.burnAt(1) == 100 && h.burnAt(0) == 0);
    // No damage, or not a number: passed.
    Check("ward: no damage passes", h.OnDamage(0.0f, 150.0f, 2000, gf::kHeavyShare, 1).took == gf::Took::Pass &&
                                        h.OnDamage(NAN, 150.0f, 2000, gf::kHeavyShare, 1).took == gf::Took::Pass &&
                                        h.left() == 1);
    // Most health not known: never heavy.
    gf::Ward u;
    u.Raise(0, 3, 20000);
    Check("ward: most not known, one burned", u.OnDamage(500.0f, 0.0f, 10, gf::kHeavyShare, 1).burned == 1);

    // One very long run of steps: past kChainMostMs it is another hit.
    gf::Ward c;
    c.Raise(0, 3, 20000);
    int newHits = 0;
    for (uint64_t t = 100; t <= 100 + 2000; t += 33) {
        if (c.OnDamage(20.0f, 150.0f, t, gf::kHeavyShare, 1).took == gf::Took::NewHit) ++newHits;
    }
    Check("ward: a run past 1.5 s is two hits", newHits == 2 && c.left() == 1);
}

void TestEnds() {
    gf::Ward w;
    w.Raise(0, 3, 20000);
    Check("fade: not before its time", !w.Expire(19999) && w.Up());
    Check("fade: at its time, once", w.Expire(20000) && !w.Up() && w.end() == gf::End::Faded && !w.Expire(20100));
    Check("fade: its left time 0", w.LeftS(20000) == 0.0f);
    gf::Ward d;
    d.Raise(0, 3, 20000);
    d.OnDamage(10.0f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("drop: it stood", d.Drop(150) && d.end() == gf::End::Dropped && !d.Absorbing(160));
    Check("drop: twice is nothing", !d.Drop(200));
    gf::Ward r;
    r.Raise(0, 3, 20000);
    r.OnDamage(10.0f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("refresh: it had 2, full again", r.Raise(5000, 3, 20000) == 2 && r.left() == 3 && r.burnAt(2) == 0 &&
                                               r.endsAt() == 25000 && r.end() == gf::End::None);
    Check("refresh: 5 with two hands", r.Raise(6000, 5, 20000) == 3 && r.count() == 5);
    Check("refresh: never past 5", r.Raise(7000, 9, 20000) == 5 && r.count() == 5);
}

void TestUpgrades() {
    gf::Ward w;
    w.Raise(0, 3, 20000);
    Check("Kaeshi: no stagger at rank 1", !w.OnDamage(10.0f, 150.0f, 100, gf::kHeavyShare, 1).stagger);
    Check("Kaeshi: the next hit at rank 2 staggers", w.OnDamage(10.0f, 150.0f, 1000, gf::kHeavyShare, 2).stagger);
    Check("Kaeshi: its later steps do not", !w.OnDamage(10.0f, 150.0f, 1033, gf::kHeavyShare, 2).stagger);
    Check("Kekkai: rank 3 while it stands", gf::TurnsArrows(w, 3) && !gf::TurnsArrows(w, 2));
    w.Drop(2000);
    Check("Kekkai: not when it is down", !gf::TurnsArrows(w, 3));
}

void TestLook() {
    const float camera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100.0f, 200.0f, 170.0f, 1};
    const float chest[3] = {100.0f, 200.0f, 170.0f - gf::kChestBelowEyeCm};
    gf::Ward w;
    flame::Tongue t[gf::kMostTalismans];
    Check("look: nothing before a cast", gf::Tongues(w, 0, chest, t) == 0);
    w.Raise(1000, 3, 20000);
    Check("look: fading in at the raise", gf::Tongues(w, 1000, chest, t) == 3 && t[0].bright == 0.0f);
    Check("look: three after the fade in", gf::Tongues(w, 1000 + gf::kFadeInMs, chest, t) == 3 && Near(t[1].bright, gf::kBright));
    bool ring = true, apart = true;
    gf::Tongues(w, 3000, chest, t);
    for (int i = 0; i < 3; ++i) {
        const float dx = t[i].at[0] - chest[0], dy = t[i].at[1] - chest[1];
        ring = ring && Near(std::sqrt(dx * dx + dy * dy), gf::kRingCm, 0.05f) && std::fabs(t[i].at[2] - chest[2]) <= gf::kBobCm + 0.01f;
        const int j = (i + 1) % 3;
        const float ex = t[i].at[0] - t[j].at[0], ey = t[i].at[1] - t[j].at[1];
        apart = apart && std::sqrt(ex * ex + ey * ey) > gf::kRingCm;  // a third of the ring apart
    }
    Check("look: round the chest at its ring", ring && apart);
    float before[3];
    std::memcpy(before, t[0].at, sizeof(before));
    gf::Tongues(w, 4000, chest, t);
    Check("look: the ring turns", std::fabs(t[0].at[0] - before[0]) + std::fabs(t[0].at[1] - before[1]) > 5.0f);
    // A burn: the highest slot flares, then curls away; its embers gone by kAshMs.
    w.OnDamage(10.0f, 150.0f, 5000, gf::kHeavyShare, 1);
    gf::Tongues(w, 5050, chest, t);
    Check("look: a burned one flares", Near(t[2].bright, 2.0f * gf::kBright) && t[2].height > gf::kHeightCm);
    gf::Tongues(w, 5000 + gf::kFlareMs + gf::kCurlMs, chest, t);
    Check("look: then it is gone, its embers left", t[2].bright == 0.0f && t[2].ember > 0.0f);
    Check("look: after its ash, two", gf::Tongues(w, 5000 + gf::kAshMs, chest, t) == 2);
    // The fade at its time: the unburned ones over kFadeOutMs.
    w.Expire(21000);
    Check("look: fading at its end", gf::Tongues(w, 21000 + gf::kFadeOutMs / 2, chest, t) == 2 && t[0].bright > 0.0f &&
                                         t[0].bright < gf::kBright);
    Check("look: nothing after", !gf::Showing(w, 21000 + gf::kFadeOutMs) && gf::Tongues(w, 21000 + gf::kFadeOutMs, chest, t) == 0);
    // The scene: its colours, and nothing when there is nothing.
    gf::Ward s;
    s.Raise(0, 5, 20000);
    flame::Scene scene;
    Check("scene: five in the ward's colours", gf::Scene(s, 1000, camera, &scene) && scene.count == 5 &&
                                                   scene.strength == 1.0f && scene.color[2][0] == gf::kColor[2][0] &&
                                                   scene.dark == 0.0f);
    Check("scene: none", !gf::Scene(gf::Ward(), 1000, camera, &scene) && scene.count == 0);
    const float bad[3] = {NAN, 0, 0};
    Check("look: a chest not known draws nothing", gf::Tongues(s, 1000, bad, t) == 0);
    // The burst of a burn, while it lasts.
    sparks::Burst b;
    float age = 0.0f;
    Check("burst: none before a burn", !gf::Burst(s, 1000, camera, &b, &age) && age < 0.0f);
    s.OnDamage(10.0f, 150.0f, 2000, gf::kHeavyShare, 1);
    Check("burst: at the burned one", gf::Burst(s, 2100, camera, &b, &age) && Near(age, 0.1f) && b.power > 0.0f &&
                                          b.power <= 1.0f && b.away[2] > 0.0f);
    Check("burst: gone after the sparks' life", !gf::Burst(s, 2000 + static_cast<uint64_t>(sparks::kLongest * 1000.0f) + 1, camera, &b, &age));
}

void TestSounds() {
    const js::Sound mine[3] = {js::Sound::GofuCast, js::Sound::GofuAbsorb, js::Sound::GofuBreak};
    for (const js::Sound s : mine) {
        const std::vector<float> b = js::Render(s);
        char label[96];
        std::snprintf(label, sizeof(label), "sound %s: its length", js::Name(s));
        Check(label, static_cast<int>(b.size()) == js::Samples(js::LengthOf(s)));
        std::snprintf(label, sizeof(label), "sound %s: heard, never clipping", js::Name(s));
        Check(label, js::Peak(b) > 0.2f && js::Peak(b) <= js::kMostPeak);
        std::snprintf(label, sizeof(label), "sound %s: starts and ends in silence", js::Name(s));
        Check(label, std::fabs(b.front()) < 0.05f && std::fabs(b.back()) < 1e-4f);
    }
    const std::vector<float> cast = js::GofuCast();
    Check("sound gofu_cast: the flutters early, quiet after",
          Rms(cast, 0.0, 0.35) > 3.0 * Rms(cast, 0.55, 0.8));
    const std::vector<float> absorb = js::GofuAbsorb();
    const double e5 = js::kChimeHz * 0.5;
    Check("sound gofu_absorb: the bell an octave under the chime",
          Energy(absorb, 0.0, 0.2, e5) > 3.0 * Energy(absorb, 0.0, 0.2, 500.0) &&
              Energy(absorb, 0.0, 0.2, e5) > 3.0 * Energy(absorb, 0.0, 0.2, js::kChimeHz));
    const std::vector<float> brk = js::GofuBreak();
    const double e4 = js::kChimeHz * 0.25;
    // Early, before its bend moves it off the bin: the bell two octaves under the chime.
    Check("sound gofu_break: a lower bell", Energy(brk, 0.0, 0.15, e4) > 2.0 * Energy(brk, 0.0, 0.15, e5));
    Check("sound gofu_break: it bends down", Energy(brk, 0.5, 0.9, e4 * 0.98) > Energy(brk, 0.5, 0.9, e4 * 1.01));
    Check("sound gofu_break: longer than the absorb", js::LengthOf(js::Sound::GofuBreak) > js::LengthOf(js::Sound::GofuAbsorb));
    Check("sound names", std::strcmp(js::Name(js::Sound::GofuCast), "gofu_cast") == 0 &&
                             std::strcmp(js::Name(js::Sound::GofuBreak), "gofu_break") == 0);
}

bool StartYes(float) { return true; }

void TestStub() {
    as::Arts t;
    as::Art a;
    a.id = "gofu";
    a.name = "Gofu";
    a.start = &StartYes;
    Check("stub: registered", t.Register(a) && t.Count() == 1 && t.Find("gofu") == t.At(0));
    Check("stub: the same id once", !t.Register(a) && t.Count() == 1);
    as::Art empty;
    empty.start = &StartYes;
    Check("stub: no id, no row", !t.Register(empty));
    as::Art noStart;
    noStart.id = "x";
    Check("stub: no start, no row", !t.Register(noStart));
    Check("stub: unknown", t.Find("hitodama") == nullptr && t.Find(std::string("gofu")) != nullptr && !t.Find(nullptr));
    for (int i = 0; i < as::kMostArts + 2; ++i) {
        static char ids[as::kMostArts + 2][8];
        std::snprintf(ids[i], sizeof(ids[i]), "a%d", i);
        as::Art more;
        more.id = ids[i];
        more.start = &StartYes;
        t.Register(more);
    }
    Check("stub: full at its most", t.Count() == as::kMostArts && !t.At(as::kMostArts));
    // The cost decision.
    as::Decision d = as::Decide(1.0f, false, false, true, 3.0f);
    Check("stub decide: paid in Ki", d.pay == as::Pay::Ki && Near(d.need, 1.0f));
    d = as::Decide(1.0f, true, false, true, 1.0f);
    Check("stub decide: two hands x1.25, refused under it", d.pay == as::Pay::Refused && Near(d.need, 1.25f));
    Check("stub decide: 0.999 is a key", as::Decide(1.0f, false, false, true, 0.9995f).pay == as::Pay::Ki);
    Check("stub decide: free", as::Decide(1.0f, true, true, true, 0.0f).pay == as::Pay::Free &&
                                   as::Decide(0.0f, false, false, true, 0.0f).pay == as::Pay::Free);
    Check("stub decide: not read", as::Decide(1.0f, false, false, false, 0.0f).pay == as::Pay::NotKnown);
}

}  // namespace

int main(int argc, char** argv) {
    TestParse();
    TestTalismansFor();
    TestWard();
    TestEnds();
    TestUpgrades();
    TestLook();
    TestSounds();
    TestStub();
    (void)argc;
    (void)argv;
    std::printf("gofu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
