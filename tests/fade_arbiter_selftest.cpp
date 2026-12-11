// Offline checks for the fade's one owner (src/feature/FadeArbiter.h, src/xr/Fade.h OwnedFader):
// the spirit start's sequence is never refused and its black is the same as the plain fader's
// at every moment; a lower priority can neither darken nor lift another owner's black; a higher
// owner takes the black over without it lifting; a refusal is said once per kind; a stuck hold
// lapses with the fader's cap.
//   build\bin\fade_arbiter_selftest.exe

#include <cmath>
#include <cstdio>

#include "feature/FadeArbiter.h"
#include "xr/Fade.h"

using namespace tsv::fade;
using tsv::feature::fadearb::FadeArbiter;
using tsv::feature::fadearb::kLeaseMs;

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

bool Same(float a, float b) { return std::fabs(a - b) < 1e-6f; }

constexpr float kOut = 1.0f;  // spiritstart::kFadeOutSeconds-like ramps
constexpr float kIn = 2.0f;

// The spirit start (StoryStampGame.cpp): ToBlack at the fade out; the stamp, the dismount, the
// place under the black (no fade asks); FromBlack at the fade in. With the arbiter, the level at
// every 50 ms is the plain fader's.
void TestSpiritStartUnchanged() {
    Fader plain;
    OwnedFader owned;
    const uint64_t out = 1000, in = 31000;
    bool allSame = true, granted = true;
    for (uint64_t t = 0; t <= 40000; t += 50) {
        if (t == out) {
            plain.ToBlack("spirit start", kOut, t);
            granted = granted && owned.ToBlack(Owner::SpiritStart, "spirit start", kOut, t).granted;
        }
        if (t == in) {
            plain.FromBlack("spirit start", kIn, t);
            granted = granted && owned.FromBlack(Owner::SpiritStart, "spirit start", kIn, t).granted;
        }
        allSame = allSame && Same(plain.Level(t), owned.fader().Level(t)) &&
                  plain.FullBlack(t) == owned.fader().FullBlack(t);
    }
    Check("spirit start: never refused", granted);
    Check("spirit start: the same black at every moment (stamp, dismount, place, fade in)", allSame);
    Check("spirit start: black through the middle", owned.fader().FullBlack(20000));
    Check("spirit start: clear after the fade in", Same(owned.fader().Level(40000), 0.0f));
    Check("spirit start: the fade free after", !owned.Holder(40000).has_value());
}

// The spirit start's black held; the mod (a lower priority) asks.
void TestLowerCannotLift() {
    OwnedFader f;
    f.ToBlack(Owner::SpiritStart, "spirit start", kOut, 0);
    const auto lift = f.FromBlack(Owner::Mod, "mod", 0.5f, 2000);
    Check("lower: its FromBlack is refused", !lift.granted && lift.holder == Owner::SpiritStart);
    Check("lower: said once", lift.firstOfKind);
    Check("lower: not said again", !f.FromBlack(Owner::Mod, "mod", 0.5f, 2100).firstOfKind);
    Check("lower: still black", f.fader().FullBlack(5000));
    // Even its own reason's name the same as the holder's: a FromBlack it does not own lifts
    // nothing (the plain fader would have lifted it).
    f.FromBlack(Owner::Mod, "spirit start", 0.5f, 2200);
    Check("lower: the holder's reason by name lifts nothing", f.fader().FullBlack(5000));
    const auto dark = f.ToBlack(Owner::Mod, "mod", 0.5f, 2300);
    Check("lower: its ToBlack is refused too", !dark.granted);
    Check("lower: the fader holds the holder's reason only", f.fader().Reasons() == 1);
    Check("lower: the holder lifts it", f.FromBlack(Owner::SpiritStart, "spirit start", kIn, 6000).released);
    Check("lower: clear after", Same(f.fader().Level(9000), 0.0f));
}

// The mod holds a black; the spirit start (higher) takes it over: the level never lifts in
// between, the mod's reason goes, its later FromBlack is refused, and the spirit start's ends it.
void TestHigherTakesOver() {
    OwnedFader f;
    f.ToBlack(Owner::Mod, "mod", 0.5f, 0);
    bool dropped = false;
    const auto take = f.ToBlack(Owner::SpiritStart, "spirit start", kOut, 1000, &dropped);
    Check("higher: granted", take.granted && take.took == Owner::Mod && dropped);
    Check("higher: never lifts in between", f.fader().FullBlack(1000) && f.fader().FullBlack(1500));
    Check("higher: one reason now", f.fader().Reasons() == 1 && f.Holder(1500) == Owner::SpiritStart);
    Check("higher: the pushed-out owner cannot lift it", !f.FromBlack(Owner::Mod, "mod", 0.5f, 2000).granted &&
                                                             f.fader().FullBlack(3000));
    f.FromBlack(Owner::SpiritStart, "spirit start", kIn, 4000);
    Check("higher: its own FromBlack ends it", Same(f.fader().Level(7000), 0.0f) && !f.Holder(7000));
}

void TestDecisions() {
    FadeArbiter a;
    Check("free: FromBlack granted, frees nothing", a.FromBlack(Owner::Mod, 0).granted &&
                                                        !a.FromBlack(Owner::Mod, 0).released);
    Check("renewal: granted, takes nothing", a.ToBlack(Owner::SpiritStart, 0).granted &&
                                                 !a.ToBlack(Owner::SpiritStart, 100).took.has_value());
    Check("same priority or lower: refused", !a.ToBlack(Owner::Mod, 200).granted && a.Refused() == 1);
    // The hold lapses kLeaseMs after the last ask (as the fader's own cap lets the black go).
    Check("lapse: held just before", a.Holder(100 + kLeaseMs - 1) == Owner::SpiritStart);
    Check("lapse: free at the cap", !a.Holder(100 + kLeaseMs).has_value());
    Check("lapse: another owner may then", a.ToBlack(Owner::Mod, 100 + kLeaseMs).granted);
    Check("lapse: the cap is the fader's", kLeaseMs == kMostHoldMs);
    // A new holder: the refusals may be said again.
    FadeArbiter b;
    b.ToBlack(Owner::SpiritStart, 0);
    Check("once: first", !b.ToBlack(Owner::Mod, 1).granted && b.Refused() == 1);
    const auto again = b.ToBlack(Owner::Mod, 2);
    Check("once: not again", !again.granted && !again.firstOfKind);
    b.FromBlack(Owner::SpiritStart, 3);
    b.ToBlack(Owner::SpiritStart, 4);
    Check("once: again after the holder changed", b.ToBlack(Owner::Mod, 5).firstOfKind);
}

}  // namespace

int main() {
    TestSpiritStartUnchanged();
    TestLowerCannotLift();
    TestHigherTakesOver();
    TestDecisions();
    std::printf("fade_arbiter_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
