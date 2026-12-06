// Offline checks for Mushin's layers (src/game/MushinLayers.h): mushin_layers.txt's table (its
// lines, comments, other words, "off", bad lines), the owner's defaults, the factor each layer's
// time step gets in the focus, the decisions logged for each layer, and the sites the hooks go on
// (their bytes are a movss load of a clock channel's dt into the register the hook scales).
//
//   build\bin\mushin_layers_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/MushinLayers.h"

using namespace tsv::mushinlayers;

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

bool Near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) < tolerance; }

void TestDefaults() {
    const Table t = Parse(false, "");
    Check("defaults: jin real", t.mode[kJin] == Mode::Real);
    Check("defaults: wind real", t.mode[kWind] == Mode::Real);
    Check("defaults: leaves real", t.mode[kLeaves] == Mode::Real);
    Check("defaults: everything else slow",
          t.mode[kParticles] == Mode::Slow && t.mode[kCloth] == Mode::Slow &&
              t.mode[kWeather] == Mode::Slow && t.mode[kAudio] == Mode::Slow &&
              t.mode[kEnemies] == Mode::Slow && t.mode[kProjectiles] == Mode::Slow);
    Check("defaults: nothing bad, not off", t.bad == 0 && !t.off);
    const Table empty = Parse(true, "");
    bool same = true;
    for (int i = 0; i < kCount; ++i) same = same && empty.mode[i] == t.mode[i];
    Check("defaults: an empty file is the defaults", same && empty.bad == 0);
    Check("names: one per layer", sizeof(kNames) / sizeof(kNames[0]) == kCount);
    for (int i = 0; i < kCount; ++i) {
        Check("names: each name is its own layer", LayerOf(kNames[i]) == i);
    }
}

void TestParse() {
    Table t = Parse(true, "wind slow\nenemies real\r\naudio real");
    Check("parse: wind slow", t.mode[kWind] == Mode::Slow && t.set[kWind]);
    Check("parse: enemies real", t.mode[kEnemies] == Mode::Real && t.set[kEnemies]);
    Check("parse: CRLF lines", t.mode[kAudio] == Mode::Real);
    Check("parse: the rest keep the defaults",
          t.mode[kJin] == Mode::Real && t.mode[kLeaves] == Mode::Real &&
              t.mode[kCloth] == Mode::Slow && !t.set[kJin]);
    t = Parse(true, "# the layers\n\n  Jin   SLOW  # Jin slowed too\nWIND: slow\ncloth=real");
    Check("parse: comments and blank lines", t.bad == 0);
    Check("parse: upper case and spacing", t.mode[kJin] == Mode::Slow);
    Check("parse: a colon", t.mode[kWind] == Mode::Slow);
    Check("parse: an equals sign", t.mode[kCloth] == Mode::Real);
    t = Parse(true, "grass slow\nhair real\nclouds real\narrows real\nsound real\nvfx real\ndebris slow");
    Check("parse: other words", t.mode[kWind] == Mode::Slow && t.mode[kCloth] == Mode::Real &&
                                    t.mode[kWeather] == Mode::Real &&
                                    t.mode[kProjectiles] == Mode::Real &&
                                    t.mode[kAudio] == Mode::Real &&
                                    t.mode[kParticles] == Mode::Real &&
                                    t.mode[kLeaves] == Mode::Slow && t.bad == 0);
    t = Parse(true, "wind fast\nrain real\nwind\nwind real slow\nleaves slow");
    Check("parse: four bad lines counted", t.bad == 4);
    Check("parse: the first bad line kept", t.firstBad == "wind fast");
    Check("parse: a bad line changes nothing", t.mode[kWind] == Mode::Real);
    Check("parse: good lines after bad ones", t.mode[kLeaves] == Mode::Slow);
    t = Parse(true, "wind slow\nwind real");
    Check("parse: the last line wins", t.mode[kWind] == Mode::Real);
    t = Parse(true, "off\nwind real");
    Check("parse: off is every layer slow", t.off);
    bool allSlow = true;
    for (int i = 0; i < kCount; ++i) allSlow = allSlow && t.mode[i] == Mode::Slow;
    Check("parse: off wins over a real line", allSlow);
    t = Parse(true, "wind real # slow");
    Check("parse: a comment after the words", t.mode[kWind] == Mode::Real && t.bad == 0);
    t = Parse(true, "no newline at the end: wind slow");
    Check("parse: a long bad line", t.bad == 1);
    t = Parse(true, "wind slow");
    Check("parse: no newline at the end", t.mode[kWind] == Mode::Slow);
}

void TestFactor() {
    Check("factor: real at 0.1 is 10", Near(Factor(Mode::Real, 0.1f), 10.0f));
    Check("factor: real at 0.3", Near(Factor(Mode::Real, 0.3f), 1.0f / 0.3f));
    Check("factor: slow is 1", Factor(Mode::Slow, 0.1f) == 1.0f);
    Check("factor: no focus is 1", Factor(Mode::Real, 1.0f) == 1.0f);
    Check("factor: faster than 1 is 1", Factor(Mode::Real, 2.0f) == 1.0f);
    Check("factor: a stopped world is 1, not endless", Factor(Mode::Real, 0.0f) == 1.0f);
    Check("factor: not a number is 1", Factor(Mode::Real, std::nanf("")) == 1.0f);
    Check("factor: at most 20", Factor(Mode::Real, 0.01f) == kMostFactor);
    Check("factor: Jin's at the least slow", Near(Factor(Mode::Real, 0.05f), 20.0f));
    Check("scaled: the dt times the factor", Near(Scaled(0.0033f, 10.0f), 0.033f));
    Check("scaled: factor 1 leaves it", Scaled(0.01f, 1.0f) == 0.01f);
    Check("scaled: a 0 dt (paused) stays 0", Scaled(0.0f, 10.0f) == 0.0f);
    Check("scaled: a bad dt is the game's", std::isnan(Scaled(std::nanf(""), 10.0f)));
    Check("scaled: a negative dt is the game's", Scaled(-1.0f, 10.0f) == -1.0f);
    Check("scaled: a bad factor leaves it", Scaled(0.01f, std::nanf("")) == 0.01f);
    // Over a focus the real layer's time keeps pace with real time: 90 frames of 1/90 s at x0.1.
    float layer = 0.0f, world = 0.0f;
    for (int i = 0; i < 90; ++i) {
        const float dt = (1.0f / 90.0f) * 0.1f;
        world += dt;
        layer += Scaled(dt, Factor(Mode::Real, 0.1f));
    }
    Check("factor: a real layer runs a real second in one", Near(layer, 1.0f, 1e-3f));
    Check("factor: the world a tenth", Near(world, 0.1f, 1e-3f));
}

void TestDecide() {
    Check("decide: slow is slow whatever", Decide(Mode::Slow, Support::Separated, true) == State::Slow &&
                                               Decide(Mode::Slow, Support::NotYet, false) == State::Slow);
    Check("decide: real and hooked", Decide(Mode::Real, Support::Separated, true) == State::Real);
    Check("decide: real, partly, hooked", Decide(Mode::Real, Support::Partly, true) == State::Real);
    Check("decide: real but other bytes", Decide(Mode::Real, Support::Separated, false) == State::NoHook);
    Check("decide: real but not separable", Decide(Mode::Real, Support::NotYet, true) == State::NotSeparable);
    Check("decide: each state has words", std::strlen(StateName(State::Slow)) > 0 &&
                                              std::strlen(StateName(State::Real)) > 0 &&
                                              std::strlen(StateName(State::NotSeparable)) > 0 &&
                                              std::strlen(StateName(State::NoHook)) > 0);
}

void TestSites() {
    bool hasSite[kCount] = {};
    for (const Site& s : kSites) {
        Check("site: a layer", s.layer > kJin && s.layer < kCount);
        hasSite[s.layer] = true;
        Check("site: it says what it is", s.what && std::strlen(s.what) > 10);
        if (s.kind == SiteKind::Scale) {
            // mulss xmm0, xmm7 (the scale times 100), then mov edx, <the RTPC's ID>; hooked on
            // the multiply itself, xmm0 holding the game channel's scale.
            Check("site: a scale's multiply", s.bytes[0] == 0xF3 && s.bytes[1] == 0x0F &&
                                                  s.bytes[2] == 0x59 && s.bytes[3] == 0xC7 &&
                                                  s.bytes[4] == 0xBA);
            Check("site: the scale is hooked where it is", s.hook == s.check && s.xmm == 0);
            continue;
        }
        // movss xmm, [rip + disp32]: F3 (REX 44 for xmm8..15) 0F 10 modrm(00 reg 101).
        const int rex = s.bytes[1] == 0x44 ? 1 : 0;
        Check("site: a movss load", s.bytes[0] == 0xF3 && s.bytes[1 + rex] == 0x0F &&
                                        s.bytes[2 + rex] == 0x10);
        const uint8_t modrm = s.bytes[3 + rex];
        Check("site: rip-relative", (modrm & 0xC7) == 0x05);
        Check("site: the register hooked is the one loaded",
              ((modrm >> 3) & 7) + (rex ? 8 : 0) == s.xmm);
        if (s.kind == SiteKind::Join) {
            // ... then jmp short to the join, where the hook is.
            Check("site: a join's jump", s.bytes[8 + rex] == 0xEB);
            Check("site: the hook is where it jumps",
                  s.hook == s.check + static_cast<uintptr_t>(8 + rex + 2 + s.bytes[9 + rex]));
        } else {
            Check("site: the hook is the next instruction",
                  s.hook == s.check + static_cast<uintptr_t>(8 + rex));
        }
        // The dt it loads is a clock channel's (+0x149EDF0 + 8, 0x18, 0x28, 0x38 or 0x48).
        int32_t disp = 0;
        std::memcpy(&disp, s.bytes + 4 + rex, 4);
        const uintptr_t target = s.check + 8 + rex + static_cast<intptr_t>(disp);
        const uintptr_t channel = target - kClock;
        Check("site: a clock channel's dt", target > kClock && channel <= 0x48 && channel % 0x10 == 8);
        Check("site: not the real channel's (it would need no hook)", channel != kRealDt);
    }
    // The sites' bytes are each their own: no two hooks on one place.
    for (int i = 0; i < kSiteCount; ++i) {
        for (int j = i + 1; j < kSiteCount; ++j) {
            Check("site: each its own place", kSites[i].hook != kSites[j].hook);
        }
    }
    Check("site: the wind's main step", kSites[0].layer == kWind && kSites[0].hook == 0x65C2E2);
    for (int i = 0; i < kCount; ++i) {
        const LayerInfo info = Info(i);
        Check("info: words for each layer", info.how && std::strlen(info.how) > 10);
        if (i == kJin) {
            Check("info: Jin is separated (his dilation, no site)",
                  info.support == Support::Separated && !hasSite[i]);
        } else if (info.support == Support::NotYet) {
            Check("info: a layer not separable has no site", !hasSite[i]);
        } else {
            Check("info: a separated layer has a site", hasSite[i]);
        }
    }
    Check("info: the wind is separated", Info(kWind).support != Support::NotYet);
    Check("info: the leaves are not yet", Info(kLeaves).support == Support::NotYet);
    Check("site: the cloth's join at +0x57E100",
          [] {
              for (const Site& s : kSites) {
                  if (s.layer == kCloth) return s.kind == SiteKind::Join && s.hook == 0x57E100 && s.xmm == 14;
              }
              return false;
          }());
}

void TestCloth() {
    const float dt = 0.0011f, real = 0.011f;
    Check("cloth: the cloth layer's factor", ClothFactor(10.0f, 1.0f, false, dt, real) == 10.0f);
    Check("cloth: slowed is 1", ClothFactor(1.0f, 1.0f, false, dt, real) == 1.0f);
    Check("cloth: Jin's own follows the jin layer", ClothFactor(1.0f, 10.0f, true, dt, real) == 10.0f);
    Check("cloth: another's does not take Jin's", ClothFactor(1.0f, 10.0f, false, dt, real) == 1.0f);
    Check("cloth: the more of the two", ClothFactor(5.0f, 10.0f, true, dt, real) == 10.0f &&
                                            ClothFactor(10.0f, 5.0f, true, dt, real) == 10.0f);
    Check("cloth: a cloth on real time is left", ClothFactor(10.0f, 10.0f, true, real, real) == 1.0f);
    Check("cloth: a bad factor is 1", ClothFactor(std::nanf(""), 1.0f, false, dt, real) == 1.0f);
}

}  // namespace

int main() {
    TestDefaults();
    TestParse();
    TestFactor();
    TestDecide();
    TestSites();
    TestCloth();
    std::printf("mushin_layers_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
