// Offline checks for the punch dash (src/game/PunchDash.h): the gate (speed, one dash a punch,
// the arm sprint, a game's move, another dash, on foot), the target in the gaze's or the fist's
// cone between kNear and dash_reach, the nearest the aim first, the chain's other enemy and its
// window, the hit's velocity, and hand_to_hand.txt's words for it (Unarmed.h).
//
//   build\bin\punch_dash_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/PunchDash.h"
#include "game/Unarmed.h"

namespace pd = tsv::punchdash;

namespace {

int g_checks = 0;
int g_failed = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

bool Near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

void TestGate() {
    pd::Gate g;
    g.peak = 400.0f;
    Check("gate: a fast punch dashes", pd::Check(g) == pd::No::None);
    pd::Gate slow = g;
    slow.peak = 250.0f;
    Check("gate: slower than dash_speed, no", pd::Check(slow) == pd::No::Slow);
    pd::Gate off = g;
    off.on = false;
    Check("gate: dash off, no", pd::Check(off) == pd::No::Off);
    pd::Gate sprint = g;
    sprint.armSprint = true;
    Check("gate: never during the arm sprint", pd::Check(sprint) == pd::No::ArmSprint);
    pd::Gate tried = g;
    tried.tried = true;
    Check("gate: one dash a punch", pd::Check(tried) == pd::No::Tried);
    pd::Gate landed = g;
    landed.landed = true;
    Check("gate: a punch that landed does not dash", pd::Check(landed) == pd::No::Landed);
    pd::Gate move = g;
    move.gameMove = true;
    Check("gate: not in a game's move or pair", pd::Check(move) == pd::No::GameMove);
    pd::Gate dashing = g;
    dashing.dashing = true;
    Check("gate: not while another dash runs", pd::Check(dashing) == pd::No::Dashing);
    pd::Gate horse = g;
    horse.onFoot = false;
    Check("gate: only on foot", pd::Check(horse) == pd::No::NotOnFoot);
    Check("gate: every reason has a name", std::strlen(pd::Name(pd::No::NoTarget)) > 0 &&
                                               std::strcmp(pd::Name(pd::No::None), "it dashes") == 0);
}

void TestChoose() {
    const pd::Settings s;
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    const float forward = 0.0f;  // the gaze along +X
    pd::Foe foes[4];
    foes[0].who = 1;  // 3 m ahead
    foes[0].at[0] = 300.0f;
    foes[1].who = 2;  // 2 m ahead, 30 degrees off
    foes[1].at[0] = 200.0f * std::cos(0.5236f);
    foes[1].at[1] = 200.0f * std::sin(0.5236f);
    foes[2].who = 3;  // behind
    foes[2].at[0] = -200.0f;
    foes[3].who = 4;  // too far: 7 m
    foes[3].at[0] = 700.0f;
    pd::Pick p = pd::Choose(s, jin, true, forward, nullptr, foes, 4);
    Check("choose: the one nearest the aim", p.index == 0 && Near(p.gap, 300.0f) && p.byGaze);
    Check("choose: nobody behind or past dash_reach",
          pd::Choose(s, jin, true, forward, nullptr, foes + 2, 2).index < 0);
    pd::Foe close[1];
    close[0].who = 5;
    close[0].at[0] = 90.0f;
    Check("choose: within reach of the fist, no dash (the punch reaches him)",
          pd::Choose(s, jin, true, forward, nullptr, close, 1).index < 0);
    const float sideways[3] = {0.0f, 600.0f, 0.0f};  // the fist moves along +Y
    pd::Foe left[1];
    left[0].who = 6;
    left[0].at[1] = 250.0f;
    p = pd::Choose(s, jin, true, forward, sideways, left, 1);
    Check("choose: the fist's way also aims", p.index == 0 && !p.byGaze && p.off < 1.0f);
    const float slowWay[3] = {0.0f, 100.0f, 0.0f};
    Check("choose: a slow fist's way does not aim",
          pd::Choose(s, jin, true, forward, slowWay, left, 1).index < 0);
    Check("choose: no gaze and no way, nobody", pd::Choose(s, jin, false, 0.0f, nullptr, foes, 4).index < 0);
    pd::Settings far = s;
    far.reach = 800.0f;
    Check("choose: dash_reach 8 m takes the far one when alone",
          pd::Choose(far, jin, true, forward, nullptr, foes + 3, 1).index == 0);
    // Two in the cone within 10 degrees of each other: the nearer.
    pd::Foe two[2];
    two[0].who = 7;
    two[0].at[0] = 400.0f;
    two[1].who = 8;
    two[1].at[0] = 250.0f;
    two[1].at[1] = 20.0f;
    Check("choose: of two near the aim, the nearer", pd::Choose(s, jin, true, forward, nullptr, two, 2).index == 1);
    // The chain: another than the last if there is one, else him again.
    Check("chain: another enemy first", pd::Choose(s, jin, true, forward, nullptr, two, 2, 8).index == 0);
    Check("chain: him again when he is the only one",
          pd::Choose(s, jin, true, forward, nullptr, two + 1, 1, 8).index == 0);
}

void TestChain() {
    pd::Chain c;
    Check("chain: closed at first", !c.Open(1000, 1.5f) && c.Avoid(1000, 1.5f) == 0);
    c.Landed(42, 1000);
    Check("chain: open after a landed dash punch", c.Open(2000, 1.5f) && c.Avoid(2000, 1.5f) == 42 &&
                                                         c.links() == 1);
    c.Landed(43, 2000);
    Check("chain: links count", c.links() == 2 && c.Avoid(3400, 1.5f) == 43);
    Check("chain: shut after dash_chain", !c.Open(3600, 1.5f) && c.Avoid(3600, 1.5f) == 0 && c.links() == 0);
    c.Landed(44, 5000);
    c.Missed();
    Check("chain: a miss ends it", !c.Open(5100, 1.5f) && c.links() == 0);
}

void TestToward() {
    const float from[3] = {0.0f, 0.0f, 130.0f}, to[3] = {300.0f, 0.0f, 130.0f};
    float v[3];
    pd::Toward(from, to, 900.0f, v);
    Check("toward: at the peak, toward him", Near(v[0], 900.0f) && Near(v[1], 0.0f) && Near(v[2], 0.0f));
    pd::Toward(from, from, 900.0f, v);
    Check("toward: no way, nothing", v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f);
    const float a[3] = {0, 0, 0}, b[3] = {0, 100, 0};
    Check("off: 90 degrees", Near(pd::OffHeading(a, b, 0.0f), 90.0f, 0.1f));
}

void TestWords() {
    const tsv::unarmed::Config plain = tsv::unarmed::Parse(true, "");
    Check("words: the defaults (on, 5 m, 300 cm/s, 40 deg, 1.5 s)",
          plain.dash.on && Near(plain.dash.reach, 500.0f) && Near(plain.dash.speed, 300.0f) &&
              Near(plain.dash.cone, 40.0f) && Near(plain.dash.chain, 1.5f));
    const tsv::unarmed::Config c =
        tsv::unarmed::Parse(true, "dash_reach 7\ndash_speed 450\ndash_cone 30\ndash_chain 2\n");
    Check("words: dash_reach (m), dash_speed, dash_cone, dash_chain",
          Near(c.dash.reach, 700.0f) && Near(c.dash.speed, 450.0f) && Near(c.dash.cone, 30.0f) &&
              Near(c.dash.chain, 2.0f));
    const tsv::unarmed::Config no = tsv::unarmed::Parse(true, "dash off\n");
    Check("words: `dash off` is the dash's, not the file's", no.on && !no.dash.on);
    const tsv::unarmed::Config yes = tsv::unarmed::Parse(true, "dash off dash on");
    Check("words: `dash on`", yes.dash.on);
    const tsv::unarmed::Config bad = tsv::unarmed::Parse(true, "dash_reach 40 dash_speed 5 dash_cone 120");
    Check("words: out of range is ignored", Near(bad.dash.reach, 500.0f) && Near(bad.dash.speed, 300.0f) &&
                                                Near(bad.dash.cone, 40.0f));
    const tsv::unarmed::Config comment = tsv::unarmed::Parse(true, "# the dash goes off at times\ndamage 0.65\n");
    Check("words: a comment's words are skipped", comment.on && comment.dash.on);
}

}  // namespace

int main() {
    TestGate();
    TestChoose();
    TestChain();
    TestToward();
    TestWords();
    std::printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    return g_failed == 0 ? 0 : 1;
}
