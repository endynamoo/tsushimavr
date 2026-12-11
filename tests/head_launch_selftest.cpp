// Offline checks for the head punch launch (src/game/HeadLaunch.h, hand_to_hand.txt head_launch):
// the words, the decision (fist, head, speed, animal, ally, alive, busy, rank, quiet), the effect
// by rank (the parry kick's), and the per-person quiet.
//
//   build\bin\head_launch_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/HeadLaunch.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace hl = tsv::headlaunch;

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

bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

constexpr float kHead = 170.0f;
constexpr float kBody = 120.0f;

hl::Punch Hard() {
    hl::Punch p;
    p.speed = 900.0f;
    p.height = kHead;
    return p;
}

void TestParse() {
    const unarmed::Config plain = unarmed::Parse(true, "damage 0.65\nwear 0.2");
    const hl::Settings& s = plain.headLaunch;
    Check("parse: on by default (the owner's game folder file)", s.on);
    Check("parse: the defaults: 700 cm/s, the parry kick's 4 m in 0.5 s, 2000 ms",
          Near(s.speed, 700.0f) && Near(s.distance, 400.0f) && Near(s.seconds, 0.5f) && s.quietMs == 2000);
    Check("parse: the same as the parry kick's launch",
          Near(s.distance, parrykick::Settings{}.launch) && Near(s.seconds, parrykick::Settings{}.launchTime));
    const unarmed::Config off = unarmed::Parse(true, "head_launch off");
    Check("parse: head_launch off is the launch's, not the file's", off.on && !off.headLaunch.on);
    Check("parse: head_launch on", unarmed::Parse(true, "head_launch off head_launch on").headLaunch.on);
    const unarmed::Config six = unarmed::Parse(true, "head_launch off\nhead_launch 6 0.8");
    Check("parse: head_launch 6 0.8 (a number turns it on)",
          six.headLaunch.on && Near(six.headLaunch.distance, 600.0f) && Near(six.headLaunch.seconds, 0.8f));
    Check("parse: head_launch 40 is out of range",
          Near(unarmed::Parse(true, "head_launch 40").headLaunch.distance, 400.0f));
    Check("parse: head_launch_speed 1100",
          Near(unarmed::Parse(true, "head_launch_speed 1100").headLaunch.speed, 1100.0f));
    Check("parse: head_launch_speed out of range keeps 700",
          Near(unarmed::Parse(true, "head_launch_speed 50").headLaunch.speed, 700.0f) &&
              Near(unarmed::Parse(true, "head_launch_speed 9000").headLaunch.speed, 700.0f));
    Check("parse: head_launch_quiet 500", unarmed::Parse(true, "head_launch_quiet 500").headLaunch.quietMs == 500);
    Check("parse: head_launch_speed is not head_launch",
          unarmed::Parse(true, "head_launch_speed 900").headLaunch.on &&
              Near(unarmed::Parse(true, "head_launch_speed 900").headLaunch.distance, 400.0f));
    Check("parse: the charged punch's launch is untouched",
          Near(unarmed::Parse(true, "head_launch 2").charge.launch, unarmed::Parse(true, "").charge.launch));
    Check("parse: the head knock-down is untouched",
          unarmed::Parse(true, "head_launch off").head.on && Near(plain.head.speed, 35.0f));
}

void TestDecide() {
    const hl::Settings s;
    using R = hl::Result;
    Check("a hard punch to the head of a normal enemy launches", hl::Decide(s, Hard()) == R::Launch);
    hl::Punch p = Hard();
    p.speed = 700.0f;
    Check("at head_launch_speed it counts", hl::Decide(s, p) == R::Launch);
    p.speed = 699.0f;
    Check("under it: too soft (the knock-down's)", hl::Decide(s, p) == R::TooSoft);
    p.speed = NAN;
    Check("NaN speed is too soft", hl::Decide(s, p) == R::TooSoft);
    p = Hard();
    p.height = kBody;
    Check("the body keeps the punch's stagger", hl::Decide(s, p) == R::NotHead);
    p.height = NAN;
    Check("an unknown height is the body", hl::Decide(s, p) == R::NotHead);
    p = Hard();
    p.fist = false;
    Check("an open hand does not", hl::Decide(s, p) == R::OpenHand);
    p = Hard();
    p.beast = true;
    Check("an animal does not", hl::Decide(s, p) == R::Animal);
    p = Hard();
    p.ally = true;
    Check("an ally does not", hl::Decide(s, p) == R::Ally);
    p = Hard();
    p.alive = false;
    Check("a dead man does not", hl::Decide(s, p) == R::Dead);
    p = Hard();
    p.busy = true;
    Check("busy does not", hl::Decide(s, p) == R::Busy);
    p = Hard();
    p.quiet = true;
    Check("launched just now: quiet", hl::Decide(s, p) == R::Quiet);
    p = Hard();
    p.rank = eliteboss::Rank::Elite;
    Check("an elite launches (half, guard broken)", hl::Decide(s, p) == R::Launch);
    p.rank = eliteboss::Rank::Boss;
    Check("a boss is left to the head knock's stagger", hl::Decide(s, p) == R::Boss);
    hl::Settings off;
    off.on = false;
    Check("head_launch off", hl::Decide(off, Hard()) == R::Off);
    Check("refusals worth a line",
          hl::Tells(R::Busy) && hl::Tells(R::Quiet) && hl::Tells(R::Dead) && !hl::Tells(R::NotHead) &&
              !hl::Tells(R::TooSoft) && !hl::Tells(R::Launch) && !hl::Tells(R::Boss));
    for (int r = 0; r <= static_cast<int>(R::Launch); ++r) {
        Check("every result has a name", hl::Name(static_cast<R>(r))[0] != '?');
    }
}

void TestEffect() {
    const hl::Settings s;
    const hl::Effect normal = hl::EffectFor(s, eliteboss::Rank::Normal);
    Check("normal: his Stun, 4 m in 0.5 s",
          normal.kick.reaction == parrykick::kReactionStun && !normal.kick.guardBreak &&
              Near(normal.distance, 400.0f) && Near(normal.seconds, 0.5f));
    const hl::Effect elite = hl::EffectFor(s, eliteboss::Rank::Elite);
    Check("elite: his guard break, half the launch",
          elite.kick.reaction == parrykick::kReactionBreak && elite.kick.guardBreak && Near(elite.distance, 200.0f));
    const hl::Effect boss = hl::EffectFor(s, eliteboss::Rank::Boss);
    Check("boss: no launch", boss.distance == 0.0f && boss.kick.stagger);
    hl::Settings far;
    far.distance = 800.0f;
    Check("the distance scales", Near(hl::EffectFor(far, eliteboss::Rank::Elite).distance, 400.0f));
}

void TestQuiet() {
    hl::Quiet q;
    Check("quiet: anyone at first", q.Ready(0x100, 1000, 2000));
    q.Note(0x100, 1000);
    Check("quiet: not him within 2 s", !q.Ready(0x100, 2999, 2000));
    Check("quiet: someone else may", q.Ready(0x200, 1500, 2000));
    Check("quiet: him again after 2 s", q.Ready(0x100, 3000, 2000));
    Check("quiet: 0 ms is never quiet", q.Ready(0x100, 1000, 0));
    for (uint64_t who = 1; who <= hl::Quiet::kKept; ++who) {
        q.Note(0x1000 + who, 5000 + who);
    }
    Check("quiet: the oldest is forgotten", q.Ready(0x100, 3000, 2000));
    Check("quiet: the newest are kept", !q.Ready(0x1000 + hl::Quiet::kKept, 5100, 2000));
    q.Note(0x1001, 9000);
    Check("quiet: a note again moves him on", !q.Ready(0x1001, 10000, 2000) && q.Ready(0x1001, 11000, 2000));
}

}  // namespace

int main() {
    TestParse();
    TestDecide();
    TestEffect();
    TestQuiet();
    std::printf("head_launch_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
