// Offline checks for the tanto's backstab (src/game/Backstab.h): tanto.txt's `backstab` words, the
// back-cone gate, the neck-reach gate, the stroke, the whole Judge, and what it does (the paired
// kill, the killing hit, the heavy backstab and its quiet time).
//
//   build\bin\backstab_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Backstab.h"
#include "game/GameMove.h"
#include "game/Tanto.h"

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

}  // namespace

int main() {
    TestConfig();
    TestBackCone();
    TestNeckReach();
    TestStroke();
    TestJudge();
    TestOutcome();
    TestMoveKind();
    std::printf("backstab: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
