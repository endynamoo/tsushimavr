// Offline checks for the nocked arrow (src/game/ArrowNock.h): the rest between the fingers,
// the pivot and its limit, the arrow laid on its line and solved from its anchors (the nock at
// the hand, the front on the rest, bout 198), the aim from that line, the lock-in and
// the draw's range (eased, rising with the pull, with no jump at the nock or the loose), the
// axes learned from the game's draw, and the bow posed by the hand.
//
//   build\bin\arrow_nock_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/ArrowNock.h"
#include "game/VrBow.h"

namespace nock = tsv::arrownock;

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

constexpr float kDeg = nock::kDegree;

float Angle(const float a[3], const float b[3]) {
    return tsv::vrbow::AngleBetween(a, b);
}

// A rigid joint turned `angle` about +Z, at `place`.
void TurnedZ(float angle, const float place[3], float out[16]) {
    const float c = std::cos(angle), s = std::sin(angle);
    const float m[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, place[0], place[1], place[2], 1};
    std::memcpy(out, m, sizeof(m));
}

// The same, then turned `tilt` about its own new X.
void Turned(float angle, float tilt, const float place[3], float out[16]) {
    TurnedZ(angle, place, out);
    const float x[3] = {out[0], out[1], out[2]};
    for (int row = 1; row < 3; ++row) {
        float turned[3];
        nock::Rotate(x, tilt, out + row * 4, turned);
        std::memcpy(out + row * 4, turned, sizeof(turned));
    }
}

void TestRestPoint() {
    // A fist round a grip: the index finger above the middle one, 2 cm apart.
    const float index[2][3] = {{10.0f, 0.0f, 3.0f}, {13.0f, -1.0f, 1.0f}};
    const float middle[2][3] = {{10.0f, 0.0f, 1.0f}, {13.0f, -1.0f, -1.0f}};
    float rest[3];
    Check("rest: made", nock::RestPoint(index, middle, rest));
    Check("rest: halfway along the first bones, between the fingers",
          Near(rest[0], 11.5f, 1e-4f) && Near(rest[1], -0.5f, 1e-4f) && Near(rest[2], 1.0f, 1e-4f));
    // As far from each finger's first bone.
    const float toIndex[3] = {rest[0] - 11.5f, rest[1] + 0.5f, rest[2] - 2.0f};
    const float toMiddle[3] = {rest[0] - 11.5f, rest[1] + 0.5f, rest[2] - 0.0f};
    Check("rest: as far from both fingers",
          Near(nock::Length(toIndex), nock::Length(toMiddle), 1e-4f));
    const float longBone[2][3] = {{10.0f, 0.0f, 3.0f}, {22.0f, 0.0f, 3.0f}};
    Check("rest: a 12 cm bone is not a finger", !nock::RestPoint(longBone, middle, rest));
    const float apart[2][3] = {{10.0f, 0.0f, 11.0f}, {13.0f, -1.0f, 9.0f}};
    Check("rest: fingers 10 cm apart are not a hand's", !nock::RestPoint(apart, middle, rest));
    float broken[2][3] = {{10.0f, 0.0f, 3.0f}, {13.0f, -1.0f, 1.0f}};
    broken[1][2] = std::nanf("");
    Check("rest: not a number", !nock::RestPoint(broken, middle, rest));
}

void TestSoftLimit() {
    const float limit = 12.0f * kDeg;
    Check("limit: the same below 3/4", Near(nock::SoftLimit(8.0f * kDeg, limit), 8.0f * kDeg, 1e-6f));
    Check("limit: the limit past 5/4", Near(nock::SoftLimit(40.0f * kDeg, limit), limit, 1e-6f));
    Check("limit: 0 keeps it on the bow's line", nock::SoftLimit(10.0f * kDeg, 0.0f) == 0.0f);
    Check("limit: not a number is 0", nock::SoftLimit(std::nanf(""), limit) == 0.0f);
    bool rising = true, under = true, smooth = true;
    float was = 0.0f, slopeWas = 1.0f;
    const float step = 0.01f * kDeg;
    for (float a = step; a < 30.0f * kDeg; a += step) {
        const float now = nock::SoftLimit(a, limit);
        const float slope = (now - was) / step;
        rising = rising && now >= was - 1e-7f;
        under = under && now <= limit + 1e-6f;
        smooth = smooth && std::fabs(slope - slopeWas) < 0.02f;  // no corner
        was = now;
        slopeWas = slope;
    }
    Check("limit: rises with the angle", rising);
    Check("limit: never past the limit", under);
    Check("limit: no corner", smooth);
}

void TestPivot() {
    const float rest[3] = {0.0f, 0.0f, 0.0f};
    const float bow[3] = {1.0f, 0.0f, 0.0f};
    const float limit = 12.0f * kDeg;
    nock::Line line;
    {
        const float hand[3] = {-60.0f, 0.0f, 0.0f};
        Check("pivot: made", nock::Pivot(rest, hand, bow, limit, &line));
        Check("pivot: along the bow", Near(line.dir[0], 1.0f, 1e-5f) && line.onBow &&
                                          Near(line.depth, 60.0f, 1e-3f) && line.pivot == 0.0f);
        Check("pivot: the nock at the hand", Near(line.nock[0], -60.0f, 1e-3f) &&
                                                 Near(line.nock[1], 0.0f, 1e-4f));
    }
    {
        // 6 cm to the side at 60: 5.7 degrees, free.
        const float hand[3] = {-60.0f, 6.0f, 0.0f};
        nock::Pivot(rest, hand, bow, limit, &line);
        float own[3] = {60.0f, -6.0f, 0.0f};
        nock::Normalize(own);
        Check("pivot: free within the limit", Angle(line.dir, own) < 1e-3f && !line.limited);
        Check("pivot: free, the nock at the hand",
              Near(line.nock[0], -60.0f, 1e-3f) && Near(line.nock[1], 6.0f, 1e-3f));
        Check("pivot: free, the angle", Near(line.off / kDeg, 5.71f, 0.01f) &&
                                            Near(line.pivot, line.off, 1e-6f));
    }
    {
        // 30 cm to the side at 60: 26.6 degrees, held at 12.
        const float hand[3] = {-60.0f, 30.0f, 0.0f};
        nock::Pivot(rest, hand, bow, limit, &line);
        Check("pivot: limited", line.limited && Near(Angle(line.dir, bow) / kDeg, 12.0f, 0.01f));
        Check("pivot: toward the hand's side, in its plane",
              line.dir[1] < 0.0f && Near(line.dir[2], 0.0f, 1e-5f));
        // The nock is where the hand is along the limited line.
        const float fromHand[3] = {hand[0] - line.nock[0], hand[1] - line.nock[1],
                                   hand[2] - line.nock[2]};
        Check("pivot: the nock is the hand's place on the line",
              Near(nock::Dot(fromHand, line.dir), 0.0f, 1e-3f));
        const float fromRest[3] = {line.nock[0] - rest[0], line.nock[1] - rest[1],
                                   line.nock[2] - rest[2]};
        float across[3];
        nock::Cross(fromRest, line.dir, across);
        Check("pivot: the nock is on the line", nock::Length(across) < 1e-3f);
        Check("pivot: drawn along the line", line.depth > 60.0f && line.depth < 67.1f);
    }
    {
        const float hand[3] = {-60.0f, 30.0f, 0.0f};
        nock::Pivot(rest, hand, bow, 0.0f, &line);
        Check("pivot: a limit of 0 keeps it on the bow", Angle(line.dir, bow) < 1e-4f);
        nock::Pivot(rest, hand, nullptr, limit, &line);
        float own[3] = {60.0f, -30.0f, 0.0f};
        nock::Normalize(own);
        Check("pivot: no bow's line: the hand's", Angle(line.dir, own) < 1e-4f && !line.onBow);
        // The same as the old knuckles' line.
        float old[3];
        Check("pivot: no bow's line is the knuckles' line",
              tsv::vrbow::ArrowLine(rest, hand, old) && Angle(old, line.dir) < 1e-4f);
    }
    {
        const float close[3] = {-2.0f, 1.0f, 0.0f};
        Check("pivot: a hand on the rest lies on the bow's line",
              nock::Pivot(rest, close, bow, limit, &line) && line.shortLine &&
                  Angle(line.dir, bow) < 1e-5f);
        Check("pivot: a hand on the rest and no bow's line: none",
              !nock::Pivot(rest, close, nullptr, limit, &line));
        const float ahead[3] = {60.0f, 0.0f, 0.0f};
        Check("pivot: a hand in front of the bow: the bow's line, drawn 0, the nock on the rest",
              nock::Pivot(rest, ahead, bow, limit, &line) && Angle(line.dir, bow) < 1e-5f &&
                  line.depth == 0.0f && line.front && Near(line.nock[0], rest[0], 1e-4f) &&
                  Near(line.nock[1], rest[1], 1e-4f) && Near(line.nock[2], rest[2], 1e-4f));
        // In front and off to the side, past the limit: still never a backward draw.
        const float aheadSide[3] = {40.0f, 30.0f, 10.0f};
        Check("pivot: in front and to the side: drawn 0, never negative",
              nock::Pivot(rest, aheadSide, bow, limit, &line) && line.depth == 0.0f &&
                  line.front);
        const float behind[3] = {-60.0f, 0.0f, 0.0f};
        Check("pivot: back behind the bow: drawn again, not front",
              nock::Pivot(rest, behind, bow, limit, &line) && line.depth > 59.0f && !line.front);
        const float wild[3] = {std::nanf(""), 0.0f, 0.0f};
        Check("pivot: not a number", !nock::Pivot(rest, wild, bow, limit, &line));
    }
    // The hand swept across: the arrow turns without a jump, and never past the limit.
    {
        bool small = true, under = true, rising = true;
        float lastDir[3] = {}, lastPivot = 0.0f;
        bool first = true;
        for (float y = 0.0f; y <= 40.0f; y += 0.1f) {
            const float hand[3] = {-60.0f, y, 5.0f};
            nock::Pivot(rest, hand, bow, limit, &line);
            if (!first) {
                small = small && Angle(line.dir, lastDir) < 0.15f * kDeg;
                rising = rising && line.pivot >= lastPivot - 1e-6f;
            }
            under = under && line.pivot <= limit + 1e-5f;
            std::memcpy(lastDir, line.dir, sizeof(lastDir));
            lastPivot = line.pivot;
            first = false;
        }
        Check("pivot: swept, no jump", small);
        Check("pivot: swept, never past the limit", under);
        Check("pivot: swept, turns further the further the hand goes", rising);
    }
}

void TestAim() {
    // The aim is the arrow's line: the draw hand counts within the limit, and past it only
    // the bow does.
    const float rest[3] = {0.0f, 0.0f, 150.0f};
    const float bow[3] = {1.0f, 0.0f, 0.0f};
    const float limit = 12.0f * kDeg;
    nock::Line line;
    float heading = 0.0f, pitch = 0.0f;
    const float straight[3] = {-60.0f, 0.0f, 150.0f};
    nock::Pivot(rest, straight, bow, limit, &line);
    tsv::vrbow::Angles(line.dir, &heading, &pitch);
    Check("aim: straight", Near(heading, 0.0f, 1e-5f) && Near(pitch, 0.0f, 1e-5f));
    // The draw hand 5 cm left: the arrow and the aim turn right by atan(5/60).
    const float left[3] = {-60.0f, 5.0f, 150.0f};
    nock::Pivot(rest, left, bow, limit, &line);
    tsv::vrbow::Angles(line.dir, &heading, &pitch);
    Check("aim: the pivot counts", Near(heading, -std::atan(5.0f / 60.0f), 1e-4f));
    // The draw hand 6 cm low: the aim rises.
    const float low[3] = {-60.0f, 0.0f, 144.0f};
    nock::Pivot(rest, low, bow, limit, &line);
    tsv::vrbow::Angles(line.dir, &heading, &pitch);
    Check("aim: a low hand aims high", Near(pitch, std::atan(6.0f / 60.0f), 1e-4f));
    // Far to the side: held at the limit; then only the bow turns it.
    const float far[3] = {-60.0f, 40.0f, 150.0f};
    nock::Pivot(rest, far, bow, limit, &line);
    tsv::vrbow::Angles(line.dir, &heading, &pitch);
    Check("aim: past the limit, the limit", Near(heading, -limit, 1e-4f));
    float turned[3] = {std::cos(5.0f * kDeg), std::sin(5.0f * kDeg), 0.0f};
    nock::Pivot(rest, far, turned, limit, &line);
    float heading2 = 0.0f;
    tsv::vrbow::Angles(line.dir, &heading2, &pitch);
    Check("aim: past the limit, the bow hand turns it", Near(heading2 - heading, 5.0f * kDeg, 1e-4f));
    // The launch keeps the game's speed along the arrow's line.
    const float game[3] = {5000.0f, 1000.0f, 800.0f};
    float velocity[3];
    Check("aim: launched along the line", tsv::vrbow::LaunchVelocity(game, line.dir, velocity) &&
                                              Angle(velocity, line.dir) < 1e-3f);
}

void TestAxisFinder() {
    // The arrow along its joint's +Y, in a joint turned 30 degrees about Z and tilted 20: the
    // samples are the line from the hand to the bow, up to 6 degrees off the arrow.
    const float place[3] = {-40.0f, -10.0f, 140.0f};
    float joint[16];
    Turned(30.0f * kDeg, 20.0f * kDeg, place, joint);
    const float local[3] = {0.0f, 1.0f, 0.0f};
    float truth[3];
    nock::FromJoint(joint, local, truth);
    nock::AxisFinder finder;
    for (int i = 0; i < nock::AxisFinder::kSamples - 1; ++i) {
        float sample[3];
        const float across[3] = {joint[0], joint[1], joint[2]};
        nock::Rotate(across, (static_cast<float>(i % 5) - 2.0f) * 3.0f * kDeg, truth, sample);
        Check("axes: a sample is taken", finder.Add(joint, sample));
    }
    float axis[3], off = 0.0f;
    bool snapped = false;
    Check("axes: not known before the samples", !finder.Known());
    float last[3];
    const float up[3] = {joint[8], joint[9], joint[10]};
    nock::Rotate(up, 4.0f * kDeg, truth, last);
    finder.Add(joint, last);
    Check("axes: known", finder.Axis(axis, &off, &snapped));
    Check("axes: snapped to +Y", snapped && axis[1] == 1.0f && axis[0] == 0.0f && axis[2] == 0.0f);
    Check("axes: the samples' average was near it", off < 6.0f * kDeg);
    // 25 degrees between two axes: not snapped, the average.
    nock::AxisFinder between;
    float skew[3];
    const float z[3] = {joint[8], joint[9], joint[10]};
    nock::Rotate(z, 25.0f * kDeg, truth, skew);
    for (int i = 0; i < nock::AxisFinder::kSamples; ++i) {
        between.Add(joint, skew);
    }
    Check("axes: far from an axis, the average",
          between.Axis(axis, &off, &snapped) && !snapped && Near(off / kDeg, 25.0f, 0.1f));
    float back[3];
    nock::FromJoint(joint, axis, back);
    Check("axes: the average is the samples' line", Angle(back, skew) < 0.01f * kDeg);
    float squashed[16];
    std::memcpy(squashed, joint, sizeof(squashed));
    squashed[0] *= 1.5f;
    Check("axes: a scaled joint is not used", !between.Add(squashed, skew));
}

void TestLayArrow() {
    // The arrow as the game holds it: along its joint's +X, the joint turned 25 degrees
    // about Z and tilted, in the right hand at (-55, -3, 148).
    const float place[3] = {-55.0f, -3.0f, 148.0f};
    float held[16];
    Turned(25.0f * kDeg, 15.0f * kDeg, place, held);
    const float axis[3] = {1.0f, 0.0f, 0.0f};
    const float hand[3] = {-52.0f, -2.0f, 149.0f};  // the right index knuckle
    const float rest[3] = {0.0f, 0.0f, 150.0f};
    const float bow[3] = {1.0f, 0.0f, 0.0f};
    nock::Line line;
    nock::Pivot(rest, hand, bow, 12.0f * kDeg, &line);
    float laid[16];
    Check("lay: made", nock::LayArrow(held, axis, hand, line, laid));
    Check("lay: still rigid", tsv::nativesword::Rigid(laid));
    float along[3];
    nock::FromJoint(laid, axis, along);
    Check("lay: along the line", Angle(along, line.dir) < 1e-3f);
    // The arrow's own line passes through the rest and the nock.
    for (const float* point : {rest, static_cast<const float*>(line.nock)}) {
        const float to[3] = {point[0] - laid[12], point[1] - laid[13], point[2] - laid[14]};
        float across[3];
        nock::Cross(to, along, across);
        Check("lay: through the rest and the nock", nock::Length(across) < 1e-2f);
    }
    // Turned the short way: the line across both directions is not turned.
    float a[3], hinge[3];
    nock::FromJoint(held, axis, a);
    nock::Cross(a, line.dir, hinge);
    nock::Normalize(hinge);
    float heldLocal[3], laidLocal[3];
    nock::IntoJoint(held, hinge, heldLocal);
    nock::IntoJoint(laid, hinge, laidLocal);
    Check("lay: turned the short way", Near(heldLocal[0], laidLocal[0], 1e-3f) &&
                                           Near(heldLocal[1], laidLocal[1], 1e-3f) &&
                                           Near(heldLocal[2], laidLocal[2], 1e-3f));
    // The lock-in eases from the hand's grip to the line.
    float mixed[16];
    Check("lay: blended from the grip", tsv::nativedraw::Blend(held, laid, 0.0f, mixed) &&
                                            Near(mixed[12], held[12], 1e-4f) &&
                                            Near(mixed[0], held[0], 1e-4f));
    tsv::nativedraw::Blend(held, laid, 1.0f, mixed);
    Check("lay: blended onto the line", Near(mixed[12], laid[12], 1e-3f) &&
                                            Near(mixed[0], laid[0], 1e-3f));
    // Held the wrong way round, exactly: half a turn, still along the line.
    const float behind[3] = {-60.0f, 0.0f, 150.0f};
    nock::Line straight;
    nock::Pivot(rest, behind, bow, 12.0f * kDeg, &straight);
    float backward[16];
    TurnedZ(180.0f * kDeg, place, backward);
    Check("lay: half a turn", nock::LayArrow(backward, axis, behind, straight, laid) &&
                                  tsv::nativesword::Rigid(laid));
    nock::FromJoint(laid, axis, along);
    Check("lay: half a turn, along the line", Angle(along, straight.dir) < 1e-3f);
    float squashed[16];
    std::memcpy(squashed, held, sizeof(squashed));
    squashed[5] *= 2.0f;
    Check("lay: a scaled joint is left alone", !nock::LayArrow(squashed, axis, hand, line, laid));
}

// How far `point` is from the arrow's own line (its joint `m`, its length `axis`).
float OffArrow(const float m[16], const float axis[3], const float point[3]) {
    float along[3], across[3];
    nock::FromJoint(m, axis, along);
    nock::Normalize(along);
    const float to[3] = {point[0] - m[12], point[1] - m[13], point[2] - m[14]};
    nock::Cross(to, along, across);
    return nock::Length(across);
}

// Where along the arrow (cm from its joint, toward the tip) `point` is.
float AlongArrow(const float m[16], const float axis[3], const float point[3]) {
    float along[3];
    nock::FromJoint(m, axis, along);
    nock::Normalize(along);
    const float to[3] = {point[0] - m[12], point[1] - m[13], point[2] - m[14]};
    return nock::Dot(to, along);
}

// Bout 198 ("the front of the arrow lost its anchor"): the arrow solved from its two anchors,
// the nock at the draw hand and the front on the rest, whatever posed the arms.
void TestSolveArrow() {
    const float axis[3] = {1.0f, 0.0f, 0.0f};
    const float rest[3] = {0.0f, 0.0f, 150.0f};
    const float bow[3] = {1.0f, 0.0f, 0.0f};
    const float hand[3] = {-60.0f, -4.0f, 152.0f};  // the right index knuckle, drawn 60 cm
    nock::Line line;
    Check("solve: a line", nock::Pivot(rest, hand, bow, 12.0f * kDeg, &line));
    // The arrow as the right hand holds it: the game's grip (a few cm off the knuckle, turned
    // and tilted), and the same hand posed differently (the game's share of the arms).
    const float place[3] = {-63.0f, -2.0f, 149.0f};
    float held[16], other[16];
    Turned(25.0f * kDeg, 15.0f * kDeg, place, held);
    const float otherPlace[3] = {-50.0f, 10.0f, 140.0f};
    Turned(-40.0f * kDeg, -30.0f * kDeg, otherPlace, other);
    float solved[16], solvedOther[16], slid = -1.0f;
    Check("solve: made", nock::SolveArrow(held, axis, hand, rest, line, 0.0f, solved, &slid));
    Check("solve: rigid", tsv::nativesword::Rigid(solved));
    Check("solve: the reach not known, nothing slid", slid == 0.0f);
    Check("solve: the front on the rest (the rest on the arrow's line)",
          OffArrow(solved, axis, rest) < 1e-2f);
    Check("solve: the nock on the arrow's line", OffArrow(solved, axis, line.nock) < 1e-2f);
    Check("solve: the rest ahead of the nock",
          AlongArrow(solved, axis, rest) > AlongArrow(solved, axis, line.nock) + 50.0f);
    float along[3];
    nock::FromJoint(solved, axis, along);
    Check("solve: along the line, nock to rest", Angle(along, line.dir) < 1e-3f);
    // The same anchors with the hand holding it elsewhere: the same line through the rest.
    Check("solve: made from another grip",
          nock::SolveArrow(other, axis, hand, rest, line, 0.0f, solvedOther, nullptr));
    float alongOther[3];
    nock::FromJoint(solvedOther, axis, alongOther);
    Check("solve: another grip, the same line", Angle(alongOther, along) < 1e-3f &&
                                                    OffArrow(solvedOther, axis, rest) < 1e-2f &&
                                                    OffArrow(solvedOther, axis, line.nock) < 1e-2f);
    // Bout 198's cause: the arrow mixed a quarter onto the line (the player's share of 0.75)
    // and three quarters where the hand holds it misses the rest; fully solved it does not.
    float quarter[16], full[16];
    tsv::nativedraw::Blend(held, solved, 0.25f, quarter);
    tsv::nativedraw::Blend(held, solved, 1.0f, full);
    Check("solve: a quarter laid (bout 198) misses the rest", OffArrow(quarter, axis, rest) > 3.0f);
    Check("solve: fully solved rests on it", OffArrow(full, axis, rest) < 1e-2f);
    // The arrow reaches 75 cm ahead of its joint and the hand is drawn back further: it slides
    // forward so its front is on the rest; drawn less, it stays at the hand.
    const float far[3] = {-95.0f, 0.0f, 150.0f};
    nock::Line farLine;
    nock::Pivot(rest, far, bow, 12.0f * kDeg, &farLine);
    const float farPlace[3] = {-95.0f, 0.0f, 150.0f};
    float farHeld[16], laid[16], kept[16];
    TurnedZ(0.0f, farPlace, farHeld);  // along +X, the line's way, gripped at the knuckle
    nock::LayArrow(farHeld, axis, far, farLine, laid);
    Check("solve: overdrawn, the front 20 cm short of the rest without the slide",
          Near(AlongArrow(laid, axis, rest), 95.0f, 0.01f));
    Check("solve: overdrawn: made",
          nock::SolveArrow(farHeld, axis, far, rest, farLine, 75.0f, kept, &slid));
    Check("solve: overdrawn: slid 20 cm", Near(slid, 20.0f, 0.01f));
    Check("solve: overdrawn: its front on the rest", Near(AlongArrow(kept, axis, rest), 75.0f, 0.01f) &&
                                                         OffArrow(kept, axis, rest) < 1e-2f);
    Check("solve: overdrawn: still along the line", Near(kept[0], laid[0], 1e-5f) &&
                                                        Near(kept[1], laid[1], 1e-5f));
    Check("solve: drawn within the reach: not slid",
          nock::SolveArrow(farHeld, axis, far, rest, farLine, 100.0f, kept, &slid) &&
              slid == 0.0f && Near(kept[12], laid[12], 1e-4f));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("solve: a rest not a number is refused",
          !nock::SolveArrow(held, axis, hand, bad, line, 0.0f, kept, nullptr));
}

void TestReach() {
    nock::Reach reach;
    const float place[3] = {-70.0f, 0.0f, 150.0f};
    float arrow[16];
    TurnedZ(0.0f, place, arrow);
    const float axis[3] = {1.0f, 0.0f, 0.0f};
    const float nearBow[3] = {-50.0f, 0.0f, 150.0f};  // 20 cm: too near to be over the bow
    const float farBow[3] = {80.0f, 0.0f, 150.0f};    // 150 cm: too far
    Check("reach: too near is not used", !reach.Add(arrow, axis, nearBow));
    Check("reach: too far is not used", !reach.Add(arrow, axis, farBow));
    Check("reach: not known", !reach.Known() && reach.value() == 0.0f);
    for (int i = 0; i < nock::Reach::kSamples; ++i) {
        const float bowAt[3] = {-70.0f + 60.0f + static_cast<float>(i), 3.0f, 152.0f};
        reach.Add(arrow, axis, bowAt);
    }
    Check("reach: known after its samples", reach.Known());
    Check("reach: the furthest the bow was along the arrow",
          Near(reach.value(), 60.0f + nock::Reach::kSamples - 1, 1e-3f));
    float squashed[16];
    std::memcpy(squashed, arrow, sizeof(squashed));
    squashed[0] *= 2.0f;
    const float bowAt[3] = {20.0f, 0.0f, 150.0f};
    Check("reach: a scaled joint is not used", !reach.Add(squashed, axis, bowAt));
}

// Bout 201 (the owner: "one instance where it was late to attach the arrow head"): the first
// nock of a session came before the game's first draw had taught the arrow's and the bow's
// lines, so it pivoted freely and was not laid. With nothing learned the defaults (+X, +X,
// 72 cm, what every draw has taught) lay it at once, as the learned lines then do.
void TestFirstNock() {
    nock::AxisFinder arrowAxis, bowAxis;
    nock::Reach reach;
    float arrowLocal[3], bowLocal[3];
    Check("first nock: nothing learned yet",
          !nock::AxisOr(arrowAxis, nock::kArrowAxis, arrowLocal) &&
              !nock::AxisOr(bowAxis, nock::kBowAxis, bowLocal));
    Check("first nock: the defaults are +X",
          arrowLocal[0] == 1.0f && arrowLocal[1] == 0.0f && arrowLocal[2] == 0.0f &&
              bowLocal[0] == 1.0f && bowLocal[1] == 0.0f && bowLocal[2] == 0.0f);
    Check("first nock: the reach as learned (72.4 to 72.8)",
          Near(nock::ReachOr(reach), 72.0f, 1e-4f));
    // The bow held turned 30 degrees, its line along its +X; the hands drawn 60 cm.
    const float bowPlace[3] = {0.0f, 0.0f, 150.0f};
    float bowJoint[16];
    TurnedZ(30.0f * kDeg, bowPlace, bowJoint);
    float forward[3];
    nock::FromJoint(bowJoint, bowLocal, forward);
    Check("first nock: the bow's line", nock::Normalize(forward));
    const float rest[3] = {0.0f, 0.0f, 150.0f};
    const float hand[3] = {-52.0f, -30.0f, 152.0f};
    nock::Line line;
    Check("first nock: a line on the bow's",
          nock::Pivot(rest, hand, forward, 12.0f * kDeg, &line) && line.onBow);
    const float place[3] = {-55.0f, -28.0f, 149.0f};
    float held[16], laid[16];
    Turned(70.0f * kDeg, 15.0f * kDeg, place, held);
    float slid = -1.0f;
    Check("first nock: laid at once",
          nock::SolveArrow(held, arrowLocal, hand, rest, line, nock::ReachOr(reach), laid, &slid));
    float along[3];
    nock::FromJoint(laid, arrowLocal, along);
    Check("first nock: along its line", Angle(along, line.dir) < 1e-3f);
    Check("first nock: within the pivot of the bow's line",
          Angle(line.dir, forward) <= 12.0f * kDeg + 1e-3f);
    Check("first nock: its front on the rest", OffArrow(laid, arrowLocal, rest) < 1e-2f);
    // What the game's first draw then teaches: the arrow 6 degrees off its +X, the bow 4 off
    // its +X. Snapped, the same lines: the next nock is laid the same.
    const float arrowPlace[3] = {-60.0f, 0.0f, 150.0f};
    float arrowJoint[16];
    TurnedZ(0.0f, arrowPlace, arrowJoint);
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float x[3] = {1.0f, 0.0f, 0.0f};
    float arrowSample[3], bowSample[3];
    nock::Rotate(up, 6.0f * kDeg, x, arrowSample);
    nock::Rotate(up, 4.0f * kDeg, x, bowSample);
    for (int i = 0; i < nock::AxisFinder::kSamples; ++i) {
        arrowAxis.Add(arrowJoint, arrowSample);
        bowAxis.Add(arrowJoint, bowSample);
    }
    float learnedArrow[3], learnedBow[3];
    Check("first nock: then learned",
          nock::AxisOr(arrowAxis, nock::kArrowAxis, learnedArrow) &&
              nock::AxisOr(bowAxis, nock::kBowAxis, learnedBow));
    Check("first nock: learned as the defaults",
          Angle(learnedArrow, nock::kArrowAxis) < 1e-6f && Angle(learnedBow, nock::kBowAxis) < 1e-6f);
    float again[16];
    nock::SolveArrow(held, learnedArrow, hand, rest, line, nock::ReachOr(reach), again, nullptr);
    bool same = true;
    for (int k = 0; k < 16; ++k) {
        same = same && Near(again[k], laid[k], 1e-4f);
    }
    Check("first nock: laid as the learned lines lay it", same);
}

void TestLock() {
    nock::Lock lock;
    const float dt = 1.0f / 90.0f;
    float was = lock.Update(true, true, dt);
    // Bout 200 (the owner): the arrow notches in its place at once, over 0.04 s.
    Check("lock: quick at the nock", was > 0.0f && was < 0.5f);
    bool rising = true, gentle = true;
    int frames = 1;
    while (!lock.on() && frames < 100) {
        const float now = lock.Update(true, true, dt);
        rising = rising && now >= was;
        gentle = gentle && now - was < 0.08f;
        was = now;
        ++frames;
    }
    Check("lock: rises", rising);
    Check("lock: done within a few frames", frames <= 5); (void)gentle;
    Check("lock: on in 0.04 s", lock.on() && frames >= 3 && frames <= 5 && was == 1.0f);
    // Unnocked with the arrow still in the hand: eased off.
    float off = lock.Update(false, true, dt);
    Check("lock: eases off", off < 1.0f && off > 0.98f);
    for (int i = 0; i < 30; ++i) {
        off = lock.Update(false, true, dt);
    }
    Check("lock: off in 0.2 s", off == 0.0f);
    // Shot or let down: the arrow left the hand, so nothing swings.
    for (int i = 0; i < 30; ++i) {
        lock.Update(true, true, dt);
    }
    Check("lock: an arrow that left is off at once", lock.Update(true, false, dt) == 0.0f);
    lock.Update(true, true, dt);
    const float kept = lock.share();
    Check("lock: a pause changes nothing", lock.Update(true, true, 2.0f) == kept &&
                                               lock.Update(true, true, std::nanf("")) == kept);
}

void TestFollow() {
    nock::Follow follow;
    Check("follow: at once with no time", follow.Update(1.0f, 0.011f, 0.0f) == 1.0f);
    const float dt = 1.0f / 90.0f;
    float was = 1.0f;
    bool falling = true;
    int frames = 0;
    while (was > 0.0f && frames < 200) {
        const float now = follow.Update(0.0f, dt, nock::kLooseTime);
        falling = falling && now < was;
        was = now;
        ++frames;
    }
    Check("follow: a shot's string goes back", falling && was == 0.0f && frames < 40);
    Check("follow: not in one image", frames > 3);
    nock::Follow slow;
    slow.Update(1.0f, dt, 0.0f);
    int slowFrames = 0;
    while (slow.value() > 0.0f && slowFrames < 400) {
        slow.Update(0.0f, dt, nock::kLetDownTime);
        ++slowFrames;
    }
    Check("follow: a let-down is slower than a shot", slowFrames > frames && slow.value() == 0.0f);
    Check("follow: a pause goes to the goal", follow.Update(0.7f, 3.0f, 0.1f) == 0.7f);
    Check("follow: not a number is ignored", follow.Update(std::nanf(""), dt, 0.1f) == 0.7f);
}

void TestDrawShare() {
    const float full = 40.0f;
    Check("share: none", nock::DrawShare(0.0f, full) == 0.0f);
    Check("share: full", nock::DrawShare(full, full) == 1.0f);
    Check("share: past full", nock::DrawShare(70.0f, full) == 1.0f);
    Check("share: half", Near(nock::DrawShare(20.0f, full), 0.5f, 1e-6f));
    Check("share: no full draw known", nock::DrawShare(20.0f, 0.0f) == 0.0f);
    bool rising = true, gentle = true;
    float was = 0.0f;
    for (float pull = 0.5f; pull <= 50.0f; pull += 0.5f) {
        const float now = nock::DrawShare(pull, full);
        rising = rising && now >= was;
        gentle = gentle && now - was <= 0.02f;  // 1.5 / 40 * 0.5 at most
        was = now;
    }
    Check("share: rises with the pull", rising);
    Check("share: no jump", gentle);
    Check("share: eased at the start", nock::DrawShare(1.0f, full) < 1.0f / full);
}

// A bow of 5 joints: the grip, the two limb tips, and the string's middle in two halves at
// (-20, 0, 0) from the grip, as bout 22's bow had them.
void BowPose(float draw, float out[5 * 16]) {
    const float places[5][3] = {{0.0f, 0.0f, 0.0f},
                                {-8.0f * draw, 0.0f, 70.0f - 4.0f * draw},
                                {-8.0f * draw, 0.0f, -70.0f + 4.0f * draw},
                                {-20.0f - 40.0f * draw, 0.0f, 0.2f},
                                {-20.0f - 40.0f * draw, 0.0f, -0.2f}};
    for (int j = 0; j < 5; ++j) {
        float m[16];
        TurnedZ(0.0f, places[j], m);
        if (j == 1 || j == 2) {  // the limbs bend
            const float y[3] = {0.0f, 1.0f, 0.0f};
            for (int row = 0; row < 3; ++row) {
                float turned[3];
                nock::Rotate(y, (j == 1 ? -0.3f : 0.3f) * draw, m + row * 4, turned);
                std::memcpy(m + row * 4, turned, sizeof(turned));
            }
        }
        std::memcpy(out + j * 16, m, sizeof(m));
    }
}

void TestBowBend() {
    nock::BowBend bend;
    float pose[5 * 16];
    BowPose(0.0f, pose);
    uint64_t now = 1000;
    bend.Update(pose, 5, true, now);  // drawn before any rest is known: nothing
    Check("bend: nothing without a rest", !bend.Ready());
    for (int i = 0; i < 100; ++i) {
        now += 11;
        bend.Update(pose, 5, false, now);
    }
    Check("bend: not drawn yet", !bend.Ready());
    // The game's draw: from rest to full over 0.5 s, then held.
    for (int i = 0; i <= 60; ++i) {
        now += 11;
        BowPose(std::fmin(1.0f, i / 45.0f), pose);
        bend.Update(pose, 5, true, now);
    }
    Check("bend: learned", bend.Ready() && (bend.string() == 3 || bend.string() == 4));
    Check("bend: the game's full draw", Near(bend.Full(bend.string()), 40.0f, 1e-3f));
    Check("bend: the string's other half goes with it",
          bend.IsString(3, bend.string()) && bend.IsString(4, bend.string()));
    Check("bend: the limbs do not", !bend.IsString(1, bend.string()) &&
                                        !bend.IsString(0, bend.string()));
    // Let go, and at rest again: the rest is kept from the settled pose.
    for (int i = 0; i < 100; ++i) {
        now += 11;
        BowPose(0.0f, pose);
        bend.Update(pose, 5, false, now);
    }
    float out[5 * 16];
    bool wrote[5] = {};
    const float none[3] = {0.0f, 0.0f, 0.0f};
    float rest[5 * 16], full[5 * 16];
    BowPose(0.0f, rest);
    BowPose(1.0f, full);
    Check("bend: posed at rest", bend.Pose(0.0f, bend.string(), none, out, wrote));
    bool same = true;
    for (int k = 0; k < 5 * 16; ++k) {
        same = same && Near(out[k], rest[k], 1e-4f);
    }
    Check("bend: at rest, the game's rest", same && wrote[0] && wrote[4]);
    const float pulled[3] = {-40.0f, 0.0f, 0.0f};
    bend.Pose(1.0f, bend.string(), pulled, out, wrote);
    same = true;
    for (int k = 0; k < 3 * 16; ++k) {
        same = same && Near(out[k], full[k], 1e-3f);
    }
    Check("bend: at full, the limbs as the game bends them", same);
    Check("bend: at full, the string on the nock",
          Near(out[3 * 16 + 12], -60.0f, 1e-3f) && Near(out[4 * 16 + 12], -60.0f, 1e-3f) &&
              Near(out[4 * 16 + 14], -0.2f, 1e-4f));
    // Half drawn: the tips between rest and full.
    const float half[3] = {-20.0f, 0.0f, 0.0f};
    bend.Pose(nock::DrawShare(20.0f, bend.Full(bend.string())), bend.string(), half, out, wrote);
    Check("bend: half drawn, the limbs half bent",
          Near(out[1 * 16 + 12], -4.0f, 0.05f) && Near(out[1 * 16 + 14], 68.0f, 0.05f));
    Check("bend: half drawn, the string half pulled", Near(out[3 * 16 + 12], -40.0f, 1e-3f));
    // A different skeleton starts again.
    float six[6 * 16];
    std::memcpy(six, full, sizeof(full));
    std::memcpy(six + 5 * 16, full, 16 * sizeof(float));
    bend.Update(six, 6, false, now);
    Check("bend: another skeleton starts again", !bend.Ready() && bend.count() == 6);
}

// A whole draw, as the pose and the bow's job do it each image: the lock-in, the pull along
// the line, the bow's share, and the loose. Nothing jumps, and the share rises with the pull.
void TestWholeDraw() {
    const float dt = 1.0f / 90.0f;
    nock::Lock lock;
    nock::Follow held;
    const float full = 40.0f;   // the game's full draw moves the string 40 cm
    const float stringRest = 20.0f;  // the string rests 20 cm behind the rest
    float lastPull = 0.0f, lastShown = 0.0f, lastShare = 0.0f;
    bool gentle = true, rising = true;
    // Nocked with the hand 12 cm behind the rest, then pulled back to 75 cm in 1 s, held,
    // and loosed.
    for (int frame = 0; frame < 180; ++frame) {
        const float t = frame * dt;
        const bool nocked = frame < 150;
        const float depth = 12.0f + 63.0f * std::fmin(1.0f, std::fmax(0.0f, t - 0.3f));
        const float share = lock.Update(nocked, nocked, dt);
        float pull = 0.0f;
        if (nocked) {
            pull = std::fmax(0.0f, depth - stringRest);
            lastPull = pull;
        }
        const float k = held.Update(nocked ? share : 0.0f, dt,
                                    nocked ? 0.0f : nock::kLooseTime);
        const float shown = lastPull * k;
        const float bent = nock::DrawShare(shown, full);
        if (frame > 0) {
            // While held, no more than the hand moves in an image (63 cm a second) plus the
            // lock-in; after the loose, the string snaps back over a few images, never in one.
            gentle = gentle && std::fabs(shown - lastShown) < (nocked ? 1.5f : 0.3f * lastPull);
            if (nocked) {
                rising = rising && bent >= lastShare - 1e-6f;
            }
        }
        lastShown = shown;
        lastShare = bent;
    }
    Check("draw: the string never jumps", gentle);
    Check("draw: the bow bends further as the hand pulls", rising);
    Check("draw: back at rest after the loose", lastShown == 0.0f && lastShare == 0.0f);
}

}  // namespace

void TestShiftRest() {
    // Looking along +X with +Z up, his right is -Y: the rest goes 2 cm that way.
    const float forward[3] = {1.0f, 0.0f, 0.0f};
    const float up[3] = {0.0f, 0.0f, 1.0f};
    float rest[3] = {10.0f, 5.0f, 100.0f};
    nock::ShiftRest(forward, up, rest);
    Check("shift: to his right", std::fabs(rest[1] - (5.0f - nock::kRestRight)) < 1e-4f &&
                                     rest[0] == 10.0f && rest[2] == 100.0f);
    // Straight up: no side to go to.
    const float vertical[3] = {0.0f, 0.0f, 1.0f};
    float still[3] = {1.0f, 2.0f, 3.0f};
    nock::ShiftRest(vertical, up, still);
    Check("shift: none along up", still[0] == 1.0f && still[1] == 2.0f && still[2] == 3.0f);
}

int main() {
    TestShiftRest();
    TestRestPoint();
    TestSoftLimit();
    TestPivot();
    TestAim();
    TestAxisFinder();
    TestLayArrow();
    TestSolveArrow();
    TestReach();
    TestFirstNock();
    TestLock();
    TestFollow();
    TestDrawShare();
    TestBowBend();
    TestWholeDraw();
    std::printf("arrow_nock_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
