// Offline checks for the easy nock (src/game/BowNock.h): bow_nock.txt, the stave from the
// grip's turn, the arrow rest, the zone, the angle off square, snap 0, and the grips' nock
// with them (BowGrips.h): a nock far out, the draw after it, the misses.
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

void TestParse() {
    nock::Config c = nock::Parse("");
    Check("no file: zone 32 cm", Near(c.zone, 0.32f, 1e-6f));
    Check("no file: angle 65", Near(c.angle, 65.0f, 1e-6f));
    Check("no file: snap on", c.snap && !c.read);
    c = nock::Parse("zone 25\nangle 40\nsnap 0\n");
    Check("zone read", Near(c.zone, 0.25f, 1e-6f));
    Check("angle read", Near(c.angle, 40.0f, 1e-6f));
    Check("snap 0 read", !c.snap && c.read);
    c = nock::Parse("ZONE 30 # a comment: zone 12\nAngle 90");
    Check("any case, comments skipped", Near(c.zone, 0.30f, 1e-6f) && Near(c.angle, 90.0f, 1e-6f));
    c = nock::Parse("zone 5 angle 120 zone 80");
    Check("out of range keeps the defaults",
          Near(c.zone, nock::kZone, 1e-6f) && Near(c.angle, nock::kAngle, 1e-6f));
    c = nock::Parse("zone wide angle 30");
    Check("a word without a number is skipped", Near(c.zone, nock::kZone, 1e-6f) &&
                                                    Near(c.angle, 30.0f, 1e-6f));
    c = nock::Parse("snap 1 zone 40 zone 10");
    Check("the last word wins, at the ends of the range", Near(c.zone, 0.10f, 1e-6f) && c.snap);
}

void TestStave() {
    float s[3];
    Check("identity: the stave is -Z", nock::Stave(kIdentity, s) && Near(s[0], 0.0f, 1e-6f) &&
                                           Near(s[1], 0.0f, 1e-6f) && Near(s[2], -1.0f, 1e-6f));
    float q[4];
    Turn(1.0f, 0.0f, 0.0f, 90.0f, q);  // -Z turned 90 about X is +Y
    Check("90 about X: the stave is +Y", nock::Stave(q, s) && Near(s[1], 1.0f, 1e-5f) &&
                                             Near(s[2], 0.0f, 1e-5f));
    Turn(0.0f, 1.0f, 0.0f, 90.0f, q);  // -Z turned 90 about Y is -X
    Check("90 about Y: the stave is -X", nock::Stave(q, s) && Near(s[0], -1.0f, 1e-5f));
    const float bad[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("no turn: no stave", !nock::Stave(bad, s));
    const float hand[3] = {1.0f, 2.0f, 3.0f};
    float rest[3];
    Turn(1.0f, 0.0f, 0.0f, 90.0f, q);
    nock::Stave(q, s);
    nock::Rest(hand, s, rest);
    Check("the rest is 4 cm up the stave",
          Near(rest[0], 1.0f, 1e-5f) && Near(rest[1], 2.04f, 1e-5f) && Near(rest[2], 3.0f, 1e-5f));
    nock::Rest(hand, nullptr, rest);
    Check("without a stave the rest is the hand", Near(rest[1], 2.0f, 1e-6f));
}

void TestAngle() {
    const float rest[3] = {0.0f, 0.0f, 0.0f};
    const float stave[3] = {0.0f, 1.0f, 0.0f};  // the stave up (Y)
    const float behind[3] = {0.0f, 0.0f, -0.3f};
    Check("square across the stave: 0", Near(nock::OffSquare(rest, behind, stave), 0.0f, 0.01f));
    const float above[3] = {0.0f, 0.3f, 0.0f};
    Check("along the stave, above: 90", Near(nock::OffSquare(rest, above, stave), 90.0f, 0.01f));
    const float below[3] = {0.0f, -0.3f, 0.0f};
    Check("along the stave, below: 90", Near(nock::OffSquare(rest, below, stave), 90.0f, 0.01f));
    const float t = std::tan(30.0f * nock::kDegree);
    const float tilted[3] = {0.0f, 0.3f * t, -0.3f};
    Check("30 deg up from square: 30", Near(nock::OffSquare(rest, tilted, stave), 30.0f, 0.01f));
    const float front[3] = {0.0f, 0.0f, 0.3f};
    Check("from the front: 0 too (either side)", Near(nock::OffSquare(rest, front, stave), 0.0f,
                                                      0.01f));
    const float side[3] = {0.3f, 0.0f, 0.0f};
    Check("from the side, still square: 0", Near(nock::OffSquare(rest, side, stave), 0.0f, 0.01f));
    Check("no stave: 0", nock::OffSquare(rest, above, nullptr) == 0.0f);
    Check("the hand at the rest: 0", nock::OffSquare(rest, rest, stave) == 0.0f);
}

void TestMeasure() {
    nock::Config c;  // 32 cm, 65 deg, snap
    float q[4];
    Turn(1.0f, 0.0f, 0.0f, 90.0f, q);  // the stave up +Y; the rest at y 0.04
    const float bow[3] = {0.0f, 0.0f, 0.0f};
    // Behind the bow, square: in at 31 cm from the rest, out at 33.
    float hand[3] = {0.0f, 0.04f, -0.31f};
    nock::Check k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("31 cm behind, square: nocks", k.nock && Near(k.distance, 0.31f, 1e-4f) &&
                                             Near(k.angle, 0.0f, 0.01f));
    hand[2] = -0.33f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("33 cm: out of the zone", !k.nock && !k.inZone);
    // The old radius would have refused 25 cm; the zone takes it.
    hand[2] = -0.25f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("25 cm (refused before): nocks", k.nock);
    // 60 deg up from square: in; 70: refused.
    const float r = 0.2f;
    hand[1] = 0.04f + r * std::sin(60.0f * nock::kDegree);
    hand[2] = -r * std::cos(60.0f * nock::kDegree);
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("60 deg off square: nocks", k.nock && Near(k.angle, 60.0f, 0.05f));
    hand[1] = 0.04f + r * std::sin(70.0f * nock::kDegree);
    hand[2] = -r * std::cos(70.0f * nock::kDegree);
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("70 deg off square: in the zone, refused", k.inZone && !k.angleOk && !k.nock);
    c.angle = 90.0f;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    Check("angle 90: anything nocks", k.nock);
    c.angle = 65.0f;
    k = nock::Measure(c, 0.20f, bow, q, false, hand);
    Check("turn not known: no angle, the rest at the hand", k.nock && k.angle == 0.0f &&
                                                                Near(k.distance, 0.238f, 0.01f));
    // snap 0: the old 20 cm between the wrists, no angle.
    c.snap = false;
    k = nock::Measure(c, 0.20f, bow, q, true, hand);
    const float above[3] = {0.0f, 0.19f, 0.0f};
    k = nock::Measure(c, 0.20f, bow, q, true, above);
    Check("snap 0: along the stave at 19 cm nocks (no angle)", k.nock && k.angle > 80.0f);
    const float far[3] = {0.0f, 0.0f, -0.25f};
    k = nock::Measure(c, 0.20f, bow, q, true, far);
    Check("snap 0: 25 cm does not", !k.nock && Near(k.distance, 0.25f, 1e-4f));
    Check("the draw starts at 28 after a near nock", Near(nock::DrawStart(0.28f, 0.15f), 0.28f,
                                                          1e-6f));
    Check("and 6 cm past a far one", Near(nock::DrawStart(0.28f, 0.32f), 0.38f, 1e-6f));
}

// The grips: the hands along Z, the stave up (+Y), 90 updates a second.
struct Archer {
    tsv::vrbow::Config bowConfig;
    grips::Config config;
    grips::Grips machine;
    grips::Output last;
    uint64_t now = 1000;
    bool grip[2] = {};
    float hand[3] = {0.0f, 0.04f, -0.6f};  // the draw hand
    int events[16] = {};
    bool everRT = false;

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
    }

    void MoveTo(float y, float z, int ms) {
        const float y0 = hand[1], z0 = hand[2];
        for (int t = 11; t <= ms; t += 11) {
            const float s = static_cast<float>(t) / static_cast<float>(ms);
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
        Check("an arrow 60 cm away: not nocked", a.last.stage == Stage::Ready);
        a.MoveTo(0.04f, -0.30f, 200);
        Check("brought to 30 cm behind the rest: nocked", a.last.stage == Stage::Nocked &&
                                                             a.Count(Event::Nocked) == 1);
        Check("held still there: no draw", !a.everRT);
        a.MoveTo(0.04f, -0.35f, 100);
        Check("back 6 cm from a far nock: still no draw", !a.everRT &&
                                                             a.last.stage == Stage::Nocked);
        a.MoveTo(0.04f, -0.60f, 300);
        Check("pulled on: drawn", a.everRT && a.Count(Event::Drawing) == 1);
        a.grip[1] = false;
        a.Step();
        Check("let go: loosed", a.last.event == Event::Loose);
    }
    {
        Archer a;
        a.TakeBoth();
        a.MoveTo(0.04f, -0.10f, 300);
        Check("in close: nocked", a.last.stage == Stage::Nocked);
        a.MoveTo(0.04f, -0.29f, 300);
        Check("a near nock draws at 28 as before", a.everRT);
    }
    {
        Archer a;
        a.TakeBoth();
        a.MoveTo(0.64f, 0.0f, 300);  // round, out of the zone, to above the fist
        a.MoveTo(0.25f, 0.0f, 200);  // down the stave
        Check("along the stave: refused, said once", a.Count(Event::NockRefused) == 1 &&
                                                        a.Count(Event::Nocked) == 0);
        a.grip[1] = false;
        a.Step();
        Check("let go: dropped, with the nearest it came", a.last.event == Event::Dropped &&
                                                              Near(a.last.nockCm, 21.0f, 1.0f) &&
                                                              a.last.nockAngle > 80.0f);
    }
    {
        Archer a;
        a.config.nock.snap = false;
        a.TakeBoth();
        a.MoveTo(0.04f, -0.25f, 300);
        Check("snap 0: 25 cm does not nock", a.last.stage == Stage::Ready);
        a.MoveTo(0.04f, -0.18f, 100);
        Check("snap 0: 18 cm does", a.last.stage == Stage::Nocked);
    }
}

}  // namespace

int main() {
    TestParse();
    TestStave();
    TestAngle();
    TestMeasure();
    TestGrips();
    std::printf("bow_nock_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
