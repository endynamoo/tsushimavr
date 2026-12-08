// Offline checks for the fist gate (src/game/FistGate.h, the owner 2026-12-08): the fist per
// hand with its hysteresis, the hand-to-hand stance (both hands empty fists), punches only from a
// fist in the stance, and the grab suppression decision; hand_to_hand.txt's switches.
//
//   build\bin\fist_gate_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/FistGate.h"
#include "game/HeadKnock.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace h = tsv::handtohand;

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

void TestFist() {
    h::Settings s;
    h::Fist f;
    Check("fist: grip alone is no fist", !f.Update(1.0f, 0.0f, 1000, s));
    Check("fist: trigger alone is no fist", !f.Update(0.0f, 1.0f, 1010, s));
    Check("fist: both under enter is no fist", !f.Update(0.5f, 0.5f, 1020, s));
    Check("fist: both past enter close it", f.Update(0.7f, 0.7f, 1030, s));
    Check("fist: past stay it stays", f.Update(0.4f, 0.4f, 1040, s));
    Check("fist: a slip keeps it at first", f.Update(0.1f, 0.7f, 1050, s));
    Check("fist: a slip under slip ms keeps it", f.Update(0.1f, 0.7f, 1050 + 100, s));
    Check("fist: back past stay keeps it", f.Update(0.7f, 0.7f, 1160, s));
    Check("fist: a new slip starts its clock", f.Update(0.1f, 0.1f, 1170, s));
    Check("fist: still closed under 150 ms", f.Update(0.1f, 0.1f, 1300, s));
    Check("fist: opens after 150 ms", !f.Update(0.1f, 0.1f, 1320, s));
    Check("fist: re-closing needs enter, not stay", !f.Update(0.5f, 0.5f, 1330, s));
}

void TestStance() {
    h::Settings s;
    h::Gate g;
    const float open[2] = {0.0f, 0.0f};
    const float full[2] = {1.0f, 1.0f};
    const float leftOnly[2] = {1.0f, 0.0f};
    const bool empty[2] = {true, true};
    const bool rightHolds[2] = {true, false};
    h::Output o = g.Update(open, open, empty, true, 1000, s);
    Check("stance: open hands, no stance", !o.stance && o.event == h::Event::None);
    o = g.Update(leftOnly, leftOnly, empty, true, 1010, s);
    Check("stance: one fist is not the stance", !o.stance && o.fist[0] && !o.fist[1]);
    Check("stance: one fist cannot punch", !h::MayPunch(s, o.stance, o.fist[0]));
    o = g.Update(full, full, rightHolds, true, 1020, s);
    Check("stance: both fists with a hand holding something: no stance", !o.stance);
    o = g.Update(full, full, empty, false, 1030, s);
    Check("stance: unknown hands: no stance", !o.stance);
    o = g.Update(full, full, empty, true, 1040, s);
    Check("stance: both empty fists enter it", o.stance && o.event == h::Event::Entered);
    Check("stance: a fist may punch in it", h::MayPunch(s, o.stance, o.fist[1]));
    Check("stance: an open hand never punches", !h::MayPunch(s, o.stance, false));
    o = g.Update(full, full, empty, true, 1050, s);
    Check("stance: lasts, no second event", o.stance && o.event == h::Event::None);
    const float rightSlip[2] = {1.0f, 0.1f};
    o = g.Update(rightSlip, full, empty, true, 1060, s);
    Check("stance: a brief slip keeps it", o.stance);
    o = g.Update(full, full, empty, true, 1100, s);
    Check("stance: the slip healed", o.stance);
    o = g.Update(rightSlip, full, empty, true, 1200, s);
    o = g.Update(rightSlip, full, empty, true, 1400, s);
    Check("stance: an opened hand leaves it", !o.stance && o.event == h::Event::Left &&
                                                  o.why == h::Why::Opened && !o.fist[1]);
    o = g.Update(full, full, empty, true, 1500, s);
    Check("stance: re-entered", o.stance && o.event == h::Event::Entered);
    o = g.Update(full, full, rightHolds, true, 1510, s);
    Check("stance: a hand that holds something leaves it at once",
          !o.stance && o.event == h::Event::Left && o.why == h::Why::Holds);
    h::Settings off;
    off.on = false;
    h::Gate g2;
    o = g2.Update(full, full, empty, true, 1000, off);
    Check("stance: gate off, never a stance", !o.stance && !o.suppress[0] && !o.suppress[1] &&
                                                 !o.stripTriggers);
    Check("punch: gate off, any closed fist punches as before", h::MayPunch(off, false, true));
    Check("punch: gate off, an open hand does not", !h::MayPunch(off, false, false));
}

void TestSuppress() {
    h::Settings s;
    Check("grab: open empty hand, no stance: grabs", !h::SuppressGrab(s, false, true, 0.0f));
    Check("grab: in the stance: nothing grabs", h::SuppressGrab(s, true, true, 0.0f));
    Check("grab: in the stance, even a hand reported busy", h::SuppressGrab(s, true, false, 0.0f));
    Check("grab: empty hand, trigger squeezed first: a fist forming, no grab",
          h::SuppressGrab(s, false, true, 0.9f));
    Check("grab: trigger light: grabs", !h::SuppressGrab(s, false, true, 0.3f));
    Check("grab: a hand that holds something with its trigger (pinch): its grip still works",
          !h::SuppressGrab(s, false, false, 0.9f));
    h::Settings noForm;
    noForm.form = false;
    Check("grab: fist_form off: trigger-first grabs", !h::SuppressGrab(noForm, false, true, 0.9f));
    Check("grab: fist_form off: the stance still suppresses", h::SuppressGrab(noForm, true, true, 0.0f));
    h::Settings off;
    off.on = false;
    Check("grab: gate off: never suppressed", !h::SuppressGrab(off, true, true, 1.0f));

    h::Gate g;
    const float full[2] = {1.0f, 1.0f};
    const bool empty[2] = {true, true};
    h::Output o = g.Update(full, full, empty, true, 1000, s);
    Check("grab: the gate's output suppresses both in the stance",
          o.suppress[0] && o.suppress[1] && o.stripTriggers);
    const float gripOnly[2] = {1.0f, 0.0f};
    const float noTrig[2] = {0.0f, 0.0f};
    h::Gate g2;
    o = g2.Update(gripOnly, noTrig, empty, true, 1000, s);
    Check("grab: grip alone, no stance: the grab goes on", !o.suppress[0] && !o.stripTriggers);
}

void TestConfig() {
    const unarmed::Config plain = unarmed::Parse(true, "");
    Check("config: fist_gate and fist_form on by default", plain.gate.on && plain.gate.form);
    const unarmed::Config gateOff = unarmed::Parse(true, "fist_gate off");
    Check("config: fist_gate off turns the gate off, not the file", gateOff.on && !gateOff.gate.on);
    const unarmed::Config formOff = unarmed::Parse(true, "fist_form off\nfist_gate on");
    Check("config: fist_form off", formOff.on && formOff.gate.on && !formOff.gate.form);
    Check("config: a bare off still turns the file off", !unarmed::Parse(true, "off").on);
    const unarmed::Config bare = unarmed::Parse(true, "fist_gate");
    Check("config: fist_gate without a word keeps the default", bare.gate.on);
}

void TestHeadKnock() {
    namespace k = tsv::headknock;
    const unarmed::Config plain = unarmed::Parse(true, "");
    const weapon::SpeedBand band = unarmed::BandOf(plain);
    Check("head: the heavy attack's force is the katana's scale at heavy::kTwoHandSpeed",
          std::fabs(k::HeavyScale() - damage::SpeedScale(heavy::kTwoHandSpeed)) < 1e-5f);
    const float t = k::Threshold(band);
    Check("head: the threshold reaches that force on the fist's band",
          weapon::ScaleAt(band, t) >= k::HeavyScale() - 1e-4f &&
              weapon::ScaleAt(band, t - 5.0f) < k::HeavyScale());
    Check("head: today 2500 cm/s is the katana's firm, so the fist's firm (700)",
          std::fabs(t - 700.0f) < 1.0f);
    Check("head: the inverse holds over the band",
          std::fabs(weapon::ScaleAt(band, k::SpeedFor(band, 1.3f)) - 1.3f) < 1e-3f &&
              std::fabs(weapon::ScaleAt(band, k::SpeedFor(band, 0.8f)) - 0.8f) < 1e-3f);
    const float head = 170.0f, body = 120.0f;
    using R = k::Result;
    using eliteboss::Rank;
    Check("head: a hard punch to the head knocks a normal enemy down",
          k::Decide(plain.head, head, 900.0f, band, Rank::Normal, false, false) == R::Knock);
    Check("head: an elite too", k::Decide(plain.head, head, 900.0f, band, Rank::Elite, false, false) == R::Knock);
    Check("head: a boss takes a heavy stagger",
          k::Decide(plain.head, head, 900.0f, band, Rank::Boss, false, false) == R::Stagger);
    Check("head: at the threshold it counts", k::Decide(plain.head, head, t, band, Rank::Normal, false, false) == R::Knock);
    Check("head: a soft punch does not",
          k::Decide(plain.head, head, 500.0f, band, Rank::Normal, false, false) == R::TooSoft);
    Check("head: the body does not", k::Decide(plain.head, body, 2000.0f, band, Rank::Normal, false, false) == R::NotHead);
    Check("head: unknown height is the body",
          k::Decide(plain.head, NAN, 2000.0f, band, Rank::Normal, false, false) == R::NotHead);
    Check("head: an animal does not", k::Decide(plain.head, head, 2000.0f, band, Rank::Normal, true, false) == R::Animal);
    Check("head: a killing punch leaves him to the death ragdoll",
          k::Decide(plain.head, head, 2000.0f, band, Rank::Normal, false, true) == R::Killed);
    Check("head: NaN speed is too soft", k::Decide(plain.head, head, NAN, band, Rank::Normal, false, false) == R::TooSoft);
    const unarmed::Config off = unarmed::Parse(true, "head_ragdoll off");
    Check("head: head_ragdoll off", off.on && !off.head.on &&
                                        k::Decide(off.head, head, 2000.0f, band, Rank::Normal, false, false) == R::Off);
    Check("head: on by default, 1.5 m", plain.head.on && std::fabs(plain.head.knock - 1.5f) < 1e-5f);
    const unarmed::Config far = unarmed::Parse(true, "head_knock 3");
    Check("head: head_knock 3", std::fabs(far.head.knock - 3.0f) < 1e-5f);
    Check("head: head_knock out of range keeps 1.5",
          std::fabs(unarmed::Parse(true, "head_knock 20").head.knock - 1.5f) < 1e-5f);
    Check("head: knock distances (normal, elite half, boss none)",
          std::fabs(k::KnockDistance(plain.head, Rank::Normal) - 150.0f) < 1e-3f &&
              std::fabs(k::KnockDistance(plain.head, Rank::Elite) - 75.0f) < 1e-3f &&
              k::KnockDistance(plain.head, Rank::Boss) == 0.0f);
    const unarmed::Config faster = unarmed::Parse(true, "light 400 firm 900 hard 1300");
    Check("head: the threshold follows the fist's band (firm 900)",
          std::fabs(k::Threshold(unarmed::BandOf(faster)) - 900.0f) < 1.0f);
}

}  // namespace

int main() {
    TestFist();
    TestStance();
    TestSuppress();
    TestConfig();
    TestHeadKnock();
    std::printf("fist_gate_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
