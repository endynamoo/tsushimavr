// Offline checks for the gadgets paid with Ki (src/game/GadgetKi.h): whose price each kind of
// ammunition is, which changes of a count are a use and which are the game's own business, how many
// can be paid, what the body shows, and the two loans (an arrow, the heal's Resolve).
//
//   build\bin\gadget_ki_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>

#include "game/GadgetKi.h"
#include "game/MultiHold.h"

using namespace tsv::gadgetki;
using tsv::ki::Ability;
namespace tg = tsv::torsogadgets;
namespace ia = tsv::infinitearrows;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

void TestKinds() {
    for (int kind = 0; kind < ia::kArrowKinds; ++kind) Check("kinds: an arrow", OfKind(kind) == Ability::Arrow);
    for (int kind = 6; kind <= 9; ++kind) Check("kinds: a dart as an arrow", OfKind(kind) == Ability::Arrow);
    for (int kind = 10; kind <= 14; ++kind) Check("kinds: a bomb", OfKind(kind) == Ability::Bomb);
    Check("kinds: the kunai", OfKind(15) == Ability::Kunai);
    Check("kinds: the smoke bomb", OfKind(16) == Ability::Smoke);
    Check("kinds: the sticky bomb", OfKind(17) == Ability::Bomb);
    Check("kinds: not the fire blade, nor what is not ammunition",
          OfKind(18) == Ability::Count && OfKind(19) == Ability::Count && OfKind(47) == Ability::Count &&
              OfKind(-1) == Ability::Count);
    Check("items: each its own", OfItem(tg::Item::Gourd) == Ability::Gourd && OfItem(tg::Item::Kunai) == Ability::Kunai &&
                                     OfItem(tg::Item::Smoke) == Ability::Smoke &&
                                     OfItem(tg::Item::Sticky) == Ability::Bomb &&
                                     OfItem(tg::Item::None) == Ability::Count);
}

void TestUses() {
    Check("use: the bow's shot, as the log has it", Uses(0, 6, 5, kShotReason) == 1);
    Check("use: the game's throw of three", Uses(15, 5, 2, 0x1234) == 3);
    Check("use: another reason of the game's", Uses(13, 2, 1, 0x1234) == 1);
    Check("not: a pickup", Uses(0, 5, 8, 0x1234) == 0 && Uses(0, 5, 5, kShotReason) == 0);
    Check("not: the mod's own change", Uses(15, 5, 4, 0) == 0);
    Check("not: the horse's refill", Uses(0, 5, 2, ia::kRefillReason) == 0);
    Check("not: a story taking them all", Uses(0, 20, 0, 0x1234) == 0);
    Check("not: the fire blade, the ingredients", Uses(18, 2, 1, 0x1234) == 0 && Uses(30, 9, 8, 0x1234) == 0);
    Check("not: a count that makes no sense", Uses(0, 2, -1, kShotReason) == 0);
}

void TestPayable() {
    Check("payable: 3 Ki, 3 arrows", Payable(3.0f, 0.0f, 1.0f, false) == 3);
    Check("payable: 0.9 Ki, none", Payable(0.9f, 0.0f, 1.0f, false) == 0);
    Check("payable: 1 Ki, the fan of five", Payable(1.0f, 0.0f, 0.2f, false) == 5);
    Check("payable: 0.5 Ki, two kunai", Payable(0.5f, 0.0f, 0.2f, false) == 2);
    Check("payable: 0.19 Ki, no kunai", Payable(0.19f, 0.0f, 0.2f, false) == 0);
    Check("payable: a bomb in the other hand first", Payable(1.4f, 1.0f, 0.2f, false) == 2 &&
                                                         Payable(1.4f, 1.0f, 1.0f, false) == 0);
    Check("payable: more in the hands than there is", Payable(0.5f, 1.0f, 1.0f, false) == 0);
    Check("payable: free, or a price of 0: as many as wanted",
          Payable(0.0f, 0.0f, 1.0f, true) == -1 && Payable(0.0f, 0.0f, 0.0f, false) == -1);
    // With the hand's own limit: the fan holds what can be paid, at most five.
    namespace mh = tsv::multihold;
    Check("payable: the hand holds it", mh::Limit(mh::kMostKunai, Payable(0.65f, 0, 0.2f, false)) == 3 &&
                                            mh::Limit(mh::kMostKunai, Payable(3.0f, 0, 0.2f, false)) == 5 &&
                                            mh::Limit(mh::kMostKunai, -1) == 5);
}

// The pool itself: a fan of five is 1 Ki in all, and nothing is half spent.
void TestPool() {
    tsv::ki::Pool pool;
    tsv::ki::Config c;
    c.start = 1.0f;
    pool.Configure(c, true);
    int thrown = 0;
    for (int i = 0; i < 5; ++i) thrown += pool.Pay(Ability::Kunai, 1000) ? 1 : 0;
    Check("pool: five kunai for 1 Ki", thrown == 5 && Near(pool.Have(), 0.0f));
    Check("pool: the sixth refused, nothing taken", !pool.Pay(Ability::Kunai, 1000) && Near(pool.Have(), 0.0f));
    c.start = 0.5f;
    pool.Configure(c, true);
    thrown = 0;
    for (int i = 0; i < 5; ++i) thrown += pool.Pay(Ability::Kunai, 1000) ? 1 : 0;
    Check("pool: half a Ki throws two", thrown == 2 && Near(pool.Have(), 0.1f));
    Check("pool: not made, given back", Near(pool.Refund(Ability::Kunai), 0.2f) && Near(pool.Have(), 0.3f));
    Check("pool: an arrow at 0.3 refused", !pool.Pay(Ability::Arrow, 1000) && Near(pool.Have(), 0.3f));
}

void TestShown() {
    Check("shown: the old way, the count", ShownCount(false, 3, true) == 3 && ShownCount(false, 0, true) == 0);
    Check("shown: some, so not counted", ShownCount(true, 1, false) == -1);
    Check("shown: out of them but learned", ShownCount(true, 0, true) == -1);
    Check("shown: never learned, hidden", ShownCount(true, 0, false) == 0);
    Check("shown: not known stays so", ShownCount(true, -1, false) == -1);
}

void TestLoans() {
    Check("arrow: one given at none", LendsArrow(true, true, 0, 0, 8));
    Check("arrow: not while some are left", !LendsArrow(true, true, 0, 1, 8) && !LendsArrow(true, true, 0, -1, 8));
    Check("arrow: not without the quiver, or the old way",
          !LendsArrow(true, false, 0, 0, 8) && !LendsArrow(false, true, 0, 0, 8));
    Check("arrow: not a kind the player may carry none of, nor a bomb",
          !LendsArrow(true, true, 2, 0, 0) && !LendsArrow(true, true, 15, 0, 3) && !LendsArrow(true, true, -1, 0, 3));
    Check("resolve: raised under one only", LendsResolve(0.0f) && LendsResolve(0.99f) && !LendsResolve(1.0f) &&
                                                !LendsResolve(-1.0f) && !LendsResolve(NAN));
    Check("resolve: kept as it was", Near(ResolveKept(false, 0.0f, 4.0f), 4.0f) &&
                                         Near(ResolveKept(true, 0.25f, 1.0f), 0.25f));
}

}  // namespace

int main() {
    TestKinds();
    TestUses();
    TestPayable();
    TestPool();
    TestShown();
    TestLoans();
    std::printf("gadget_ki_selftest: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
