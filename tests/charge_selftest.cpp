// Offline checks for the charged launch punch (src/game/Charge.h and Launch.h, hand-to-hand H3
// and H4): hand_to_hand.txt's words for it, the gesture's order (triggers, then the zone), the
// zone round the gourd, the buzz's ramp, every cancel, the window and its fall, the rule for
// elites and bosses, and the launch's path with its wall stop and its table of four.
//
//   build\bin\charge_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/AnimalKind.h"
#include "game/Charge.h"
#include "game/Launch.h"
#include "game/TorsoGadgets.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace c = tsv::charge;
namespace l = tsv::launch;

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

void TestConfig() {
    const unarmed::Config plain = unarmed::Parse(true, "");
    Check("config: the charge is on with hand_to_hand.txt", unarmed::Charges(plain));
    Check("config: the defaults", Near(plain.charge.time, 1.5f) && Near(plain.charge.zone, 25.0f) &&
                                      Near(plain.charge.window, 4.0f) &&
                                      Near(plain.charge.decay, 1.5f) &&
                                      Near(plain.charge.launch, 6.0f) &&
                                      Near(plain.charge.launchTime, 0.6f));
    Check("config: off without the file", !unarmed::Charges(unarmed::Parse(false, "")));
    Check("config: nocharge", !unarmed::Charges(unarmed::Parse(true, "nocharge")));
    Check("config: nopunch takes the charge too", !unarmed::Charges(unarmed::Parse(true, "nopunch")));
    const unarmed::Config set =
        unarmed::Parse(true, "charge_time 2.5\nzone 30, window 6 2\nlaunch 8 0.9");
    Check("config: the words", Near(set.charge.time, 2.5f) && Near(set.charge.zone, 30.0f) &&
                                   Near(set.charge.window, 6.0f) && Near(set.charge.decay, 2.0f) &&
                                   Near(set.charge.launch, 8.0f) && Near(set.charge.launchTime, 0.9f));
    const unarmed::Config one = unarmed::Parse(true, "window 5 launch 4 damage 0.2");
    Check("config: the second numbers are optional",
          Near(one.charge.window, 5.0f) && Near(one.charge.decay, 1.5f) &&
              Near(one.charge.launch, 4.0f) && Near(one.charge.launchTime, 0.6f) &&
              Near(one.damage, 0.2f));
    const unarmed::Config bad = unarmed::Parse(true, "charge_time 0 zone 500 window 99 launch -1");
    Check("config: numbers out of range keep the defaults",
          Near(bad.charge.time, 1.5f) && Near(bad.charge.zone, 25.0f) &&
              Near(bad.charge.window, 4.0f) && Near(bad.charge.launch, 6.0f));
}

void TestZone() {
    // The zone's middle is the gourd's own place.
    const torsogadgets::Place* gourd = nullptr;
    for (const torsogadgets::Place& p : torsogadgets::kPlaces) {
        if (p.item == torsogadgets::Item::Gourd) {
            gourd = &p;
        }
    }
    Check("zone: round the gourd (TorsoGadgets.h)",
          gourd && gourd->anchor == torsogadgets::Anchor::Belt && Near(gourd->offset[0], c::kGourd[0]) &&
              Near(gourd->offset[1], c::kGourd[1]) && Near(gourd->offset[2], c::kGourd[2]));
    const float z = c::kZoneDefault;
    Check("zone: at the gourd", c::InZone(c::kGourd, z));
    const float higher[3] = {c::kGourd[0], c::kGourd[1], c::kGourd[2] + 35.0f};
    Check("zone: a little higher is in (the owner)", c::InZone(higher, z));
    const float tooHigh[3] = {c::kGourd[0], c::kGourd[1], c::kGourd[2] + 45.0f};
    Check("zone: up at the chest is out", !c::InZone(tooHigh, z));
    const float low[3] = {c::kGourd[0], c::kGourd[1], c::kGourd[2] - 20.0f};
    Check("zone: well below is out", !c::InZone(low, z));
    const float loose[3] = {c::kGourd[0] + 15.0f, c::kGourd[1] - 10.0f, c::kGourd[2] + 10.0f};
    Check("zone: loose (15 cm forward, 10 out)", c::InZone(loose, z));
    const float front[3] = {c::kGourd[0] + 30.0f, c::kGourd[1], c::kGourd[2]};
    Check("zone: 30 cm in front is out", !c::InZone(front, z));
    const float middle[3] = {10.0f, 0.0f, 10.0f};
    Check("zone: his middle is out (never the clap's)", !c::InZone(middle, z));
    const float leftHip[3] = {3.7f, 23.3f, -5.7f};
    Check("zone: the left hip is out (the katana's)", !c::InZone(leftHip, z));
    const float wider[3] = {c::kGourd[0] + 35.0f, c::kGourd[1], c::kGourd[2]};
    Check("zone: `zone` makes it wider", c::InZone(wider, 40.0f) && !c::InZone(wider, z));
    const float nan[3] = {NAN, 0.0f, 0.0f};
    Check("zone: not a number is out", !c::InZone(nan, z));
}

c::Input Hands(bool lt, bool rt, bool lz, bool rz) {
    c::Input in;
    in.on = true;
    in.trigger[0] = lt;
    in.trigger[1] = rt;
    in.inZone[0] = lz;
    in.inZone[1] = rz;
    in.free[0] = in.free[1] = true;
    in.dt = 1.0f / 90.0f;
    return in;
}

// Runs `seconds` of the same input; the last event other than None, and the count of `want`.
c::Said Run(c::Charge& ch, const c::Input& in, const c::Settings& s, float seconds,
            c::Event want = c::Event::None, int* count = nullptr) {
    c::Said last;
    const int frames = static_cast<int>(std::lround(seconds / in.dt));
    for (int i = 0; i < frames; ++i) {
        const c::Said said = ch.Update(in, s);
        if (said.event != c::Event::None) {
            last = said;
            if (count && said.event == want) {
                ++*count;
            }
        }
    }
    return last;
}

void TestOrder() {
    const c::Settings s;
    {
        c::Charge ch;
        c::Said said = ch.Update(Hands(true, true, false, false), s);
        Check("order: both triggers anywhere arm it", said.event == c::Event::Armed &&
                                                          ch.state() == c::State::Armed);
        said = ch.Update(Hands(true, true, true, true), s);
        Check("order: then the zone starts the charge",
              said.event == c::Event::Charging && said.percent == 0 &&
                  ch.state() == c::State::Charging);
    }
    {
        c::Charge ch;
        ch.Update(Hands(true, false, true, true), s);
        Check("order: one trigger does nothing", ch.state() == c::State::Idle);
        const c::Said said = ch.Update(Hands(true, true, true, true), s);
        Check("order: triggers pressed in the zone do not charge",
              said.event == c::Event::None && ch.state() == c::State::Idle);
        Run(ch, Hands(true, true, true, true), s, 3.0f);
        Check("order: and never MAX there", !ch.Ready() && ch.Buzz() == 0.0f);
        ch.Update(Hands(true, true, true, false), s);
        Check("order: a hand out of the zone arms it", ch.state() == c::State::Armed);
        ch.Update(Hands(true, true, true, true), s);
        Check("order: and back in, it charges", ch.state() == c::State::Charging);
    }
    {
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        ch.Update(Hands(true, true, true, false), s);
        Check("order: one hand in the zone is not enough", ch.state() == c::State::Armed);
    }
    {
        c::Charge ch;
        c::Input in = Hands(true, true, false, false);
        in.free[1] = false;
        ch.Update(in, s);
        Check("order: a hand that holds something does not arm", ch.state() == c::State::Idle);
    }
}

void TestRamp() {
    const c::Settings s;
    c::Charge ch;
    ch.Update(Hands(true, true, false, false), s);
    float last = -1.0f;
    bool rising = true;
    int quarters = 0;
    c::Said max;
    const c::Input in = Hands(true, true, true, true);
    for (int i = 0; i < 200 && !ch.Ready(); ++i) {
        const c::Said said = ch.Update(in, s);
        if (said.event == c::Event::Charging && said.percent > 0) {
            ++quarters;
        }
        if (said.event == c::Event::Max) {
            max = said;
        }
        const float buzz = ch.Buzz();
        rising = rising && buzz >= last;
        last = buzz;
    }
    Check("ramp: the buzz rises with the power", rising);
    Check("ramp: told at 25, 50 and 75%", quarters == 3);
    Check("ramp: MAX after charge_time", ch.Ready() && max.event == c::Event::Max &&
                                             Near(ch.power(), 1.0f));
    Check("ramp: the most buzz at MAX", Near(ch.Buzz(), 1.0f));
    c::Charge again;
    again.Update(Hands(true, true, false, false), s);
    Run(again, in, s, 0.75f);
    Check("ramp: half way at half the time", Near(again.power(), 0.5f, 0.03f) && !again.Ready() &&
                                                 again.Buzz() > c::kBuzzLeast && again.Buzz() < 1.0f);
    c::Settings quick = s;
    quick.time = 0.5f;
    c::Charge fast;
    fast.Update(Hands(true, true, false, false), quick);
    Run(fast, in, quick, 0.6f);
    Check("ramp: charge_time sets it", fast.Ready());
    Check("ramp: the hands close into fists while it builds", fast.Fists() && !c::Charge().Fists());
}

void TestCancel() {
    const c::Settings s;
    const c::Input zone = Hands(true, true, true, true);
    {
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 0.5f);
        const c::Said said = ch.Update(Hands(true, false, true, true), s);
        Check("cancel: a trigger let go while charging", said.event == c::Event::Cancelled &&
                                                              ch.state() == c::State::Idle &&
                                                              ch.Buzz() == 0.0f);
    }
    {
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 2.0f);
        const c::Said said = ch.Update(Hands(false, true, false, false), s);
        Check("cancel: a trigger let go at MAX, before the punch",
              said.event == c::Event::Cancelled && !ch.Ready());
    }
    {
        c::Charge ch;
        const c::Said said = ch.Update(Hands(false, false, false, false), s);
        Check("cancel: nothing to cancel when idle", said.event == c::Event::None);
    }
    {
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 0.5f);
        c::Input in = zone;
        in.gate = "riding";
        const c::Said said = ch.Update(in, s);
        Check("cancel: a gate (riding, a menu, death)", said.event == c::Event::Cancelled &&
                                                            said.why && ch.state() == c::State::Idle);
    }
    {
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 2.0f);
        c::Input in = zone;
        in.free[1] = false;
        Check("cancel: a hand takes something", ch.Update(in, s).event == c::Event::Cancelled);
    }
    {
        // Out of the zone before the top: it falls back, then is cancelled; the triggers still down.
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 0.75f);
        const float half = ch.power();
        Run(ch, Hands(true, true, false, false), s, 0.3f);
        Check("cancel: out of the zone it falls", ch.power() < half && ch.state() == c::State::Charging);
        const c::Said said = Run(ch, Hands(true, true, false, false), s, 1.0f);
        Check("cancel: to nothing: the hands left the zone",
              said.event == c::Event::Cancelled && ch.state() == c::State::Armed);
        Run(ch, zone, s, 2.0f);
        Check("cancel: back in the zone it charges again", ch.Ready());
    }
    {
        // The window: MAX held `window` s anywhere, then the fall, then gone.
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 1.6f);  // MAX at 1.5 s
        const c::Input away = Hands(true, true, false, false);
        Run(ch, away, s, 3.8f);
        Check("window: MAX waits for the punch away from the zone", ch.Ready());
        Run(ch, away, s, 0.2f);
        Check("window: then it falls", !ch.Ready() && ch.power() < 1.0f && ch.power() > 0.8f);
        const c::Said said = Run(ch, away, s, 1.5f);
        Check("window: and runs out", said.event == c::Event::Cancelled && said.why &&
                                          ch.Buzz() == 0.0f && ch.state() == c::State::Armed);
        c::Charge back;
        back.Update(Hands(true, true, false, false), s);
        Run(back, zone, s, 2.0f);
        Run(back, away, s, 4.5f);
        int maxes = 0;
        Run(back, zone, s, 1.2f, c::Event::Max, &maxes);
        Check("window: back in the zone while it falls, MAX again", back.Ready() && maxes == 1);
    }
    {
        // A charged punch spends it; both triggers again for the next.
        c::Charge ch;
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 2.0f);
        ch.Spend();
        Check("spend: the punch spends it", !ch.Ready() && ch.state() == c::State::Idle);
        Run(ch, zone, s, 2.0f);
        Check("spend: not again with the triggers still down", !ch.Ready() && ch.spent());
        ch.Update(Hands(true, false, false, false), s);
        ch.Update(Hands(true, true, false, false), s);
        Run(ch, zone, s, 2.0f);
        Check("spend: again after a trigger is let go and pressed", ch.Ready());
    }
}

void TestRule() {
    // The game's real flags (AnimalKind.h), and EliteBoss.h's names.
    const auto flags = [](int32_t a) { return animal::kTable[a].flags; };
    Check("rule: a skirmisher dies of it", c::OutcomeFor(flags(0), 0) == c::Outcome::Kill);
    Check("rule: a bandit spearman dies of it", c::OutcomeFor(flags(49), 49) == c::Outcome::Kill);
    Check("rule: a heavy axeman (a normal brute) dies of it",
          c::OutcomeFor(flags(44), 44) == c::Outcome::Kill);
    Check("rule: an elite swordsman does not", c::OutcomeFor(flags(41), 41) == c::Outcome::Strong);
    Check("rule: the Khan (a boss) does not", c::OutcomeFor(flags(7), 7) == c::Outcome::Strong);
    Check("rule: a samurai duelist does not", c::OutcomeFor(flags(13), 13) == c::Outcome::Strong);
    Check("rule: an Oni elite does not",
          c::OutcomeFor(flags(69) | eliteboss::kOniElite, 69) == c::Outcome::Strong);
    Check("rule: the kill is his health and one", Near(c::Amount(c::Outcome::Kill, 80.0f, 40.0f, 6.0f), 81.0f));
    Check("rule: health not known: the punch", Near(c::Amount(c::Outcome::Kill, NAN, 40.0f, 6.0f), 6.0f));
    Check("rule: an elite takes twice the katana's hit",
          Near(c::Amount(c::Outcome::Strong, 300.0f, 40.0f, 6.0f), 80.0f));
    Check("rule: never less than the punch", Near(c::Amount(c::Outcome::Strong, 300.0f, 1.0f, 6.0f), 6.0f));
    Check("rule: not one hit for an elite at full health",
          c::Amount(c::Outcome::Strong, 300.0f, 40.0f, 6.0f) < 300.0f);
}

void Fly(l::Flight& f, float seconds, float place[2], float gameSpeed = 0.0f) {
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>(std::lround(seconds / dt));
    for (int i = 0; i < frames; ++i) {
        const float next[2] = {place[0] + f.way[0] * gameSpeed * dt, place[1] + f.way[1] * gameSpeed * dt};
        float add[2];
        l::Step(f, place, next, dt, add);
        place[0] = next[0] + add[0];
        place[1] = next[1] + add[1];
    }
}

void TestLaunch() {
    Check("launch: the profile starts at 0 and ends at the distance",
          Near(l::Profile(0.0f, 0.6f, 600.0f), 0.0f) && Near(l::Profile(0.6f, 0.6f, 600.0f), 600.0f) &&
              Near(l::Profile(5.0f, 0.6f, 600.0f), 600.0f));
    Check("launch: eased out (three quarters at half the time)",
          Near(l::Profile(0.3f, 0.6f, 600.0f), 450.0f));
    const float start[3] = {1000.0f, 2000.0f, 50.0f};
    const float way[2] = {3.0f, 4.0f};
    {
        l::Flight f;
        Check("launch: begins", l::Begin(&f, 0x1234, start, way, 600.0f, 0.6f) && f.pushing &&
                                    Near(f.way[0], 0.6f) && Near(f.way[1], 0.8f));
        float place[2] = {start[0], start[1]};
        Fly(f, 0.3f, place);
        Check("launch: still pushing half way", f.pushing && f.pushed > 400.0f && f.pushed < 500.0f);
        Fly(f, 0.4f, place);
        Check("launch: the whole distance in the open", !f.pushing && !f.walled &&
                                                            Near(f.pushed, 600.0f, 0.5f) &&
                                                            Near(f.travelled, 600.0f, 0.5f) &&
                                                            Near(f.along, 600.0f, 0.5f));
        Check("launch: along the way", Near(place[0], start[0] + 360.0f, 0.5f) &&
                                           Near(place[1], start[1] + 480.0f, 0.5f));
        Check("launch: fast at first (twice the mean)", f.peak > 1800.0f && f.peak <= 2000.0f + 1.0f);
        Check("launch: followed after the push", !l::Over(f));
        Fly(f, 0.6f, place);
        Check("launch: then over", l::Over(f));
    }
    {
        l::Flight f;
        l::Begin(&f, 0x1234, start, way, 600.0f, 0.6f);
        l::SetWall(f, 300.0f);
        float place[2] = {start[0], start[1]};
        Fly(f, 1.5f, place);
        Check("launch: stops short of a wall", f.walled && !f.pushing &&
                                                    Near(f.along, 300.0f - l::kStandOff, 0.5f));
        Check("launch: never through it", f.along < 300.0f);
    }
    {
        // The game's own reaction moves him too: the wall stop counts it.
        l::Flight f;
        l::Begin(&f, 0x1234, start, way, 600.0f, 0.6f);
        l::SetWall(f, 400.0f);
        float place[2] = {start[0], start[1]};
        for (int i = 0; i < 200 && f.pushing; ++i) {
            Fly(f, 1.0f / 60.0f, place, 300.0f);
        }
        Check("launch: the game's steps count toward the wall",
              f.walled && f.along <= 400.0f - l::kStandOff + 0.5f && f.game > 0.0f &&
                  f.pushed < 400.0f - l::kStandOff - 1.0f);
    }
    {
        l::Flight f;
        l::Begin(&f, 0x1234, start, way, 600.0f, 0.6f);
        l::SetWall(f, 500.0f);
        l::SetWall(f, 900.0f);
        Check("launch: the nearest wall is kept", Near(f.wall, 500.0f));
        float here[3] = {start[0], start[1], start[2]}, from[3], to[3];
        Check("launch: the wall ray at his hips, as far as the push goes and the stand-off",
              l::WallRay(f, here, from, to) && Near(from[2], start[2] + l::kRayHeight) &&
                  Near(std::hypot(to[0] - from[0], to[1] - from[1]), 600.0f + l::kStandOff, 0.5f));
        Fly(f, 1.0f, here);
        Check("launch: no wall ray once it stops", !l::WallRay(f, here, from, to));
    }
    {
        l::Flight f;
        const float none[2] = {0.0f, 0.0f};
        Check("launch: no way, no flight", !l::Begin(&f, 0x1234, start, none, 600.0f, 0.6f));
        Check("launch: nobody, no flight", !l::Begin(&f, 0, start, way, 600.0f, 0.6f));
        Check("launch: no time, no flight", !l::Begin(&f, 0x1234, start, way, 600.0f, 0.0f));
        Check("launch: a distance of 0 only follows him",
              l::Begin(&f, 0x1234, start, way, 0.0f, 0.6f) && !f.pushing);
    }
    {
        l::Flight f;
        l::Begin(&f, 0x1234, start, way, 600.0f, 0.6f);
        float place[2] = {start[0], start[1]};
        float add[2];
        l::Step(f, place, place, 0.5f, add);  // his first update: its dt is not known
        Check("launch: the first update pushes nothing", Near(add[0], 0.0f) && Near(add[1], 0.0f));
        l::Step(f, place, place, 5.0f, add);  // a long pause: one step at most
        Check("launch: a long gap is one short step", Near(f.elapsed, l::kLongestStep));
    }
    {
        l::Table t;
        for (uint64_t who = 1; who <= 4; ++who) {
            l::Begin(t.Add(who), who, start, way, 600.0f, 0.6f);
        }
        Check("launch: four at once", t.Count() == 4 && t.Find(1) && t.Find(4));
        l::Begin(t.Add(2), 2, start, way, 300.0f, 0.6f);
        Check("launch: the same man again replaces his own", t.Count() == 4 && Near(t.Find(2)->distance, 300.0f));
        l::Begin(t.Add(5), 5, start, way, 600.0f, 0.6f);
        Check("launch: a fifth takes the oldest", t.Count() == 4 && !t.Find(1) && t.Find(5));
        t.Remove(5);
        Check("launch: removed", t.Count() == 3 && !t.Find(5));
    }
}

}  // namespace

int main() {
    TestConfig();
    TestZone();
    TestOrder();
    TestRamp();
    TestCancel();
    TestRule();
    TestLaunch();
    std::printf("charge_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
