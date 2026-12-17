// Offline checks for Gofu, the ward (src/game/jutsu/Gofu.h, docs/JUTSU-TREE.md 2.3): gofu.txt, the
// talismans a cast raises, only a blow that lands burning one (the game's estimates of it none), the
// heavy blow, the break, the fade, the drop and the refresh, Kaeshi's stagger and Kekkai's stub, who
// goes first when two guards are up (src/game/JinBuffs.h), the talismans' looks and their burst, its
// synthesized sounds (src/game/JutsuSynth.h) and its row of the arts' table (src/game/Jutsu.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/Genjutsu.h"
#include "game/JinBuffs.h"
#include "game/Jutsu.h"
#include "game/JutsuSynth.h"
#include "game/jutsu/Gofu.h"

namespace gf = tsv::gofu;
namespace js = tsv::jutsusynth;
namespace ju = tsv::jutsu;
namespace paper = tsv::paper;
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
                                                            Near(d.heavyShare, 0.4f) &&
                                                            d.rank == 1 && d.look.kind == gf::LookKind::Paper &&
                                                            d.sounds == 1.0f && d.badLines == 0);
    const gf::Settings s = gf::Parse(true, "talismans 4\nseconds 30 # longer\nheavy 0.5\nrank 2\nlook none\nsounds none\n");
    Check("parse: each word", s.on && s.talismans == 4 && s.upMs == 30000 && Near(s.heavyShare, 0.5f) &&
                                  s.rank == 2 && s.look.kind == gf::LookKind::None && s.sounds == 0.0f && s.badLines == 0);
    const gf::Settings k = gf::Parse(true, "look lights\nring 60\nlow 35\nsize 1.5\nturn 20\ntilt 1\nbright 0.5\nsounds 0.4\n");
    Check("parse: the look's numbers", k.look.kind == gf::LookKind::Lights && Near(k.look.ringCm, 60) &&
                                           Near(k.look.lowCm, 35) && Near(k.look.size, 1.5f) && Near(k.look.roundS, 20) &&
                                           Near(k.look.tilt, 1) && Near(k.look.bright, 0.5f) && Near(k.sounds, 0.4f) &&
                                           k.badLines == 0);
    Check("parse: the cost is ki.txt's, not this file's", gf::Parse(true, "cost 2\n").badLines == 1);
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

// The attack of a striker.
constexpr gf::Blow kA{0x1000, 0x10, 0xAA}, kB{0x2000, 0x20, 0xBB};

// One landed blow asked again every frame (33 ms) for `ms` (a request with no id).
gf::Step Hit(gf::Ward* w, float damage, float most, uint64_t at, uint64_t ms, int* steps, gf::Step* first,
             int rank = 1) {
    gf::Step last;
    *steps = 0;
    for (uint64_t t = at; t <= at + ms; t += 33) {
        last = w->OnDamage(kA, true, damage, most, t, gf::kHeavyShare, rank);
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
    // A second blow after a gap.
    last = Hit(&w, 37.5f, 150.0f, 2100, 300, &steps, &first);
    Check("ward: the next hit after a gap, another", first.took == gf::Took::NewHit && w.left() == 1);
    // A heavy hit (62.5 of 150: over 40%) with one left: it burns the last and breaks it, and every
    // step of that hit is still taken.
    last = Hit(&w, 62.5f, 150.0f, 3100, 600, &steps, &first);
    Check("ward: the heavy hit breaks it", first.took == gf::Took::NewHit && first.heavy && first.burned == 1 &&
                                               first.broke && !w.Up() && w.end() == gf::End::Broke && w.downAt() == 3100);
    Check("ward: the breaking hit's steps all taken", last.took == gf::Took::SameHit && steps == 19);
    Check("ward: absorbing while that hit runs, then not", w.Absorbing(3700 + 100) && !w.Absorbing(3700 + 300));
    Check("ward: a later hit passes", w.OnDamage(kA, true, 30.0f, 150.0f, 5000, gf::kHeavyShare, 1).took == gf::Took::Pass);

    // A heavy hit with three: two burned.
    gf::Ward h;
    h.Raise(0, 3, 20000);
    const gf::Step heavy = h.OnDamage(kA, true, 62.5f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("ward: a heavy hit burns two", heavy.burned == 2 && heavy.left == 1 && !heavy.broke && h.burnAt(2) == 100 &&
                                             h.burnAt(1) == 100 && h.burnAt(0) == 0);
    // No damage, or not a number: passed.
    Check("ward: no damage passes", h.OnDamage(kA, true, 0.0f, 150.0f, 2000, gf::kHeavyShare, 1).took == gf::Took::Pass &&
                                        h.OnDamage(kA, true, NAN, 150.0f, 2000, gf::kHeavyShare, 1).took == gf::Took::Pass &&
                                        h.left() == 1);
    // Most health not known: never heavy.
    gf::Ward u;
    u.Raise(0, 3, 20000);
    Check("ward: most not known, one burned", u.OnDamage(kA, true, 500.0f, 0.0f, 10, gf::kHeavyShare, 1).burned == 1);

    // One very long run of steps (a fire): past kChainMostMs it is another blow.
    gf::Ward c;
    c.Raise(0, 3, 20000);
    int newHits = 0;
    for (uint64_t t = 100; t <= 100 + 2000; t += 33) {
        if (c.OnDamage(kA, true, 20.0f, 150.0f, t, gf::kHeavyShare, 1).took == gf::Took::NewHit) ++newHits;
    }
    Check("ward: a run past 1.5 s is two hits", newHits == 2 && c.left() == 1);
}

// The game estimates an attack's damage every frame while it winds up (JinBuffs.h "What one damage
// step is"; bout 370, 09:54:25.173: 37.5 each frame, the blow 0.92 s later).
void TestEstimates() {
    gf::Ward w;
    w.Raise(1000, 3, 20000);
    int none = 0, steps = 0;
    for (uint64_t t = 1100; t < 2020; t += 33, ++steps) {
        const gf::Step s = w.OnDamage(kA, false, 37.5f, 150.0f, t, gf::kHeavyShare, 2);
        none += s.took == gf::Took::Foreseen && s.burned == 0 && !s.stagger;
    }
    Check("estimates: 0.92 s of wind-up answered, nothing burned, nobody staggered", none == steps && steps > 25 && w.left() == 3);
    Check("estimates: a blow parried or dodged (it never lands) costs nothing",
          w.OnDamage(kB, false, 37.5f, 150.0f, 2300, gf::kHeavyShare, 1).took == gf::Took::Foreseen && w.left() == 3);
    const gf::Step blow = w.OnDamage(kA, true, 37.5f, 150.0f, 2400, gf::kHeavyShare, 1);
    Check("estimates: the blow that lands burns one", blow.took == gf::Took::NewHit && blow.burned == 1 && w.left() == 2);
    // Its estimates go on a moment after it landed, and the next strike of the same move is its own.
    Check("estimates: after it landed, still none",
          w.OnDamage(kA, false, 37.5f, 150.0f, 2433, gf::kHeavyShare, 1).took == gf::Took::Foreseen && w.left() == 2);
    for (uint64_t t = 2466; t < 2900; t += 33) w.OnDamage(kA, false, 37.5f, 150.0f, t, gf::kHeavyShare, 1);
    Check("estimates: a combo's next strike burns its own",
          w.OnDamage(kA, true, 37.5f, 150.0f, 2900, gf::kHeavyShare, 1).took == gf::Took::NewHit && w.left() == 1);
    // Two at once: each blow burns its own.
    gf::Ward two;
    two.Raise(0, 3, 20000);
    two.OnDamage(kA, true, 20.0f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("two strikers at once: two talismans",
          two.OnDamage(kB, true, 20.0f, 150.0f, 110, gf::kHeavyShare, 1).took == gf::Took::NewHit && two.left() == 1 &&
              two.OnDamage(kA, true, 20.0f, 150.0f, 130, gf::kHeavyShare, 1).took == gf::Took::SameHit);
    // The blow that breaks it: its own estimates still none, another's pass to the next guard.
    two.OnDamage(kA, true, 20.0f, 150.0f, 1000, gf::kHeavyShare, 1);
    Check("broken: the breaking blow's estimates none, another striker's pass",
          !two.Up() && two.OnDamage(kA, false, 20.0f, 150.0f, 1033, gf::kHeavyShare, 1).took == gf::Took::Foreseen &&
              two.OnDamage(kB, false, 20.0f, 150.0f, 1034, gf::kHeavyShare, 1).took == gf::Took::Pass &&
              two.OnDamage(kB, true, 20.0f, 150.0f, 1500, gf::kHeavyShare, 1).took == gf::Took::Pass);
}

// Which call of the damage step it is, by the code after it (the pinned exe's bytes).
void TestStepKind() {
    namespace jb = tsv::jinbuffs;
    const uint8_t blow[7] = {0xC7, 0x43, 0x28, 0x01, 0x00, 0x00, 0x00};
    const uint8_t estimate[7] = {0x48, 0x8B, 0x4F, 0x60, 0x48, 0x85, 0xC9};
    const uint8_t other[7] = {0x48, 0x8B, 0x4B, 0x60, 0x48, 0x85, 0xC9};
    Check("step: the blow, the estimate, neither", jb::StepKindOf(blow) == jb::StepKind::Blow &&
                                                       jb::StepKindOf(estimate) == jb::StepKind::Estimate &&
                                                       jb::StepKindOf(other) == jb::StepKind::Unknown);
}

// Two guards up: the ward, then Genjutsu's (Genjutsu.h Lethal), a killing blow of 60 at 50 health.
void TestTwoUp() {
    namespace jb = tsv::jinbuffs;
    const bool used[4] = {true, true, true, false};
    const int order[4] = {0, 0, -100, 0};  // the lock break, Genjutsu, the ward (set last)
    int calls[4] = {};
    Check("two up: the ward is asked first", jb::GuardOrder(used, order, 4, calls) == 3 && calls[0] == 2 && calls[1] == 0);
    gf::Ward w;
    w.Raise(0, 1, 20000);
    bool swapped = false;
    const auto chain = [&](const gf::Blow& by, bool lands, uint64_t now) {
        float damage = 60.0f;
        if (w.OnDamage(by, lands, damage, 150.0f, now, gf::kHeavyShare, 1).took != gf::Took::Pass) damage = 0.0f;
        swapped = swapped || tsv::genjutsu::Lethal(50.0f, damage);
        return damage;
    };
    Check("two up: the killing blow's wind-up and the blow: the last talisman, no swap",
          chain(kA, false, 100) == 0.0f && chain(kA, true, 900) == 0.0f && !swapped && !w.Up());
    Check("two up: the next killing blow is Genjutsu's", chain(kB, true, 2000) == 60.0f && swapped);
}

void TestRow() {
    const ju::SpellInfo* row = ju::InfoOf(ju::Spell::Gofu);
    Check("row: gofu, its two-hand power the ward's", row && std::strcmp(row->id, "gofu") == 0 &&
                                                          Near(row->power, gf::kTwoHandPower, 1e-6f));
}

void TestEnds() {
    gf::Ward w;
    w.Raise(0, 3, 20000);
    Check("fade: not before its time", !w.Expire(19999) && w.Up());
    Check("fade: at its time, once", w.Expire(20000) && !w.Up() && w.end() == gf::End::Faded && !w.Expire(20100));
    Check("fade: its left time 0", w.LeftS(20000) == 0.0f);
    gf::Ward d;
    d.Raise(0, 3, 20000);
    d.OnDamage(kA, true, 10.0f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("drop: it stood", d.Drop(150) && d.end() == gf::End::Dropped && !d.Absorbing(160));
    Check("drop: twice is nothing", !d.Drop(200));
    gf::Ward r;
    r.Raise(0, 3, 20000);
    r.OnDamage(kA, true, 10.0f, 150.0f, 100, gf::kHeavyShare, 1);
    Check("refresh: it had 2, full again", r.Raise(5000, 3, 20000) == 2 && r.left() == 3 && r.burnAt(2) == 0 &&
                                               r.endsAt() == 25000 && r.end() == gf::End::None);
    Check("refresh: 5 with two hands", r.Raise(6000, 5, 20000) == 3 && r.count() == 5);
    Check("refresh: never past 5", r.Raise(7000, 9, 20000) == 5 && r.count() == 5);
}

void TestUpgrades() {
    gf::Ward w;
    w.Raise(0, 3, 20000);
    Check("Kaeshi: no stagger at rank 1", !w.OnDamage(kA, true, 10.0f, 150.0f, 100, gf::kHeavyShare, 1).stagger);
    Check("Kaeshi: the next hit at rank 2 staggers", w.OnDamage(kA, true, 10.0f, 150.0f, 1000, gf::kHeavyShare, 2).stagger);
    Check("Kaeshi: its later steps do not", !w.OnDamage(kA, true, 10.0f, 150.0f, 1033, gf::kHeavyShare, 2).stagger);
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
    w.OnDamage(kA, true, 10.0f, 150.0f, 5000, gf::kHeavyShare, 1);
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
    s.OnDamage(kA, true, 10.0f, 150.0f, 2000, gf::kHeavyShare, 1);
    Check("burst: at the burned one", gf::Burst(s, 2100, camera, &b, &age) && Near(age, 0.1f) && b.power > 0.0f &&
                                          b.power <= 1.0f && b.away[2] > 0.0f);
    // The burst at a paper's middle, at a light's foot and up.
    gf::Look lights;
    lights.kind = gf::LookKind::Lights;
    sparks::Burst low;
    gf::Burst(s, 2100, camera, &low, &age, lights);
    Check("burst: at the light's middle", Near(low.at[2] - b.at[2], gf::kHeightCm * 0.5f));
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
    const double e5 = js::kWardBellHz * 0.5;
    Check("sound gofu_absorb: the bell an octave under the chime",
          Energy(absorb, 0.0, 0.2, e5) > 3.0 * Energy(absorb, 0.0, 0.2, 500.0) &&
              Energy(absorb, 0.0, 0.2, e5) > 3.0 * Energy(absorb, 0.0, 0.2, js::kWardBellHz));
    const std::vector<float> brk = js::GofuBreak();
    const double e4 = js::kWardBellHz * 0.25;
    // Early, before its bend moves it off the bin: the bell two octaves under the chime.
    Check("sound gofu_break: a lower bell", Energy(brk, 0.0, 0.15, e4) > 2.0 * Energy(brk, 0.0, 0.15, e5));
    Check("sound gofu_break: it bends down", Energy(brk, 0.5, 0.9, e4 * 0.98) > Energy(brk, 0.5, 0.9, e4 * 1.01));
    Check("sound gofu_break: longer than the absorb", js::LengthOf(js::Sound::GofuBreak) > js::LengthOf(js::Sound::GofuAbsorb));
    Check("sound names", std::strcmp(js::Name(js::Sound::GofuCast), "gofu_cast") == 0 &&
                             std::strcmp(js::Name(js::Sound::GofuBreak), "gofu_break") == 0);
}

void TestPapers() {
    const float camera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100.0f, 200.0f, 170.0f, 1};
    const gf::Look look;
    paper::Scene p;
    gf::Ward w;
    Check("papers: none before a cast", !gf::Papers(w, 0, camera, look, &p) && p.count == 0);
    w.Raise(1000, 5, 20000);
    Check("papers: five with two hands", gf::Papers(w, 2000, camera, look, &p) && p.count == 5 && Near(p.bright, look.bright));
    bool square = true, facing = true, upright = true;
    for (int i = 0; i < p.count; ++i) {
        const paper::Sheet& s = p.sheet[i];
        const auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
        square = square && Near(dot(s.out, s.up), 0, 1e-4f) && Near(dot(s.out, s.right), 0, 1e-4f) &&
                 Near(dot(s.up, s.right), 0, 1e-4f) && Near(dot(s.up, s.up), 1, 1e-4f);
        const float toEye[3] = {camera[12] - s.center[0], camera[13] - s.center[1], camera[14] - s.center[2]};
        facing = facing && dot(s.out, toEye) > 0.9f * std::sqrt(dot(toEye, toEye));
        upright = upright && s.up[2] > 0.7f && Near(s.right[2], 0, 1e-4f);
        // Read from inside the ring, the letter is not mirrored: right x up = its face.
        const float* a = s.right;
        const float* b = s.up;
        const float cross[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        facing = facing && dot(cross, s.out) > 0.99f;
    }
    Check("papers: flat sheets, upright, their faces up to the eyes", square && facing && upright);
    w.OnDamage(kA, true, 10.0f, 150.0f, 5000, gf::kHeavyShare, 1);
    gf::Papers(w, 5450, camera, look, &p);
    Check("papers: a burned one burns where it was", p.count == 5 && Near(p.sheet[4].burn, 0.5f, 0.01f) && p.sheet[0].burn == 0.0f);
    Check("papers: then it is gone", gf::Papers(w, 5000 + gf::kAshMs, camera, look, &p) && p.count == 4);
    float bad[16];
    std::memcpy(bad, camera, sizeof(bad));
    bad[12] = NAN;
    Check("papers: a camera not known draws nothing", !gf::Papers(w, 6000, bad, look, &p));
    w.Expire(21000);
    Check("papers: fading at the end, then none", gf::Papers(w, 21300, camera, look, &p) && p.sheet[0].alpha < 0.6f &&
                                                      !gf::Papers(w, 21000 + gf::kFadeOutMs, camera, look, &p));
}

}  // namespace

int main(int argc, char** argv) {
    TestParse();
    TestTalismansFor();
    TestWard();
    TestEstimates();
    TestStepKind();
    TestTwoUp();
    TestRow();
    TestEnds();
    TestUpgrades();
    TestLook();
    TestSounds();
    TestPapers();
    (void)argc;
    (void)argv;
    std::printf("gofu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
