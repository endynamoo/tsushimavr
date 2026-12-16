// Offline checks for the tanto's backstab (src/game/Backstab.h): tanto.txt's `backstab` words, the
// back-cone gate, the neck-reach gate, the stroke, the whole Judge, and what it does (the paired
// kill, the killing hit, the heavy backstab and its quiet time).
//
//   build\bin\backstab_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Backstab.h"
#include "game/GameMove.h"
#include "game/Tanto.h"
#include "xr/SwordButtons.h"

using namespace tsv::backstab;
namespace tanto = tsv::tanto;
namespace gamemove = tsv::gamemove;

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

bool Near(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

void TestConfig() {
    tanto::Config c = tanto::Parse(true, "");
    Check("config: on with tanto.txt, the defaults",
          c.backstab.on && c.backstab.cone == kConeDefault && c.backstab.reach == kReachDefault &&
              c.backstab.cut == kCutDefault && c.backstab.heavy == kHeavyDefault);
    c = tanto::Parse(true, "backstab off");
    Check("config: backstab off", !c.backstab.on);
    c = tanto::Parse(true, "backstab off\nbackstab on");
    Check("config: the last word wins", c.backstab.on);
    c = tanto::Parse(true, "backstab cone 45 backstab reach 30\nbackstab cut 600, backstab heavy 0.25");
    Check("config: cone, reach, cut and heavy",
          c.backstab.cone == 45.0f && c.backstab.reach == 30.0f && c.backstab.cut == 600.0f &&
              c.backstab.heavy == 0.25f);
    c = tanto::Parse(true, "backstab cone 5 backstab reach 100 backstab cut 50 backstab heavy 2");
    Check("config: out of range keeps the defaults",
          c.backstab.cone == kConeDefault && c.backstab.reach == kReachDefault &&
              c.backstab.cut == kCutDefault && c.backstab.heavy == kHeavyDefault);
    c = tanto::Parse(true, "backstab cone 180 neck 25");
    Check("config: the backstab words leave the others alone",
          c.backstab.cone == 180.0f && c.neck == 25.0f && c.assassinate);
    c = tanto::Parse(true, "noassassinate");
    Check("config: noassassinate keeps the backstab", !c.assassinate && c.backstab.on);
    c = tanto::Parse(true, "backstab");
    Check("config: a lone word changes nothing", c.backstab.on && c.backstab.cone == kConeDefault);
}

// He stands at the origin facing +X; his back is -X.
void TestBackCone() {
    const float forward[3] = {1, 0, 0};
    const float him[3] = {0, 0, 0};
    const float behind[3] = {-80, 0, 0};
    const float front[3] = {80, 0, 0};
    const float side[3] = {0, 80, 0};
    Check("cone: straight behind is 0", Near(BackAngle(forward, him, behind), 0.0f));
    Check("cone: straight in front is 180", Near(BackAngle(forward, him, front), 180.0f));
    Check("cone: at his side is 90", Near(BackAngle(forward, him, side), 90.0f));
    // Bout 237's question: is the front read the wrong way round? Facing +X, Jin at -X is
    // behind (0), wherever he stands in the world and however long the front is.
    {
        const float fwd[3] = {0.7f, 0.0f, 0.3f};
        const float at[3] = {-57649.0f, -583701.0f, 3921.0f};
        const float jinBehind[3] = {-57649.0f - 90.0f, -583701.0f, 3920.0f};
        const float jinFront[3] = {-57649.0f + 90.0f, -583701.0f, 3920.0f};
        Check("cone: facing +X, Jin at -X is 0 (behind)", Near(BackAngle(fwd, at, jinBehind), 0.0f, 0.05f));
        Check("cone: facing +X, Jin at +X is 180 (in front)",
              Near(BackAngle(fwd, at, jinFront), 180.0f, 0.05f));
        const float fy[3] = {0, -1, 0};
        const float jinNorth[3] = {0, 50, 0};
        Check("cone: facing -Y, Jin at +Y is 0", Near(BackAngle(fy, him, jinNorth), 0.0f));
        float u[2] = {9, 9};
        Check("flat unit: made one long", FlatUnit(3.0f, 4.0f, u) && Near(u[0], 0.6f, 1e-5f) &&
                                             Near(u[1], 0.8f, 1e-5f));
        Check("flat unit: none for nothing", !FlatUnit(0.0f, 0.0f, u) && u[0] == 0.0f && u[1] == 0.0f);
        Check("flat unit: none for NaN", !FlatUnit(NAN, 1.0f, u));
        // The angle is the front's and the way to Jin's: back = acos(-front . toJin).
        float f[2], t[2];
        FlatUnit(fwd[0], fwd[1], f);
        FlatUnit(jinBehind[0] - at[0], jinBehind[1] - at[1], t);
        Check("flat unit: behind means the two point apart", Near(f[0] * t[0] + f[1] * t[1], -1.0f, 1e-5f));
    }
    const float at60[3] = {-80.0f * std::cos(60.0f / 57.29578f), 80.0f * std::sin(60.0f / 57.29578f), 0};
    const float at80[3] = {-80.0f * std::cos(80.0f / 57.29578f), 80.0f * std::sin(80.0f / 57.29578f), 0};
    Check("cone: 60 deg round is 60", Near(BackAngle(forward, him, at60), 60.0f, 0.05f));
    Check("cone: 60 deg is in a 70 deg cone", InBackCone(BackAngle(forward, him, at60), 70.0f));
    Check("cone: 80 deg is out of a 70 deg cone", !InBackCone(BackAngle(forward, him, at80), 70.0f));
    const float at60other[3] = {at60[0], -at60[1], 0};
    Check("cone: the other side alike",
          Near(BackAngle(forward, him, at60), BackAngle(forward, him, at60other), 0.01f));
    Check("cone: in front is never in it", !InBackCone(BackAngle(forward, him, front), 70.0f));
    Check("cone: a 180 deg cone takes in front", InBackCone(BackAngle(forward, him, front), 180.0f));
    // Height and the length of his facing do not matter; nor where he stands.
    const float tall[3] = {-80, 0, 300};
    const float longForward[3] = {50, 0, 9};
    Check("cone: only the flat counts", Near(BackAngle(longForward, him, tall), 0.0f));
    const float elsewhere[3] = {1000, 2000, 50};
    const float jin[3] = {1000 - 50, 2000 - 50, 0};
    Check("cone: anywhere in the world (45 deg)",
          Near(BackAngle(forward, elsewhere, jin), 45.0f, 0.05f));
    // Unknown: no facing, or Jin on top of him.
    const float none[3] = {0, 0, 0};
    const float up[3] = {0, 0, 1};
    const float onTop[3] = {1, 1, 0};
    Check("cone: no facing is unknown", std::isnan(BackAngle(none, him, behind)));
    Check("cone: a straight-up facing is unknown", std::isnan(BackAngle(up, him, behind)));
    Check("cone: Jin on top of him is unknown", std::isnan(BackAngle(forward, him, onTop)));
    Check("cone: unknown is never in it", !InBackCone(NAN, 180.0f));
}

void TestNeckReach() {
    const float feet[3] = {100, 200, 50};
    float neck[3];
    NeckByHeight(feet, neck);
    Check("neck: by height, kNeckAbove over his feet",
          neck[0] == 100 && neck[1] == 200 && neck[2] == 50 + kNeckAbove);
    // The nape, 15 cm behind his neck's middle at its height: in reach.
    const float nape[3] = {85, 200, 50 + kNeckAbove};
    Check("neck: the nape is near", NearNeck(Distance(nape, neck), kReachDefault));
    // The upper back: 15 cm behind, 18 below.
    const float upperBack[3] = {85, 200, 50 + kNeckAbove - 18};
    Check("neck: the upper back is near (23 cm)",
          Near(Distance(upperBack, neck), std::sqrt(15.0f * 15.0f + 18.0f * 18.0f)) &&
              NearNeck(Distance(upperBack, neck), kReachDefault));
    // The small of the back (60 below) and the legs: not.
    const float lowBack[3] = {85, 200, 50 + kNeckAbove - 60};
    Check("neck: the small of the back is too far", !NearNeck(Distance(lowBack, neck), kReachDefault));
    Check("neck: exactly at the reach counts", NearNeck(25.0f, 25.0f));
    Check("neck: just past it does not", !NearNeck(25.01f, 25.0f));
    Check("neck: a wider reach takes the low back", NearNeck(Distance(lowBack, neck), 60.0f + 15.0f));
    const float unknown[3] = {NAN, NAN, NAN};
    Check("neck: an unknown neck is never near", !NearNeck(Distance(nape, unknown), 60.0f));
}

void TestStroke() {
    Check("stroke: a thrust at any speed", Stab(true, 50.0f, 5.0f, kCutDefault));
    Check("stroke: a short hard cut", Stab(false, 500.0f, 40.0f, kCutDefault));
    Check("stroke: a short slow cut is not", !Stab(false, 300.0f, 40.0f, kCutDefault));
    Check("stroke: a long hard cut is not", !Stab(false, 1500.0f, 120.0f, kCutDefault));
    Check("stroke: at the edges", Stab(false, kCutDefault, kShortCut, kCutDefault));
    Check("stroke: an unread speed is not", !Stab(false, NAN, 10.0f, kCutDefault));
}

void TestJudge() {
    Config c;
    c.cone = 70.0f;  // the old back cone: Judge's own gates (the shipped cone is 180)
    Input in;
    in.tanto = true;
    in.thrust = true;
    in.speed = 500.0f;
    in.swept = 20.0f;
    in.backAngle = 30.0f;
    in.neck = 12.0f;
    Check("judge: a thrust at the nape from behind", Judge(c, in) == Why::Yes);
    // Aware or not does not enter: Judge has no awareness at all (the owner: "even if they notice
    // you").
    Config off = c;
    off.on = false;
    Check("judge: off", Judge(off, in) == Why::Off);
    Input k = in;
    k.tanto = false;
    Check("judge: the katana is not the tanto", Judge(c, k) == Why::NotTanto);
    k = in;
    k.thrust = false;
    k.swept = 120.0f;
    Check("judge: a long cut is not a stab", Judge(c, k) == Why::NotStab);
    k = in;
    k.backAngle = 120.0f;
    Check("judge: from in front is not behind", Judge(c, k) == Why::NotBehind);
    k = in;
    k.backAngle = NAN;
    Check("judge: an unknown facing", Judge(c, k) == Why::Unknown);
    k = in;
    k.neck = 40.0f;
    Check("judge: the chest from behind is not the neck", Judge(c, k) == Why::NotNeck);
    Config wide = c;
    wide.cone = 130.0f;
    wide.reach = 45.0f;
    k = in;
    k.backAngle = 120.0f;
    k.neck = 40.0f;
    Check("judge: the switch's cone and reach", Judge(wide, k) == Why::Yes);
    // Bout 234's swing 261 on the brute (Jin behind him, a thrust 136 cm up: 14 below a 150 cm
    // neck and some 15 cm behind its middle, ~21 cm): a backstab now.
    k = in;
    k.backAngle = 20.0f;
    k.neck = std::sqrt(14.0f * 14.0f + 15.0f * 15.0f);
    Check("judge: bout 234's swing 261 is a backstab", Judge(c, k) == Why::Yes);
    Check("judge: every reason has words", WhyText(Why::NotNeck)[0] != '?' && WhyText(Why::Yes)[0] != '?');
}

void TestOutcome() {
    Check("outcome: a normal enemy is asked", AskPairedKill(Rank::Normal));
    Check("outcome: an elite is asked", AskPairedKill(Rank::Elite));
    Check("outcome: a boss is asked too", AskPairedKill(Rank::Boss));
    Check("outcome: yes is the paired kill", Decide(Rank::Normal, true, true) == Outcome::PairedKill);
    Check("outcome: an elite's yes is the paired kill", Decide(Rank::Elite, true, true) == Outcome::PairedKill);
    Check("outcome: a boss's yes is the paired kill", Decide(Rank::Boss, true, true) == Outcome::PairedKill);
    Check("outcome: a normal enemy refused: the killing hit",
          Decide(Rank::Normal, false, true) == Outcome::KillingHit);
    Check("outcome: the killing hit has no quiet time",
          Decide(Rank::Normal, false, false) == Outcome::KillingHit);
    Check("outcome: an elite refused: the killing hit", Decide(Rank::Elite, false, true) == Outcome::KillingHit);
    Check("outcome: an elite, no quiet time: still the killing hit", Decide(Rank::Elite, false, false) == Outcome::KillingHit);
    Check("outcome: a boss refused: the killing hit", Decide(Rank::Boss, false, true) == Outcome::KillingHit);
    Check("outcome: the killing hit kills", KillAmount(3.0f, 146.8f) > 146.8f);
    Check("outcome: the killing hit is never less than the stab", KillAmount(50.0f, 10.0f) == 50.0f);
    Check("outcome: heavy is a share of his most health", Near(HeavyAmount(3.0f, 200.0f, 0.4f), 80.0f));
    Check("outcome: heavy without his most health is 4 stabs", Near(HeavyAmount(3.0f, NAN, 0.4f), 12.0f));
    Check("outcome: heavy is never less than the stab", HeavyAmount(100.0f, 200.0f, 0.1f) == 100.0f);
    HeavyQuiet q;
    Check("quiet: the first heavy goes", q.Take(7, 10000));
    Check("quiet: not again on him at once", !q.Allows(7, 11000) && !q.Take(7, 11000));
    Check("quiet: another person goes", q.Take(8, 11000));
    Check("quiet: him again after the quiet time", q.Allows(7, 10000 + kHeavyQuietMs) &&
                                                       q.Take(7, 10000 + kHeavyQuietMs));
    for (uint64_t p = 100; p < 120; ++p) q.Take(p, 20000 + p);
    Check("quiet: many people do not overflow", q.Take(200, 30000));
}

void TestMoveKind() {
    const gamemove::Profile p = gamemove::ProfileOf(gamemove::Kind::Backstab);
    Check("move: the backstab's start is checked (asked by key)",
          p.startMs > 0 && gamemove::AskedByKey(gamemove::Kind::Backstab));
    Check("move: not a dive (never asked again), not Mushin's",
          !gamemove::IsDive(gamemove::Kind::Backstab) && !gamemove::IsMushin(gamemove::Kind::Backstab));
    Check("move: it has a name", p.name && p.name[0] == 'b');
    // An ask the game said yes to but never started: NotStarted at startMs, so the fallback hit.
    gamemove::GameMove m;
    m.Start(gamemove::Kind::Backstab, 1000, 100.0f, 5);
    Check("move: nothing yet", m.Update(1100, 100.0f, 5) == gamemove::Event::Nothing);
    Check("move: never started", m.Update(1000 + p.startMs, 100.0f, 5) == gamemove::Event::NotStarted);
    m.Start(gamemove::Kind::Backstab, 1000, 100.0f, 5);
    m.NoteStarted(1000);
    Check("move: started in the ask, then it lands",
          m.Update(1000 + p.startMs, 100.0f, 6) == gamemove::Event::Nothing &&
              m.Update(1900, 0.0f, 6) == gamemove::Event::Landed);
}


// --- The lethal tanto (2026-12-10) -------------------------------------------------------------

void TestLethalConfig() {
    tanto::Config c = tanto::Parse(true, "");
    Check("lethal config: shipped: any side, 35 cm, the trigger, both, 0.5",
          c.backstab.cone == 180.0f && c.backstab.reach == 35.0f &&
              c.backstab.trigger == Trigger::Held && c.backstab.lethal == Lethal::Both &&
              c.backstab.lethalDamage == kLethalDefault && kLethalDefault == 0.5f);
    c = tanto::Parse(true, "assassinate always");
    Check("lethal config: assassinate always", c.backstab.trigger == Trigger::Always);
    c = tanto::Parse(true, "assassinate off");
    Check("lethal config: assassinate off", c.backstab.trigger == Trigger::Off && c.assassinate);
    c = tanto::Parse(true, "assassinate off\nassassinate trigger");
    Check("lethal config: the last word wins", c.backstab.trigger == Trigger::Held);
    c = tanto::Parse(true, "assassinate sometimes");
    Check("lethal config: an unknown mode keeps the trigger", c.backstab.trigger == Trigger::Held);
    c = tanto::Parse(true, "lethal head");
    Check("lethal config: lethal head", c.backstab.lethal == Lethal::Head);
    c = tanto::Parse(true, "lethal neck neck 30");
    Check("lethal config: lethal neck leaves the neck touch's `neck` alone",
          c.backstab.lethal == Lethal::Neck && c.neck == 30.0f);
    c = tanto::Parse(true, "lethal neck lethal both");
    Check("lethal config: lethal both", c.backstab.lethal == Lethal::Both);
    Check("lethal config: body_assassinate on by default", c.backstab.bodyAssassinate);
    c = tanto::Parse(true, "body_assassinate off");
    Check("lethal config: body_assassinate off", !c.backstab.bodyAssassinate);
    c = tanto::Parse(true, "body_assassinate off body_assassinate on");
    Check("lethal config: body_assassinate on", c.backstab.bodyAssassinate);
    c = tanto::Parse(true, "body_assassinate maybe");
    Check("lethal config: an unknown word keeps it on", c.backstab.bodyAssassinate);
    c = tanto::Parse(true, "lethal_damage 0.3");
    Check("lethal config: lethal_damage", c.backstab.lethalDamage == 0.3f);
    c = tanto::Parse(true, "lethal_damage 0.01 lethal_damage 3");
    Check("lethal config: lethal_damage out of range keeps 0.5", c.backstab.lethalDamage == kLethalDefault);
    c = tanto::Parse(true, "noassassinate");
    Check("lethal config: noassassinate (the neck touch) keeps the trigger",
          !c.assassinate && c.backstab.trigger == Trigger::Held);
    Check("lethal config: names", TriggerName(Trigger::Held)[0] == 't' &&
                                      TriggerName(Trigger::Always)[0] == 'a' &&
                                      LethalName(Lethal::Neck)[0] == 'n');
}

void TestTrigger() {
    Check("trigger: the tanto in the right hand: the right trigger", TriggerHand(1, false) == 1);
    Check("trigger: the tanto in the left hand: the left trigger", TriggerHand(0, false) == 0);
    Check("trigger: pinched in the right fist (its trigger holds the pinch): the left",
          TriggerHand(1, true) == 0);
    Check("trigger: pinched in the left fist: the right", TriggerHand(0, true) == 1);
    Check("trigger: no tanto in a hand: none", TriggerHand(-1, false) == -1 && TriggerHand(-1, true) == -1);
    Check("trigger: held asks", WantsAssassination(Trigger::Held, true));
    Check("trigger: not held does not", !WantsAssassination(Trigger::Held, false));
    Check("trigger: always asks without it", WantsAssassination(Trigger::Always, false));
    Check("trigger: off never asks", !WantsAssassination(Trigger::Off, true));
}

// He stands with his feet at the origin, facing +X; his neck joint 150 cm up.
Place At(float x, float y, float z, float backAngle, bool thrust = true) {
    Place p;
    p.stab = thrust;
    p.at[0] = x;
    p.at[1] = y;
    p.at[2] = z;
    p.neckAt[0] = 0.0f;
    p.neckAt[1] = 0.0f;
    p.neckAt[2] = 150.0f;
    p.neckJoint = true;
    p.neck = Distance(p.at, p.neckAt);
    p.backAngle = backAngle;
    p.height = z;
    return p;
}

void TestPart() {
    Config c;
    // 14:25:59 to 14:26:02: four front thrusts 21 to 30 cm from the neck joint, refused (cone 70,
    // reach 25). Lethal now.
    Check("part: a front thrust 28 cm from the neck joint (14:26) is the neck",
          PartOf(c, At(25.0f, 0.0f, 137.0f, 176.0f)) == Part::Neck);
    Check("part: a front thrust 24 cm (14:30, the live tune) is the neck",
          PartOf(c, At(20.0f, 0.0f, 137.0f, 176.0f)) == Part::Neck);
    Check("part: from his side", PartOf(c, At(0.0f, 20.0f, 145.0f, 90.0f)) == Part::Neck);
    Check("part: from behind", PartOf(c, At(-15.0f, 0.0f, 150.0f, 5.0f)) == Part::Neck);
    Check("part: an unknown side counts with the 180 cone",
          PartOf(c, At(10.0f, 0.0f, 150.0f, NAN)) == Part::Neck);
    // The head: over his neck joint (PunchHead.h), 40 cm up from the neck's middle and beyond
    // the neck's reach.
    Check("part: the top of the skull, 40 cm over the joint, is the head",
          PartOf(c, At(5.0f, 0.0f, 190.0f, 176.0f)) == Part::Head);
    Config head = c;
    head.lethal = Lethal::Head;
    Check("part: lethal head: a stab at the joint is the head (PunchHead's reach)",
          PartOf(head, At(10.0f, 0.0f, 155.0f, 176.0f)) == Part::Head);
    Check("part: lethal head: the throat 25 cm off, below the joint, is the body",
          PartOf(head, At(25.0f, 0.0f, 140.0f, 176.0f)) == Part::Body);
    Config neck = c;
    neck.lethal = Lethal::Neck;
    Check("part: lethal neck: the top of the skull is not",
          PartOf(neck, At(5.0f, 0.0f, 190.0f, 176.0f)) == Part::None);
    Place noJoint = At(5.0f, 0.0f, 150.0f, 176.0f);
    noJoint.neckJoint = false;
    noJoint.neck = 60.0f;
    Check("part: no neck joint: the head by height (140 cm over his feet)",
          PartOf(c, noJoint) == Part::Head);
    // The back: from behind, at torso height (Kage-Kubi's JudgeSmoke).
    Check("part: a thrust into his back from behind", PartOf(c, At(-15.0f, 0.0f, 110.0f, 10.0f)) == Part::Back);
    Check("part: the chest from the front is the body", PartOf(c, At(15.0f, 0.0f, 110.0f, 176.0f)) == Part::Body);
    Check("part: the back from his side (100 deg) is the body",
          PartOf(c, At(0.0f, -15.0f, 110.0f, 100.0f)) == Part::Body);
    Check("part: the legs from behind are the body (from the neck down)",
          PartOf(c, At(-15.0f, 0.0f, 50.0f, 10.0f)) == Part::Body);
    Place unknownBody = At(15.0f, 0.0f, 110.0f, 176.0f);
    unknownBody.neckJoint = false;
    unknownBody.neck = 60.0f;
    Check("part: no joint: below kNeckAbove is the body", PartOf(c, unknownBody) == Part::Body);
    unknownBody.height = NAN;
    unknownBody.at[2] = NAN;
    Check("part: nowhere known: not the body", PartOf(c, unknownBody) == Part::None);
    Check("part: below the joint", BelowNeck(At(15.0f, 0.0f, 149.0f, 176.0f)) &&
                                       !BelowNeck(At(15.0f, 0.0f, 151.0f, 176.0f)));
    Check("part: a long cut is never lethal", PartOf(c, At(20.0f, 0.0f, 137.0f, 176.0f, false)) == Part::None);
    Config off = c;
    off.on = false;
    Check("part: off", PartOf(off, At(20.0f, 0.0f, 137.0f, 176.0f)) == Part::None);
    Config narrow = c;
    narrow.cone = 70.0f;
    Check("part: a 70 cone keeps the front neck out (below the joint: the body)",
          PartOf(narrow, At(20.0f, 0.0f, 137.0f, 176.0f)) == Part::Body);
    Check("part: a 70 cone, above the joint from the front: nothing",
          PartOf(narrow, At(20.0f, 0.0f, 160.0f, 176.0f)) == Part::None);
    Check("part: names", PartName(Part::Head)[0] == 't' && PartName(Part::None)[0] == 't' && PartName(Part::Body)[0] == 't');
}

void TestChoose() {
    Config c;
    // The decision table.
    struct Row {
        Part part;
        bool wants;
        Rank rank;
        bool quiet;
        Act act;
        const char* name;
    };
    const Row rows[] = {
        {Part::Neck, true, Rank::Normal, true, Act::AskGame, "neck, trigger, normal: the assassination"},
        {Part::Head, true, Rank::Elite, true, Act::AskGame, "head, trigger, elite: the assassination"},
        {Part::Back, true, Rank::Boss, false, Act::AskGame, "back, trigger, boss: the assassination"},
        {Part::Neck, false, Rank::Normal, true, Act::Kill, "neck, no trigger, normal: killed, no animation"},
        {Part::Head, false, Rank::Normal, false, Act::Kill, "head, no trigger, normal: killed (no quiet time)"},
        {Part::Neck, false, Rank::Elite, true, Act::Heavy, "neck, no trigger, elite: heavy"},
        {Part::Head, false, Rank::Boss, true, Act::Heavy, "head, no trigger, boss: heavy"},
        {Part::Neck, false, Rank::Boss, false, Act::Plain, "neck, no trigger, boss just hit: plain"},
        {Part::Back, false, Rank::Normal, true, Act::AskGame, "back thrust, no trigger: the assassination"},
        {Part::Body, false, Rank::Normal, true, Act::AskGame, "chest thrust from the front, no trigger: the assassination"},
        {Part::Body, false, Rank::Boss, false, Act::AskGame, "body thrust, boss: the assassination (as the trigger's)"},
        {Part::Body, true, Rank::Elite, true, Act::AskGame, "body, trigger: the assassination"},
        {Part::None, true, Rank::Normal, true, Act::None, "the body with the trigger: own hit"},
        {Part::None, false, Rank::Normal, true, Act::None, "the body: own hit"},
    };
    for (const Row& r : rows) {
        Check(r.name, Choose(c, r.part, r.wants, r.rank, r.quiet) == r.act);
    }
    Check("choose: a short cut into the body, no trigger: own hit",
          Choose(c, Part::Body, false, Rank::Normal, true, false) == Act::None);
    Check("choose: a short cut into the body with the trigger: the assassination",
          Choose(c, Part::Body, true, Rank::Normal, true, false) == Act::AskGame);
    Check("choose: a neck short cut is still lethal (no animation)",
          Choose(c, Part::Neck, false, Rank::Normal, true, false) == Act::Kill);
    Config noBody = c;
    noBody.bodyAssassinate = false;
    Check("choose: body_assassinate off: a body thrust is the tanto's own hit",
          Choose(noBody, Part::Body, false, Rank::Normal, true) == Act::None &&
              Choose(noBody, Part::Back, false, Rank::Normal, true) == Act::None);
    Check("choose: body_assassinate off: the trigger still asks",
          Choose(noBody, Part::Body, true, Rank::Normal, true) == Act::AskGame);
    Check("choose: body_assassinate off: the neck still kills",
          Choose(noBody, Part::Neck, false, Rank::Normal, true) == Act::Kill);
    Config off = c;
    off.on = false;
    Check("choose: off is never lethal", Choose(off, Part::Neck, true, Rank::Normal, true) == Act::None);
    Check("choose: assassinate off: the trigger does not ask (WantsAssassination), still lethal",
          Choose(c, Part::Neck, WantsAssassination(Trigger::Off, true), Rank::Normal, true) == Act::Kill);
    Check("choose: the heavy amount is lethal_damage of his most health",
          Near(HeavyAmount(3.0f, 200.0f, c.lethalDamage), 100.0f));
    Check("choose: texts", ActText(Act::AskGame)[0] != '?' && ActText(Act::Plain)[0] != '?');
}

void TestHold() {
    Hold dual;  // the katana right forward, the tanto left reverse
    dual.katanaHand = 1;
    dual.katanaGrip = 0;
    dual.tantoHand = 0;
    dual.tantoGrip = 1;
    Check("hold: dual wielding", DualWielding(dual) && SameHold(dual, dual));
    Hold moved = dual;
    moved.tantoHand = 1;
    moved.tantoGrip = 0;
    moved.pinch = true;
    Hold put = Restored(dual, moved);
    Check("hold: a tanto moved into the katana's fist goes back to the left, reverse, unpinched",
          SameHold(put, dual));
    Hold pinched;  // both in the right fist, pinched
    pinched.katanaHand = 1;
    pinched.tantoHand = 1;
    pinched.tantoGrip = 1;
    pinched.pinch = true;
    Hold lost = pinched;
    lost.pinch = false;
    Check("hold: a pinch lost in the move is put back", Restored(pinched, lost).pinch &&
                                                            SameHold(Restored(pinched, lost), pinched));
    Hold katanaGone = pinched;
    katanaGone.katanaHand = -1;
    katanaGone.pinch = false;
    put = Restored(pinched, katanaGone);
    Check("hold: the katana out of the hand: no pinch, the tanto stays",
          put.katanaHand == -1 && put.tantoHand == 1 && !put.pinch);
    Hold dropped = dual;
    dropped.tantoHand = -1;
    put = Restored(dual, dropped);
    Check("hold: a tanto let go stays let go", put.tantoHand == -1 && put.katanaHand == 1);
    Hold flipped = dual;
    flipped.katanaGrip = 1;
    Check("hold: a grip turned in the move is put back", Restored(dual, flipped).katanaGrip == 0);
    Check("hold: nothing moved: the same", SameHold(Restored(dual, dual), dual));
    Hold alone;  // the tanto alone in the right hand
    alone.tantoHand = 1;
    alone.tantoGrip = 1;
    Check("hold: alone: not dual wielding", !DualWielding(alone) && SameHold(Restored(alone, alone), alone));
    Hold noBefore;  // the hold was not known at the ask
    Check("hold: nothing known before: nothing changed", SameHold(Restored(noBefore, dual), dual));
    char text[96];
    HoldText(pinched, text, sizeof(text));
    Check("hold: text", std::strstr(text, "PINCHED") != nullptr && std::strstr(text, "right/reverse") != nullptr);
    Check("keep: while it runs", KeepThroughMove(true, false, 0));
    Check("keep: after, while the game has Jin's body", KeepThroughMove(false, true, 1000));
    Check("keep: not past kKeepAfterMs", !KeepThroughMove(false, true, kKeepAfterMs + 1));
    Check("keep: not once the game let go", !KeepThroughMove(false, false, 100));
}

void TestTriggerKept() {
    namespace xr = tsv::xr;
    xr::SwordState sword;
    sword.known = true;
    sword.tanto = true;
    tsv::input::GamepadState pad;
    pad.rightTrigger = 0.8f;
    Check("rt: the tanto out, not its trigger: RT reaches the game",
          !xr::KeepPinchTrigger(sword, &pad) && pad.rightTrigger == 0.8f);
    sword.tantoTrigger = true;
    Check("rt: the lethal tanto's right trigger is kept from the game",
          xr::KeepPinchTrigger(sword, &pad) && pad.rightTrigger == 0.0f);
}

void TestPutBack() {
    Check("bow: the left trigger is the bow", TriggerIsBow(true, false, -1, false));
    Check("bow: not while it is the tanto's assassination trigger", !TriggerIsBow(true, false, 0, false));
    Check("bow: the right trigger's tanto leaves the left the bow's", TriggerIsBow(true, false, 1, false));
    Check("bow: not while the blades are put back", !TriggerIsBow(true, false, -1, true));
    Check("bow: not in a wipe", !TriggerIsBow(true, true, -1, false));
    Hold before;  // the live case: katana right, tanto left
    before.katanaHand = 1;
    before.tantoHand = 0;
    before.tantoGrip = 1;
    Sticky sticky;
    const bool relaxed[2] = {false, true};  // the left grip let go in the move, the right held
    sticky.Start(before, relaxed);
    Check("sticky: the relaxed left hand keeps the tanto", sticky.On(0));
    Check("sticky: the right grip held is the grip's", !sticky.On(1));
    Check("sticky: holds while the grip is up", sticky.Step(0, false) && sticky.Step(0, false));
    Check("sticky: the grip down ends it", !sticky.Step(0, true) && !sticky.On(0));
    Check("sticky: and it stays ended", !sticky.Step(0, false));
    Hold alone;
    alone.tantoHand = 1;
    const bool none[2] = {false, false};
    sticky.Start(alone, none);
    Check("sticky: only the hands that held a blade", !sticky.On(0) && sticky.On(1));
    sticky.Clear();
    Check("sticky: clear", !sticky.On(1) && !sticky.Step(-1, false));
    Check("retake: in its hand: nothing", TantoRetake(0, 0, false, false) == Retake::None);
    Check("retake: fell (16:51:52): picked up", TantoRetake(0, -1, false, true) == Retake::PickUp);
    Check("retake: sheathed by the move: snatched", TantoRetake(0, -1, true, false) == Retake::Snatch);
    Check("retake: in the other hand: its slot", TantoRetake(0, 1, false, false) == Retake::Slot);
    Check("retake: not in a hand before: nothing", TantoRetake(-1, -1, true, false) == Retake::None);
    Check("retake: on its way: left alone", TantoRetake(0, -1, false, false) == Retake::None);
    Check("retake: names", RetakeName(Retake::PickUp)[0] == 'p');
}
void TestPairRefusal() {
    // 12:16:29: the victim mid-attack: not asked (the game's pair would not hold him).
    Check("pair: mid-attack refused", PairRefusal(3, -1) != nullptr);
    Check("pair: move state 0 is an attack too", PairRefusal(0, -1) != nullptr);
    // The four that landed (aware, in no attack) and a staggered enemy (a reaction): asked.
    Check("pair: in no attack asked", PairRefusal(-1, -1) == nullptr);
    Check("pair: a reaction (staggered) asked", PairRefusal(-1, 2) == nullptr);
    Check("pair: unread asked", PairRefusal(kStateUnread, kStateUnread) == nullptr);
}
}  // namespace

int main() {
    TestConfig();
    TestBackCone();
    TestNeckReach();
    TestStroke();
    TestJudge();
    TestOutcome();
    TestMoveKind();
    TestLethalConfig();
    TestTrigger();
    TestPart();
    TestChoose();
    TestHold();
    TestTriggerKept();
    TestPutBack();
    TestPairRefusal();
    std::printf("backstab: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
