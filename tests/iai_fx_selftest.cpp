// Offline checks for the Iai Flash's own look and sound (src/game/IaiFx.h, src/game/IaiSynth.h;
// 2026-12-18, feat/iai-feedback): iai.txt's words (fx, sound, fx_strength, sound_volume, and "fx off"
// not turning the flash off), the light over time, the arc's path (the readings before the flash,
// the step, the jump, the sweep's end), the dash's line drawn out, the cut and its glint, the edge
// pulse, the keys (never 0, apart from Ikazuchi's), the scene's room after Ikazuchi's, one scene
// for both eyes, and the two synthesized sounds (length, peak, silent end, unlike each other).
//
//   build\bin\iai_fx_selftest.exe [--write-wavs <dir>]   (writes <dir>\iai_draw.wav, iai_cut.wav)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

#include "game/Iai.h"
#include "game/IaiFx.h"
#include "game/IaiSynth.h"

namespace fx = tsv::iaifx;
namespace syn = tsv::iaisynth;
namespace js = tsv::jutsusynth;
namespace bl = tsv::bolt;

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

bool Near(float a, float b, float within = 1e-3f) { return std::fabs(a - b) < within; }

void TestWords() {
    using tsv::iai::Parse;
    tsv::iai::Settings s = Parse(false, "");
    Check("words: on by default", s.on && s.fx && s.sound && Near(s.fxStrength, 1.0f) && Near(s.soundVolume, 0.8f));
    s = Parse(true, "fx off");
    Check("words: fx off is the look's, the flash stays on", s.on && !s.fx && s.sound);
    s = Parse(true, "sound off\nreach 4");
    Check("words: sound off, the rest read on", s.on && s.fx && !s.sound && Near(s.reach, 400.0f));
    s = Parse(true, "fx_strength 1.6 sound_volume 0.35");
    Check("words: the numbers", Near(s.fxStrength, 1.6f) && Near(s.soundVolume, 0.35f));
    s = Parse(true, "fx_strength 3 sound_volume 1.5");
    Check("words: out of range keeps the defaults", Near(s.fxStrength, 1.0f) && Near(s.soundVolume, 0.8f));
    s = Parse(true, "fx_strength 0 sound_volume 0");
    Check("words: 0 is allowed", Near(s.fxStrength, 0.0f) && Near(s.soundVolume, 0.0f));
    s = Parse(true, "fx on sound on off");
    Check("words: a plain off still turns the flash off", !s.on && s.fx && s.sound);
    s = Parse(true, "reach 4\ndash_reach 20\ncooldown 0\nspeed 260\nfx off # the look\n");
    Check("words: the owner's file with a comment", s.on && !s.fx && Near(s.dashReach, 2000.0f) && Near(s.speed, 260.0f));
    Check("words: the settings differ by the new words", !(Parse(true, "fx off") == Parse(true, "")) &&
                                                             !(Parse(true, "sound_volume 0.5") == Parse(true, "")));
}

void TestLight() {
    Check("light: none before", fx::Fade(-0.01f, 0.3f) == 0.0f);
    Check("light: full at first", fx::Fade(0.0f, 0.3f) == 1.0f && fx::Fade(0.039f, 0.3f) == 1.0f);
    Check("light: falling", fx::Fade(0.1f, 0.3f) > fx::Fade(0.2f, 0.3f) && fx::Fade(0.2f, 0.3f) > 0.0f);
    Check("light: gone at its life", fx::Fade(0.3f, 0.3f) == 0.0f && fx::Fade(5.0f, 0.3f) == 0.0f);
    Check("light: not a number", fx::Fade(NAN, 0.3f) == 0.0f);
    Check("flash: white at first, gone by 3x", fx::CoreFlash(0.0f) == 1.0f && fx::CoreFlash(0.07f) > 0.0f &&
                                                   fx::CoreFlash(0.07f) < 1.0f && fx::CoreFlash(0.15f) == 0.0f);
    Check("edge: up, then down, then none", fx::EdgeAmount(0.0f, 1.0f) == 0.0f &&
                                                Near(fx::EdgeAmount(fx::kEdgeRiseS, 1.0f), fx::kEdgeMost) &&
                                                fx::EdgeAmount(0.1f, 1.0f) < fx::kEdgeMost &&
                                                fx::EdgeAmount(fx::kEdgeLifeS, 1.0f) == 0.0f);
    Check("edge: by the strength, capped", Near(fx::EdgeAmount(fx::kEdgeRiseS, 2.0f), 0.6f) &&
                                               fx::EdgeAmount(fx::kEdgeRiseS, 9.0f) <= 0.6f &&
                                               fx::EdgeAmount(fx::kEdgeRiseS, 0.0f) == 0.0f);
    Check("drawn out", fx::DrawnOut(-1.0f, 0.06f) == 0.0f && Near(fx::DrawnOut(0.03f, 0.06f), 0.5f) &&
                           fx::DrawnOut(0.06f, 0.06f) == 1.0f);
    Check("glint: swells, then shrinks", fx::GlintArm(0.0f) == 0.0f &&
                                             Near(fx::GlintArm(0.2f * fx::kGlintLifeS), fx::kGlintArm) &&
                                             fx::GlintArm(0.15f) < fx::kGlintArm && fx::GlintArm(fx::kGlintLifeS) == 0.0f);
}

fx::Sample At(uint64_t at, float x, float y = 0.0f) {
    fx::Sample s;
    s.at = at;
    s.base[0] = x;
    s.base[1] = y;
    s.base[2] = 100.0f;
    s.tip[0] = x;
    s.tip[1] = y + 80.0f;
    s.tip[2] = 100.0f;
    return s;
}

void TestArc() {
    fx::Arc a;
    a.flashAt = 1000;
    Check("arc: too old a reading", !a.Add(At(1000 - fx::kBeforeMs - 1, 0.0f)));
    Check("arc: the reading just before", a.Add(At(950, 0.0f)) && a.n == 1);
    Check("arc: the tip's place on the blade", Near(a.tip[0][1], fx::kTipAlong * 80.0f) &&
                                                   Near(a.inner[0][1], fx::kInnerAlong * 80.0f));
    Check("arc: a reading that did not move is skipped", !a.Add(At(960, 0.5f)) && a.n == 1);
    Check("arc: a reading out of time order is skipped", !a.Add(At(940, 10.0f)) && a.n == 1);
    Check("arc: open while sweeping", a.Open(1100) && !a.Open(1000 + fx::kSweepMs + 1));
    Check("arc: a step", a.Add(At(1011, 10.0f)) && a.n == 2);
    Check("arc: after the sweep, nothing", !a.Add(At(1000 + fx::kSweepMs + 5, 30.0f)) && a.n == 2);
    Check("arc: a jump closes it", !a.Add(At(1022, 10.0f + fx::kArcJumpCm + 1.0f)) && a.closed && !a.Open(1030));
    fx::Arc full;
    full.flashAt = 1000;
    for (int i = 0; i < 40; ++i) full.Add(At(1000 + i * 4, 5.0f * i));
    Check("arc: full at its most", full.n == fx::kMostArc && full.closed);
    fx::Trail t;
    for (int i = 0; i < 50; ++i) t.Add(At(static_cast<uint64_t>(i) * 10, static_cast<float>(i)));
    fx::Sample got[fx::Trail::kKeep];
    Check("trail: keeps the newest", t.size() == fx::Trail::kKeep && t.Since(0, got, fx::Trail::kKeep) == fx::Trail::kKeep &&
                                         got[0].at == (50 - fx::Trail::kKeep) * 10);
    Check("trail: since", t.Since(450, got, fx::Trail::kKeep) == 5 && got[0].at == 450);
    fx::Sample bad = At(600, NAN);
    t.Add(bad);
    Check("trail: a reading not a number is dropped", t.Since(600, got, fx::Trail::kKeep) == 0);
}

// A flash at 1000 swinging 10 cm a reading every 11 ms.
fx::Effect Swing() {
    fx::Effect e;
    e.seed = 77;
    e.arc.flashAt = 1000;
    for (int i = 0; i < 30; ++i) e.arc.Add(At(950 + i * 11, 10.0f * i));
    return e;
}

void TestScene() {
    fx::Effect e = Swing();
    bl::Scene scene;
    fx::Made m = fx::Build(e, 1000, nullptr, &scene);
    Check("scene: at the flash, the pieces before it", m.arc >= 4 && m.arc == scene.count - m.inner &&
                                                           m.dash == 0 && m.cut == 0 && m.glint == 0);
    bool steel = true, keys = true, flash = true;
    for (int i = 0; i < scene.count; ++i) {
        steel = steel && scene.look[i][2] == fx::kSteel;
        keys = keys && scene.key[i] != 0 && (scene.key[i] & 0x80000000u) != 0;
    }
    flash = scene.look[0][3] == 1.0f;
    Check("scene: steel, keyed, white at first", steel && keys && flash);
    const int arcAtFlash = m.arc;
    scene = bl::Scene();
    m = fx::Build(e, 1100, nullptr, &scene);
    Check("scene: more of the path as the blade goes on", m.arc > arcAtFlash && m.inner > 0);
    scene = bl::Scene();
    m = fx::Build(e, 1000 + fx::kSweepMs + static_cast<uint64_t>(fx::kPieceLifeS * 1000.0f) + 5, nullptr, &scene);
    Check("scene: all gone after the sweep and a piece's life", m.total() == 0 && scene.count == 0 &&
                                                                    !e.Showing(1000 + fx::kSweepMs + 400));
    Check("scene: showing while it lives", e.Showing(1100));
    // The same scene twice: the same keys (both eyes of a pair, and the made frame's hold).
    bl::Scene one, two;
    fx::Build(e, 1080, nullptr, &one);
    fx::Build(e, 1080, nullptr, &two);
    bool same = one.count == two.count;
    for (int i = 0; same && i < one.count; ++i) {
        same = one.key[i] == two.key[i] && std::memcmp(one.seg[i], two.seg[i], sizeof(one.seg[i])) == 0;
    }
    Check("scene: the same for both eyes", same);
    // The dash: drawn out from the onryō.
    fx::Effect d;
    d.seed = 5;
    d.dash.on = true;
    d.dash.at = 2000;
    d.dash.to[0] = 1200.0f;
    scene = bl::Scene();
    m = fx::Build(d, 2000, nullptr, &scene);
    Check("dash: nothing at its first moment", m.dash == 0);
    scene = bl::Scene();
    m = fx::Build(d, 2030, nullptr, &scene);
    Check("dash: half drawn out", m.dash == fx::kDashPieces / 2 && Near(scene.seg[0][0][2], fx::kDashHeight) &&
                                      Near(scene.seg[m.dash - 1][1][0], 600.0f, 1.0f));
    scene = bl::Scene();
    m = fx::Build(d, 2100, nullptr, &scene);
    Check("dash: all of it, brighter toward him", m.dash == fx::kDashPieces &&
                                                     scene.look[fx::kDashPieces - 1][1] > scene.look[0][1]);
    Check("dash: gone after its life", fx::Build(d, 2000 + 460, nullptr, &scene).dash == 0);
    // The cut: through him, the middle thickest; the glint facing the camera.
    fx::Effect c;
    c.seed = 9;
    c.cut.on = true;
    c.cut.at = 3000;
    c.cut.centre[2] = 120.0f;
    c.cut.way[0] = 1.0f;
    scene = bl::Scene();
    m = fx::Build(c, 3045, nullptr, &scene);
    Check("cut: all of the slash and the glint", m.cut == fx::kCutPieces && m.glint == 4);
    Check("cut: the slash's length", Near(scene.seg[0][0][0], -fx::kCutLength / 2.0f, 0.5f) &&
                                         Near(scene.seg[fx::kCutPieces - 1][1][0], fx::kCutLength / 2.0f, 0.5f));
    Check("cut: thickest in the middle", scene.look[fx::kCutPieces / 2][0] > scene.look[0][0] &&
                                             scene.look[fx::kCutPieces / 2][0] > scene.look[fx::kCutPieces - 1][0]);
    float camera[16] = {1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1};  // forward X, left Z, up X: odd, but read
    scene = bl::Scene();
    m = fx::Build(c, 3050, camera, &scene);
    const int g0 = m.cut;
    Check("glint: along the camera's left", Near(scene.seg[g0][1][2] - 120.0f, fx::GlintArm(0.05f) * 0.7f, 0.5f));
    scene = bl::Scene();
    m = fx::Build(c, 3000 + 300, nullptr, &scene);
    Check("glint: gone before the slash", m.glint == 0 && m.cut > 0);
    // The cut's line: by the motion, else across, tilted down.
    float way[3];
    const float move[3] = {0.0f, 300.0f, 0.0f};
    const float from[3] = {0.0f, 0.0f, 0.0f}, centre[3] = {500.0f, 0.0f, 120.0f};
    Check("way: by the draw's motion", fx::CutWay(move, from, centre, way) && Near(way[1], 1.0f));
    const float still[3] = {0.0f, 0.0f, 0.0f};
    Check("way: across when the motion is not known", fx::CutWay(still, from, centre, way) && Near(way[0], 0.0f) &&
                                                          way[2] < -0.4f && Near(std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]), 1.0f));
    Check("way: nothing to go by", !fx::CutWay(nullptr, nullptr, centre, way));
    // The strength: 0 draws nothing; 2 brighter.
    fx::Effect off = Swing();
    off.strength = 0.0f;
    scene = bl::Scene();
    Check("strength 0: nothing", fx::Build(off, 1050, nullptr, &scene).total() == 0);
    fx::Effect bright = Swing();
    bright.strength = 2.0f;
    bl::Scene a, b;
    fx::Build(Swing(), 1050, nullptr, &a);
    fx::Build(bright, 1050, nullptr, &b);
    Check("strength 2: twice the light", a.count == b.count && a.count > 0 && Near(b.look[0][1], 2.0f * a.look[0][1]));
    // After Ikazuchi's: appended, never over them; dropped when full.
    bl::Scene crowded;
    crowded.count = bl::kSegments - 3;
    fx::Effect all = Swing();
    all.cut = c.cut;
    all.cut.at = 1000;
    m = fx::Build(all, 1030, nullptr, &crowded);
    Check("room: after Ikazuchi's, the rest dropped", crowded.count == bl::kSegments && m.total() == 3 && m.dropped > 0);
    bl::Scene empty;
    m = fx::Build(all, 1030, nullptr, &empty);
    Check("room: everything fits alone", m.dropped == 0 && m.total() <= fx::kMostSegments);
    // Projected for an eye: shown, with the colour carried through.
    float eye[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -300.0f, 40.0f, 100.0f, 1};
    bl::Shown shown;
    Check("projected: shown in the steel", bl::Project(empty, eye, 1.0f, 1.0f, &shown) && shown.look[0][2] == fx::kSteel);
}

double Energy(const std::vector<float>& b, double hz) {
    // Goertzel over the first 0.2 s.
    const int n = std::min<int>(static_cast<int>(b.size()), js::Samples(0.2f));
    const double w = js::kTwoPi * hz / js::kRate;
    const double c = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;
    for (int i = 0; i < n; ++i) {
        const double s0 = b[static_cast<size_t>(i)] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return (s1 * s1 + s2 * s2 - c * s1 * s2) / n;
}

void TestSounds() {
    const std::vector<float> draw = syn::Render(syn::Sound::Draw);
    const std::vector<float> cut = syn::Render(syn::Sound::Cut);
    Check("sounds: their lengths", draw.size() == static_cast<size_t>(js::Samples(syn::kDrawS)) &&
                                       cut.size() == static_cast<size_t>(js::Samples(syn::kCutS)));
    Check("sounds: peaks under the most", Near(js::Peak(draw), syn::kDrawPeak) && Near(js::Peak(cut), syn::kCutPeak) &&
                                              js::Peak(draw) <= js::kMostPeak && js::Peak(cut) <= js::kMostPeak);
    Check("sounds: silent ends", draw.back() == 0.0f && cut.back() == 0.0f);
    bool finite = true;
    for (float v : draw) finite = finite && std::isfinite(v);
    for (float v : cut) finite = finite && std::isfinite(v);
    Check("sounds: every sample a number", finite);
    // The owner, 2026-12-18: "a smoother sound not a ting noise", then "a high pitched `ching` ...
    // it's close just low pitched": the ching's high voice above the old low body, no click.
    Check("draw: its high ching", Energy(draw, syn::kDrawHz) > 4.0 * Energy(draw, 180.0));
    Check("draw: no click (its first 2 ms quiet)", [&] {
        float most = 0.0f;
        for (int i = 0; i < js::Samples(0.002f); ++i) most = std::fmax(most, std::fabs(draw[static_cast<size_t>(i)]));
        return most < 0.25f * js::Peak(draw);
    }());
    Check("cut: a deep thump under it", Energy(cut, 60.0) > 4.0 * Energy(draw, 60.0));
    Check("cut: its swish and ching over the low hum's band", Energy(cut, syn::kCutHz) + Energy(cut, syn::kDrawHz) > Energy(cut, 1200.0) * 0.5);
    Check("sounds: the same every time", draw == syn::Render(syn::Sound::Draw));
    Check("sounds: names", std::string(syn::Name(syn::Sound::Draw)) != syn::Name(syn::Sound::Cut));
}

// --- The second round (2026-12-18): the pull in hand, the slow motion, the chain, the impact frame.

void TestSecondWords() {
    using tsv::iai::Parse;
    tsv::iai::Settings s = Parse(false, "");
    Check("words2: the defaults (pull off: the first flash a draw, 2026-12-18)", s.impact && !s.pull && Near(s.pullZone, 35.0f) && s.pullTimeMs == 300 &&
                                      s.pullCooldownMs == 1000 && Near(s.slowS, 2.0f) && Near(s.slowDepth, 0.3f) &&
                                      s.chain && s.chainGapMs == 300);
    s = Parse(true, "impact off pull off chain off");
    Check("words2: offs are their own, the flash stays on", s.on && !s.impact && !s.pull && !s.chain);
    s = Parse(true, "pull_zone 0 pull_time 0.5 pull_cooldown 2 chain_gap 0.1 slow_time 3 slow_depth 0.2");
    Check("words2: the numbers", Near(s.pullZone, 0.0f) && s.pullTimeMs == 500 && s.pullCooldownMs == 2000 &&
                                     s.chainGapMs == 100 && Near(s.slowS, 3.0f) && Near(s.slowDepth, 0.2f));
    s = Parse(true, "slow_time 0");
    Check("words2: slow_time 0 is none", Near(s.slowS, 0.0f));
    s = Parse(true, "slow_time 0.5 slow_depth 1 pull_zone 300");
    Check("words2: out of range keeps the defaults", Near(s.slowS, 2.0f) && Near(s.slowDepth, 0.3f) && Near(s.pullZone, 35.0f));
}

namespace ia = tsv::iai;

ia::PullInput Hand(uint64_t now, float x, float vx, uint64_t lastFlash = 0, bool chain = false) {
    ia::PullInput in;
    in.now = now;
    in.held = true;
    in.known = true;
    in.hipKnown = true;
    in.wrist[0] = x;  // the hip at 0, the wrist along X
    in.v[0] = vx;
    in.lastFlashAt = lastFlash;
    in.chain = chain;
    return in;
}

void TestPull() {
    const ia::Settings s = ia::Parse(true, "speed 260 pull on chain on");
    ia::PullWatch w;
    // The hand at the hip, then fast out from it within the pull's time: a PULL.
    Check("pull: at the hip, slow: nothing", !w.Update(Hand(1000, 10.0f, 20.0f), s).fired);
    ia::Pull p = w.Update(Hand(1100, 40.0f, 400.0f), s);
    Check("pull: fast out from the hip", p.fired && !p.chain && Near(p.speed, 400.0f) && p.outMs == 100);
    p = w.Update(Hand(1111, 50.0f, 420.0f), s);
    Check("pull: the same stroke, once", !p.fired && !p.refused && !p.swing);
    // A swing from the guard (never near the hip): not a flash, counted once.
    ia::PullWatch g;
    g.Update(Hand(2000, 80.0f, 50.0f), s);
    p = g.Update(Hand(2010, 85.0f, 500.0f), s);
    Check("swing: a fast stroke away from the hip's zone is a swing", !p.fired && p.swing);
    Check("swing: once a stroke", !g.Update(Hand(2020, 90.0f, 520.0f), s).swing);
    // Fast but toward the hip (a cut ending at the left hip): a swing.
    ia::PullWatch t;
    t.Update(Hand(3000, 20.0f, 10.0f), s);
    p = t.Update(Hand(3050, 25.0f, -500.0f), s);
    Check("swing: fast toward the hip is no pull", !p.fired && p.swing);
    // Too long after leaving the hip.
    ia::PullWatch l;
    l.Update(Hand(4000, 20.0f, 10.0f), s);
    l.Update(Hand(4100, 60.0f, 100.0f), s);
    p = l.Update(Hand(4400, 70.0f, 400.0f), s);
    Check("swing: fast only after pull_time", !p.fired && p.swing);
    // The cooldown from the last flash: refused, logged, once; back at the hip, again after it.
    ia::PullWatch c;
    c.Update(Hand(5000, 10.0f, 10.0f, 4800), s);
    p = c.Update(Hand(5050, 30.0f, 400.0f, 4800), s);
    Check("pull: refused within pull_cooldown", !p.fired && p.refused && p.why == ia::PullWhy::Cooldown);
    c.Update(Hand(5200, 60.0f, 10.0f, 4800), s);   // slowed
    p = c.Update(Hand(5300, 70.0f, 400.0f, 4800), s);
    Check("pull: not again without the hip", !p.fired && !p.refused && p.swing);
    c.Update(Hand(5900, 10.0f, 10.0f, 4800), s);
    p = c.Update(Hand(6000, 30.0f, 400.0f, 4800), s);
    Check("pull: again after the cooldown, from the hip", p.fired);
    // The chain: any new fast stroke, chain_gap apart.
    ia::PullWatch ch;
    ch.Update(Hand(7000, 90.0f, 10.0f, 6900, true), s);
    p = ch.Update(Hand(7010, 95.0f, 400.0f, 6900, true), s);
    Check("chain: a stroke too soon after the last flash", p.refused && p.why == ia::PullWhy::ChainGap);
    ch.Update(Hand(7300, 90.0f, 10.0f, 6900, true), s);
    p = ch.Update(Hand(7320, 95.0f, -400.0f, 6900, true), s);
    Check("chain: any new fast stroke after the gap, any way", p.fired && p.chain);
    p = ch.Update(Hand(7330, 95.0f, -420.0f, 7320, true), s);
    Check("chain: the same stroke never twice", !p.fired && !p.refused);
    // Not in hand, the draw being decided, pull off.
    ia::PullWatch o;
    ia::PullInput in = Hand(8000, 10.0f, 10.0f);
    in.held = false;
    o.Update(in, s);
    in = Hand(8050, 30.0f, 400.0f);
    in.held = false;
    Check("pull: not in hand, nothing", !o.Update(in, s).fired);
    ia::PullWatch d;
    d.Update(Hand(9000, 10.0f, 10.0f), s);
    in = Hand(9050, 30.0f, 400.0f);
    in.drawOpen = true;
    Check("pull: never while a draw is decided", !d.Update(in, s).fired);
    const ia::Settings off = ia::Parse(true, "speed 260 pull off");
    ia::PullWatch f;
    f.Update(Hand(10000, 10.0f, 10.0f), off);
    Check("pull off: a swing", f.Update(Hand(10050, 30.0f, 400.0f), off).swing);
    const ia::Settings any = ia::Parse(true, "speed 260 pull on pull_zone 0");
    ia::PullWatch a;
    a.Update(Hand(11000, 90.0f, 10.0f), any);
    Check("pull_zone 0: every fast stroke", a.Update(Hand(11050, 95.0f, -400.0f), any).fired);
    ia::PullWatch nohip;
    in = Hand(12000, 10.0f, 10.0f);
    in.hipKnown = false;
    nohip.Update(in, s);
    in = Hand(12050, 30.0f, 400.0f);
    in.hipKnown = false;
    Check("pull: the hip not known: a swing", nohip.Update(in, s).swing);
}

void TestSlowAndChain() {
    Check("slow: at once", Near(ia::SlowScale(0, 2.0f, 0.3f), 0.3f));
    Check("slow: held", Near(ia::SlowScale(1400, 2.0f, 0.3f), 0.3f));
    Check("slow: easing back", Near(ia::SlowScale(1750, 2.0f, 0.3f), 0.65f, 0.01f));
    Check("slow: over at its time", ia::SlowScale(2000, 2.0f, 0.3f) == 1.0f && ia::SlowScale(9000, 2.0f, 0.3f) == 1.0f);
    Check("slow: 0 is none", ia::SlowScale(0, 0.0f, 0.3f) == 1.0f);
    Check("slow: 3 s holds longer", Near(ia::SlowScale(2400, 3.0f, 0.3f), 0.3f));
    Check("link: paid with enough", ia::LinkFor(true, false, 2.0f, 1.0f, 2.0f) == ia::Link::Paid);
    Check("link: 0.9995 pays 1", ia::LinkFor(true, false, 0.9995f, 1.0f, 2.0f) == ia::Link::Paid);
    Check("link: not enough: no charge, no slow", ia::LinkFor(true, false, 0.5f, 1.0f, 2.0f) == ia::Link::NotEnough);
    Check("link: free", ia::LinkFor(true, true, 0.0f, 1.0f, 2.0f) == ia::Link::Free &&
                            ia::LinkFor(true, false, 0.0f, 0.0f, 2.0f) == ia::Link::Free);
    Check("link: slow 0: nothing", ia::LinkFor(true, false, 3.0f, 1.0f, 0.0f) == ia::Link::NoSlow);
}

void TestImpact() {
    fx::Ring r = fx::ImpactRing(0.0f, true, 1.0f, true);
    Check("impact: white first, over the whole view", Near(r.amount, fx::kImpactWhite) && r.tint[0] == 1.0f &&
                                                          r.innerDeg < 0.0f);
    r = fx::ImpactRing(0.03f, true, 1.0f, true);
    Check("impact: then ink", Near(r.amount, fx::kImpactInk) && r.tint[0] < 0.1f);
    r = fx::ImpactRing(0.06f, true, 1.0f, true);
    Check("impact: then the edge pulse", Near(r.amount, fx::EdgeAmount(0.06f, 1.0f)) && Near(r.innerDeg, fx::kEdgeInnerDeg));
    r = fx::ImpactRing(0.0f, false, 1.0f, true);
    Check("impact: an empty flash's weaker, no ink", Near(r.amount, fx::kImpactWhite * fx::kImpactEmpty) &&
                                                         fx::ImpactRing(0.03f, false, 1.0f, true).innerDeg > 0.0f);
    Check("impact: capped", fx::ImpactRing(0.0f, true, 2.0f, true).amount <= fx::kImpactMost);
    Check("impact off: the edge pulse only", fx::ImpactRing(0.0f, true, 1.0f, false).innerDeg > 0.0f);
    Check("impact: fx_strength 0 is none", fx::ImpactRing(0.0f, true, 0.0f, true).amount == 0.0f);
    Check("impact: over by the edge pulse's end", fx::ImpactRing(fx::kEdgeLifeS, true, 1.0f, true).amount == 0.0f);
}

void TestZap() {
    const std::vector<float> cut = syn::Render(syn::Sound::Cut);
    // The snap: loud in its first 4 ms; the buzz's 110 Hz present; the sizzle's high band after 0.1 s.
    float first = 0.0f;
    for (int i = 0; i < js::Samples(0.004f); ++i) first = std::fmax(first, std::fabs(cut[static_cast<size_t>(i)]));
    Check("zap: the snap at once", first > 0.3f * js::Peak(cut));
    Check("zap: the arc's buzz", Energy(cut, syn::kZapHz) > 3.0 * Energy(syn::Render(syn::Sound::Draw), syn::kZapHz));
    double late = 0.0;
    for (int i = js::Samples(0.15f); i < js::Samples(0.3f); ++i) late += std::fabs(cut[static_cast<size_t>(i)]);
    Check("zap: the sizzle goes on", late > 0.0);
}

int WriteWavs(const char* dir) {
    const char* names[syn::kSounds] = {"iai_draw", "iai_cut"};
    for (int i = 0; i < syn::kSounds; ++i) {
        const std::string path = std::string(dir) + "\\" + names[i] + ".wav";
        std::ofstream out(path, std::ios::binary);
        const std::string w = js::Wav(syn::Render(static_cast<syn::Sound>(i)));
        out.write(w.data(), static_cast<std::streamsize>(w.size()));
        if (!out) {
            std::printf("could not write %s\n", path.c_str());
            return 1;
        }
        std::printf("wrote %s\n", path.c_str());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--write-wavs") == 0) return WriteWavs(argv[2]);
    TestWords();
    TestLight();
    TestArc();
    TestScene();
    TestSounds();
    TestSecondWords();
    TestPull();
    TestSlowAndChain();
    TestImpact();
    TestZap();
    std::printf("iai_fx_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
