// Offline checks for the game's own bow animation in the arms (src/game/BowAnim.h,
// bow_nock.txt's "anim"): when it is wanted, the ramp in and out, the share, the game's hands
// read from their joints, the short turn, the game's hands turned onto the player's line, the
// mix, both hands together (the posed line points where the player's does, at any share), the
// arrow laid by the player's share; and bow_nock.txt's new words (start, full, margin, anim)
// and defaults (BowNock.h).
//
//   build\bin\bow_anim_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/BowAnim.h"
#include "game/BowGrips.h"
#include "game/BowNock.h"

namespace anim = tsv::bowanim;
namespace nock = tsv::bownock;
using tsv::nativearms::HandTarget;
using tsv::vrbow::Stage;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

bool NearV(const float a[3], const float b[3], float tolerance) {
    return Near(a[0], b[0], tolerance) && Near(a[1], b[1], tolerance) &&
           Near(a[2], b[2], tolerance);
}

float Angle(const float a[3], const float b[3]) {
    const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    const float lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
    return std::acos(c) / 0.0174532925f;
}

HandTarget Hand(float x, float y, float z, const float fingers[3], const float thumb[3]) {
    HandTarget t{};
    t.wrist[0] = x;
    t.wrist[1] = y;
    t.wrist[2] = z;
    for (int i = 0; i < 3; ++i) {
        t.fingers[i] = fingers[i];
        t.thumb[i] = thumb[i];
    }
    return t;
}

void TestWanted() {
    Check("nocked with an arrow: wanted", anim::Wanted(Stage::Nocked, true, false));
    Check("drawing: wanted", anim::Wanted(Stage::Drawing, true, false));
    Check("full: wanted", anim::Wanted(Stage::Full, true, false));
    Check("ready (an arrow not nocked): not", !anim::Wanted(Stage::Ready, true, false));
    Check("idle: not", !anim::Wanted(Stage::Idle, false, false));
    Check("no arrow in the hand: not", !anim::Wanted(Stage::Nocked, false, false));
    Check("the game's release after a shot: wanted", anim::Wanted(Stage::Ready, false, true));
}

void TestRamp() {
    anim::Ramp ramp;
    Check("starts out", ramp.share() == 0.0f);
    float share = 0.0f;
    for (int i = 0; i < 5; ++i) {
        share = ramp.Update(true, 0.025f);  // 0.125 s: half the way in
    }
    Check("half the time in: half (eased)", Near(share, 0.5f, 1e-4f));
    for (int i = 0; i < 6; ++i) {
        share = ramp.Update(true, 0.025f);
    }
    Check("in after 0.25 s", share == 1.0f);
    Check("a dt over 0.5 s changes nothing", ramp.Update(false, 0.9f) == 1.0f);
    Check("a dt below 0 changes nothing", ramp.Update(false, -0.1f) == 1.0f);
    share = ramp.Update(false, 0.15f);  // half of 0.3 s
    Check("half the time out: half", Near(share, 0.5f, 1e-4f));
    share = ramp.Update(false, 0.2f);
    Check("out after 0.3 s", share == 0.0f);
    ramp.Update(true, 0.1f);
    ramp.Reset();
    Check("reset: out", ramp.share() == 0.0f);
}

void TestGameShare() {
    Check("anim 0.75, in: 0.75", Near(anim::GameShare(0.75f, 1.0f), 0.75f, 1e-6f));
    Check("anim 0.75, half in: 0.375", Near(anim::GameShare(0.75f, 0.5f), 0.375f, 1e-6f));
    Check("anim 0 (the old arms): 0", anim::GameShare(0.0f, 1.0f) == 0.0f);
    Check("anim over 1 is 1", anim::GameShare(3.0f, 1.0f) == 1.0f);
    Check("not a number: 0", anim::GameShare(NAN, 1.0f) == 0.0f &&
                                 anim::GameShare(0.75f, NAN) == 0.0f);
}

void TestFromHand() {
    // Left hand: fingers +X, thumb side -Z; right hand: fingers -X, thumb side +Z.
    const float joint[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 5, 6, 7, 1};
    const HandTarget left = anim::FromHand(joint, 0);
    const HandTarget right = anim::FromHand(joint, 1);
    const float at[3] = {5, 6, 7};
    const float rowX[3] = {0, 1, 0}, rowZ[3] = {1, 0, 0};
    const float minusX[3] = {0, -1, 0}, minusZ[3] = {-1, 0, 0};
    Check("left: the wrist at the joint", NearV(left.wrist, at, 1e-6f));
    Check("left: fingers along +X, thumb along -Z",
          NearV(left.fingers, rowX, 1e-6f) && NearV(left.thumb, minusZ, 1e-6f));
    Check("right: fingers along -X, thumb along +Z",
          NearV(right.fingers, minusX, 1e-6f) && NearV(right.thumb, rowZ, 1e-6f));
}

void TestShortTurn() {
    const float x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, z[3] = {0, 0, 1};
    anim::Turn t;
    Check("x onto y", anim::ShortTurn(x, y, &t) && Near(t.angle, 1.5707963f, 1e-5f));
    float out[3];
    anim::Apply(t, x, out);
    Check("x goes to y", NearV(out, y, 1e-5f));
    anim::Apply(t, z, out);
    Check("the axis (z) stays", NearV(out, z, 1e-5f));
    Check("the same way: no turn", anim::ShortTurn(x, x, &t) && t.angle == 0.0f);
    anim::Apply(t, y, out);
    Check("no turn leaves y", NearV(out, y, 1e-6f));
    const float minusX[3] = {-1, 0, 0};
    Check("opposite: refused", !anim::ShortTurn(x, minusX, &t));
    const float notUnit[3] = {2, 0, 0};
    Check("not unit: refused", !anim::ShortTurn(notUnit, y, &t));
    const float d[3] = {0.6f, 0.0f, 0.8f}, e[3] = {0.0f, 0.8f, -0.6f};
    Check("any two", anim::ShortTurn(d, e, &t));
    anim::Apply(t, d, out);
    Check("d goes to e", NearV(out, e, 1e-5f));
}

// The game's bow pose: the left wrist 60 cm ahead of the right, both at shoulder height, the
// game aiming along +X. The player's aims 20 degrees up and 30 to the left, and draws less.
const float kFingersL[3] = {1, 0, 0}, kThumbL[3] = {0, 0, 1};
const float kFingersR[3] = {0, -1, 0}, kThumbR[3] = {0, 0, 1};

void Setup(HandTarget game[2], HandTarget player[2], float pivot[3]) {
    game[0] = Hand(55.0f, 10.0f, 140.0f, kFingersL, kThumbL);
    game[1] = Hand(-5.0f, -2.0f, 145.0f, kFingersR, kThumbR);
    const float pitch = 20.0f * 0.0174532925f, yaw = 30.0f * 0.0174532925f;
    const float dir[3] = {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw),
                          std::sin(pitch)};
    const float right[3] = {2.0f, -4.0f, 142.0f};
    const float draw = 45.0f;
    float fingersL[3] = {dir[0], dir[1], dir[2]};
    float thumbL[3] = {0, 0, 1};
    player[1] = Hand(right[0], right[1], right[2], kFingersR, kThumbR);
    player[0] = Hand(right[0] + dir[0] * draw, right[1] + dir[1] * draw, right[2] + dir[2] * draw,
                     fingersL, thumbL);
    pivot[0] = 0.0f;
    pivot[1] = 0.0f;
    pivot[2] = 145.0f;
}

void TestAlign() {
    HandTarget game[2], player[2], turned[2];
    float pivot[3];
    Setup(game, player, pivot);
    float angle = -1.0f;
    Check("the game's hands turn onto the player's line",
          anim::Align(game, player, pivot, turned, &angle));
    float gl[3], pl[3], tl[3];
    anim::WristLine(game, gl);
    anim::WristLine(player, pl);
    anim::WristLine(turned, tl);
    Check("the turned line is the player's", Angle(tl, pl) < 0.01f);
    Check("turned by the angle between the lines",
          Near(angle / 0.0174532925f, Angle(gl, pl), 0.01f));
    const float gameApart = std::hypot(game[0].wrist[0] - game[1].wrist[0],
                                       game[0].wrist[1] - game[1].wrist[1],
                                       game[0].wrist[2] - game[1].wrist[2]);
    const float turnedApart = std::hypot(turned[0].wrist[0] - turned[1].wrist[0],
                                         turned[0].wrist[1] - turned[1].wrist[1],
                                         turned[0].wrist[2] - turned[1].wrist[2]);
    Check("the game's draw length is kept", Near(gameApart, turnedApart, 1e-3f));
    for (int side = 0; side < 2; ++side) {
        const float a[3] = {game[side].wrist[0] - pivot[0], game[side].wrist[1] - pivot[1],
                            game[side].wrist[2] - pivot[2]};
        const float b[3] = {turned[side].wrist[0] - pivot[0], turned[side].wrist[1] - pivot[1],
                            turned[side].wrist[2] - pivot[2]};
        Check("each wrist as far from the pivot",
              Near(std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]),
                   std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]), 1e-3f));
        // The hand's grip turns with the line: its angle to the line is the game's.
        Check("the fingers keep their angle to the line",
              Near(Angle(turned[side].fingers, tl), Angle(game[side].fingers, gl), 0.05f));
    }

    // Refusals: short lines, opposite lines, a turn over 110 degrees.
    HandTarget shortGame[2] = {game[0], game[1]};
    shortGame[0].wrist[0] = shortGame[1].wrist[0] + 3.0f;
    shortGame[0].wrist[1] = shortGame[1].wrist[1];
    shortGame[0].wrist[2] = shortGame[1].wrist[2];
    HandTarget untouched[2] = {player[0], player[1]};
    Check("a game line under 8 cm: refused",
          !anim::Align(shortGame, player, pivot, untouched, nullptr) &&
              NearV(untouched[0].wrist, player[0].wrist, 0.0f));
    HandTarget backward[2] = {game[1], game[0]};  // the game's line the other way round
    HandTarget flat[2] = {player[0], player[1]};
    for (int side = 0; side < 2; ++side) {
        flat[side].wrist[2] = 140.0f;
    }
    flat[0].wrist[0] = 50.0f;
    flat[0].wrist[1] = 0.0f;
    flat[1].wrist[0] = 0.0f;
    flat[1].wrist[1] = 0.0f;
    Check("opposite lines: refused", !anim::Align(backward, flat, pivot, untouched, nullptr));
    HandTarget wide[2] = {flat[0], flat[1]};
    wide[0].wrist[0] = -40.0f;  // 132 degrees off the game's line
    wide[0].wrist[1] = 30.0f;
    Check("a turn over 110 degrees: refused", !anim::Align(game, wide, pivot, untouched, nullptr));
}

void TestMix() {
    const HandTarget p = Hand(0, 0, 0, kFingersL, kThumbL);
    const float fx[3] = {0, 1, 0};
    const HandTarget g = Hand(10, 20, 30, fx, kThumbL);
    HandTarget m = anim::Mix(p, g, 0.0f);
    Check("share 0: the player's", NearV(m.wrist, p.wrist, 1e-6f) &&
                                       NearV(m.fingers, p.fingers, 1e-6f));
    m = anim::Mix(p, g, 1.0f);
    Check("share 1: the game's", NearV(m.wrist, g.wrist, 1e-6f) &&
                                     NearV(m.fingers, g.fingers, 1e-6f));
    m = anim::Mix(p, g, 0.75f);
    const float at[3] = {7.5f, 15.0f, 22.5f};
    Check("share 0.75: the wrist 3/4 of the way", NearV(m.wrist, at, 1e-4f));
    Check("the fingers between, unit, nearer the game's",
          Near(std::sqrt(m.fingers[0] * m.fingers[0] + m.fingers[1] * m.fingers[1] +
                         m.fingers[2] * m.fingers[2]),
               1.0f, 1e-5f) &&
              Angle(m.fingers, g.fingers) < Angle(m.fingers, p.fingers));
    m = anim::Mix(p, g, 5.0f);
    Check("over 1 is 1", NearV(m.wrist, g.wrist, 1e-6f));
    m = anim::Mix(p, g, NAN);
    Check("not a number is 0", NearV(m.wrist, p.wrist, 1e-6f));
    const float back[3] = {-1, 0, 0}, down[3] = {0, 0, -1};
    const HandTarget o = Hand(0, 0, 0, back, down);
    m = anim::Mix(p, o, 0.5f);  // the ways cancel out: the nearer end (the game's at 0.5)
    Check("ways that cancel: one end's, unit",
          NearV(m.fingers, back, 1e-6f) && NearV(m.thumb, down, 1e-6f));
}

void TestHands() {
    HandTarget game[2], player[2], out[2];
    float pivot[3];
    Setup(game, player, pivot);
    float pl[3], ol[3];
    anim::WristLine(player, pl);
    for (float share : {0.25f, 0.5f, 0.75f, 0.9f, 1.0f}) {
        float angle = 0.0f;
        Check("hands at a share", anim::Hands(game, player, pivot, share, out, &angle));
        anim::WristLine(out, ol);
        Check("the posed line points where the player's does", Angle(ol, pl) < 0.02f);
    }
    // At 0.75, the draw length is 3/4 the game's (60.5 cm) and 1/4 the player's (45).
    anim::Hands(game, player, pivot, 0.75f, out, nullptr);
    const float apart = std::hypot(out[0].wrist[0] - out[1].wrist[0],
                                   out[0].wrist[1] - out[1].wrist[1],
                                   out[0].wrist[2] - out[1].wrist[2]);
    const float gameApart = std::hypot(game[0].wrist[0] - game[1].wrist[0],
                                       game[0].wrist[1] - game[1].wrist[1],
                                       game[0].wrist[2] - game[1].wrist[2]);
    Check("0.75: the draw mostly the game's",
          Near(apart, 0.75f * gameApart + 0.25f * 45.0f, 0.01f));
    float angle = 1.0f;
    Check("share 0: the player's hands, unchanged",
          !anim::Hands(game, player, pivot, 0.0f, out, &angle) &&
              NearV(out[0].wrist, player[0].wrist, 0.0f) &&
              NearV(out[1].wrist, player[1].wrist, 0.0f) && angle == 0.0f);
}

void TestLaid() {
    Check("no game share: laid as locked", Near(anim::LaidShare(1.0f, 0.0f), 1.0f, 1e-6f));
    Check("0.75 the game's: a quarter laid", Near(anim::LaidShare(1.0f, 0.75f), 0.25f, 1e-6f));
    Check("half locked, 0.75: an eighth", Near(anim::LaidShare(0.5f, 0.75f), 0.125f, 1e-6f));
    Check("all the game's: not laid", anim::LaidShare(1.0f, 1.0f) == 0.0f);
    Check("not a number: 0 game share", Near(anim::LaidShare(1.0f, NAN), 1.0f, 1e-6f));
}

void TestNockFile() {
    nock::Config c = nock::Parse("");
    Check("defaults: string 25, span 35 (bout 197)",
          Near(c.string, 0.25f, 1e-6f) && Near(c.span, 0.35f, 1e-6f));
    Check("defaults: RT at 20, full at 36, 4 cm past the nearest (0.7 of 28, 52, 6)",
          Near(c.start, 0.20f, 1e-6f) && Near(c.full, 0.36f, 1e-6f) &&
              Near(c.margin, 0.04f, 1e-6f));
    Check("default anim 0.75", Near(c.anim, 0.75f, 1e-6f));
    c = nock::Parse("string 35 span 30");
    Check("string up to 35", Near(c.string, 0.35f, 1e-6f) && Near(c.span, 0.30f, 1e-6f));
    c = nock::Parse("string 36");
    Check("string 36 keeps the default", Near(c.string, 0.25f, 1e-6f));
    c = nock::Parse("start 28 full 52 margin 6 anim 0");
    Check("the old draw and arms are one file away",
          Near(c.start, 0.28f, 1e-6f) && Near(c.full, 0.52f, 1e-6f) &&
              Near(c.margin, 0.06f, 1e-6f) && c.anim == 0.0f && c.read);
    c = nock::Parse("anim 1.5 margin 30 start 2 full 120");
    Check("out of range keeps the defaults",
          Near(c.anim, 0.75f, 1e-6f) && Near(c.margin, 0.04f, 1e-6f) &&
              Near(c.start, 0.20f, 1e-6f) && Near(c.full, 0.36f, 1e-6f));
    c = nock::Parse("start 40 full 42");
    Check("a full draw not 4 past the start keeps both defaults",
          Near(c.start, 0.20f, 1e-6f) && Near(c.full, 0.36f, 1e-6f));
    c = nock::Parse("full 30 # start 25\nanim 0.5");
    Check("comments; full alone", Near(c.full, 0.30f, 1e-6f) && Near(c.start, 0.20f, 1e-6f) &&
                                      Near(c.anim, 0.5f, 1e-6f));
    Check("the draw starts at the start after a near nock",
          Near(nock::DrawStart(0.20f, 0.10f, 0.04f), 0.20f, 1e-6f));
    Check("and the margin past a far one",
          Near(nock::DrawStart(0.20f, 0.30f, 0.04f), 0.34f, 1e-6f));
}

// The grips with the defaults, the hands along one line (the bow's turn not known: the plain
// distance from the rest): RT past 20 cm, half the tension at 28, full at 36 (0.7 of 28, 52).
void TestShorterDraw() {
    namespace grips = tsv::bowgrips;
    tsv::vrbow::Config bow;
    bow.drawStart = nock::Parse("").start;
    bow.fullDraw = nock::Parse("").full;
    grips::Config config;
    grips::Grips machine;
    grips::Output out;
    uint64_t now = 1000;
    bool everFull = false, drawingAt20 = false;
    float tension28 = -1.0f;
    const auto step = [&](bool left, bool right, float apart) {
        grips::Input in;
        now += 11;
        in.grip[0] = left;
        in.grip[1] = right;
        in.reach.known = true;
        in.reach.bow.in = true;
        in.reach.bow.spot = 10.0f;
        in.reach.quiver.in = true;
        in.reach.quiver.spot = 10.0f;
        in.tracked = true;
        in.drawHand[2] = apart;  // no turn: the rest is the bow hand
        in.now = now;
        out = machine.Update(bow, config, in);
        everFull = everFull || out.event == grips::Event::Full;
    };
    step(true, false, 0.5f);   // the bow
    step(true, true, 0.5f);    // an arrow
    step(true, true, 0.12f);   // nocked (the old 20 cm between the hands)
    Check("nocked", out.stage == Stage::Nocked);
    step(true, true, 0.19f);
    Check("19 cm: not drawn yet", out.stage == Stage::Nocked && !out.holdRT);
    step(true, true, 0.205f);
    drawingAt20 = out.stage == Stage::Drawing && out.holdRT;
    Check("past 20 cm: RT, the game's draw", drawingAt20);
    step(true, true, 0.28f);
    tension28 = out.tension;
    Check("28 cm: half the tension", Near(tension28, 0.5f, 0.02f));
    step(true, true, 0.365f);
    Check("past 36 cm: full, with its click", everFull && out.stage == Stage::Full);
    step(true, true, 0.33f);
    Check("eased off 3 cm: still full", out.stage == Stage::Full);
    step(true, true, 0.32f);
    Check("eased off 4 cm (10% of the draw): drawing again", out.stage == Stage::Drawing);
    step(true, false, 0.32f);
    Check("let go: loose", out.event == grips::Event::Loose);
}

}  // namespace

int main() {
    TestWanted();
    TestRamp();
    TestGameShare();
    TestFromHand();
    TestShortTurn();
    TestAlign();
    TestMix();
    TestHands();
    TestLaid();
    TestNockFile();
    TestShorterDraw();
    std::printf("bow_anim_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
