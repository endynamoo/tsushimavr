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

void TestMomentumWords() {
    Table t = Parse(false, "");
    Check("momentum: on by default, x1.8 over 3 s",
          Near(t.momentumCap, 1.8f) && Near(t.momentumSeconds, 3.0f));
    t = Parse(true, "momentum 2.5 4");
    Check("momentum: cap and seconds", Near(t.momentumCap, 2.5f) && Near(t.momentumSeconds, 4.0f) &&
                                           t.bad == 0);
    t = Parse(true, "momentum 0");
    Check("momentum: 0 is off", t.momentumCap == 1.0f && t.bad == 0);
    t = Parse(true, "Momentum OFF");
    Check("momentum: off", t.momentumCap == 1.0f);
    t = Parse(true, "momentum 5 3\nmomentum 1.5 0.01\nmomentum fast 3\nmomentum 2");
    Check("momentum: out of range or wrong words are bad lines", t.bad == 4 &&
                                                                     Near(t.momentumCap, 1.8f));
    t = Parse(true, "momentum 1 3");
    Check("momentum: a cap of 1 is none", t.momentumCap == 1.0f && t.bad == 0);
    t = Parse(true, "momentum 2 2 # faster\nwind slow");
    Check("momentum: with a comment, other lines read", Near(t.momentumCap, 2.0f) &&
                                                            t.mode[kWind] == Mode::Slow);
}

// Jin's speed against his real speed, frame by frame at 90 Hz, walking `cmPerS` along (dx, dy).
float Walk(Momentum& m, float seconds, float cmPerS, float dx, float dy, bool on = true,
           float cap = 1.8f, float ramp = 3.0f) {
    const float dt = 1.0f / 90.0f;
    float f = m.factor();
    const float len = std::sqrt(dx * dx + dy * dy);
    for (float t = 0.0f; t < seconds; t += dt) {
        const float move[2] = {dx / len * cmPerS * dt * f, dy / len * cmPerS * dt * f};
        f = m.Update(move, dt, on, cap, ramp);
    }
    return f;
}

void TestMomentum() {
    Momentum m;
    Check("momentum: 1 at first", m.factor() == 1.0f);
    float f = Walk(m, 1.0f, 300.0f, 1.0f, 0.0f);
    Check("momentum: rising after 1 s", f > 1.05f && f < 1.8f);
    const float at1 = f;
    f = Walk(m, 1.0f, 300.0f, 1.0f, 0.0f);
    Check("momentum: higher after 2 s", f > at1);
    f = Walk(m, 1.2f, 300.0f, 1.0f, 0.0f);
    Check("momentum: full after about 3 s", Near(f, 1.8f, 1e-3f));
    f = Walk(m, 5.0f, 300.0f, 1.0f, 0.0f);
    Check("momentum: never over the cap", Near(f, 1.8f, 1e-3f));
    // A gentle bend (20 degrees) keeps it.
    f = Walk(m, 1.0f, 300.0f, std::cos(0.35f), std::sin(0.35f));
    Check("momentum: kept through a gentle bend", f > 1.75f);
    // A hard turn (back the other way) drops it fast.
    Walk(m, 3.0f, 300.0f, 1.0f, 0.0f);
    f = Walk(m, 0.4f, 300.0f, -1.0f, 0.0f);
    Check("momentum: a hard turn drops it within 0.4 s", f < 1.1f);
    // Then he builds again in the new way.
    f = Walk(m, 3.5f, 300.0f, -1.0f, 0.0f);
    Check("momentum: builds again the new way", Near(f, 1.8f, 1e-3f));
    // Stopping drops it fast.
    // (his speed is judged over 0.1 s, so it takes about 0.25 s to fall under the stop, then
    // 0.3 s from full to 1)
    f = Walk(m, 0.6f, 0.0f, 1.0f, 0.0f);
    Check("momentum: stopping drops it within 0.6 s", f == 1.0f);
    Check("momentum: dropping", m.ramp() == Ramp::Dropping);
    // Too slow to advance, not stopped: held.
    Momentum h;
    Walk(h, 1.5f, 300.0f, 0.0f, 1.0f);
    Walk(h, 0.5f, 70.0f / h.factor(), 0.0f, 1.0f);
    const float held = h.factor();
    f = Walk(h, 1.0f, 70.0f / held, 0.0f, 1.0f);
    Check("momentum: held while walking slowly", held > 1.1f && Near(f, held, 1e-4f) &&
                                                     h.ramp() == Ramp::Holding);
    // Off: 1, at once.
    f = Walk(h, 0.1f, 300.0f, 0.0f, 1.0f, false);
    Check("momentum: off is 1", f == 1.0f && h.ramp() == Ramp::Off);
    // No cap: 1.
    Momentum n;
    f = Walk(n, 4.0f, 300.0f, 1.0f, 0.0f, true, 1.0f);
    Check("momentum: a cap of 1 is none", f == 1.0f);
    // Smooth: no step bigger than a frame's share.
    Momentum s;
    float last = 1.0f, jump = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const float move[2] = {300.0f / 90.0f * last, 0.0f};
        const float now = s.Update(move, 1.0f / 90.0f, true, 1.8f, 3.0f);
        jump = std::fmax(jump, std::fabs(now - last));
        last = now;
    }
    Check("momentum: continuous", jump < 0.01f);
    // A game that moves him every other frame still advances (the window).
    Momentum e;
    for (int i = 0; i < 270; ++i) {
        const float move[2] = {i % 2 ? 600.0f / 90.0f : 0.0f, 0.0f};
        e.Update(move, 1.0f / 90.0f, true, 1.8f, 3.0f);
    }
    Check("momentum: every other frame counts", e.factor() > 1.7f);
    // A pause or a load (a long dt) keeps it as it was.
    const float before = e.factor();
    const float move0[2] = {0.0f, 0.0f};
    Check("momentum: a long dt changes nothing", e.Update(move0, 1.0f, true, 1.8f, 3.0f) == before);
    Check("momentum: steps of 0.1", Near(MomentumStep(1.46f), 1.5f) && MomentumStep(1.0f) == 1.0f &&
                                        Near(MomentumStep(1.8f), 1.8f) && MomentumStep(0.5f) == 1.0f);
}

// One update of Jin's travel in the focus, as the move's hook makes it (RoomMove.cpp): the game's
// step at `realCmPerS` of real time, his velocity `velocity` (+0x200) and the step's rate over
// the game's dt (+0x240, `rate`); the blend, the budget and kTravelMost. Returns the step made.
float Made(TravelBlend& blend, TravelBudget& budget, float realCmPerS, float velocity, float rate,
           float scale, float momentum, float dt) {
    float step[2] = {realCmPerS * dt, 0.0f};
    const float factor = blend.Update(velocity, rate, dt, scale, momentum);
    budget.Apply(step, factor, velocity, momentum, dt);
    Travel(step, 1.0f, dt);
    return step[0];
}

// The owner, 2026-12-06 (after bout 223): "Mushin still has too much jank, check log. For all
// jank." His travel's stretch now comes from the game's own numbers, smoothly: no x1 <-> x10.
void TestBlend() {
    const float dt = 1.0f / 90.0f;
    // The target: root motion (rate (m/scale) x his velocity) is left; a game-time step (rate =
    // his velocity) is stretched m/scale; between is between.
    Check("blend: root motion is left", Near(StretchTarget(425.0f, 4250.0f, 0.1f), 1.0f));
    Check("blend: a game-time step x1/scale", Near(StretchTarget(424.0f, 425.0f, 0.1f), 10.0f, 0.05f));
    Check("blend: the momentum on a game-time step", Near(StretchTarget(400.0f, 400.0f, 0.1f, 1.8f), 18.0f));
    Check("blend: the momentum's root motion is left (no x1.8 squared)",
          Near(StretchTarget(425.0f, 425.0f * 18.0f, 0.1f, 1.8f), 1.0f));
    Check("blend: a blend is between", Near(StretchTarget(400.0f, 2000.0f, 0.1f), 2.0f));
    // Bout 223's "slowed" verdicts with the velocity at the step's real speed (472 cm/s in the
    // game's time, velocity 62; 489 / 43; 358 / 30): dilated shuffles, no x10 any more.
    Check("blend: bout 223's shuffles are not stretched x10",
          StretchTarget(62.0f, 4720.0f, 0.1f) < 1.01f && StretchTarget(43.0f, 4890.0f, 0.1f) < 1.01f);
    Check("blend: too slow to judge", StretchTarget(10.0f, 100.0f, 0.1f) < 0.0f);
    Check("blend: no focus is not judged", StretchTarget(400.0f, 400.0f, 1.0f) < 0.0f);
    Check("blend: no rate is not judged", StretchTarget(400.0f, 0.0f, 0.1f) < 0.0f);
    Check("blend: not a number", StretchTarget(std::nanf(""), 400.0f, 0.1f) < 0.0f);
    Check("blend: held to the most", Near(StretchTarget(400.0f, 1.0f, 0.1f), 10.0f) &&
                                         Near(StretchMost(0.01f, 1.0f), kMostFactor));

    // The first judged step is taken as it is; standing keeps it.
    TravelBlend a;
    Check("blend: x1 before any step", a.factor() == 1.0f && !a.known());
    Check("blend: the first step at once", Near(a.Update(400.0f, 400.0f, dt, 0.1f), 10.0f, 0.05f));
    Check("blend: standing keeps it", Near(a.Update(5.0f, 0.0f, dt, 0.1f), 10.0f, 0.05f));
    // A switch to root motion: down within 0.1 s.
    for (int i = 0; i < 9; ++i) a.Update(400.0f, 4000.0f, dt, 0.1f);
    Check("blend: down within 0.1 s", a.factor() < 1.2f);
    // And back up, smoothly: never a jump, all of it within 0.6 s.
    float jump = 0.0f, last = a.factor();
    for (int i = 0; i < 54; ++i) {
        const float now = a.Update(400.0f, 400.0f, dt, 0.1f);
        jump = std::fmax(jump, std::fabs(std::log(now / last)));
        last = now;
    }
    Check("blend: up with no jump", jump <= std::log(10.0f) * dt / kBlendFull + 1e-4f);
    Check("blend: up within 0.6 s", a.factor() > 9.5f);
    Check("blend: a pause changes nothing", Near(a.Update(400.0f, 4000.0f, 1.0f, 0.1f), a.factor()));
    a.Reset();
    Check("blend: reset", a.factor() == 1.0f && !a.known());
    Check("blend: no focus resets", Near(a.Update(400.0f, 400.0f, dt, 0.1f), 10.0f, 0.05f) &&
                                        a.Update(400.0f, 400.0f, dt, 1.0f) == 1.0f && !a.known());

    // Bout 223 (21:27:08.7 to 09.1): game-time steps during the draw (24 cm/s of real time,
    // velocity 218), then on landing root motion at 450 cm/s (rate 4500). The judge stretched
    // the first real-speed steps x10 (1209 cm/s); now he never goes over 1.1 times his velocity.
    TravelBlend b;
    TravelBudget g;
    float slowTotal = 0.0f;
    for (int i = 0; i < 36; ++i) slowTotal += Made(b, g, 21.8f, 218.0f, 218.0f, 0.1f, 1.0f, dt);
    Check("blend: the draw's game-time steps at his velocity", Near(slowTotal / (36 * dt), 218.0f, 15.0f));
    float fastest = 0.0f, landTotal = 0.0f;
    for (int i = 0; i < 45; ++i) {
        const float made = Made(b, g, 450.0f, 450.0f, 4500.0f, 0.1f, 1.0f, dt);
        fastest = std::fmax(fastest, made / dt);
        landTotal += made;
    }
    Check("blend: no lurch on landing", fastest <= 450.0f * kBudgetMargin + 1.0f);
    Check("blend: and then the game's own run", Near(landTotal / (45 * dt), 450.0f, 25.0f));

    // At full momentum (x1.8, on his dilation too): root motion at 425 x 1.8 = 765 cm/s is left,
    // not made 1374 (bout 223 21:27:06: x1.8 squared).
    TravelBlend c;
    TravelBudget h;
    float run = 0.0f;
    for (int i = 0; i < 90; ++i) run += Made(c, h, 765.0f, 425.0f, 425.0f * 18.0f, 0.1f, 1.8f, dt);
    Check("blend: full momentum is x1.8 once", Near(run, 765.0f, 5.0f));
    // A game-time run at full momentum: 425 cm/s natural, x1.8.
    TravelBlend d;
    TravelBudget k;
    run = 0.0f;
    for (int i = 0; i < 90; ++i) run += Made(d, k, 42.5f, 425.0f, 425.0f, 0.1f, 1.8f, dt);
    Check("blend: a game-time run at full momentum x1.8", Near(run, 765.0f, 25.0f));

    // A game that moves him every other update (a zero step, then a double): the budget keeps
    // the distance.
    TravelBlend e;
    TravelBudget m;
    float every = 0.0f;
    for (int i = 0; i < 90; ++i) {
        float step[2] = {i % 2 ? 2.0f * 30.0f * dt : 0.0f, 0.0f};  // 30 cm/s of real time
        const float f = e.Update(300.0f, i % 2 ? 300.0f : 0.0f, dt, 0.1f, 1.0f);
        m.Apply(step, f, 300.0f, 1.0f, dt);
        every += step[0];
    }
    Check("blend: every other update keeps the distance", Near(every, 300.0f, 15.0f));
    // Never below the game's own step, and a step with no velocity known is the blend's.
    TravelBudget n;
    float shortStep[2] = {10.0f, 0.0f};
    Check("budget: never below the game's", n.Apply(shortStep, 3.0f, 30.0f, 1.0f, dt) == 1.0f &&
                                                  shortStep[0] == 10.0f);
    float unknown[2] = {1.0f, 0.0f};
    Check("budget: no velocity known, the game's step",
          n.Apply(unknown, 3.0f, 0.0f, 1.0f, dt) == 1.0f && unknown[0] == 1.0f);
    float none[2] = {1.0f, 0.0f};
    Check("budget: x1 is left", n.Apply(none, 1.0f, 300.0f, 1.0f, dt) == 1.0f && none[0] == 1.0f);
}

// The strike dash's clearance: "dash lift", the ease, and the height over the ground (no arc).
void TestDashLift() {
    Table t = Parse(false, "");
    Check("lift: 5 cm by default", Near(t.dashLift, 5.0f) && Near(kDashLiftDefault, 5.0f));
    t = Parse(true, "dash lift 8");
    Check("lift: dash lift 8", Near(t.dashLift, 8.0f) && t.bad == 0);
    t = Parse(true, "dash lift 0");
    Check("lift: 0 is off", t.dashLift == 0.0f && t.bad == 0);
    t = Parse(true, "Dash Lift OFF");
    Check("lift: off", t.dashLift == 0.0f && t.bad == 0);
    t = Parse(true, "dash lift 40\ndash lift -3\ndash 5\ndash lift high");
    Check("lift: out of range or wrong words are bad", t.bad == 4 && Near(t.dashLift, 5.0f));

    // The ease: 0 to 1 over 0.1 s while dashing, back over 0.1 s after.
    const float dt = 1.0f / 90.0f;
    float w = 0.0f;
    for (int i = 0; i < 4; ++i) w = LiftWeight(w, true, dt);
    Check("lift: easing in", w > 0.4f && w < 0.5f);
    for (int i = 0; i < 6; ++i) w = LiftWeight(w, true, dt);
    Check("lift: full after 0.1 s", w == 1.0f);
    for (int i = 0; i < 100; ++i) w = LiftWeight(w, true, dt);
    Check("lift: held at full", w == 1.0f);
    for (int i = 0; i < 5; ++i) w = LiftWeight(w, false, dt);
    Check("lift: easing out", w > 0.4f && w < 0.6f);
    for (int i = 0; i < 6; ++i) w = LiftWeight(w, false, dt);
    Check("lift: out after 0.1 s", w == 0.0f);
    Check("lift: a pause keeps it", LiftWeight(0.5f, true, 1.0f) == 0.5f);
    Check("lift: a pause out of the dash is 0", LiftWeight(0.5f, false, 1.0f) == 0.0f);

    // The height: the ground plus the lift at full, the game's at 0, between in the ease.
    Check("height: full is the ground plus 5", Near(DashZ(100.0f, 98.0f, 5.0f, 1.0f), 103.0f));
    Check("height: none is the game's", DashZ(100.0f, 98.0f, 5.0f, 0.0f) == 100.0f);
    Check("height: half way", Near(DashZ(100.0f, 98.0f, 5.0f, 0.5f), 101.5f));
    Check("height: rising ground lifts him", Near(DashZ(100.0f, 130.0f, 5.0f, 1.0f), 135.0f));
    Check("height: falling ground lowers him", Near(DashZ(100.0f, 80.0f, 5.0f, 1.0f), 85.0f));
    Check("height: a ground too far is not his", DashZ(100.0f, -50.0f, 5.0f, 1.0f) == 100.0f &&
                                                     DashZ(100.0f, 250.0f, 5.0f, 1.0f) == 100.0f);
    Check("height: not a number is the game's", DashZ(100.0f, std::nanf(""), 5.0f, 1.0f) == 100.0f);
    // No arc: over a dash on flat ground the clearance is the same all through its middle.
    float most = 0.0f, least = 1e9f;
    w = 0.0f;
    for (int i = 0; i < 60; ++i) {
        w = LiftWeight(w, i < 45, dt);
        const float z = DashZ(0.0f, 0.0f, 5.0f, w);
        if (i >= 10 && i < 45) {
            most = std::fmax(most, z);
            least = std::fmin(least, z);
        }
    }
    Check("height: steady in the dash, no arc", Near(most, 5.0f) && Near(least, 5.0f));
    // Up a slope (2 cm a frame): always the lift over the ground under him, never into it.
    w = 1.0f;
    bool under = false;
    for (int i = 0; i < 40; ++i) {
        const float ground = 2.0f * static_cast<float>(i);
        const float game = ground - 3.0f;  // the game's height lags the rising ground
        const float z = DashZ(game, ground, 5.0f, w);
        if (z < ground + 4.99f) under = true;
    }
    Check("height: up a slope, never into the ground", !under);
}

void TestTravel() {
    float step[2] = {1.0f, 0.0f};  // 1 cm in 1/90 s: 90 cm/s slowed
    const float dt = 1.0f / 90.0f;
    Check("travel: x10", Near(Travel(step, 10.0f, dt), 10.0f) && Near(step[0], 10.0f));
    float same[2] = {1.0f, 2.0f};
    Check("travel: 1 leaves it", Travel(same, 1.0f, dt) == 1.0f && same[0] == 1.0f && same[1] == 2.0f);
    float big[2] = {20.0f, 0.0f};  // already 1800 cm/s
    const float k = Travel(big, 10.0f, dt);
    Check("travel: held to the most", Near(big[0] / dt, kTravelMost, 1.0f) && k < 2.0f);
    float huge[2] = {50.0f, 0.0f};  // faster than the most already: left
    Check("travel: never shortened", Travel(huge, 10.0f, dt) == 1.0f && huge[0] == 50.0f);
    float none[2] = {0.0f, 0.0f};
    Check("travel: no step stays none", Travel(none, 10.0f, dt) == 1.0f && none[0] == 0.0f);
    float paused[2] = {1.0f, 0.0f};
    Check("travel: a pause is left", Travel(paused, 10.0f, 0.5f) == 1.0f && paused[0] == 1.0f);
    float bad[2] = {1.0f, 0.0f};
    Check("travel: a bad factor is left", Travel(bad, std::nanf(""), dt) == 1.0f && bad[0] == 1.0f);
    // The way is kept.
    float way[2] = {3.0f, 4.0f};
    Travel(way, 2.0f, dt);
    Check("travel: the way is kept", Near(way[0], 6.0f) && Near(way[1], 8.0f));
    // Over a focus at x0.10, his slowed steps make his real speed again.
    float total = 0.0f;
    for (int i = 0; i < 90; ++i) {
        float s[2] = {300.0f * 0.1f * dt, 0.0f};  // 300 cm/s in game time, slowed
        Travel(s, Factor(Mode::Real, 0.1f), dt);
        total += s[0];
    }
    Check("travel: his real speed over a second", Near(total, 300.0f, 0.5f));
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

// The owner, bout 212: any steady turn loses momentum; only straight running raises it.
void TestTurnBleeds() {
    using namespace tsv::mushinlayers;
    Momentum m;
    const float dt = 1.0f / 72.0f;
    for (int i = 0; i < 72 * 4; ++i) {
        const float step[2] = {500.0f * dt, 0.0f};
        m.Update(step, dt, true, 1.8f, 3.0f);
    }
    const float full = m.factor();
    Check("bleed: straight builds it full", full > 1.79f);
    float a = 0.0f;
    // A steady 45 deg/s curve for one second, and the kTurnWindow its smoothed rate takes to
    // show (2026-12-06: the rate is smoothed so that a run's sway is no turn).
    for (int i = 0; i < 72 + static_cast<int>(72 * kTurnWindow); ++i) {
        a += 45.0f * dt / 57.2957795f;
        const float step[2] = {500.0f * dt * std::cos(a), 500.0f * dt * std::sin(a)};
        m.Update(step, dt, true, 1.8f, 3.0f);
    }
    Check("bleed: a steady curve loses about half", m.factor() < full - 0.3f && m.factor() > 1.0f);
    for (int i = 0; i < 72 * 2; ++i) {  // a tight circle: it all goes
        a += 120.0f * dt / 57.2957795f;
        const float step[2] = {500.0f * dt * std::cos(a), 500.0f * dt * std::sin(a)};
        m.Update(step, dt, true, 1.8f, 3.0f);
    }
    Check("bleed: a tight turn loses it all", m.factor() < 1.01f);
}


// The owner, 2026-12-06: "Mushin still has too much jank, check log. For all jank." Bout 223: a
// straight run's sway read as turns every other update ("dropping (he turned)" 209 times in
// 12 s, the dilation x15 -> x14 -> x15 in 33 ms). The sway is no turn; a held curve still is.
void TestSwayIsNoTurn() {
    using namespace tsv::mushinlayers;
    const float dt = 1.0f / 120.0f;
    Momentum m;
    int flips = 0;
    Ramp last = Ramp::Off;
    float lowAfterFull = 9.0f;
    bool full = false;
    float side = 0.0f;
    for (int i = 0; i < 120 * 5; ++i) {
        // 1379 cm/s (bout 223 21:27:05), his gait swaying him 3 cm either side at 3 Hz, and the
        // way jittering 0.4 degrees either side each update (the unsigned rate flipped the ramp
        // over 100 times in these 5 s).
        const float nowSide = 3.0f * std::sin(2.0f * 3.14159265f * 3.0f * i * dt);
        const float lateral = nowSide - side;
        side = nowSide;
        const float a = (i % 2 ? 0.4f : -0.4f) / 57.2957795f;
        const float fwd = 1379.0f * dt;
        const float step[2] = {fwd * std::cos(a) - lateral * std::sin(a),
                               fwd * std::sin(a) + lateral * std::cos(a)};
        const float f = m.Update(step, dt, true, 1.8f, 3.0f);
        if (m.ramp() == Ramp::Dropping && last != Ramp::Dropping) ++flips;
        last = m.ramp();
        if (f > 1.799f) full = true;
        if (full) lowAfterFull = std::fmin(lowAfterFull, f);
    }
    Check("sway: a straight run builds to full", full);
    Check("sway: never read as a turn", flips == 0);
    Check("sway: and stays full", lowAfterFull > 1.79f);
    // A curve of 25 deg/s held (bout 223 21:26:58: the stick 63 to 76 degrees aside) bleeds it.
    float a = 0.0f;
    for (int i = 0; i < 120; ++i) {
        a += 25.0f * dt / 57.2957795f;
        const float sway = (i % 2 ? 0.4f : -0.4f) / 57.2957795f;
        const float step[2] = {600.0f * dt * std::cos(a + sway), 600.0f * dt * std::sin(a + sway)};
        m.Update(step, dt, true, 1.8f, 3.0f);
    }
    Check("sway: a held curve still bleeds", m.factor() < 1.75f && std::fabs(m.turn()) > 15.0f);
}

int main() {
    TestTurnBleeds();
    TestSwayIsNoTurn();
    TestDefaults();
    TestParse();
    TestFactor();
    TestDecide();
    TestSites();
    TestCloth();
    TestMomentumWords();
    TestMomentum();
    TestTravel();
    TestBlend();
    TestDashLift();
    std::printf("mushin_layers_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
