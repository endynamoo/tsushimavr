// Offline checks for the pad presses' observer (src/feature/PadPressArbiter.h): a part's own
// presses never conflict, two parts in the same group and window do (who, which button, when),
// other groups and later presses do not, the log is one line per pair per kQuietMs with the
// quiet ones counted, and `wouldRefuse` follows the owners' priorities. It never refuses.
//   build\bin\pad_press_arbiter_selftest.exe

#include <cstdio>

#include "feature/PadPressArbiter.h"

using namespace tsv::feature::padpress;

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

void TestOwnPresses() {
    Observer o;
    bool any = false;
    // BlockHit renews LB through a parry; RealHit's finisher X while its own LB let go.
    for (uint64_t t = 0; t < 2000; t += 16) any = any || o.Note(Who::BlockHit, Button::LB, t, 300).conflict;
    Check("own: a part's renewals never conflict", !any);
    Check("own: X after its own LB", !o.Note(Who::BlockHit, Button::X, 2000, 100).conflict);
    // A shorter press of the same part does not shorten its window.
    Observer p;
    p.Note(Who::MainMenu, Button::A, 0, 1000);
    p.Note(Who::MainMenu, Button::B, 10, 120);
    Check("own: the longer window stands", p.Holder(Group::Menu, 900) == Who::MainMenu);
    Check("conflicts: none counted", o.Conflicts() == 0 && p.Conflicts() == 0);
}

void TestMenuOverlap() {
    Observer o;
    o.Note(Who::PromptStop, Button::A, 1000, 120);
    const Overlap x = o.Note(Who::GameMenu, Button::A, 1100, 120);
    Check("menu: prompt stop's A then progression's A: a conflict", x.conflict);
    Check("menu: says who and which", x.other == Who::PromptStop && x.otherButton == Button::A);
    Check("menu: says when", x.otherAt == 1000 && x.otherUntil == 1000 + 120 + kSettleMs);
    Check("menu: the higher priority would be let through", !x.wouldRefuse);
    Check("menu: logged", x.log && x.quiet == 0);
    Check("menu: the newer press holds the group", o.Holder(Group::Menu, 1150) == Who::GameMenu);
    // START and B are in the menu group too: the in-game menu's START over a held A.
    const Overlap y = o.Note(Who::PromptStop, Button::B, 1200, 120);
    Check("menu: the lower priority would be refused", y.conflict && y.wouldRefuse && y.other == Who::GameMenu);
    Check("menu: after the window, no conflict",
          !o.Note(Who::MainMenu, Button::Start, 1200 + 120 + kSettleMs, 120).conflict);
    Check("menu: counted", o.Conflicts() == 2);
}

void TestGroups() {
    Observer o;
    o.Note(Who::MainMenu, Button::A, 0, 120);
    Check("groups: X is not a menu button", !o.Note(Who::RealHit, Button::X, 10, 200).conflict);
    Check("groups: Y alone", !o.Note(Who::StoryStamp, Button::Y, 20, 400).conflict);
    Check("groups: D-pad right alone", !o.Note(Who::BladeWipe, Button::DpadRight, 30, 300).conflict);
    // LB and X: X does nothing while LB is down.
    Observer g;
    g.Note(Who::BlockHit, Button::LB, 0, 500);
    const Overlap x = g.Note(Who::RealHit, Button::X, 100, 200);
    Check("groups: another part's X under a held LB", x.conflict && x.other == Who::BlockHit &&
                                                         x.otherButton == Button::LB);
    Check("groups: equal priority would be refused", x.wouldRefuse);
    Check("groups: Y by two parts", g.Note(Who::RealHit, Button::Y, 0, 300).conflict == false &&
                                        g.Note(Who::StoryStamp, Button::Y, 50, 300).conflict);
}

void TestQuietLog() {
    Observer o;
    int logged = 0;
    uint32_t quietSaid = 0;
    for (uint64_t t = 0; t < kQuietMs; t += 100) {
        o.Note(Who::PromptStop, Button::A, t, 120);
        const Overlap x = o.Note(Who::GameMenu, Button::A, t + 10, 120);
        if (x.log) ++logged;
        // the reverse pair (prompt stop's A after progression's) is a pair of its own
    }
    Check("quiet: one line per pair in the window", logged == 1);
    o.Note(Who::PromptStop, Button::A, kQuietMs + 1000, 120);
    const Overlap later = o.Note(Who::GameMenu, Button::A, kQuietMs + 1010, 120);
    quietSaid = later.quiet;
    Check("quiet: the next line after the window", later.log);
    Check("quiet: and says how many were not logged", quietSaid == static_cast<uint32_t>(kQuietMs / 100 - 1));
}

}  // namespace

int main() {
    TestOwnPresses();
    TestMenuOverlap();
    TestGroups();
    TestQuietLog();
    std::printf("pad_press_arbiter_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
