// Offline checks for the game's own item grants blocked at the source (src/game/ItemGrants.h):
// items.txt's words, the gear kinds' groups and the verdict per grant.
//   build\bin\item_grants_selftest.exe

#include <cstdio>
#include <string>

#include "game/ItemGrants.h"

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

namespace ig = tsv::itemgrants;

void TestParse() {
    Check("parse: no file is block", ig::Parse("").mode == ig::Mode::Block);
    Check("parse: grants block", ig::Parse("grants block\n").mode == ig::Mode::Block);
    Check("parse: grants blockall", ig::Parse("grants blockall\n").mode == ig::Mode::BlockAll);
    Check("parse: grants allow", ig::Parse("grants allow").mode == ig::Mode::Allow);
    Check("parse: bare probe", ig::Parse("probe").mode == ig::Mode::Probe);
    Check("parse: comment skipped", ig::Parse("# grants allow\ngrants block").mode == ig::Mode::Block);
    Check("parse: last word wins", ig::Parse("grants allow\ngrants blockall").mode == ig::Mode::BlockAll);
    const ig::Config c = ig::Parse("grants maybe");
    Check("parse: unknown word noted", c.unknown && c.mode == ig::Mode::Block);
    Check("parse: known words not noted", !ig::Parse("grants block # the default").unknown);
}

void TestGroups() {
    Check("group: HeadHelmet01 worn", ig::GroupOf(0) == ig::Group::Worn);
    Check("group: HeadHashihimeMask worn", ig::GroupOf(160) == ig::Group::Worn);
    Check("group: first charm", ig::GroupOf(161) == ig::Group::Charm);
    Check("group: LegendaryCharm05 charm", ig::GroupOf(190) == ig::Group::Charm);
    Check("group: ChestSamurai armour", ig::GroupOf(270) == ig::Group::Armour);
    Check("group: ChestTraveler armour", ig::GroupOf(281) == ig::Group::Armour);
    Check("group: ChestSakaiYoung armour", ig::GroupOf(291) == ig::Group::Armour);
    Check("group: SwordKatana weapon", ig::GroupOf(294) == ig::Group::Weapon);
    Check("group: SayaStandard weapon", ig::GroupOf(301) == ig::Group::Weapon);
    Check("group: Longbow weapon", ig::GroupOf(309) == ig::Group::Weapon);
    Check("group: Grapple tool", ig::GroupOf(313) == ig::Group::Tool);
    Check("group: UltimateFlurry ability", ig::GroupOf(326) == ig::Group::Ability);
    Check("group: Saddle horse", ig::GroupOf(333) == ig::Group::Horse);
    Check("group: HorseArmor horse", ig::GroupOf(334) == ig::Group::Horse);
    Check("group: Saddlebag other", ig::GroupOf(335) == ig::Group::Other);
    Check("group: out of range other", ig::GroupOf(336) == ig::Group::Other && ig::GroupOf(-1) == ig::Group::Other);
    Check("default: armour blocked", ig::BlockedByDefault(281));
    Check("default: katana kept", !ig::BlockedByDefault(294));
    Check("default: bow kept", !ig::BlockedByDefault(307));
}

ig::Grant G(int kind, bool acquire = true, bool owned = false, bool ours = false) {
    ig::Grant g;
    g.kind = kind;
    g.acquire = acquire;
    g.ownedNow = owned;
    g.ours = ours;
    return g;
}

void TestDecide() {
    using ig::Decide;
    using ig::Mode;
    using ig::Verdict;
    Check("decide: armour blocked", Decide(Mode::Block, G(281)) == Verdict::Block);
    Check("decide: charm blocked", Decide(Mode::Block, G(170)) == Verdict::Block);
    Check("decide: mask blocked", Decide(Mode::Block, G(150)) == Verdict::Block);
    Check("decide: saddle blocked", Decide(Mode::Block, G(333)) == Verdict::Block);
    Check("decide: katana passes under block", Decide(Mode::Block, G(294)) == Verdict::Pass);
    Check("decide: katana blocked under blockall", Decide(Mode::BlockAll, G(294)) == Verdict::Block);
    Check("decide: allow passes", Decide(Mode::Allow, G(281)) == Verdict::Pass);
    Check("decide: probe would block", Decide(Mode::Probe, G(281)) == Verdict::WouldBlock);
    Check("decide: probe passes a weapon", Decide(Mode::Probe, G(294)) == Verdict::Pass);
    Check("decide: the mod's own passes", Decide(Mode::BlockAll, G(281, true, false, true)) == Verdict::Pass);
    Check("decide: a take-away passes", Decide(Mode::BlockAll, G(281, false)) == Verdict::Pass);
    Check("decide: owned already passes", Decide(Mode::Block, G(281, true, true)) == Verdict::Pass);
    Check("decide: not a kind passes", Decide(Mode::BlockAll, G(400)) == Verdict::Pass &&
                                           Decide(Mode::BlockAll, G(-1)) == Verdict::Pass);
}

}  // namespace

int main() {
    TestParse();
    TestGroups();
    TestDecide();
    std::printf("item_grants_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
