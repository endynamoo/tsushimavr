// Offline checks for the fist gate (src/game/FistGate.h, the owner 2026-12-08): the fist per
// hand with its hysteresis, punches only from a free fist (the other hand may hold a weapon), the
// full stance (both free fists), and the grab suppression decision; hand_to_hand.txt's switches.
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

void TestHands() {
    h::Settings s;
    const float full[2] = {1.0f, 1.0f};
    const float open[2] = {0.0f, 0.0f};
    const bool empty[2] = {true, true};
    const bool rightHolds[2] = {true, false};  // [0] left empty, [1] right holds the katana
    const bool leftHolds[2] = {false, true};
    {
        h::Gate g;
        // The katana in the right hand (its grip and trigger held as it is), the left a fist.
        const h::Output o = g.Update(full, full, rightHolds, true, 1000, s);
        Check("hands: weapon in the right, the left fist punches", o.punch[0] && !o.punch[1]);
        Check("hands: the left fist's grip takes nothing, the weapon hand's works",
              o.suppress[0] && !o.suppress[1]);
        Check("hands: the left fist's trigger stays off the pad, the weapon hand's does not",
              o.stripTrigger[0] && !o.stripTrigger[1]);
        Check("hands: one free fist is no full stance", !o.stance);
        Check("hands: the left free fist is said", o.handEvent[0] == h::Event::Entered &&
                                                       o.handEvent[1] == h::Event::None);
    }
    {
        h::Gate g;
        const h::Output o = g.Update(full, full, leftHolds, true, 1000, s);
        Check("hands: weapon in the left, the right fist punches", !o.punch[0] && o.punch[1]);
        Check("hands: weapon in the left, only the right grip is kept",
              !o.suppress[0] && o.suppress[1]);
    }
    {
        h::Gate g;
        const float leftOpen[2] = {0.0f, 1.0f};
        const h::Output o = g.Update(leftOpen, leftOpen, rightHolds, true, 1000, s);
        Check("hands: an open free hand never punches", !o.punch[0] && !o.punch[1]);
        Check("hands: an open free hand grabs", !o.suppress[0]);
        Check("hands: MayPunch: an open hand never", !h::MayPunch(s, true, false) &&
                                                         !h::MayPunch(s, false, true));
    }
    {
        h::Gate g;
        const float gripOnly[2] = {1.0f, 0.0f};
        const float noTrigger[2] = {0.0f, 0.0f};
        const h::Output o = g.Update(gripOnly, noTrigger, empty, true, 1000, s);
        Check("hands: grip alone is no fist, its grab goes on", !o.punch[0] && !o.suppress[0]);
    }
    {
        h::Gate g;
        h::Output o = g.Update(open, open, empty, true, 1000, s);
        Check("stance: open hands, nothing", !o.stance && !o.punch[0] && !o.punch[1]);
        o = g.Update(full, full, empty, false, 1010, s);
        Check("stance: unknown hands: no punches", !o.stance && !o.punch[0] && !o.punch[1] &&
                                                     !o.suppress[0]);
        o = g.Update(full, full, empty, true, 1020, s);
        Check("stance: both free fists are the full stance",
              o.stance && o.event == h::Event::Entered && o.punch[0] && o.punch[1] &&
                  o.suppress[0] && o.suppress[1] && o.stripTrigger[0] && o.stripTrigger[1]);
        o = g.Update(full, full, empty, true, 1030, s);
        Check("stance: lasts, no second event", o.stance && o.event == h::Event::None &&
                                                    o.handEvent[0] == h::Event::None);
        const float rightSlip[2] = {1.0f, 0.1f};
        o = g.Update(rightSlip, full, empty, true, 1040, s);
        Check("stance: a brief slip keeps it", o.stance && o.punch[1]);
        o = g.Update(full, full, empty, true, 1080, s);
        o = g.Update(rightSlip, full, empty, true, 1200, s);
        o = g.Update(rightSlip, full, empty, true, 1400, s);
        Check("stance: an opened hand leaves it, the other still punches",
              !o.stance && o.event == h::Event::Left && o.why == h::Why::Opened && !o.punch[1] &&
                  o.punch[0] && o.handEvent[1] == h::Event::Left);
        o = g.Update(full, full, empty, true, 1500, s);
        Check("stance: re-entered", o.stance && o.event == h::Event::Entered);
        o = g.Update(full, full, rightHolds, true, 1510, s);
        Check("stance: a hand that holds something leaves it at once",
              !o.stance && o.event == h::Event::Left && o.why == h::Why::Holds && o.punch[0] &&
                  !o.punch[1]);
    }
    {
        h::Settings off;
        off.on = false;
        h::Gate g;
        const h::Output o = g.Update(full, full, empty, true, 1000, off);
        Check("off: never a stance, nothing kept", !o.stance && !o.suppress[0] && !o.suppress[1] &&
                                                     !o.stripTrigger[0] && !o.punch[0]);
        Check("off: any closed fist punches as before", h::MayPunch(off, false, true));
        Check("off: an open hand does not", !h::MayPunch(off, false, false));
    }
}

void TestSuppress() {
    h::Settings s;
    Check("grab: open empty hand grabs", !h::SuppressGrab(s, true, false, 0.0f));
    Check("grab: a free fist takes nothing", h::SuppressGrab(s, true, true, 1.0f));
    Check("grab: a hand that holds something is never kept", !h::SuppressGrab(s, false, true, 1.0f));
    Check("grab: empty hand, trigger squeezed first: a fist forming, no grab",
          h::SuppressGrab(s, true, false, 0.9f));
    Check("grab: trigger light: grabs", !h::SuppressGrab(s, true, false, 0.3f));
    Check("grab: a hand that holds something with its trigger (pinch): its grip still works",
          !h::SuppressGrab(s, false, false, 0.9f));
    h::Settings noForm;
    noForm.form = false;
    Check("grab: fist_form off: trigger-first grabs", !h::SuppressGrab(noForm, true, false, 0.9f));
    Check("grab: fist_form off: a free fist still takes nothing", h::SuppressGrab(noForm, true, true, 1.0f));
    h::Settings off;
    off.on = false;
    Check("grab: gate off: never suppressed", !h::SuppressGrab(off, true, true, 1.0f));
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
    const float head = 170.0f, body = 120.0f;
    using R = k::Result;
    using eliteboss::Rank;
    Check("head: head_speed 35 by default", std::fabs(plain.head.speed - 35.0f) < 1e-5f);
    Check("head: a 40 cm/s punch to the head knocks a normal enemy down",
          k::Decide(plain.head, head, 40.0f, Rank::Normal, false, false) == R::Knock);
    Check("head: at 35 it counts", k::Decide(plain.head, head, 35.0f, Rank::Normal, false, false) == R::Knock);
    Check("head: under 35 it does not",
          k::Decide(plain.head, head, 30.0f, Rank::Normal, false, false) == R::TooSoft);
    Check("head: an elite too", k::Decide(plain.head, head, 500.0f, Rank::Elite, false, false) == R::Knock);
    Check("head: a boss takes a heavy stagger",
          k::Decide(plain.head, head, 500.0f, Rank::Boss, false, false) == R::Stagger);
    Check("head: the body does not", k::Decide(plain.head, body, 2000.0f, Rank::Normal, false, false) == R::NotHead);
    Check("head: unknown height is the body",
          k::Decide(plain.head, NAN, 2000.0f, Rank::Normal, false, false) == R::NotHead);
    Check("head: an animal does not", k::Decide(plain.head, head, 2000.0f, Rank::Normal, true, false) == R::Animal);
    Check("head: a killing punch leaves him to the death ragdoll",
          k::Decide(plain.head, head, 2000.0f, Rank::Normal, false, true) == R::Killed);
    Check("head: NaN speed is too soft", k::Decide(plain.head, head, NAN, Rank::Normal, false, false) == R::TooSoft);
    const unarmed::Config off = unarmed::Parse(true, "head_ragdoll off");
    Check("head: head_ragdoll off", off.on && !off.head.on &&
                                        k::Decide(off.head, head, 2000.0f, Rank::Normal, false, false) == R::Off);
    const unarmed::Config twenty = unarmed::Parse(true, "head_speed 20");
    Check("head: head_speed 20", std::fabs(twenty.head.speed - 20.0f) < 1e-5f &&
                                     k::Decide(twenty.head, head, 25.0f, Rank::Normal, false, false) == R::Knock);
    Check("head: head_speed out of range keeps 35",
          std::fabs(unarmed::Parse(true, "head_speed 5").head.speed - 35.0f) < 1e-5f &&
              std::fabs(unarmed::Parse(true, "head_speed 3000").head.speed - 35.0f) < 1e-5f);
    Check("head: on by default, 1.5 m", plain.head.on && std::fabs(plain.head.knock - 1.5f) < 1e-5f);
    Check("head: head_knock 3", std::fabs(unarmed::Parse(true, "head_knock 3").head.knock - 3.0f) < 1e-5f);
    Check("head: head_knock out of range keeps 1.5",
          std::fabs(unarmed::Parse(true, "head_knock 20").head.knock - 1.5f) < 1e-5f);
    Check("head: knock distances (normal, elite half, boss none)",
          std::fabs(k::KnockDistance(plain.head, Rank::Normal) - 150.0f) < 1e-3f &&
              std::fabs(k::KnockDistance(plain.head, Rank::Elite) - 75.0f) < 1e-3f &&
              k::KnockDistance(plain.head, Rank::Boss) == 0.0f);
}

}  // namespace

int main() {
    TestFist();
    TestHands();
    TestSuppress();
    TestConfig();
    TestHeadKnock();
    std::printf("fist_gate_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
