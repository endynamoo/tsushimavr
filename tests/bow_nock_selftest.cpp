// Offline checks for the nock at the string (src/game/BowNock.h): bow_nock.txt, the stave and
// the back of the bow from the grip's turn, the arrow rest, the string and its zone, the angle
// off square, the draw behind the bow only, snap 0, bout 193's own hand poses, and the grips'
// nock with them (BowGrips.h): the nock at the string, none beside or in front of the bow, the
// draw after it, the misses.
//
//   build\bin\bow_nock_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/BowGrips.h"
#include "game/BowNock.h"

namespace nock = tsv::bownock;
namespace grips = tsv::bowgrips;
using grips::Event;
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

const float kIdentity[4] = {0.0f, 0.0f, 0.0f, 1.0f};

// A turn of `degrees` about the unit axis.
void Turn(float x, float y, float z, float degrees, float q[4]) {
    const float h = degrees * nock::kDegree * 0.5f;
    q[0] = x * std::sin(h);
    q[1] = y * std::sin(h);
    q[2] = z * std::sin(h);
    q[3] = std::cos(h);
}

// The numbers these checks were made for (bout 193): the string 14 cm round, 20 up and down,
// the draw 6 cm past the nearest. Bout 197's defaults (25, 35 and 4) are checked in
// bow_anim_selftest.
nock::Config Bout193() {
    nock::Config c;
    c.string = 0.14f;
    c.span = 0.20f;
    c.margin = 0.06f;
    return c;
}

void TestParse() {
    nock::Config c = nock::Parse("");
    Check("no file: string 25 cm (bout 197)", Near(c.string, 0.25f, 1e-6f));
    Check("no file: brace 20 cm", Near(c.brace, 0.20f, 1e-6f));
    Check("no file: span 35 cm (bout 197)", Near(c.span, 0.35f, 1e-6f));
    Check("no file: angle 65", Near(c.angle, 65.0f, 1e-6f));
    Check("no file: snap on", c.snap && !c.read && !c.oldZone);
    c = nock::Parse("string 12\nbrace 22\nspan 30\nangle 40\nsnap 0\n");
    Check("string read", Near(c.string, 0.12f, 1e-6f));
    Check("brace read", Near(c.brace, 0.22f, 1e-6f));
    Check("span read", Near(c.span, 0.30f, 1e-6f));
    Check("angle read", Near(c.angle, 40.0f, 1e-6f));
    Check("snap 0 read", !c.snap && c.read);
    c = nock::Parse("STRING 15 # a comment: string 6\nAngle 90");
    Check("any case, comments skipped", Near(c.string, 0.15f, 1e-6f) &&
                                            Near(c.angle, 90.0f, 1e-6f));
    c = nock::Parse("string 4 string 25 brace 5 brace 40 span 80 angle 120");
    Check("out of range keeps the defaults",
          Near(c.string, nock::kString, 1e-6f) && Near(c.brace, nock::kBrace, 1e-6f) &&
              Near(c.span, nock::kSpan, 1e-6f) && Near(c.angle, nock::kAngle, 1e-6f));
    c = nock::Parse("string wide angle 30");
    Check("a word without a number is skipped", Near(c.string, nock::kString, 1e-6f) &&
                                                    Near(c.angle, 30.0f, 1e-6f));
    c = nock::Parse("snap 1 string 20 string 5 span 0 brace 35");
    Check("the last word wins, at the ends of the range",
          Near(c.string, 0.05f, 1e-6f) && Near(c.span, 0.0f, 1e-6f) &&
              Near(c.brace, 0.35f, 1e-6f) && c.snap);
    c = nock::Parse("zone 32 angle 50");
    Check("PR #44's zone: noted, not read", c.oldZone && c.read &&
                                                Near(c.string, nock::kString, 1e-6f) &&
                                                Near(c.angle, 50.0f, 1e-6f));
}

void TestAxes() {
    float s[3], b[3];
    Check("identity: the stave is -Z", nock::Stave(kIdentity, s) && Near(s[0], 0.0f, 1e-6f) &&
                                           Near(s[1], 0.0f, 1e-6f) && Near(s[2], -1.0f, 1e-6f));
    Check("identity: behind the bow is +Y", nock::Back(kIdentity, b) && Near(b[1], 1.0f, 1e-6f));
    float q[4];
    Turn(1.0f, 0.0f, 0.0f, 90.0f, q);  // -Z turned 90 about X is +Y, +Y is +Z
    Check("90 about X: the stave is +Y", nock::Stave(q, s) && Near(s[1], 1.0f, 1e-5f) &&
                                             Near(s[2], 0.0f, 1e-5f));
    Check("90 about X: behind is +Z", nock::Back(q, b) && Near(b[2], 1.0f, 1e-5f));
    Check("the back is square to the stave", Near(nock::Dot(s, b), 0.0f, 1e-5f));
    Turn(0.0f, 1.0f, 0.0f, 90.0f, q);  // -Z turned 90 about Y is -X
    Check("90 about Y: the stave is -X", nock::Stave(q, s) && Near(s[0], -1.0f, 1e-5f));
    const float bad[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("no turn: no stave, no back", !nock::Stave(bad, s) && !nock::Back(bad, b));
    const float hand[3] = {1.0f, 2.0f, 3.0f};
    float rest[3];
    Turn(1.0f, 0.0f, 0.0f, 90.0f, q);
    nock::Stave(q, s);
    nock::Back(q, b);
    nock::Rest(hand, s, rest);
    Check("the rest is 4 cm up the stave",
          Near(rest[0], 1.0f, 1e-5f) && Near(rest[1], 2.04f, 1e-5f) && Near(rest[2], 3.0f, 1e-5f));
    float at[3];
    nock::NockPoint(rest, b, 0.20f, at);
    Check("the nocking point is the brace behind the rest",
          Near(at[0], 1.0f, 1e-5f) && Near(at[1], 2.04f, 1e-5f) && Near(at[2], 3.2f, 1e-5f));
    nock::Rest(hand, nullptr, rest);
    Check("without a stave the rest is the hand", Near(rest[1], 2.0f, 1e-6f));
}

void TestAngle() {
    const float rest[3] = {0.0f, 0.0f, 0.0f};
    const float stave[3] = {0.0f, 1.0f, 0.0f};  // the stave up (Y)
    const float behind[3] = {0.0f, 0.0f, 0.3f};
    Check("square across the stave: 0", Near(nock::OffSquare(rest, behind, stave), 0.0f, 0.01f));
    const float above[3] = {0.0f, 0.3f, 0.0f};
    Check("along the stave, above: 90", Near(nock::OffSquare(rest, above, stave), 90.0f, 0.01f));
    const float below[3] = {0.0f, -0.3f, 0.0f};
    Check("along the stave, below: 90", Near(nock::OffSquare(rest, below, stave), 90.0f, 0.01f));
    const float t = std::tan(30.0f * nock::kDegree);
    const float tilted[3] = {0.0f, 0.3f * t, 0.3f};
    Check("30 deg up from square: 30", Near(nock::OffSquare(rest, tilted, stave), 30.0f, 0.01f));
    const float side[3] = {0.3f, 0.0f, 0.0f};
    Check("from the side, still square: 0", Near(nock::OffSquare(rest, side, stave), 0.0f, 0.01f));
    Check("no stave: 0", nock::OffSquare(rest, above, nullptr) == 0.0f);
    Check("the hand at the rest: 0", nock::OffSquare(rest, rest, stave) == 0.0f);
}

void TestDrawLength() {
    const float rest[3] = {0.0f, 0.0f, 0.0f};
    const float back[3] = {0.0f, 0.0f, 1.0f};
    const float square[3] = {0.0f, 0.0f, 0.5f};
    Check("square behind: the distance", Near(nock::DrawLength(rest, back, square), 0.5f, 1e-5f));
    const float c45 = std::cos(45.0f * nock::kDegree);
    const float off45[3] = {0.5f * c45, 0.0f, 0.5f * c45};
    Check("45 deg off square behind: the distance",
          Near(nock::DrawLength(rest, back, off45), 0.5f, 1e-5f));
    const float c70 = std::cos(70.0f * nock::kDegree), s70 = std::sin(70.0f * nock::kDegree);
    const float off70[3] = {0.5f * s70, 0.0f, 0.5f * c70};
    Check("70 deg: twice how far behind", Near(nock::DrawLength(rest, back, off70),
                                               2.0f * 0.5f * c70, 1e-5f));
    const float beside[3] = {0.5f, 0.0f, 0.0f};
    Check("beside the bow: 0", nock::DrawLength(rest, back, beside) == 0.0f);
    const float front[3] = {0.0f, 0.1f, -0.5f};
    Check("in front of the bow: 0, never backward", nock::DrawLength(rest, back, front) == 0.0f);
    Check("no back (turn not known): the distance as before",
          Near(nock::DrawLength(rest, nullptr, front), std::sqrt(0.26f), 1e-5f));
    // Swept from behind round to the front: never below 0, never a jump.
    float last = nock::DrawLength(rest, back, square);
    bool smooth = true, never = true;
    for (int i = 1; i <= 180; ++i) {
        const float a = static_cast<float>(i) * nock::kDegree;
        const float p[3] = {0.5f * std::sin(a), 0.0f, 0.5f * std::cos(a)};
        const float d = nock::DrawLength(rest, back, p);
        smooth = smooth && std::fabs(d - last) <= 0.02f;
        never = never && d >= 0.0f;
        last = d;
    }
    Check("swept round the bow: no jump", smooth);
    Check("swept round the bow: never negative", never);
}

// The bow hand at the origin, the stave up (+Y), behind the bow +Z: the rest at y 0.04, the
// nocking point at z 0.20 (the default brace).
void TestMeasure() {
    nock::Config c = Bout193();
    float q[4];
    Turn(1.0f, 0.0f, 0.0f, 90.0f, q);
    const float bow[3] = {0.0f, 0.0f, 0.0f};
    float hand[3] = {0.0f, 0.04f, 0.20f};
    nock::Check k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("at the nocking point: nocks", k.nock && k.string && Near(k.distance, 0.0f, 1e-5f) &&
                                             Near(k.toNock, 0.0f, 1e-5f) &&
                                             Near(k.angle, 0.0f, 0.01f) && !k.front);
    Check("at the nocking point: drawn the brace", Near(k.draw, 0.20f, 1e-5f) &&
                                                      Near(k.behind, 0.20f, 1e-5f));
    hand[0] = 0.13f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("13 cm beside the string: nocks", k.nock && Near(k.distance, 0.13f, 1e-4f));
    hand[0] = 0.15f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("15 cm beside the string: not", !k.nock && !k.inZone);
    hand[0] = 0.0f;
    hand[2] = 0.33f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("13 cm behind the string: nocks", k.nock && Near(k.distance, 0.13f, 1e-4f));
    hand[2] = 0.07f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("13 cm in front of the string, still behind the bow: nocks",
          k.nock && Near(k.distance, 0.13f, 1e-4f) && Near(k.behind, 0.07f, 1e-4f));
    hand[2] = 0.05f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("5 cm behind the bow (15 from the string): not", !k.nock);
    // Up the string: within the span it is the distance to the string's line.
    const float up[3] = {0.10f, 0.04f + 0.15f, 0.20f};
    k = nock::Measure(c, 0.20f, bow, q, true, up);
    Check("15 cm up the string, 10 beside it: nocks",
          k.nock && Near(k.distance, 0.10f, 1e-4f) && Near(k.along, 0.15f, 1e-4f) &&
              Near(k.toNock, std::sqrt(0.0325f), 1e-4f));
    const float past[3] = {0.0f, 0.04f + 0.30f, 0.20f};
    k = nock::Measure(c, 0.20f, bow, q, true, past);
    Check("30 cm up the string: 10 past the span, nocks",
          k.nock && Near(k.distance, 0.10f, 1e-4f) && Near(k.angle, 56.3f, 0.1f));
    const float far[3] = {0.0f, 0.04f + 0.40f, 0.20f};
    k = nock::Measure(c, 0.20f, bow, q, true, far);
    Check("40 cm up the string: out of the zone", !k.inZone);
    // Bout 193: nocked 31 cm from the rest, beside the bow and well short of the string.
    const float bout193[3] = {0.29f, 0.04f, 0.11f};
    k = nock::Measure(c, 0.20f, bow, q, true, bout193);
    Check("31 cm from the rest, beside the bow (bout 193's nock): not now",
          !k.nock && k.distance > 0.29f);
    // In front of the bow: never, whatever the numbers.
    const float ahead[3] = {0.0f, 0.04f, -0.20f};
    k = nock::Measure(c, 0.20f, bow, q, true, ahead);
    Check("20 cm in front of the bow: not, drawn 0", !k.nock && k.front && k.draw == 0.0f);
    nock::Config wide = c;
    wide.string = 0.20f;
    wide.brace = 0.10f;
    const float justAhead[3] = {0.0f, 0.04f, -0.05f};
    k = nock::Measure(wide, 0.20f, bow, q, true, justAhead);
    Check("string 20, brace 10: 15 cm from the string but in front: not",
          Near(k.distance, 0.15f, 1e-4f) && k.front && !k.inZone && !k.nock);
    // Far along the string, near the bow: in the zone, refused for the angle.
    const float steep[3] = {0.0f, 0.04f + 0.21f, 0.07f};
    k = nock::Measure(c, 0.20f, bow, q, true, steep);
    Check("21 cm up, 7 behind the bow: in the zone, refused (72 deg)",
          k.inZone && !k.angleOk && !k.nock && Near(k.angle, 71.6f, 0.2f));
    c.angle = 90.0f;
    k = nock::Measure(c, 0.20f, bow, q, true, steep);
    Check("angle 90: it nocks", k.nock);
    c.angle = 65.0f;
    // The bow's turn not known: no string to measure to, the old 20 cm between the hands.
    const float close[3] = {0.0f, 0.0f, 0.15f};
    k = nock::Measure(c, 0.20f, bow, q, false, close);
    Check("turn not known: the old 20 cm between the hands", k.nock && !k.string &&
                                                                 Near(k.distance, 0.15f, 1e-5f));
    const float nearFar[3] = {0.0f, 0.0f, 0.25f};
    k = nock::Measure(c, 0.20f, bow, q, false, nearFar);
    Check("turn not known: 25 cm does not", !k.nock);
    // snap 0: the old 20 cm between the hands, no angle.
    c.snap = false;
    const float above[3] = {0.0f, 0.19f, 0.0f};
    k = nock::Measure(c, 0.20f, bow, q, true, above);
    Check("snap 0: along the stave at 19 cm nocks (no angle)", k.nock && !k.string &&
                                                                  k.angle > 80.0f);
    k = nock::Measure(c, 0.20f, bow, q, true, nearFar);
    Check("snap 0: 25 cm does not", !k.nock && Near(k.distance, 0.25f, 1e-4f));
    Check("the draw starts at 28 after a near nock", Near(nock::DrawStart(0.28f, 0.15f), 0.28f,
                                                          1e-6f));
    Check("and 6 cm past a far one", Near(nock::DrawStart(0.28f, 0.32f, 0.06f), 0.38f, 1e-6f));
}

// Bout 193's own controllers (the log's "xr: hand" lines, OpenXR grips in the stage, metres).
struct Pose {
    float left[3], turn[4], right[3];
};

void TestBout193() {
    nock::Config c = Bout193();
    // 22:27:25.927, nocked, held at the string: 19 cm behind the rest, 9 beside, 10 up.
    const Pose held = {{-0.848f, -0.357f, -0.728f}, {-0.747f, -0.247f, 0.358f, -0.503f},
                       {-0.614f, -0.300f, -0.657f}};
    nock::Check k = nock::Measure(c, 0.20f, held.left, held.turn, true, held.right);
    Check("bout 193, the hand held at the string: in the zone",
          k.nock && k.distance < 0.11f && k.behind > 0.17f);
    // 22:27:35.918, the full draw: 52 cm between the hands, 26 deg off square behind the bow.
    const Pose full = {{-0.983f, -0.350f, -0.742f}, {-0.701f, -0.313f, 0.340f, -0.544f},
                       {-0.485f, -0.239f, -0.578f}};
    k = nock::Measure(c, 0.20f, full.left, full.turn, true, full.right);
    Check("bout 193, the full draw: drawn 52 cm, as the hands were apart",
          Near(k.draw, 0.522f, 0.01f) && !k.front);
    // 22:27:49.925 (JANK MARK 8): the hand 17 cm in front of the bow, 26 cm from the rest; it
    // went on to count as a 52 cm full draw at 22:27:52.
    const Pose ahead = {{-0.697f, -0.269f, -0.558f}, {-0.836f, -0.102f, -0.145f, -0.520f},
                        {-0.591f, -0.298f, -0.759f}};
    k = nock::Measure(c, 0.20f, ahead.left, ahead.turn, true, ahead.right);
    Check("bout 193, mark 8: in front of the bow, no nock, drawn 0",
          k.front && !k.nock && k.draw == 0.0f && k.behind < -0.15f);
    // 22:27:53.070: 66 cm from the rest, 52 in front: still drawn 0.
    const Pose farAhead = {{-0.714f, -0.279f, -0.450f}, {-0.802f, -0.106f, -0.187f, -0.557f},
                           {-0.454f, -0.366f, -1.030f}};
    k = nock::Measure(c, 0.20f, farAhead.left, farAhead.turn, true, farAhead.right);
    Check("bout 193, 66 cm out in front: drawn 0", k.front && k.draw == 0.0f);
}

// The draw these checks were made for: RT past 28 cm, full at 52 (0.7 of that since bout 197).
tsv::vrbow::Config Bout193Bow() {
    tsv::vrbow::Config c;
    c.drawStart = 0.28f;
    c.fullDraw = 0.52f;
    return c;
}

grips::Config Bout193Grips() {
    grips::Config c;
    c.nock = Bout193();
    return c;
}

// The grips: the stave up (+Y), behind the bow +Z, 90 updates a second.
struct Archer {
    tsv::vrbow::Config bowConfig = Bout193Bow();
    grips::Config config = Bout193Grips();
    grips::Grips machine;
    grips::Output last;
    uint64_t now = 1000;
    bool grip[2] = {};
    float hand[3] = {0.0f, 0.04f, 0.6f};  // the draw hand
    int events[16] = {};
    bool everRT = false;
    float mostTension = 0.0f;
    bool nockString = false;  // at the Nocked event
    float nockCm = -1.0f;

    void Step() {
        now += 11;
        grips::Input in;
        in.grip[0] = grip[0];
        in.grip[1] = grip[1];
        in.reach.known = true;
        in.reach.bow.in = true;
        in.reach.bow.spot = 10.0f;
        in.reach.quiver.in = true;
        in.reach.quiver.spot = 10.0f;
        in.tracked = true;
        Turn(1.0f, 0.0f, 0.0f, 90.0f, in.bowTurn);
        in.turnKnown = true;
        for (int k = 0; k < 3; ++k) {
            in.drawHand[k] = hand[k];
        }
        in.now = now;
        last = machine.Update(bowConfig, config, in);
        ++events[static_cast<int>(last.event)];
        everRT |= last.holdRT;
        mostTension = std::fmax(mostTension, last.tension);
        if (last.event == Event::Nocked) {
            nockString = last.nockString;
            nockCm = last.nockCm;
        }
    }

    void MoveTo(float x, float y, float z, int ms) {
        const float x0 = hand[0], y0 = hand[1], z0 = hand[2];
        for (int t = 11; t <= ms; t += 11) {
            const float s = static_cast<float>(t) / static_cast<float>(ms);
            hand[0] = x0 + (x - x0) * s;
            hand[1] = y0 + (y - y0) * s;
            hand[2] = z0 + (z - z0) * s;
            Step();
        }
    }

    void TakeBoth() {
        grip[0] = true;
        Step();
        grip[1] = true;
        Step();
    }

    int Count(Event e) const { return events[static_cast<int>(e)]; }
};

void TestGrips() {
    {
        Archer a;
        a.TakeBoth();
        Check("an arrow 56 cm behind the rest: not nocked", a.last.stage == Stage::Ready);
        a.MoveTo(0.05f, 0.04f, 0.20f, 300);
        Check("brought to the string: nocked", a.last.stage == Stage::Nocked &&
                                                  a.Count(Event::Nocked) == 1);
        Check("nocked: measured to the string, within 14 cm", a.nockString &&
                                                                 a.nockCm <= 14.0f);
        Check("held still there: no draw", !a.everRT);
        a.MoveTo(0.05f, 0.04f, 0.60f, 300);
        Check("pulled back: drawn", a.everRT && a.Count(Event::Drawing) == 1);
        Check("pulled back 56 cm: full", a.last.stage == Stage::Full &&
                                             Near(a.last.draw, 0.602f, 0.01f));
        a.grip[1] = false;
        a.Step();
        Check("let go: loosed", a.last.event == Event::Loose);
    }
    {
        // Bout 193: the arrow nocked 31 cm from the rest, beside the bow.
        Archer a;
        a.TakeBoth();
        a.MoveTo(0.45f, 0.04f, 0.11f, 200);
        a.MoveTo(0.29f, 0.04f, 0.11f, 200);
        Check("31 cm out beside the bow: not nocked", a.last.stage == Stage::Ready &&
                                                         a.Count(Event::Nocked) == 0);
        a.MoveTo(0.10f, 0.04f, 0.17f, 200);
        Check("then in to the string: nocked", a.last.stage == Stage::Nocked);
    }
    {
        // An arrow brought in from in front of the bow never nocks there.
        Archer a;
        a.hand[2] = -0.40f;
        a.TakeBoth();
        a.MoveTo(0.05f, 0.04f, -0.05f, 300);
        Check("from in front, up to the bow: not nocked", a.Count(Event::Nocked) == 0 &&
                                                             a.last.stage == Stage::Ready);
        a.grip[1] = false;
        a.Step();
        Check("let go: a miss, nearest 26 cm from the string, in front",
              a.last.event == Event::Dropped && a.last.nockString &&
                  Near(a.last.nockCm, 25.5f, 1.0f) && a.last.nockBehindCm < 0.0f);
    }
    {
        // Nocked, then the hand goes round in front of the bow: no draw, however far.
        Archer a;
        a.TakeBoth();
        a.MoveTo(0.0f, 0.04f, 0.20f, 300);
        Check("nocked at the string", a.last.stage == Stage::Nocked);
        a.MoveTo(0.25f, 0.04f, 0.0f, 200);
        a.MoveTo(0.10f, 0.04f, -0.50f, 300);
        Check("50 cm in front of the bow: no RT, no tension (bout 193 drew it full)",
              !a.everRT && a.mostTension == 0.0f && a.last.draw == 0.0f &&
                  a.last.stage == Stage::Nocked && a.last.apart > 0.45f);
        a.MoveTo(0.25f, 0.04f, 0.0f, 300);
        a.MoveTo(0.0f, 0.04f, 0.60f, 300);
        Check("back behind and pulled: drawn from there", a.everRT &&
                                                             a.last.stage == Stage::Full);
        // Drawn, then swung round to the front with RT still down: tension falls to 0.
        a.MoveTo(0.40f, 0.04f, 0.0f, 300);
        a.MoveTo(0.10f, 0.04f, -0.50f, 300);
        Check("drawn, swung in front: tension 0, not full", a.last.tension == 0.0f &&
                                                               a.last.draw == 0.0f &&
                                                               a.last.stage == Stage::Drawing);
    }
    {
        Archer a;
        a.TakeBoth();
        a.MoveTo(0.0f, 0.04f, 0.15f, 300);
        Check("in close at the string: nocked", a.last.stage == Stage::Nocked);
        a.MoveTo(0.0f, 0.04f, 0.29f, 300);
        Check("drawn at 28 as before", a.everRT);
    }
    {
        Archer a;
        a.TakeBoth();
        a.MoveTo(0.0f, 0.64f, 0.07f, 300);  // round, out of the zone, to high above the fist
        a.MoveTo(0.0f, 0.25f, 0.07f, 300);  // down, near the bow
        Check("far along the string, near the bow: refused, said once",
              a.Count(Event::NockRefused) == 1 && a.Count(Event::Nocked) == 0);
        a.grip[1] = false;
        a.Step();
        Check("let go: dropped, with the nearest it came to the string",
              a.last.event == Event::Dropped && a.last.nockString &&
                  Near(a.last.nockCm, 13.0f, 0.5f) && a.last.nockAngle > 70.0f &&
                  a.last.nockBehindCm > 0.0f);
    }
    {
        Archer a;
        a.config.nock.snap = false;
        a.TakeBoth();
        a.MoveTo(0.0f, 0.04f, 0.25f, 300);
        Check("snap 0: 25 cm does not nock", a.last.stage == Stage::Ready);
        a.MoveTo(0.0f, 0.04f, 0.18f, 100);
        Check("snap 0: 18 cm does", a.last.stage == Stage::Nocked);
    }
}

}  // namespace

int main() {
    TestParse();
    TestAxes();
    TestAngle();
    TestDrawLength();
    TestMeasure();
    TestBout193();
    TestGrips();
    std::printf("bow_nock_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
