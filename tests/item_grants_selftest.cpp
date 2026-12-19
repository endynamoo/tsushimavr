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

namespace hn = tsv::hudnotice;

void TestNotices() {
    // The kinds' names: the exe's table (+0x17BC2A0), spot checks at both ends and the known ones.
    Check("notice: 83 kinds", hn::kKinds == 83);
    Check("notice: names", std::string(hn::KindName(0)) == "SimpleDialog" &&
                               std::string(hn::KindName(2)) == "AmmoUnlocked" &&
                               std::string(hn::KindName(42)) == "GhostToolUnlockReminder" &&
                               std::string(hn::KindName(54)) == "Tutorial" &&
                               std::string(hn::KindName(82)) == "LegendsSecretSkin" &&
                               std::string(hn::KindName(83)) == "?" && std::string(hn::KindName(-1)) == "?");
    // The default set: items, unlocks and tutorials; the tickers, objectives, prompts and titles stay.
    const hn::Kinds d = hn::Kinds::Defaults();
    const int stamped[] = {1, 2, 3, 4, 5, 11, 17, 32, 42, 44, 45, 46, 47, 54, 55, 56, 78};
    bool all = true;
    for (int k : stamped) all = all && d.Has(k);
    Check("notice: item, unlock and tutorial kinds stamped", all);
    Check("notice: default count", d.Count() == 23);
    // Bout 407 (the owner: the big white resource banner blocks the view): the pick-up tickers are stamped.
    Check("notice: pick-up tickers stamped", d.Has(26) && d.Has(27) && d.Has(28) && d.Has(29) && d.Has(30) && d.Has(52));
    Check("notice: objectives kept", !d.Has(35) && !d.Has(36) && !d.Has(34));
    Check("notice: prompts and dialog kept", !d.Has(0) && !d.Has(9) && !d.Has(10) && !d.Has(15));
    Check("notice: a place's name: kept, and known while it is up",
          !d.Has(75) && !d.Has(76) && !d.Has(77) && hn::RegionKind(76) && hn::RegionKind(77) && !hn::RegionKind(78) &&
              hn::RegionUp(1000, 1000) && hn::RegionUp(1000, 8000) && !hn::RegionUp(1000, 8500) && !hn::RegionUp(0, 5));
    Check("notice: story titles kept", !d.Has(68) && !d.Has(70) && !d.Has(6) && !d.Has(7));
    Check("notice: groups", hn::GroupOf(1) == hn::Group::Item && hn::GroupOf(2) == hn::Group::Unlock &&
                                hn::GroupOf(54) == hn::Group::Tutorial && hn::GroupOf(36) == hn::Group::Other);
    // A kind by number or by name.
    Check("notice: kind by number", hn::KindFromWord("54") == 54 && hn::KindFromWord("0") == 0);
    Check("notice: kind by name", hn::KindFromWord("showstopper") == 6 &&
                                      hn::KindFromWord("AmmoUnlocked") == 2);
    Check("notice: not a kind", hn::KindFromWord("83") == -1 && hn::KindFromWord("banana") == -1 &&
                                    hn::KindFromWord("") == -1 && hn::KindFromWord("Tutorials") == -1);
    // items.txt's notice words.
    const ig::Config none = ig::Parse("");
    Check("notice parse: no file stamps", none.notices == hn::Mode::Stamp && none.kinds.Count() == 23);
    Check("notice parse: shipped text", !ig::Parse("grants block\nnotices stamp\n").unknown &&
                                            ig::Parse("grants block\nnotices stamp\n").mode == ig::Mode::Block);
    Check("notice parse: keep", ig::Parse("notices keep").notices == hn::Mode::Keep);
    const ig::Config probe = ig::Parse("grants block\nnotices probe");
    Check("notice parse: probe is the notices' here", probe.notices == hn::Mode::Probe &&
                                                         probe.mode == ig::Mode::Block && !probe.unknown);
    const ig::Config edits = ig::Parse("stamp showstopper\nshow 54 # the tutorials back\nstamp 6");
    Check("notice parse: stamp and show", edits.kinds.Has(6) && !edits.kinds.Has(54) &&
                                              edits.kinds.Has(2) && !edits.unknown);
    Check("notice parse: a bad kind", ig::Parse("stamp banana").unknown);
    Check("notice parse: a word with nothing after", ig::Parse("notices").unknown && ig::Parse("show\n54").unknown);
    Check("notice parse: a bad mode", ig::Parse("notices maybe").unknown);
    // The verdict.
    Check("notice decide: stamped", hn::Decide(hn::Mode::Stamp, d, 2) == hn::Verdict::Stamp);
    Check("notice decide: other shown", hn::Decide(hn::Mode::Stamp, d, 36) == hn::Verdict::Show);
    Check("notice decide: keep shows", hn::Decide(hn::Mode::Keep, d, 2) == hn::Verdict::Show);
    Check("notice decide: probe", hn::Decide(hn::Mode::Probe, d, 54) == hn::Verdict::WouldStamp &&
                                      hn::Decide(hn::Mode::Probe, d, 36) == hn::Verdict::Show);
    Check("notice decide: not a kind shown", hn::Decide(hn::Mode::Stamp, d, -1) == hn::Verdict::Show &&
                                                 hn::Decide(hn::Mode::Stamp, d, 200) == hn::Verdict::Show);
    // A stop paired with a stamped notice (PromptStopGame.cpp): within 3 s either way.
    Check("notice near", hn::Near(10000, 8000, hn::kStopPairMs) && hn::Near(8000, 10000, hn::kStopPairMs) &&
                             !hn::Near(20000, 8000, hn::kStopPairMs) && !hn::Near(5000, 0, hn::kStopPairMs));
}

}  // namespace

int main() {
    TestParse();
    TestGroups();
    TestDecide();
    TestNotices();
    std::printf("item_grants_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
