// Offline checks for the bow on the back, out of the view with the head (src/game/BowView.h,
// 2026-12-17):
// 1. head_view.txt's word `bow`, and what it must not change.
// 2. On the back: hidden after the settle, and only with the head.
// 3. The grab: shown from the very pose that takes it; hidden again after the put-away.
// 4. Dropped, thrown, another bow, no bow, no skips.
// 5. Whether the instanced twins are needed.

#include <cstdio>

#include "game/BodyView.h"
#include "game/BowView.h"
#include "game/Headwear.h"

using namespace tsv::bowview;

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

Input OnBack(uint64_t now) {
    Input in;
    in.item = 0x1000;
    in.onBack = true;
    in.headOut = true;
    in.now = now;
    return in;
}

// A bow hidden on the back at `now`.
Stowed HiddenAt(uint64_t now) {
    Stowed s;
    s.Update(OnBack(now - kSettleMs));
    s.Update(OnBack(now));
    return s;
}

void TestWord() {
    using tsv::headwear::HeadView;
    using tsv::headwear::ParseHeadView;
    Check("the default hides it", HeadView{}.bow && ParseHeadView("on\n").bow);
    const HeadView off = ParseHeadView("on\nbow off\n");
    Check("bow off leaves the head view on", !off.bow && off.on && off.unknown == 0);
    Check("bow on", ParseHeadView("bow on").bow && ParseHeadView("bow on").unknown == 0);
    Check("off before bow on is the head view's", !ParseHeadView("off\nbow on").on);
    const HeadView bad = ParseHeadView("bow maybe");
    Check("a bad value keeps the default and is told", bad.bow && bad.unknown == 2);
    Check("a change is seen", off != HeadView{});
    Check("the bodies words are read past it",
          tsv::bodyview::Parse("bow off\nbodies push").mode == tsv::bodyview::Mode::Push);
}

void TestHide() {
    Stowed s;
    Check("just on the back: settling", s.Update(OnBack(1000)) == Why::Settling && !s.hidden());
    Check("still settling", s.Update(OnBack(1000 + kSettleMs - 1)) == Why::Settling);
    Check("then hidden", s.Update(OnBack(1000 + kSettleMs)) == Why::Hidden && s.hidden());
    Check("and stays so", s.Update(OnBack(90000)) == Why::Hidden);
    Input in = OnBack(90010);
    in.headOut = false;
    Check("the view backs up: shown at once", s.Update(in) == Why::HeadShown);
    Check("the head out of the view again: hidden at once", s.Update(OnBack(90020)) == Why::Hidden);
    in = OnBack(90030);
    in.on = false;
    Check("the word off: shown", s.Update(in) == Why::Off);
    Check("and on again: hidden", s.Update(OnBack(90040)) == Why::Hidden);
    in = OnBack(90050);
    in.ready = false;
    Check("no skips: shown", s.Update(in) == Why::NoSkips);
}

void TestGrab() {
    Stowed s = HiddenAt(5000);
    Check("hidden before the grab", s.hidden());
    Input in = OnBack(5011);
    in.inHand = true;  // the grip takes it: the game still has it on the back
    Check("shown in the pose that takes it", s.Update(in) == Why::InHand);
    in.now = 5500;
    in.onBack = false;  // now on the hand's joint
    Check("shown in the hand", s.Update(in) == Why::InHand);
    in.now = 9000;
    in.inHand = false;  // let go, the game is putting it away
    Check("shown while it is put away", s.Update(in) == Why::OffBack);
    Check("back on the back: settling", s.Update(OnBack(9400)) == Why::Settling);
    Check("hidden once settled", s.Update(OnBack(9400 + kSettleMs)) == Why::Hidden);
    in = OnBack(10000);
    in.inHand = true;
    s.Update(in);
    Check("a grip that let go on the back settles again", s.Update(OnBack(10010)) == Why::Settling);
}

void TestOthers() {
    Stowed s = HiddenAt(5000);
    Input in = OnBack(5010);
    in.onBack = false;
    Check("dropped or thrown: shown", s.Update(in) == Why::OffBack);
    s = HiddenAt(5000);
    in = OnBack(5010);
    in.item = 0x2000;
    Check("another bow settles first", s.Update(in) == Why::Settling);
    in.item = 0;
    in.now = 5020;
    Check("no bow", s.Update(in) == Why::NoBow);
    in.inHand = true;
    Check("no bow, whatever the hand does", s.Update(in) == Why::NoBow);
}

// The stowed shield: the same rules, and only near the eye.
void TestShield() {
    Stowed s;
    Input in = OnBack(1000);
    in.nearEye = false;
    s.Update(in);
    in.now = 5000;
    Check("shield: clear of the view: shown", s.Update(in) == Why::Clear && !s.hidden());
    in.nearEye = true;
    in.now = 5010;
    Check("shield: near the eye: hidden at once", s.Update(in) == Why::Hidden);
    in.headOut = false;
    Check("shield: the view backed up: shown", s.Update(in) == Why::HeadShown);
    Check("near: in at kNearCm, out at kClearCm", NearView(kNearCm - 1.0f, false) && !NearView(kNearCm + 1.0f, false) &&
                                                      NearView(kClearCm - 1.0f, true) && !NearView(kClearCm, true));
    Check("near: not known is near", NearView(NAN, false) && NearView(NAN, true));
}

void TestTwins() {
    Check("a skinned bow needs no twins", !NeedsTwins(0, false));
    Check("a rigid part does", NeedsTwins(1, false));
    Check("nothing skipped in a second does", NeedsTwins(0, true));
}

}  // namespace

int main() {
    TestWord();
    TestHide();
    TestGrab();
    TestOthers();
    TestShield();
    TestTwins();
    std::printf("bow view selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
