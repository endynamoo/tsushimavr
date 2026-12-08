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
    Check("defaults (bout 231): on, 5 spots of 4 cm, 8 to 26 cm, limit 0.4, no angles, bent",
          d.on && !d.probe && d.spots == 5 && d.radius == 4.0f && d.shortest == 8.0f &&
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
    Check("angle 45, angle2 90", c.angle == 45.0f && c.angle2 == 90.0f);
    Check("length 8 24", c.shortest == 8.0f && c.longest == 24.0f);
    Check("kill 2", c.kill == 2.0f);
    Check("power 0.5", c.power == 0.5f);
    Check("no_wrap", !c.wrap);
    Check("spots out of range: the default", Parse("spots 12").spots == 5 && Parse("spots 0").spots == 5);
    Check("radius out of range: the default", Parse("radius 100").radius == 4.0f);
    Check("limit above 1: the default", Near(Parse("limit 2").limit, 0.4f));
    Check("a negative angle", Parse("angle -270").angle == -270.0f);
    Check("length with one number: the shortest only", Parse("length 10").shortest == 10.0f &&
                                                          Parse("length 10").longest == 26.0f);
    Check("length 30 10: the longest at least the shortest",
          Parse("length 30 10").shortest == 30.0f && Parse("length 30 10").longest == 30.0f);
    Check("a word without its number leaves the default", Parse("radius probe").radius == 4.0f &&
                                                             Parse("radius probe").probe);
    char text[1200];
    Check("describes the defaults", Describe(Config{}, text, sizeof(text)) > 0 &&
                                        std::strstr(text, "5 spot(s)") != nullptr);
    Check("describes off", Describe(Parse("off"), text, sizeof(text)) > 0 &&
                               std::strstr(text, "OFF") != nullptr);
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

// Bout 229: the katana's own blood from each real hit.
void TestBlade() {
    Check("katana: on by default, 0.4", Config{}.katana && Near(Config{}.katanaAmount, 0.4f));
    Check("katana: the words", !Parse("no_katana").katana &&
                                   Near(Parse("katana_amount 1.5").katanaAmount, 1.5f) &&
                                   Near(Parse("katana_amount 9").katanaAmount, 0.4f));
    BladeCut cut;
    cut.hilt[0] = 0.0f;
    cut.blade[2] = 100.0f;  // a blade straight up, 100 cm
    cut.at[0] = 10.0f;
    cut.at[2] = 60.0f;      // met 60 cm up, 10 cm off its line
    cut.move[0] = 500.0f;
    cut.power = 1.0f;
    Spot s[kMostBladeSpots];
    BladePlan p = PlanBlade(Config{}, cut, s);
    // Bout 231: 4 spots on a hit that does not kill (3 before), 6 cm apart around where it met.
    Check("katana: a cut, 4 spots around where it met", p.count == kBladeSpots && kBladeSpots == 4 &&
                                                            Near(p.share, 0.6f) &&
                                                            Near(s[0].at[2], 51.0f) &&
                                                            Near(s[1].at[2], 57.0f) &&
                                                            Near(s[2].at[2], 63.0f) &&
                                                            Near(s[3].at[2], 69.0f));
    Check("katana: on the blade's line", Near(s[0].at[0], 0.0f) && Near(s[2].at[1], 0.0f) &&
                                             s[0].at[3] == 1.0f && s[0].dir[3] == 0.0f);
    Check("katana: its direction the motion", Near(s[1].dir[0], 1.0f));
    Check("katana: amount and limit", s[0].amount > 0.3f && s[0].amount < 0.5f &&
                                          Near(s[0].limit, kBladeLimit) &&
                                          Near(s[0].radius, kBladeRadius));
    cut.killed = true;
    p = PlanBlade(Config{}, cut, s);
    Check("katana: a kill, more and more blood", p.count == kMostBladeSpots &&
                                                     s[0].amount > 0.5f &&
                                                     Near(s[0].limit, kBladeLimit * 1.5f));
    cut.killed = false;
    cut.thrust = true;
    p = PlanBlade(Config{}, cut, s);
    Check("katana: a thrust, toward the tip", p.count == kBladeSpots && Near(s[0].at[2], 60.0f) &&
                                                  Near(s[3].at[2], 78.0f));
    cut.thrust = false;
    cut.at[2] = 2.0f;
    p = PlanBlade(Config{}, cut, s);
    Check("katana: never on the hilt", Near(p.share, kBladeFrom) && s[0].at[2] >= kBladeFrom * 100.0f - 1e-3f);
    cut.at[2] = 140.0f;
    p = PlanBlade(Config{}, cut, s);
    Check("katana: never past the tip", Near(p.share, kBladeTo) && s[3].at[2] <= kBladeTo * 100.0f + 1e-3f);
    cut.move[0] = 0.0f;
    cut.at[2] = 50.0f;
    p = PlanBlade(Config{}, cut, s);
    Check("katana: no motion: along the blade", p.count == kBladeSpots && Near(s[0].dir[2], 1.0f));
    Check("katana: none with no_katana", PlanBlade(Parse("no_katana"), cut, s).count == 0);
    Check("katana: none with amount 0", PlanBlade(Parse("katana_amount 0"), cut, s).count == 0);
    BladeCut none;
    Check("katana: none without the blade", PlanBlade(Config{}, none, s).count == 0);
    none.blade[2] = 100.0f;
    none.at[0] = NAN;
    Check("katana: none without the place", PlanBlade(Config{}, none, s).count == 0);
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
    const float width = 4.0f * (0.8f + 0.5f * reach);  // bout 231: the radius by power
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
    Check("a soft cut: the narrowest (x0.8)", Near(s[0].drawn, 3.2f));
    const float softAmount = s[0].amount;
    const float softWidth = s[0].drawn;
    cut.power = 1.5f;
    p = PlanSpots(c, cut, s);
    Check("a hard cut: the longest", Near(p.length, 26.0f));
    Check("a harder cut is bloodier", s[0].amount > softAmount);
    Check("a harder cut is wider (x1.3)", s[0].drawn > softWidth && Near(s[0].drawn, 5.2f));
    cut.power = 2.0f;
    Check("a heavy swing: no longer than the longest", Near(PlanSpots(c, cut, s).length, 26.0f));
    const float hardAmount = s[0].amount;
    cut.killed = true;
    p = PlanSpots(c, cut, s);
    Check("a killing cut: x1.25 longer (kill 1.5)", Near(p.length, 32.5f));
    Check("a killing cut: wider (x1.2)", Near(s[0].drawn, 5.2f * kKillRadius));
    Check("a killing cut: x1.5 the amount", Near(s[0].amount, hardAmount * 1.5f));
    Check("a killing cut: limit x1.5 (0.6)", Near(s[0].limit, 0.6f));
    // Bout 231: not only a killing cut: every cut that lands gets a gash, a soft one too.
    cut.killed = false;
    cut.power = 0.4f;
    Check("a soft cut that does not kill: a gash of 5 spots", PlanSpots(c, cut, s).count == 5);
    cut.killed = true;
    Check("the limit never above 1", Near(PlanSpots(Parse("limit 0.9"), cut, s).count ? s[0].limit : 0.0f, 1.0f));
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
    TestBlade();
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
