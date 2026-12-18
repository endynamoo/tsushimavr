// Offline checks for more blood (src/game/Blood.h, 2026-12-06):
// 1. blood.txt's words, their ranges, and the factors each knob gets.
// 2. The math at each hook: the amount and its limits by the game's own rule, blood taken
//    off (mud) left alone, the option off (scale 0) left alone, the whole-body radius left alone.
// 3. Finding the sites in a made-up image: at their places, moved (by their signatures, and
//    checked by their calls and leas), and not taken when the getter reads another byte.
// 4. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): every
//    site at its place on the pinned build, the getter reading the Blood option, the manager
//    +0x14ACE68 with its scale 1.0. Skipped without the exe.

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
#include "game/BladeWipe.h"
#include "game/Blood.h"

using namespace tsv::blood;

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

bool Near(float a, float b) {
    return std::fabs(a - b) < 1.0e-4f;
}

// --- 1. blood.txt ------------------------------------------------------------------------------

void TestParse() {
    const Config none;
    Check("defaults: on, Normal, x1.25", none.on && none.mode == Mode::Normal && none.factor == 1.25f &&
                                             kNormal == 1.25f && kDefault == kNormal);
    Factors f = Resolve(none);
    Check("defaults: body, level, particles, blade x1.25", f.body == 1.25f && f.level == 1.25f &&
                                                              f.particles == 1.25f && f.blade == 1.25f &&
                                                              !f.none);
    Check("defaults: a spot's area x1.25", Near(f.size * f.size, 1.25f));
    // Max: the blood up to 2026-12-17, exactly (x2.5).
    const Config max = Parse("max\n");
    Check("max: on, x2.5", max.on && max.mode == Mode::Max && max.factor == 2.5f && kMax == 2.5f);
    f = Resolve(max);
    Check("max: body, level, particles, blade x2.5", f.body == 2.5f && f.level == 2.5f &&
                                                        f.particles == 2.5f && f.blade == 2.5f);
    Check("max: a spot's area x2.5 (its radius by the square root)",
          Near(f.size * f.size, 2.5f));
    f = Resolve(none);
    Check("defaults: the materials' constant unchanged", f.shader == 1.0f);
    Check("an empty file is the defaults", Parse("") == Config{});
    Check("off", !Parse("off").on);
    f = Resolve(Parse("off"));
    Check("off: every factor 1", f.body == 1.0f && f.level == 1.0f && f.size == 1.0f &&
                                     f.particles == 1.0f && f.shader == 1.0f && f.blade == 1.0f);
    Check("blood 4", Parse("blood 4").factor == 4.0f);
    Check("the number alone", Parse("3\n").factor == 3.0f);
    Check("factor, upper case", Parse("FACTOR 1.5").factor == 1.5f);
    Check("blood: at most 10", Parse("blood 50").factor == 10.0f);
    Check("blood: at least 0.1", Parse("blood 0").factor == 0.1f);
    Check("blood without a number: the default", Parse("blood probe").factor == kNormal &&
                                                     Parse("blood probe").probe);
    const Config c = Parse("blood 2; size 1, shader 1.5 particles 0 blade 1 level 3 body 2.2");
    f = Resolve(c);
    Check("each knob", f.body == 2.2f && f.level == 3.0f && f.size == 1.0f &&
                           f.particles == 0.0f && f.shader == 1.5f && f.blade == 1.0f);
    Check("a knob: at most 10", Resolve(Parse("size 99")).size == 10.0f);
    Check("a knob: not below 0", Resolve(Parse("level -2")).level == 0.0f);
    Check("unknown words are skipped", Parse("lots of gore 2").factor == 2.0f);
    char text[1200];
    Check("describe: on", Describe(none, text, sizeof(text)) > 0 && std::strstr(text, "NORMAL x1.25"));
    Check("describe: max", Describe(max, text, sizeof(text)) > 0 && std::strstr(text, "MAX x2.50"));
    Check("describe: off", Describe(Parse("off"), text, sizeof(text)) > 0 &&
                               std::strstr(text, "OFF"));
}

// 2026-12-18: the three levels (Normal, Max, None), read from blood.txt, and the launcher's pick's
// text (WithMode: the level word replaced, every other word kept).
void TestLevels() {
    Check("level: the words", Parse("normal").mode == Mode::Normal && Parse("MAX").mode == Mode::Max &&
                                  Parse("none").mode == Mode::None && Parse("Bloodless\n").mode == Mode::None);
    Check("level: the last word wins", Parse("max none").mode == Mode::None && Parse("none max").mode == Mode::Max);
    Check("level: after blood without a number", Parse("blood none").mode == Mode::None &&
                                                     Parse("blood max").factor == kMax);
    Check("level: a number over the level", Parse("max blood 4").factor == 4.0f && Parse("3 max").factor == 3.0f &&
                                                Resolve(Parse("max 1.5")).body == 1.5f);
    Check("level: in equality", !(Parse("max") == Parse("")) && !(Parse("none") == Parse("")) &&
                                    Parse("normal") == Parse(""));
    const Factors n = Resolve(Parse("none"));
    Check("none: bloodless, every factor 1", n.none && n.body == 1.0f && n.level == 1.0f && n.size == 1.0f &&
                                                 n.particles == 1.0f && n.shader == 1.0f && n.blade == 1.0f &&
                                                 n.katana == 1.0f && n.selfAmount == 1.0f);
    Check("none: with off too", Resolve(Parse("off none")).none && Resolve(Parse("none off")).none);
    Check("none: not Normal, Max or off", !Resolve(Parse("")).none && !Resolve(Parse("max")).none &&
                                              !Resolve(Parse("off")).none);
    char text[1200];
    Check("none: described", Describe(Parse("bloodless"), text, sizeof(text)) > 0 &&
                                 std::strstr(text, "NONE (bloodless)") && std::strstr(text, "dismemberment"));
    Check("none: your own described", DescribeOwn(Parse("none"), text, sizeof(text)) > 0 &&
                                          std::strstr(text, "none (bloodless)"));
    Check("mode of: no file is Normal", ModeOf(false, "none\n") == Mode::Normal &&
                                            ModeOf(true, "") == Mode::Normal && ModeOf(true, "max") == Mode::Max);
    // The launcher's pick: the level word replaced, the rest kept.
    Check("with mode: no file, Normal: none needed", WithMode("", Mode::Normal).empty());
    Check("with mode: Max, None", WithMode("", Mode::Max) == "max\n" && WithMode("", Mode::None) == "none\n");
    Check("with mode: a level replaced", WithMode("max\n", Mode::None) == "none\n" &&
                                             WithMode("none\n", Mode::Normal).empty() &&
                                             WithMode("bloodless\r\n", Mode::Max) == "max\n");
    Check("with mode: other words kept", WithMode("probe max\nkatana 3\n", Mode::None) == "none\nprobe\nkatana 3\n" &&
                                             WithMode("seam 0.5, MAX self_most 0.2", Mode::Normal) ==
                                                 "seam 0.5 self_most 0.2\n");
    for (const Mode m : {Mode::Normal, Mode::Max, Mode::None}) {
        const std::string t = WithMode("katana 3 none\nprobe\n", m);
        const Config c = Parse(t);
        Check("with mode: reads back", c.mode == m && c.katana == 3.0f && c.probe);
    }
}

// --- 2. The math -------------------------------------------------------------------------------

// Bout 227: the head and face keep the game's own blood; the katana gets more.
void TestFaceAndKatana() {
    const Factors d = Resolve(Parse("max"));
    Check("face: 140 cm by default", d.face == kFaceAbove && kFaceAbove == 140.0f);
    Check("face: a place at 150 cm is his face", AtFace(150.0f, d.face) && AtFace(140.0f, d.face));
    Check("face: the chest is not", !AtFace(120.0f, d.face) && !AtFace(-1.0f, d.face));
    Check("face: not a number is not", !AtFace(std::nanf(""), d.face));
    Check("face: 0 turns it off", !AtFace(170.0f, Resolve(Parse("face 0")).face));
    Check("face: set", Resolve(Parse("face 150")).face == 150.0f &&
                           Resolve(Parse("face 999")).face == 300.0f);
    Check("katana: 2 x factor, its spots x factor, within 10 cm",
          d.katana == 5.0f && d.katanaSize == 2.5f && d.katanaNear == 10.0f);
    Check("katana: Normal x2.5, its spots x1.25", Resolve(Parse("")).katana == 2.5f &&
                                                      Resolve(Parse("")).katanaSize == 1.25f);
    const Factors k = Resolve(Parse("blood 2 katana 6 katana_size 3 katana_near 15"));
    Check("katana: set", k.katana == 6.0f && k.katanaSize == 3.0f && k.katanaNear == 15.0f &&
                             k.body == 2.0f);
    Check("katana: follows blood", Resolve(Parse("blood 3")).katana == 6.0f);
    const Factors off = Resolve(Parse("off"));
    Check("off: no face test, no katana", off.face == 0.0f && off.katana == 1.0f &&
                                              off.katanaSize == 1.0f);
    Check("katana: in equality", !(Parse("katana 3") == Parse("katana 4")) &&
                                     !(Parse("face 100") == Parse("")));
    char text[1200];
    Check("describe: the katana and the face",
          Describe(Parse("max"), text, sizeof(text)) > 0 && std::strstr(text, "x5.00") &&
              std::strstr(text, "140 cm"));
    // Bout 234: a body's blood passed on to the katana (the hilt) x0.25 by default.
    Check("katana_hand: x0.25 by default", d.katanaHand == kKatanaHand && kKatanaHand == 0.25f);
    Check("katana_hand: set", Resolve(Parse("katana_hand 1")).katanaHand == 1.0f &&
                                  Resolve(Parse("katana_hand 0")).katanaHand == 0.0f &&
                                  Resolve(Parse("katana_hand 99")).katanaHand == kMost);
    Check("katana_hand: not with blood off", Resolve(Parse("off")).katanaHand == 1.0f);
    Check("katana_hand: in equality", !(Parse("katana_hand 0.5") == Parse("")));
    Check("describe: the hilt", std::strstr(text, "the katana or the tanto (its hilt) x0.25") != nullptr);
    // 2026-12-10 (the owner: "the tanto ... the hilt does [get bloody]"): on the tanto's model a
    // body's request (an actor: Jin's hand's blood) is the hilt's, x`katana_hand` as the katana's,
    // never Jin's own x`body`; its own (no actor, placed) are a blade's; elsewhere neither.
    Check("tanto: the hand's blood on its hilt", BladeRequestKind(true, true, false, true) == BladeRequest::Hand &&
                                                     BladeRequestKind(true, true, false, false) == BladeRequest::Hand);
    Check("tanto: its own blood", BladeRequestKind(true, false, true, true) == BladeRequest::Own);
    Check("tanto: no place, no actor", BladeRequestKind(true, false, true, false) == BladeRequest::None);
    Check("tanto: another model", BladeRequestKind(false, true, false, true) == BladeRequest::None &&
                                      BladeRequestKind(false, false, true, true) == BladeRequest::None);
    float amount = 0.8f, limit = 0.6f, read = 1.0f;
    Check("katana_hand: the amount and the limits x0.25",
          ScaleRequest(0.25f, 0.25f, &amount, &limit, &read) && Near(amount, 0.2f) &&
              Near(read, 0.25f) && Near(limit, 0.6f * (0.5f * 0.25f + 0.5f)));
    amount = -0.5f;
    Check("katana_hand: a request that takes blood off is left alone (the wipe's strips)",
          !ScaleRequest(0.25f, 0.25f, &amount, &limit, &read) && amount == -0.5f);
    Check("strips: their radius left alone", ScaleRadius(7.0f, 1, -1.0f, 2.5f) == 7.0f);
}

// Bout 231: a level is the whole body's (his face's too): raised only on Jin by default.
void TestLevelsOnlyJin() {
    const Factors d = Resolve(Parse("max"));
    Check("levels: Jin's x2.5, others' the game's own", d.level == 2.5f && d.levelOthers == 1.0f);
    Check("levels: Normal, Jin's x1.25, others' the game's own",
          Resolve(Parse("")).level == 1.25f && Resolve(Parse("")).levelOthers == 1.0f);
    Check("levels: others' limits the game's own", d.limits == 1.0f);
    const Factors k = Resolve(Parse("level_others 2 limits 1.5 level 3"));
    Check("levels: the words", k.levelOthers == 2.0f && k.limits == 1.5f && k.level == 3.0f);
    Check("levels: in equality", !(Parse("limits 2") == Parse("")) &&
                                     !(Parse("level_others 2") == Parse("")));
    Check("levels: off is 1", Resolve(Parse("off")).levelOthers == 1.0f &&
                                  Resolve(Parse("off")).limits == 1.0f);
    Check("levels: a knob at most 10", Resolve(Parse("limits 50")).limits == 10.0f);
    // SET_BLOOD_LEVEL's factor by model.
    Check("level: Jin's model x level", LevelFactorFor(0x5000, 0x5000, 2.5f, 1.0f) == 2.5f);
    Check("level: an enemy's model x level_others", LevelFactorFor(0x6000, 0x5000, 2.5f, 1.0f) == 1.0f);
    Check("level: Jin not known: as others", LevelFactorFor(0x5000, 0, 2.5f, 1.0f) == 1.0f);
    Check("level: an enemy's SET_BLOOD_LEVEL kept",
          ScaleLevel(0.4f, 1, LevelFactorFor(0x6000, 0x5000, 2.5f, 1.0f)) == 0.4f);
    // A request on an enemy: the amount x2.5, the limits the game's own.
    float amount = 0.4f, limit = 0.5f, read = 1.0f;
    Check("a request on others: scaled", ScaleRequest(2.5f, 1.0f, &amount, &limit, &read));
    Check("a request on others: the amount x2.5", Near(amount, 1.0f));
    Check("a request on others: the limit kept", Near(limit, 0.5f) && Near(read, 1.0f));
    amount = 0.4f, limit = 0.5f, read = 1.0f;
    Check("a request: limits x2 alone", ScaleRequest(1.0f, 2.0f, &amount, &limit, &read) &&
                                            Near(amount, 0.4f) && Near(limit, 0.75f));
    amount = 0.4f, limit = 0.5f, read = 1.0f;
    Check("a request: both 1 left alone", !ScaleRequest(1.0f, 1.0f, &amount, &limit, &read));
    Check("a request: a bad limits factor left alone",
          !ScaleRequest(2.5f, NAN, &amount, &limit, &read) && amount == 0.4f);
    // The limits' scale CalmFace takes back.
    Check("limit scale: x2.5 is 1.75, x1 is 1", Near(LimitScale(2.5f), 1.75f) &&
                                                  Near(LimitScale(1.0f), 1.0f) &&
                                                  Near(LimitScale(NAN), 1.0f));
    char text[1400];
    Check("describe: the levels", Describe(Parse(""), text, sizeof(text)) > 0 &&
                                      std::strstr(text, "on Jin") != nullptr &&
                                      std::strstr(text, "x1.00 on others") != nullptr);
}

// Bout 369: the player's own blood (SelfBlood.h): the cap, and the seams on the forearms.
void TestSelf() {
    const Factors d = Resolve(Parse(""));
    Check("self: the defaults (Normal: at most 0.30)", d.selfMost == kSelfMostNormal && kSelfMostNormal == 0.3f &&
                                                           d.selfAmount == d.body && d.selfAmount == 1.25f &&
                                    d.seam == kSeamShare && d.seamReach == kSeamReach &&
                                    d.seamAt == kSeamFromWrist && Parse("").selfTest < 0.0f);
    Check("self: Max at most 0.45, x2.5", Resolve(Parse("max")).selfMost == kSelfMost && kSelfMost == 0.45f &&
                                              Resolve(Parse("max")).selfAmount == 2.5f);
    Check("self: self_most over a level", Parse("max self_most 0.2").selfMost == 0.2f &&
                                              Parse("self_most 0.2 max").selfMost == 0.2f);
    const Config c = Parse("self_most 0.6 self_amount 1.5 seam 0.5 seam_reach 5 seam_at 11 self_test 0.4 blood 3");
    Check("self: the words", c.selfMost == 0.6f && c.selfAmount == 1.5f && c.seam == 0.5f &&
                                 c.seamReach == 5.0f && c.seamAt == 11.0f && c.selfTest == 0.4f &&
                                 c.factor == 3.0f && Resolve(c).body == 3.0f);
    Check("self: the ranges", Parse("self_most 9").selfMost == 1.0f && Parse("seam -1").seam == 0.0f &&
                                  Parse("seam_reach 0").seamReach == 1.0f);
    Check("self: a word without its number", Parse("seam probe").seam == kSeamShare && Parse("seam probe").probe);
    Check("self: in equality", !(Parse("self_most 0.5") == Parse("")) && !(Parse("seam 0.5") == Parse("")) &&
                                   !(Parse("self_amount 1") == Parse("")) && !(Parse("self_test 0") == Parse("")) &&
                                   !(Parse("seam_at 8") == Parse("")) && !(Parse("seam_reach 8") == Parse("")));
    const Factors off = Resolve(Parse("off"));
    Check("self: off is the game's", off.selfMost == 1.0f && off.selfAmount == 1.0f && off.seam == 0.0f);
    // The others' and the blades' factors do not follow the player's words.
    const Factors o = Resolve(Parse("self_most 0.1 self_amount 0 seam 0"));
    Check("self: enemies and blades as they were", o.body == d.body && o.limits == d.limits && o.katana == d.katana &&
                                                       o.katanaHand == d.katanaHand && o.size == d.size);
    char text[1200];
    Check("self: described", DescribeOwn(Parse("self_test 0.4"), text, sizeof(text)) > 0 &&
                                 std::strstr(text, "at most 0.30") && std::strstr(text, "90% off") &&
                                 std::strstr(text, "set to 0.40 now"));
    Check("self: described, off and none", DescribeOwn(Parse("off"), text, sizeof(text)) > 0 &&
                                               std::strstr(text, "the game's") &&
                                               DescribeOwn(Parse("seam 0 self_most 1"), text, sizeof(text)) > 0 &&
                                               std::strstr(text, "no cap") && std::strstr(text, "seam 0"));

    // The cap: limit 1 is final, limit 2 still gets (read / 2 + 1 / 2).
    float l1 = 1.4f, l2 = 0.8f;
    Check("cap: both limits lowered", CapLimits(0.45f, &l1, &l2, 2.5f) && l1 == 0.45f && Near(l2 * 1.75f, 0.45f));
    l1 = 0.3f, l2 = 0.1f;
    Check("cap: lower limits kept", !CapLimits(0.45f, &l1, &l2, 2.5f) && l1 == 0.3f && l2 == 0.1f);
    l1 = 1.4f, l2 = 0.8f;
    Check("cap: 1 is no cap", !CapLimits(1.0f, &l1, &l2, 2.5f) && l1 == 1.4f && l2 == 0.8f);
    l1 = NAN;
    Check("cap: not a number left alone", !CapLimits(0.45f, &l1, &l2, 1.0f));
    Check("cap: SET_BLOOD_LEVEL", CapLevel(0.75f, 0.45f) == 0.45f && CapLevel(0.2f, 0.45f) == 0.2f &&
                                      CapLevel(0.0f, 0.45f) == 0.0f && CapLevel(2.0f, 1.0f) == 1.0f);
    // The game's level rule, as in +0x9D6DBA.
    Check("level after: the first request", Near(LevelAfter(NAN, 2.5f, 0.0f, 1.0f), std::sqrt(2.5f) / 3.0f));
    Check("level after: at its limit", LevelAfter(0.0f, 12.0f, 0.0f, 0.45f) == 0.45f);
    Check("level after: never lower", LevelAfter(0.6f, 12.0f, 0.0f, 0.45f) == 0.6f);
    Check("level after: taken off", LevelAfter(0.6f, -1.0f, 0.0f, 1.0f) == 0.6f);

    // The mask with the cap, however often he is hit: at most half of the pattern.
    float m = 0.0f;
    for (int i = 0; i < 20; ++i) m = MaskAfter(m, 0.0f, 100.0f, 12.0f, 0.0f, 0.45f);
    Check("mask: 20 hits stay at the cap", Near(m, 0.45f) && PatternShare(m) < 0.55f);
    for (int i = 0; i < 20; ++i) m = MaskAfter(m, 0.0f, 100.0f, 12.0f, 0.0f, 1.0f);
    Check("mask: without it, all of the pattern", m == 1.0f && PatternShare(m) == 1.0f);
    Check("mask: the drying still takes it off (its floor)", MaskAfter(0.45f, 0.0f, 400.0f, -0.02f, -1.0f / 255.0f, 1.0f) < 0.45f);

    // The seam's spot: on the skin (3.5 cm from the bone) at `along` cm from the seam.
    for (int side = 0; side < 2; ++side) {
        const SeamSpot s = PlanSeam(side, kSeamShare, kSeamReach, kSeamFromWrist);
        const auto at = [&](float along, float mask) {
            return MaskAfter(mask, std::sqrt(along * along + kSeamSkin * kSeamSkin), s.radius, s.amount, 0.0f, 1.0f);
        };
        Check("seam: 90% off at it", Near(at(0.0f, 0.45f), 0.045f));
        Check("seam: hardly any pattern left there", PatternShare(at(0.0f, 0.45f)) < 0.06f);
        Check("seam: nothing off from its reach on", Near(at(7.0f, 0.45f), 0.45f) && at(9.0f, 0.45f) == 0.45f);
        bool smooth = true;
        for (float x = 0.5f; x <= 7.0f; x += 0.5f) {
            smooth = smooth && at(x, 0.45f) >= at(x - 0.5f, 0.45f) && at(x, 0.45f) - at(x - 0.5f, 0.45f) < 0.06f;
        }
        Check("seam: a smooth rise, no step", smooth);
        // Blood again after it, and the spot again: the same fade, not a wider gap.
        float far = 0.45f, mid = 0.45f;
        for (int i = 0; i < 10; ++i) {
            far = at(6.0f, MaskAfter(far, 0.0f, 100.0f, 2.5f, 0.0f, 0.45f));
            mid = at(0.0f, MaskAfter(mid, 0.0f, 100.0f, 2.5f, 0.0f, 0.45f));
        }
        Check("seam: ten hits later the same fade", Near(far, at(6.0f, 0.45f)) && Near(mid, 0.045f));
        // The joint is 12 cm from the wrist; the bone runs to the hand along +X (left), -X (right).
        Check("seam: its place on the joint", Near(s.alongX, side == 0 ? 2.3f : -2.3f));
    }
    Check("seam: share 0 or a bad side: none", PlanSeam(0, 0.0f, 7.0f, 9.7f).amount == 0.0f &&
                                                   PlanSeam(2, 0.9f, 7.0f, 9.7f).amount == 0.0f &&
                                                   PlanSeam(0, NAN, 7.0f, 9.7f).amount == 0.0f);

    // The rest pose's joints (cm), stretched, and not a forearm.
    const float elbow[3] = {-4.1f, 47.3f, 147.0f}, middle[3] = {-3.0f, 59.25f, 147.1f}, wrist[3] = {-1.9f, 71.2f, 147.1f};
    const float longMiddle[3] = {-2.4f, 62.9f, 147.1f}, longWrist[3] = {-0.8f, 78.5f, 147.1f};
    const float farWrist[3] = {-1.9f, 99.0f, 147.1f};
    Check("forearm: at rest", IsForearm(elbow, middle, wrist));
    Check("forearm: stretched by the reach", IsForearm(elbow, longMiddle, longWrist));
    Check("forearm: not these", !IsForearm(elbow, wrist, middle) && !IsForearm(elbow, elbow, elbow) &&
                                    !IsForearm(elbow, middle, farWrist));

    // When: a still arm at once, a swinging one after it slows or 0.8 s; not without room.
    SeamWait w;
    float at[3] = {};
    Check("wait: nothing landed, nothing sent", !w.Step(1000, at, true) && !w.Step(1020, at, true));
    w.Landed(1030);
    Check("wait: a still arm, at once", w.Step(1040, at, true) && !w.due());
    w.Landed(1050);
    Check("wait: not twice within 150 ms", !w.Step(1060, at, true) && !w.Step(1180, at, true) && w.Step(1200, at, true));
    SeamWait fast;
    fast.Landed(1000);
    bool early = false;
    uint64_t now = 1000;
    for (; now < 1790; now += 16) {
        at[0] += 4.8f;  // 300 cm/s
        early = early || fast.Step(now, at, true);
    }
    Check("wait: a swinging arm waits", !early && fast.speed() > 250.0f);
    at[0] += 4.8f;
    Check("wait: at most 0.8 s", fast.Step(1802, at, true));
    SeamWait full;
    full.Step(1000, at, true);
    full.Landed(1010);
    Check("wait: no room, not sent", !full.Step(1020, at, false) && full.due() && full.Step(1040, at, true));

    Check("level line: a rise, a fall of 0.1, to none", LevelNews(0.0f, 0.45f) && LevelNews(0.45f, 0.34f) &&
                                                            LevelNews(0.05f, 0.0f) && !LevelNews(0.45f, 0.40f) &&
                                                            !LevelNews(0.45f, 0.46f) && !LevelNews(0.0f, NAN));
}

void TestMath() {
    // The game's scale 1 (the option on): amount 0.4, limit 0.5 * (1/2 + 1/2).
    float amount = 0.4f, limit = 0.5f, read = 1.0f;
    Check("a request: scaled", ScaleRequest(2.5f, &amount, &limit, &read));
    Check("a request: the amount x2.5", Near(amount, 1.0f));
    Check("a request: the limit by the game's rule (2.5 / 2 + 1 / 2 = 1.75)", Near(limit, 0.875f));
    Check("a request: the scale read x2.5", Near(read, 2.5f));
    // The game's scale 0 (the option off): nothing.
    amount = 0.0f, limit = 0.0f, read = 0.0f;
    Check("the option off: left alone", !ScaleRequest(2.5f, &amount, &limit, &read) &&
                                            amount == 0.0f && read == 0.0f);
    // Mud taking blood off (a negative amount): nothing.
    amount = -0.8f, limit = 1.0f, read = 1.0f;
    Check("taken off (mud): left alone", !ScaleRequest(2.5f, &amount, &limit, &read) &&
                                             amount == -0.8f && limit == 1.0f && read == 1.0f);
    amount = 0.4f, limit = 0.5f, read = 1.0f;
    Check("x1: left alone", !ScaleRequest(1.0f, &amount, &limit, &read) && amount == 0.4f);
    amount = NAN;
    Check("not a number: left alone", !ScaleRequest(2.5f, &amount, &limit, &read));
    // SET_BLOOD_LEVEL.
    Check("level: mode 1 x2.5", Near(ScaleLevel(0.3f, 1, 2.5f), 0.75f));
    Check("level: mode 0 (mud) alone", ScaleLevel(0.3f, 0, 2.5f) == 0.3f);
    Check("level: 0 (a clean) alone", ScaleLevel(0.0f, 1, 2.5f) == 0.0f);
    // A spot's radius.
    Check("radius: x1.58", Near(ScaleRadius(10.0f, 1, 0.5f, std::sqrt(2.5f)), 10.0f * std::sqrt(2.5f)));
    Check("radius: the whole body alone", ScaleRadius(3.4e38f, 1, 0.5f, 2.0f) == 3.4e38f);
    Check("radius: taken off alone", ScaleRadius(10.0f, 1, -0.5f, 2.0f) == 10.0f);
    Check("radius: mode 0 alone", ScaleRadius(10.0f, 0, 0.5f, 2.0f) == 10.0f);
    // The particles and the materials.
    Check("read: x2.5", ScaleRead(1.0f, 2.5f) == 2.5f);
    Check("read: 0 stays 0 (the option off)", ScaleRead(0.0f, 2.5f) == 0.0f);
    Check("read: x0", ScaleRead(1.0f, 0.0f) == 0.0f);
    // The mod's own katana blood: more of it takes more strokes.
    const float plain = tsv::bladewipe::Removed(200.0f, 0.6f);
    const float more = tsv::bladewipe::Removed(200.0f, 0.6f, 2.5f);
    Check("blade: a fast stroke takes 0.6", Near(plain, 0.6f));
    Check("blade: with x2.5 blood, 0.24", Near(more, 0.24f));
    Check("blade: less than 1 is not fewer strokes",
          tsv::bladewipe::Removed(200.0f, 0.6f, 0.5f) == plain);
}

// --- 3. Finding the sites in a made-up image ----------------------------------------------------

struct Image {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x4000, 0xCC);
    void Put(uint32_t at, const char* pattern) {
        tsv::sigs::Pattern p;
        tsv::sigs::Parse(pattern, p);
        for (size_t i = 0; i < p.bytes.size(); ++i) bytes[at + i] = p.keep[i] ? p.bytes[i] : 0;
    }
    void Rel(uint32_t insn, uint32_t dispAt, uint32_t size, uint32_t target) {
        const int32_t d = static_cast<int32_t>(target) - static_cast<int32_t>(insn + size);
        std::memcpy(&bytes[insn + dispAt], &d, 4);
    }
    const uint8_t* At(uint32_t rva, size_t size) const {
        return rva + size <= bytes.size() ? bytes.data() + rva : nullptr;
    }
};

constexpr uint32_t kOption = 0x3800, kManagerAt = 0x3900;

// The sites at `shift` from a base place, each call and lea aimed right.
Image Made(uint32_t shift, uint32_t option) {
    Image m;
    const uint32_t getter = 0x100 + shift;
    m.Put(getter, kGetter.pattern);
    m.Rel(getter, 2, 7, option);
    const uint32_t amount = 0x200 + shift;
    m.Put(amount, kAmount.pattern);
    for (uint32_t lea : {0u, 0xCu, 0x24u}) m.Rel(amount + lea, 3, 7, kManagerAt);
    for (uint32_t call : {7u, 0x17u, 0x38u}) m.Rel(amount + call, 1, 5, getter);
    m.Put(0x300 + shift, kRadius.pattern);
    m.Put(0x400 + shift, kLevelScale.pattern);
    m.Rel(0x400 + shift, 3, 7, kManagerAt);
    m.Rel(0x400 + shift + 7, 1, 5, getter);
    m.Put(0x480 + shift, kLevel.pattern);
    m.Put(0x500 + shift, kParticles.pattern);
    m.Rel(0x500 + shift + 3, 3, 7, kManagerAt);
    m.Rel(0x500 + shift + 0xF, 1, 5, getter);
    // A second opcode of the same shape, reading something else: not taken.
    m.Put(0x580 + shift, kParticles.pattern);
    m.Rel(0x580 + shift + 3, 3, 7, 0x3A00);
    m.Rel(0x580 + shift + 0xF, 1, 5, 0x3B00);
    m.Put(0x600 + shift, kGpu.pattern);
    m.Rel(0x600 + shift + 8, 1, 5, getter);
    const uint32_t shader = 0x700 + shift, thunk = 0x780 + shift;
    m.Put(shader, kShader.pattern);
    m.Rel(shader + 0x10, 1, 5, thunk);
    m.Put(thunk, kShaderThunk);
    m.Rel(thunk, 3, 7, kManagerAt);
    m.Rel(thunk + 7, 1, 5, getter);
    return m;
}

Found LocateIn(const Image& m, uint32_t option) {
    const auto fetch = [&](uint32_t rva, size_t size) { return m.At(rva, size); };
    const auto findAll = [&](const char* pattern, uint32_t* out, size_t max) -> size_t {
        tsv::sigs::Pattern p;
        size_t where[8] = {};
        if (max > 8) max = 8;
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(m.bytes.data(), 0x3000, p, where, max)
                             : 0;
        for (size_t i = 0; i < n && i < max; ++i) out[i] = static_cast<uint32_t>(where[i]);
        return n > max ? max : n;
    };
    return Locate(fetch, findAll, option);
}

void TestLocate() {
    // Moved: none at its place on the pinned build (those are far outside the image).
    const Image m = Made(0x10, kOption);
    const Found f = LocateIn(m, kOption);
    Check("moved: the getter by its signature", f.getter == 0x110);
    Check("moved: the option", f.option == kOption);
    Check("moved: the manager from the amount site's lea", f.manager == kManagerAt);
    Check("moved: the amount hook", f.amount == 0x210 + kAmount.hook);
    Check("moved: the radius hook", f.radius == 0x310 + kRadius.hook);
    Check("moved: the level hook", f.level == 0x490 + kLevel.hook);
    Check("moved: the particles' hook, not the other opcode", f.particles == 0x510 + kParticles.hook);
    Check("moved: the GPU constant's hook", f.gpu == 0x610 + kGpu.hook);
    Check("moved: the materials' hook, through its thunk", f.shader == 0x710 + kShader.hook);
    // The getter reads another byte than the Blood option: nothing is taken.
    const Found other = LocateIn(m, kOption + 1);
    Check("another byte: no getter, no hooks", !other.getter && !other.amount && !other.radius &&
                                                   !other.level && !other.particles &&
                                                   !other.gpu && !other.shader);
    // No option known: nothing either.
    Check("no option: nothing", !LocateIn(m, 0).getter);
    // A site whose call goes elsewhere is not taken.
    Image bad = Made(0, kOption);
    bad.Rel(0x600 + 8, 1, 5, 0x3C00);
    const Found b = LocateIn(bad, kOption);
    Check("a call elsewhere: that site not taken, the rest are", !b.gpu && b.amount && b.particles);
}

// --- 4. The game's exe ---------------------------------------------------------------------------

struct Exe {
    std::vector<uint8_t> file;
    uint64_t imageBase = 0;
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
    const size_t optional = pe + 24;
    std::memcpy(&e.imageBase, &e.file[optional + 24], 8);
    const size_t first = optional + u16(pe + 20);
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
    const auto findAll = [&](const char* pattern, uint32_t* out, size_t max) -> size_t {
        tsv::sigs::Pattern p;
        size_t where[8] = {};
        if (max > 8) max = 8;
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(textData, textSize, p, where, max)
                             : 0;
        for (size_t i = 0; i < n && i < max; ++i) out[i] = text->rva + static_cast<uint32_t>(where[i]);
        return n > max ? max : n;
    };
    const tsv::dismember::Found options = tsv::dismember::Locate(fetch, [&](const char* pattern) {
        uint32_t at[2] = {};
        return findAll(pattern, at, 2) == 1 ? at[0] : 0u;
    });
    const Found f = Locate(fetch, findAll, options.bloodOption);
    std::printf("game exe (%s build): the option +0x%X, the getter +0x%X, the manager +0x%X; "
                "hooks: amount +0x%X, radius +0x%X, level +0x%X, particles +0x%X, GPU +0x%X, "
                "materials +0x%X\n",
                pinned ? "the pinned" : "another", f.option, f.getter, f.manager, f.amount,
                f.radius, f.level, f.particles, f.gpu, f.shader);
    if (!pinned) return;
    Check("pinned: the Blood option", f.option == tsv::dismember::kBloodOptionByte);
    Check("pinned: the getter", f.getter == kGetter.rva);
    Check("pinned: the manager", f.manager == kManager);
    Check("pinned: the amount hook +0x9D6C2C", f.amount == 0x9D6C2C);
    Check("pinned: the radius hook +0x9D6E5A", f.radius == 0x9D6E5A);
    Check("pinned: the level hook +0x9DAC86", f.level == 0x9DAC86);
    Check("pinned: the particles' hook +0x745A3E", f.particles == 0x745A3E);
    Check("pinned: the GPU constant's hook +0x75087B", f.gpu == 0x75087B);
    Check("pinned: the materials' hook +0xD168C5", f.shader == 0xD168C5);
    Check("pinned: bloodless, the getter's load +0x637579", f.load == 0x637579);
    Check("pinned: bloodless, the materials' show-blood flag +0xD0ECC5", f.showFlag == 0xD0ECC5);
    // The scale in the exe is 1 (nothing writes it; the option's getter gives it or 0).
    const uint8_t* scale = exe.At(kManager, 4);
    float v = 0.0f;
    if (scale) std::memcpy(&v, scale, 4);
    Check("pinned: the scale is 1 in the exe", v == 1.0f);
    // Each pattern alone: the getter's, the amount's, the radius's, the level's and the GPU's
    // are unique; the particles' matches twice (another opcode), the materials' 32 times.
    uint32_t at[8] = {};
    Check("pinned: the getter's pattern once", findAll(kGetter.pattern, at, 8) == 1);
    Check("pinned: the amount's pattern once", findAll(kAmount.pattern, at, 8) == 1);
    Check("pinned: the radius's pattern once", findAll(kRadius.pattern, at, 8) == 1);
    Check("pinned: the level's pattern once", findAll(kLevel.pattern, at, 8) == 1);
    Check("pinned: the GPU's pattern once", findAll(kGpu.pattern, at, 8) == 1);
    Check("pinned: the particles' pattern twice", findAll(kParticles.pattern, at, 8) == 2);
}

}  // namespace

int main(int argc, char** argv) {
    TestLevelsOnlyJin();
    TestFaceAndKatana();
    TestParse();
    TestLevels();
    TestMath();
    TestSelf();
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
    std::printf("blood_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
