// Offline checks for sword gashes (src/game/Gash.h, 2026-12-06):
// 1. gash.txt's words and their ranges.
// 2. Where the spots go: the middle one at the hit point, the rest along the cut (the blade's
//    motion without its part along the blade, on his skin), the length by power and longer for
//    a killing cut, bent around his body, one deep spot for a thrust or a blade going in along
//    itself, the radius sent divided by blood.txt's factor.
// 3. Who gets one: not Jin, allies or horses; only with the game's Blood option on; only on a
//    model that takes blood.
// 4. Finding the code in a made-up image: by its signature, through the worker's and the hub's
//    calls, and not taken when the hub or the request is not as expected.
// 5. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): every
//    piece at its place on the pinned build, the worker's pattern unique, the native's thunk
//    calling it with its defaults (limit 1, floor -1/255). Skipped without the exe.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "core/SigScan.h"
#include "game/Gash.h"

using namespace tsv::gash;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Near(float a, float b, float eps = 1.0e-3f) {
    return std::fabs(a - b) < eps;
}

// --- 1. gash.txt ----------------------------------------------------------------------------------

void TestParse() {
    const Config d;
    Check("defaults (bout 240): on, 5 spots of 6 cm, 8 to 26 cm, limit 0.4, mark 1, no angles, bent",
          d.on && !d.probe && d.spots == 5 && d.radius == 6.0f && Near(d.mark, 1.0f) && d.shortest == 8.0f &&
              d.longest == 26.0f && Near(d.limit, 0.4f) && d.angle == kNoAngle &&
              d.angle2 == kNoAngle && d.wrap);
    Check("an empty file is the defaults", Parse("") == Config{});
    Check("off", !Parse("off").on);
    Check("probe keeps it on", Parse("probe").on && Parse("probe").probe);
    const Config c = Parse("Spots 7\nradius 4.5, amount 2; limit 0.9 angle 45 angle2 90 "
                           "length 8 24 kill 2 power 0.5 no_wrap");
    Check("spots 7", c.spots == 7);
    Check("radius 4.5", c.radius == 4.5f);
    Check("amount 2", c.amount == 2.0f);
    Check("limit 0.9", c.limit == 0.9f);
    Check("mark 0.7", Near(Parse("mark 0.7").mark, 0.7f));
    Check("mark out of range: the default", Near(Parse("mark 0").mark, 1.0f) &&
                                                Near(Parse("mark 2").mark, 1.0f));
    Check("angle 45, angle2 90", c.angle == 45.0f && c.angle2 == 90.0f);
    Check("length 8 24", c.shortest == 8.0f && c.longest == 24.0f);
    Check("kill 2", c.kill == 2.0f);
    Check("power 0.5", c.power == 0.5f);
    Check("no_wrap", !c.wrap);
    Check("spots out of range: the default", Parse("spots 12").spots == 5 && Parse("spots 0").spots == 5);
    Check("radius out of range: the default", Parse("radius 100").radius == 6.0f);
    Check("limit above 1: the default", Near(Parse("limit 2").limit, 0.4f));
    Check("a negative angle", Parse("angle -270").angle == -270.0f);
    Check("length with one number: the shortest only", Parse("length 10").shortest == 10.0f &&
                                                          Parse("length 10").longest == 26.0f);
    Check("length 30 10: the longest at least the shortest",
          Parse("length 30 10").shortest == 30.0f && Parse("length 30 10").longest == 30.0f);
    Check("a word without its number leaves the default", Parse("radius probe").radius == 6.0f &&
                                                             Parse("radius probe").probe);
    char text[1200];
    Check("describes the defaults", Describe(Config{}, text, sizeof(text)) > 0 &&
                                        std::strstr(text, "5 spot(s)") != nullptr);
    Check("describes off", Describe(Parse("off"), text, sizeof(text)) > 0 &&
                               std::strstr(text, "OFF") != nullptr);
}

// --- Bout 240: the wound's own limit, his level held (GashMark) -----------------------------------

Cut Chest();

void TestMark() {
    // The log: "limit 0.40; ... his body's level 0.480 -> 0.480" on all 13 gashes: a spot capped
    // at 0.4 adds nothing where the game's own blood already is at 0.48.
    Check("bout 240: a 0.4 spot on a body at 0.48 draws nothing", !MarkShows(0.4f, 0.48f));
    Check("bout 240: a 0.4 spot on a body at 0.5 draws nothing", !MarkShows(0.4f, 0.5f));
    Check("a 0.4 spot on a clean body shows", MarkShows(0.4f, NAN) && MarkShows(0.4f, 0.0f));
    Check("the default mark (1) shows on a bloodied body", MarkShows(Config{}.mark, 0.5f));
    Check("the default mark shows even at 0.9", MarkShows(Config{}.mark, 0.9f));
    // A gash's spots now go at the wound's limit (mark 1): its level, raised by the request, is
    // held to where `limit` would have let it go.
    Cut cut = Chest();
    Spot s[kMostSpots];
    const Plan p = PlanSpots(Config{}, cut, s);
    Check("the defaults: every spot at mark 1", p.count == 5 && Near(s[0].limit, 1.0f) &&
                                                    Near(s[4].limit, 1.0f));
    Check("the defaults: the level cap is limit (0.4)", Near(p.levelCap, 0.4f));
    Check("held: 0.48 raised to 0.9 goes back to 0.48", Near(HeldLevel(0.48f, 0.9f, 0.4f), 0.48f));
    Check("held: no record before, raised to 0.9: to the cap 0.4", Near(HeldLevel(NAN, 0.9f, 0.4f), 0.4f));
    Check("held: 0.2 raised to 0.35, under the cap: left", std::isnan(HeldLevel(0.2f, 0.35f, 0.4f)));
    Check("held: 0.2 raised to 0.7: to the cap", Near(HeldLevel(0.2f, 0.7f, 0.4f), 0.4f));
    Check("held: not raised: left", std::isnan(HeldLevel(0.5f, 0.5f, 0.4f)));
    Check("held: the level not read: left", std::isnan(HeldLevel(0.5f, NAN, 0.4f)));
    Check("held: never below what it was", HeldLevel(0.6f, 0.9f, 0.4f) >= 0.6f);
    char text[1200];
    Check("described: the wound's limit", Describe(Config{}, text, sizeof(text)) > 0 &&
                                              std::strstr(text, "the wound's own limit 1.00") != nullptr);
}

// --- 2. The spots ---------------------------------------------------------------------------------

float Distance(const float a[], const float b[]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// A level slash across his chest: he stands at the origin, the blade meets his front 15 cm out
// (x), pointing into him, moving sideways (y).
Cut Chest() {
    Cut c;
    c.at[0] = 15.0f;
    c.at[1] = 0.0f;
    c.at[2] = 130.0f;
    c.move[0] = 0.0f;
    c.move[1] = 3000.0f;
    c.move[2] = 0.0f;
    c.blade[0] = -80.0f;
    c.blade[1] = 20.0f;
    c.blade[2] = 0.0f;
    c.axisKnown = true;
    c.power = 1.0f;
    return c;
}

// Bout 227: his head and face keep the game's own amount. Bout 229: a normal gash there, not none.
void TestFace() {
    Check("face: 140 by default, settable", Config{}.face == 140.0f && Parse("face 150").face == 150.0f &&
                                                Parse("face 0").face == 0.0f);
    Spot spots[4];
    const float z[4] = {110.0f, 150.0f, 139.0f, 175.0f};
    for (int i = 0; i < 4; ++i) {
        spots[i].at[2] = 1000.0f + z[i];
        spots[i].amount = 2.5f;
        spots[i].limit = 0.6f;
        spots[i].radius = 2.0f;
    }
    // blood.txt's limits x(2.5 / 2 + 1 / 2) on others (as before bout 231's `limits`).
    const int calmed = CalmFace(spots, 4, 1000.0f, 140.0f, 2.5f, 1.75f);
    Check("face: the spots on his head kept, at the game's own amount",
          calmed == 2 && Near(spots[1].amount, 1.0f) && Near(spots[3].amount, 1.0f) &&
              Near(spots[1].limit, 0.6f / 1.75f));
    Check("face: the rest as they were", Near(spots[0].amount, 2.5f) && Near(spots[2].amount, 2.5f) &&
                                             Near(spots[0].limit, 0.6f));
    Check("face: every spot the same size", spots[1].radius == 2.0f && spots[0].radius == 2.0f);
    // After blood.txt's x2.5 (amount) and its limit rule, the face spot is the game's own.
    Check("face: blood.txt then gives the plain amount back",
          Near(spots[1].amount * 2.5f, 2.5f / 2.5f * 2.5f) &&
              Near(spots[1].limit * (0.5f * 2.5f + 0.5f), 0.6f));
    Spot all[2];
    all[0].at[2] = 170.0f;
    all[1].at[2] = 180.0f;
    all[0].amount = all[1].amount = 1.0f;
    Check("face: 0 changes none", CalmFace(all, 2, 0.0f, 0.0f, 2.5f, 1.0f) == 0 && all[0].amount == 1.0f);
    Check("face: no feet changes none", CalmFace(all, 2, std::nanf(""), 140.0f, 2.5f, 1.0f) == 0);
    Check("face: no factor changes none", CalmFace(all, 2, 0.0f, 140.0f, 0.0f, 1.0f) == 0 &&
                                              CalmFace(all, 2, 0.0f, 140.0f, NAN, 1.0f) == 0);
    // Bout 231: blood.txt leaves the limits of others at the game's own (`limits` 1): the face's
    // spots keep their limit, only the amount comes back; a bad scale is taken as 1.
    all[0].limit = all[1].limit = 0.4f;
    all[0].amount = all[1].amount = 2.5f;
    Check("face: the game's own limits (bout 231): the limit kept",
          CalmFace(all, 2, 0.0f, 140.0f, 2.5f, 1.0f) == 2 && Near(all[0].limit, 0.4f) &&
              Near(all[0].amount, 1.0f));
    all[0].limit = 0.4f;
    Check("face: a bad limit scale is 1", CalmFace(all, 1, 0.0f, 140.0f, 2.5f, NAN) == 1 &&
                                              Near(all[0].limit, 0.4f));
    char text[1200];
    Check("face: described", Describe(Config{}, text, sizeof(text)) > 0 &&
                                 std::strstr(text, "140 cm") != nullptr &&
                                 std::strstr(text, "katana") != nullptr);
}

// Bout 229: the katana's own blood from each real hit. Bout 234: spread along the blade, in
// the katana's own frame.
void TestBlade() {
    Check("katana: on by default, 0.6", Config{}.katana && Near(Config{}.katanaAmount, 0.6f));
    Check("katana: the words", !Parse("no_katana").katana &&
                                   Near(Parse("katana_amount 1.5").katanaAmount, 1.5f) &&
                                   Near(Parse("katana_amount 9").katanaAmount, 0.6f));
    // realhit's blade points: Z 5 at the world's 0, Z 85 at 80 cm up (1 cm a Z).
    BladeCut cut;
    cut.blade[2] = kSwordToZ - kSwordFromZ;
    cut.at[0] = 10.0f;
    cut.at[2] = 76.0f;  // met at Z 81: 94% of the blade from the guard (as bout 234's 97%)
    cut.move[0] = 500.0f;
    cut.power = 1.0f;
    Spot s[kMostBladeSpots];
    BladePlan p = PlanBlade(Config{}, cut, s);
    const auto zOf = [](const Spot& o) { return o.at[2] + kSwordFromZ; };
    Check("katana: a cut, 6 spots", p.count == kBladeSpots && kBladeSpots == 6);
    Check("katana: met near the tip", p.share > 0.9f && p.share < 0.97f);
    // Spread: from 20% to 100% of the blade from the guard, never gathered at one place.
    const float lo = BladeZ(0.2f), hi = BladeZ(1.0f);
    bool inside = true, rising = true, apart = true;
    for (int i = 0; i < p.count; ++i) {
        inside = inside && zOf(s[i]) >= lo - 1e-3f && zOf(s[i]) <= hi + 1e-3f &&
                 Near(zOf(s[i]), p.z[i]);
        if (i > 0) {
            rising = rising && p.z[i] > p.z[i - 1];
            apart = apart && p.z[i] - p.z[i - 1] >= 8.0f;  // not a patch: 8 cm or more apart
        }
    }
    Check("katana: spread from 20% to 100% of the blade", inside);
    Check("katana: from the guard toward the tip, 8 cm or more apart", rising && apart);
    const float span = p.z[p.count - 1] - p.z[0];
    Check("katana: over most of the blade (40 cm or more)", span >= 40.0f);
    Check("katana: none at the hilt (all past 30% of the blade)", p.z[0] >= BladeZ(0.3f));
    Check("katana: none gathered at the tip (at most one past 90%)",
          p.z[p.count - 2] < BladeZ(0.9f));
    // Weighted toward the cutting part: the middle of the spots there, more of them past half.
    int past = 0;
    for (int i = 0; i < p.count; ++i) past += p.z[i] >= BladeZ(0.5f);
    Check("katana: weighted toward the cutting part", past >= 4 && p.focus > 0.6f &&
                                                          p.focus < 0.85f);
    Check("katana: on the blade's line", Near(s[0].at[0], 0.0f) && Near(s[2].at[1], 0.0f) &&
                                             s[0].at[3] == 1.0f && s[0].dir[3] == 0.0f);
    Check("katana: its direction the motion", Near(s[1].dir[0], 1.0f));
    float most = 0.0f;
    int bloodiest = -1;
    for (int i = 0; i < p.count; ++i) {
        if (s[i].amount > most) {
            most = s[i].amount;
            bloodiest = i;
        }
    }
    Check("katana: more amount, limit and radius (bout 234)",
          most > 0.6f && most < 0.85f && s[0].amount > 0.4f && Near(s[0].limit, kBladeLimit) &&
              kBladeLimit > 0.3f && Near(s[0].radius, kBladeRadius) && kBladeRadius > 3.0f);
    Check("katana: the bloodiest spot at the cutting part, the least near the guard",
          bloodiest >= 3 && s[0].amount < most && s[0].amount <= s[1].amount);
    // Where it met moves the spots a little, never off the blade.
    BladeCut low = cut;
    low.at[2] = 2.0f;  // at the hilt
    BladePlan pl = PlanBlade(Config{}, low, s);
    Check("katana: met at the hilt: share 0, spots still from 20%",
          Near(pl.share, 0.0f) && pl.z[0] >= lo - 1e-3f && pl.focus < p.focus);
    BladeCut far = cut;
    far.at[2] = 140.0f;
    BladePlan pf = PlanBlade(Config{}, far, s);
    Check("katana: met past the tip: share 1, never past the tip",
          Near(pf.share, 1.0f) && pf.z[pf.count - 1] <= hi + 1e-3f);
    cut.killed = true;
    p = PlanBlade(Config{}, cut, s);
    float killMost = 0.0f;
    for (int i = 0; i < p.count; ++i) killMost = std::fmax(killMost, s[i].amount);
    Check("katana: a kill, more spots and more blood", p.count == kMostBladeSpots &&
                                                           killMost > most * 1.4f &&
                                                           Near(s[0].limit, std::fmin(1.0f, kBladeLimit * 1.5f)));
    Check("katana: a kill, its spots spread too",
          p.z[0] >= lo - 1e-3f && p.z[p.count - 1] <= hi + 1e-3f && p.z[p.count - 1] - p.z[0] >= 40.0f);
    cut.killed = false;
    cut.thrust = true;
    BladePlan pt = PlanBlade(Config{}, cut, s);
    Check("katana: a thrust, a little more toward the tip", pt.count == kBladeSpots &&
                                                               pt.focus > p.focus - 1e-4f);
    cut.thrust = false;
    cut.move[0] = 0.0f;
    cut.at[2] = 50.0f;
    p = PlanBlade(Config{}, cut, s);
    Check("katana: no motion: along the blade", p.count == kBladeSpots && Near(s[0].dir[2], 1.0f));
    Check("katana: none with no_katana", PlanBlade(Parse("no_katana"), cut, s).count == 0);
    Check("katana: none with amount 0", PlanBlade(Parse("katana_amount 0"), cut, s).count == 0);
    BladeCut none;
    Check("katana: none without the blade", PlanBlade(Config{}, none, s).count == 0);
    none.blade[2] = 80.0f;
    none.at[0] = NAN;
    p = PlanBlade(Config{}, none, s);
    Check("katana: the place not known: spread all the same",
          p.count == kBladeSpots && std::isnan(p.share) && Near(p.focus, kBladeFocus));
    Check("katana: Spread's ends", [] {
        float z[2];
        Spread(1, 0.7f, z);
        return z[0] > 0.6f && z[0] < 0.7f;
    }());
}

// Bout 234: the katana's own frame (a spot on the entity's root, joint -1).
void TestFrame() {
    // The entity's root: the sword's frame turned (X -> Y, Y -> -X), at (100, 200, 300).
    float root[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 300, 1};
    float w[3], l[3];
    const float local[3] = {2.0f, 3.0f, 40.0f};
    ToWorld(root, local, w);
    Check("frame: to the world", Near(w[0], 97.0f) && Near(w[1], 202.0f) && Near(w[2], 340.0f));
    Check("frame: and back", ToLocal(root, w, l) && Near(l[0], 2.0f) && Near(l[1], 3.0f) &&
                                 Near(l[2], 40.0f));
    // Realhit's blade points where the sword's frame puts them: the sword's own frame.
    float first[3], last[3];
    const float f0[3] = {0.0f, 0.5f, kSwordFromZ}, f1[3] = {0.0f, -1.0f, kSwordToZ};
    ToWorld(root, f0, first);
    ToWorld(root, f1, last);
    BladeLocal b = LocateBlade(root, first, last);
    float at[3];
    Check("frame: the sword's own", b.kind == FrameKind::Sword && b.off < 2.0f &&
                                        LocalAt(b, 50.0f, at) && Near(at[2], 50.0f) &&
                                        Near(at[0], 0.0f) && Near(at[1], 0.0f));
    // A frame whose blade runs along its X from 10 cm: measured.
    float other[16] = {0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 0, 1};
    const float g0[3] = {kSwordFromZ + 10.0f, 0.0f, 0.0f}, g1[3] = {kSwordToZ + 10.0f, 0.0f, 0.0f};
    // A point at local (x, 0, 0) of `other` is world x * (0, 0, 1): the blade up its Z.
    ToWorld(other, g0, first);
    ToWorld(other, g1, last);
    b = LocateBlade(other, first, last);
    float axis[3];
    LocalAxis(b, axis);
    Check("frame: another frame, measured", b.kind == FrameKind::Measured &&
                                                LocalAt(b, 45.0f, at) && Near(at[0], 55.0f) &&
                                                Near(axis[0], 1.0f));
    // The blade's points too far apart for a katana (a stale or wrong root): world places.
    const float h0[3] = {0.0f, 0.0f, 0.0f}, h1[3] = {0.0f, 0.0f, 300.0f};
    b = LocateBlade(root, h0, h1);
    Check("frame: not a katana's length: none", b.kind == FrameKind::None && !LocalAt(b, 30.0f, at));
    const float flat[16] = {};
    Check("frame: a root that cannot be inverted: none",
          LocateBlade(flat, first, last).kind == FrameKind::None);
}

// Bout 234: the wipe's strips take blood off, the level never below 0.
void TestWipeStrip() {
    Strip st = WipeStrip(1.0f, 0.9f);
    Check("strip: a fast strip, a negative amount", Near(st.amount, -kStripAmount) &&
                                                        st.amount < 0.0f);
    Check("strip: lowers the level by its share", Near(st.floor, -kStripLevel));
    st = WipeStrip(0.25f, 0.9f);
    Check("strip: a slow one less", Near(st.amount, -0.25f * kStripAmount) &&
                                        Near(st.floor, -0.25f * kStripLevel));
    st = WipeStrip(1.0f, 0.05f);
    Check("strip: never below 0", Near(st.floor, -0.05f));
    st = WipeStrip(1.0f, NAN);
    Check("strip: the level not known: the spot only", st.floor == 0.0f && st.amount < 0.0f);
    st = WipeStrip(5.0f, -0.3f);
    Check("strip: strength at most 1, a level below 0 kept", Near(st.amount, -kStripAmount) &&
                                                                st.floor == 0.0f);
    Check("strip: about a palm wide", kStripRadius >= 5.0f && kStripRadius <= 10.0f);
}

void TestSpots() {
    Config c;
    Spot s[kMostSpots];
    // Straight (no_wrap): the middle spot on the point, the rest along y, evenly.
    c.wrap = false;
    Cut cut = Chest();
    Plan p = PlanSpots(c, cut, s);
    Check("5 spots", p.count == 5 && !p.single);
    Check("the middle spot on the hit point", Distance(s[2].at, cut.at) < 1.0e-3f);
    Check("the cut runs across him (y), not into him", Near(std::fabs(p.along[1]), 1.0f) &&
                                                           Near(p.along[0], 0.0f) &&
                                                           Near(p.along[2], 0.0f));
    const float reach = (1.0f - kPowerShort) / (kPowerLong - kPowerShort);
    const float length = 8.0f + 18.0f * reach;
    const float width = c.radius * (0.8f + 0.5f * reach);  // bout 231: the radius by power
    Check("power 1: the length between the shortest and the longest", Near(p.length, length));
    Check("first to last is the length", Near(Distance(s[0].at, s[4].at), length));
    Check("evenly spaced", Near(Distance(s[0].at, s[1].at), length / 4.0f) &&
                               Near(Distance(s[3].at, s[4].at), length / 4.0f));
    Check("symmetric about the point", Near(Distance(s[0].at, cut.at), Distance(s[4].at, cut.at)));
    Check("each spot's direction is the cut's", Near(s[0].dir[1], p.along[1]) && s[0].dir[3] == 0.0f &&
                                                    s[0].at[3] == 1.0f);
    Check("the radius by power (no blood.txt factor)", Near(s[0].radius, width) &&
                                                          Near(s[0].drawn, width) &&
                                                          Near(p.radius, width));
    // The blade's motion has a part into him: the cut stays where the swept plane meets his skin.
    cut.move[0] = -1500.0f;
    p = PlanSpots(c, cut, s);
    float swept[3];
    Cross3(cut.blade, cut.move, swept);
    const float sl = Len3(swept);
    Check("the cut lies in the blade's swept plane", Near(Dot3(p.along, swept) / sl, 0.0f));
    Check("the cut lies on his skin (no part outward)", Near(p.along[0], 0.0f));
    Check("the cut goes with the blade's motion", Dot3(p.along, cut.move) > 0.0f);
    // Without his axis: the motion without its part along the blade.
    cut.axisKnown = false;
    p = PlanSpots(c, cut, s);
    Check("no axis: the cut square to the blade", Near(Dot3(p.along, cut.blade) / Len3(cut.blade), 0.0f));
    cut = Chest();
    // The blade sweeping flat along his skin: the motion along the skin.
    cut.blade[0] = 0.0f;
    cut.blade[1] = 0.0f;
    cut.blade[2] = 80.0f;
    cut.move[0] = 500.0f;
    p = PlanSpots(c, cut, s);
    Check("flat along his skin: across him", p.count == 5 && Near(p.along[0], 0.0f) && p.along[1] > 0.9f);
    cut = Chest();
    // Power: soft, hard, heavy; a killing cut is longer and bloodier.
    cut.power = 0.4f;
    p = PlanSpots(c, cut, s);
    Check("a soft cut: the shortest", Near(p.length, 8.0f));
    Check("a soft cut: the narrowest (x0.8)", Near(s[0].drawn, c.radius * 0.8f));
    const float softAmount = s[0].amount;
    const float softWidth = s[0].drawn;
    cut.power = 1.5f;
    p = PlanSpots(c, cut, s);
    Check("a hard cut: the longest", Near(p.length, 26.0f));
    Check("a harder cut is bloodier", s[0].amount > softAmount);
    Check("a harder cut is wider (x1.3)", s[0].drawn > softWidth && Near(s[0].drawn, c.radius * 1.3f));
    cut.power = 2.0f;
    Check("a heavy swing: no longer than the longest", Near(PlanSpots(c, cut, s).length, 26.0f));
    const float hardAmount = s[0].amount;
    cut.killed = true;
    p = PlanSpots(c, cut, s);
    Check("a killing cut: x1.25 longer (kill 1.5)", Near(p.length, 32.5f));
    Check("a killing cut: wider (x1.2)", Near(s[0].drawn, c.radius * 1.3f * kKillRadius));
    Check("a killing cut: x1.5 the amount", Near(s[0].amount, hardAmount * 1.5f));
    // Bout 240: the spot's limit is `mark` (1), the body's level cap `limit` x kill (0.6).
    Check("a killing cut: the wound's limit is mark (1)", Near(s[0].limit, 1.0f));
    Check("a killing cut: his level held at limit x1.5 (0.6)", Near(p.levelCap, 0.6f));
    // Bout 231: not only a killing cut: every cut that lands gets a gash, a soft one too.
    cut.killed = false;
    cut.power = 0.4f;
    Check("a soft cut that does not kill: a gash of 5 spots", PlanSpots(c, cut, s).count == 5);
    cut.killed = true;
    Check("the level cap never above 1", Near(PlanSpots(Parse("limit 0.9"), cut, s).levelCap, 1.0f));
    Check("mark 0.6: the wound's limit 0.6", PlanSpots(Parse("mark 0.6"), cut, s).count == 5 &&
                                                 Near(s[0].limit, 0.6f));
    cut = Chest();
    // Bent around him: every spot at the point's distance from his axis.
    c.wrap = true;
    p = PlanSpots(c, cut, s);
    Check("bent around him", p.wrapped);
    bool onSkin = true;
    for (int i = 0; i < p.count; ++i) {
        onSkin = onSkin && Near(std::sqrt(s[i].at[0] * s[i].at[0] + s[i].at[1] * s[i].at[1]), 15.0f);
    }
    Check("every spot 15 cm from his axis", onSkin);
    Check("the ends bend back (x less than the point's)", s[0].at[0] < 15.0f && s[4].at[0] < 15.0f);
    Check("bent: still the middle on the point", Distance(s[2].at, cut.at) < 1.0e-3f);
    // A downward diagonal: the cut keeps its vertical part, without the part into him.
    cut.move[0] = -800.0f;
    cut.move[1] = 2000.0f;
    cut.move[2] = -2000.0f;
    cut.blade[0] = -60.0f;
    cut.blade[1] = 0.0f;
    cut.blade[2] = 40.0f;
    p = PlanSpots(c, cut, s);
    Check("a diagonal: no part into him (x)", Near(p.along[0], 0.0f));
    Check("a diagonal: down and across", p.along[2] < -0.1f && p.along[1] > 0.1f);
    cut = Chest();
    // An arm held out (60 cm from his axis): a straight line.
    cut.at[0] = 60.0f;
    p = PlanSpots(c, cut, s);
    Check("a limb held out: not bent", !p.wrapped && p.count == 5);
    // No axis: straight.
    cut = Chest();
    cut.axisKnown = false;
    Check("no axis: not bent", !PlanSpots(c, cut, s).wrapped);
    // A thrust: one deep spot on the point, along the blade.
    cut = Chest();
    cut.thrust = true;
    p = PlanSpots(c, cut, s);
    Check("a thrust: one spot", p.count == 1 && p.single);
    Check("a thrust: on the point", Distance(s[0].at, cut.at) < 1.0e-3f);
    Check("a thrust: deeper (larger, bloodier)", Near(s[0].radius, width * kThrustRadius));
    Check("a thrust: its direction along the blade", s[0].dir[0] < -0.9f);
    // The blade going in along itself: one spot.
    cut = Chest();
    cut.move[0] = -2000.0f;
    cut.move[1] = 500.0f;
    cut.move[2] = 0.0f;
    cut.blade[0] = -80.0f;
    cut.blade[1] = 20.0f;
    p = PlanSpots(c, cut, s);
    Check("along itself: one spot", p.count == 1 && p.single);
    // No motion: one spot, its direction 0.
    cut = Chest();
    cut.move[0] = cut.move[1] = cut.move[2] = 0.0f;
    p = PlanSpots(c, cut, s);
    Check("no motion: one spot", p.count == 1 && s[0].dir[0] == 0.0f && s[0].dir[1] == 0.0f);
    // spots 1, spots 9.
    cut = Chest();
    Check("spots 1: one", PlanSpots(Parse("spots 1"), cut, s).count == 1);
    Check("spots 9: nine", PlanSpots(Parse("spots 9"), cut, s).count == 9);
    // blood.txt's radius factor: the radius sent is divided by it, drawn as asked.
    cut.radiusFactor = std::sqrt(2.5f);
    PlanSpots(c, cut, s);
    Check("blood.txt x1.58: the radius sent / 1.58", Near(s[0].radius * std::sqrt(2.5f), width) &&
                                                         Near(s[0].drawn, width));
    cut.radiusFactor = 0.0f;
    PlanSpots(c, cut, s);
    Check("a factor of 0 (blood.txt leaves it): as asked", Near(s[0].radius, width));
    // Not a number anywhere: no NaN spots.
    cut = Chest();
    cut.move[1] = NAN;
    p = PlanSpots(c, cut, s);
    cut = Chest();
    cut.at[2] = NAN;
    Check("a NaN place: no spots", PlanSpots(c, cut, s).count == 0);
    cut = Chest();
    cut.move[1] = NAN;
    p = PlanSpots(c, cut, s);
    Check("a NaN motion: one spot on the point", p.count == 1 && std::isfinite(s[0].dir[0]) &&
                                                     Distance(s[0].at, cut.at) < 1.0e-3f);
}

// --- 3. Who ---------------------------------------------------------------------------------------

void TestJudge() {
    const Config c;
    Victim v;
    v.bloodOption = 1;
    Check("an enemy: a gash", Judge(c, v) == Why::Gash);
    Victim w = v;
    w.jin = true;
    Check("Jin: none", Judge(c, w) == Why::Jin);
    w = v;
    w.ally = true;
    Check("an ally: none", Judge(c, w) == Why::Ally);
    w = v;
    w.horse = true;
    Check("a horse: none", Judge(c, w) == Why::Horse);
    w = v;
    w.bloodOption = 0;
    Check("the Blood option off: none", Judge(c, w) == Why::BloodOff);
    w.bloodOption = -1;
    Check("the Blood option not known: none", Judge(c, w) == Why::BloodUnknown);
    w = v;
    w.codeFound = false;
    Check("the code not found: none", Judge(c, w) == Why::CodeMissing);
    w = v;
    w.faulted = true;
    Check("faulted: none", Judge(c, w) == Why::Faulted);
    w = v;
    w.bleeds = false;
    Check("a model without blood: none", Judge(c, w) == Why::NoBlood);
    w = v;
    w.model = false;
    Check("no model: none", Judge(c, w) == Why::NoModel);
    w = v;
    w.power = 0.4f;
    Check("power under `power`: none", Judge(Parse("power 0.5"), w) == Why::Weak);
    Check("off: none", Judge(Parse("off"), v) == Why::Off);
    Check("every reason has a text", std::strcmp(WhyText(Why::NoBlood), "?") != 0);
}

// Bout 231: the katana's blood on every landed hit, whoever it met: not held back by the gash's
// own reasons (a horse, an ally, a model without blood, a soft cut), only by its own.
void TestJudgeBlade() {
    const Config c;
    Victim v;
    v.bloodOption = 1;
    Check("katana blood: an enemy", JudgeBlade(c, v) == Why::Gash);
    Victim w = v;
    w.horse = true;  // a bear was taken for one until bout 231
    Check("katana blood: a horse (or a bear) too", JudgeBlade(c, w) == Why::Gash);
    w = v;
    w.bleeds = false;
    Check("katana blood: a body that takes none, still", JudgeBlade(c, w) == Why::Gash);
    w = v;
    w.model = false;
    Check("katana blood: his model not read, still", JudgeBlade(c, w) == Why::Gash);
    w = v;
    w.power = 0.1f;
    Check("katana blood: a soft hit, still", JudgeBlade(Parse("power 0.5"), w) == Why::Gash);
    w = v;
    w.ally = true;
    Check("katana blood: an ally, still", JudgeBlade(c, w) == Why::Gash);
    w = v;
    w.jin = true;
    Check("katana blood: not Jin", JudgeBlade(c, w) == Why::Jin);
    w = v;
    w.bloodOption = 0;
    Check("katana blood: not with the Blood option off", JudgeBlade(c, w) == Why::BloodOff);
    w.bloodOption = -1;
    Check("katana blood: not with the option not known", JudgeBlade(c, w) == Why::BloodUnknown);
    w = v;
    w.faulted = true;
    Check("katana blood: not after a fault", JudgeBlade(c, w) == Why::Faulted);
    w = v;
    w.codeFound = false;
    Check("katana blood: not without the code", JudgeBlade(c, w) == Why::CodeMissing);
    Check("katana blood: not with no_katana", JudgeBlade(Parse("no_katana"), v) == Why::Off);
    Check("katana blood: not with gash.txt off", JudgeBlade(Parse("off"), v) == Why::Off);
    // And the hit that does not kill bloodies it as a kill does, a little less.
    BladeCut cut;
    cut.blade[2] = 100.0f;
    cut.at[2] = 60.0f;
    cut.move[0] = 500.0f;
    cut.power = 0.5f;
    Spot s[kMostBladeSpots];
    const BladePlan p = PlanBlade(c, cut, s);
    Check("katana blood: a soft hit that does not kill: spots", p.count == kBladeSpots &&
                                                                    s[0].amount > 0.0f);
}

// --- 4. Finding the code in a made-up image ----------------------------------------------------------

struct Image {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x4000, 0xCC);
    const uint8_t* At(uint32_t rva, size_t size) const {
        return rva + size <= bytes.size() ? bytes.data() + rva : nullptr;
    }
    void Put(uint32_t rva, const char* pattern) {
        tsv::sigs::Pattern p;
        tsv::sigs::Parse(pattern, p);
        for (size_t i = 0; i < p.bytes.size(); ++i) bytes[rva + i] = p.keep[i] ? p.bytes[i] : 0x00;
    }
    void Call(uint32_t from, uint32_t to) {
        bytes[from] = 0xE8;
        const int32_t rel = static_cast<int32_t>(to) - static_cast<int32_t>(from + 5);
        std::memcpy(&bytes[from + 1], &rel, 4);
    }
};

constexpr uint32_t kW = 0x100, kH = 0x800, kR = 0x1000, kL = 0x2000;

Image Made() {
    Image m;
    m.Put(kW, kWorker.pattern);
    m.Put(kW + kWorkerStoresAt, kWorkerStores);
    m.Put(kW + kWorkerCallAt, kWorkerCall);
    m.Call(kW + kWorkerCallAt + kWorkerCallFrom, kH);
    m.Put(kH, kHub.pattern);
    m.Call(kH + kHubCallAt, kR);
    m.Put(kR, kRequest.pattern);
    m.Put(kR + kRequestSpotAt, kRequestSpot);
    m.Call(kR + kRequestSpotAt, kL);
    m.Put(kL, kLookup);
    return m;
}

Found LocateIn(const Image& m) {
    const auto fetch = [&](uint32_t rva, size_t size) { return m.At(rva, size); };
    const auto find = [&](const char* pattern) -> uint32_t {
        tsv::sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(m.bytes.data(), m.bytes.size(), p, where, 2)
                             : 0;
        return n == 1 ? static_cast<uint32_t>(where[0]) : 0u;
    };
    return Locate(fetch, find);
}

void TestLocate() {
    Image m = Made();
    Found f = LocateIn(m);
    Check("moved: the worker by its signature", f.worker == kW);
    Check("moved: the hub through the worker's call", f.hub == kH);
    Check("moved: the request through the hub's call", f.request == kR);
    Check("moved: the record's layout", f.record && f.ok());
    m = Made();
    m.bytes[kH + 0x11] = 0xF0;  // the model no longer at +0x2E8
    f = LocateIn(m);
    Check("a hub reading another field: nothing", !f.ok() && !f.worker);
    m = Made();
    m.bytes[kR + 0x3D] = 0x08;  // another blood flag
    Check("a request with another flag: nothing", !LocateIn(m).ok());
    m = Made();
    m.bytes[kW + kWorkerStoresAt + 11] = 0x48;  // the radius stored elsewhere
    Check("the worker's stores changed: nothing", !LocateIn(m).ok());
    m = Made();
    m.bytes[kR + kRequestSpotAt + 12] = 0x08;  // the spots at +0x800
    f = LocateIn(m);
    Check("the record's layout changed: gashes, no probe reads", f.ok() && !f.record);
    Check("the clean (SET_BLOOD_LEVEL's worker) not in the made-up image: 0", f.setLevel == 0);
    m = Made();
    m.Put(0x3800, kSetLevel.pattern);
    f = LocateIn(m);
    Check("moved: the clean by its signature, the rest as before", f.setLevel == 0x3800 && f.ok());
    m = Made();
    m.Put(0x3000, kWorker.pattern);  // two workers: not sure which
    Check("two matches: nothing", !LocateIn(m).ok());
}

// --- 5. The game's exe ---------------------------------------------------------------------------

struct Exe {
    std::vector<uint8_t> file;
    struct Section {
        char name[9];
        uint32_t rva, size, raw, rawSize;
    };
    std::vector<Section> sections;
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const Section& s : sections) {
            const uint32_t n = s.size < s.rawSize ? s.size : s.rawSize;
            if (rva >= s.rva && rva + size <= s.rva + n) return file.data() + s.raw + (rva - s.rva);
        }
        return nullptr;
    }
    const Section* Text() const {
        for (const Section& s : sections) {
            if (std::strcmp(s.name, ".text") == 0) return &s;
        }
        return nullptr;
    }
};

bool Load(const std::string& path, Exe& e) {
    std::ifstream f(path, std::ios::binary);
    e.file.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &e.file[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &e.file[o], 4); return v; };
    if (e.file.size() < 0x400 || e.file[0] != 'M' || e.file[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > e.file.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > e.file.size()) return false;
        Exe::Section sec{};
        std::memcpy(sec.name, &e.file[s], 8);
        sec.size = u32(s + 8);
        sec.rva = u32(s + 12);
        sec.rawSize = u32(s + 16);
        sec.raw = u32(s + 20);
        e.sections.push_back(sec);
    }
    return true;
}

float FloatAt(const Exe& exe, uint32_t rva) {
    float v = NAN;
    if (const uint8_t* b = exe.At(rva, 4)) std::memcpy(&v, b, 4);
    return v;
}

void TestGame(const std::string& path) {
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    const Exe::Section* text = exe.Text();
    Check("the exe has a .text section", text != nullptr);
    if (!text) return;
    const bool pinned = exe.file.size() == tsv::modswitch::kPinnedSize;
    const uint8_t* textData = exe.At(text->rva, 1);
    const size_t textSize = text->size < text->rawSize ? text->size : text->rawSize;
    const auto fetch = [&](uint32_t rva, size_t size) { return exe.At(rva, size); };
    const auto count = [&](const char* pattern, uint32_t* first) -> size_t {
        tsv::sigs::Pattern p;
        size_t where[4] = {};
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(textData, textSize, p, where, 4)
                             : 0;
        if (first) *first = n ? text->rva + static_cast<uint32_t>(where[0]) : 0;
        return n;
    };
    const auto find = [&](const char* pattern) -> uint32_t {
        uint32_t at = 0;
        return count(pattern, &at) == 1 ? at : 0u;
    };
    const Found f = Locate(fetch, find);
    std::printf("game exe (%s build): the worker +0x%X, the hub +0x%X, the request +0x%X, the "
                "record's layout %s\n",
                pinned ? "the pinned" : "another", f.worker, f.hub, f.request,
                f.record ? "as expected" : "NOT as expected");
    if (!pinned) return;
    Check("pinned: the worker +0x586B80", f.worker == kWorker.rva);
    Check("pinned: the hub +0x5874D0", f.hub == kHub.rva);
    Check("pinned: the request +0x9D6B30", f.request == kRequest.rva);
    Check("pinned: the record's layout", f.record);
    Check("pinned: the worker's pattern once", count(kWorker.pattern, nullptr) == 1);
    Check("pinned: the hub's pattern once", count(kHub.pattern, nullptr) == 1);
    Check("pinned: the request's pattern once", count(kRequest.pattern, nullptr) == 1);
    Check("pinned: the lookup's pattern once", count(kLookup, nullptr) == 1);
    // Bout 234: the clean, SET_BLOOD_LEVEL's worker, and what the strips and the joint spots
    // rely on.
    Check("pinned: the clean +0x9DABF0", f.setLevel == kSetLevel.rva);
    Check("pinned: the clean's pattern once", count(kSetLevel.pattern, nullptr) == 1);
    const auto at = [&](uint32_t rva, const char* pattern) {
        const size_t n = tsv::dismember::PatternSize(pattern);
        return n && tsv::dismember::Matches(exe.At(rva, n), pattern);
    };
    Check("pinned: the clean stores the set level, drops the waiting spots, then the level",
          at(0x9DAC86, "F3 0F 11 B0 10 07 00 00 C7 80 00 07 00 00 00 00 00 00 F3 0F 5D 35 ?? ?? ?? "
                       "?? F3 0F 11 B0 14 07 00 00"));
    // Bout 240: the level is clamped to max(limits), never lowered; the spot keeps them
    // (limit1 - limit2 at +0x60, limit2 at +0x64) for the renderer: a spot's limit caps it.
    Check("pinned: the level at most max(limits)", at(0x9D6DC2, "41 0F 28 D0 F3 41 0F 5F D1"));
    Check("pinned: then max(level + floor), min(limits), max(the old level)",
          at(0x9D6E0C, "F3 0F 5F C3 F3 0F 5D C2 F3 0F 5F C1"));
    Check("pinned: the spot keeps its limits at +0x60 and +0x64",
          at(0x9D6EB5, "F3 47 0F 11 4C 11 60 F3 47 0F 11 44 11 64"));
    Check("pinned: a negative amount lowers the level by its floor",
          at(0x9D6E22, "F3 0F 10 43 68 F3 41 0F 5D C2 F3 0F 58 80 14 07 00 00"));
    Check("pinned: a spot on a joint: the entity [model +0x68] with no actor, [+0xE2] & 8 leaves it out",
          at(0x9D96B2, "48 8B 4B E8 48 85 C9 75 04 49 8B 4F 68 F6 81 E2 00 00 00 08"));
    Check("pinned: and its joint's matrix from [entity +0x278]",
          at(0x9D96EB, "48 C1 E0 06 48 03 81 78 02 00 00"));
    Check("pinned: the renderer sends the set level and clears it (-1)",
          at(0x9D99D9, "41 8B 8E 10 07 00 00 89 4B 10 48 8D 4C 24 30 41 C7 86 00 07 00 00 00 00 00 "
                       "00 41 C7 86 10 07 00 00 00 00 80 BF"));
    // ADD_BLOOD_AT_FIXED_POS's thunk calls the worker, with its defaults: the limit 1.0 (when
    // not given) and the floor -1/255.
    const uint8_t* call = exe.At(kNativeThunk + kNativeCallAt, 5);
    Check("pinned: the native's thunk calls the worker",
          call && call[0] == 0xE8 &&
              tsv::dismember::Target(kNativeThunk + kNativeCallAt, call, 1, 5) == kWorker.rva);
    const uint8_t* limit = exe.At(kNativeThunk + 0xD, 8);  // movss xmm1, [rip+X]
    Check("pinned: the thunk's default limit is 1",
          limit && limit[0] == 0xF3 && FloatAt(exe, tsv::dismember::Target(kNativeThunk + 0xD, limit, 4, 8)) == 1.0f);
    const uint8_t* floor = exe.At(kNativeThunk + 0x34, 8);  // movss xmm0, [rip+X]
    Check("pinned: the thunk's floor is -1/255",
          floor && floor[0] == 0xF3 &&
              FloatAt(exe, tsv::dismember::Target(kNativeThunk + 0x34, floor, 4, 8)) == kFloor);
}

}  // namespace

int main(int argc, char** argv) {
    TestFace();
    TestMark();
    TestBlade();
    TestFrame();
    TestWipeStrip();
    TestParse();
    TestSpots();
    TestJudge();
    TestJudgeBlade();
    TestLocate();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("gash_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
