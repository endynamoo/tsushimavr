// Offline checks for the game's guard asked by key (DirectBlock.h, docs/OPENXR-ONLY.md step 5).
// Run: build\bin\direct_block_selftest.exe
#include <cstdio>
#include <string>

#include "game/DirectAsk.h"
#include "game/DirectBlock.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
constexpr uint64_t kGuard = 0x1111222233334444ull;
constexpr uint64_t kGuardHeld = 0x5555666677778888ull;
}  // namespace

int main() {
    using namespace tsv::directblock;

    // LB's reasons: btnk 0x12 in the four bands of 29 (the table at +0x1208F40).
    Check("LB pressed is band 0", BandOf(kPressed) == 0);
    Check("LB up is band 1", BandOf(kUp) == 1);
    Check("LB pressed and held is band 2", BandOf(kPressedHeld) == 2);
    Check("LB down is band 3", BandOf(kDown) == 3);
    Check("each band is 29 apart", kUp - kPressed == 29 && kPressedHeld - kUp == 29 && kDown - kPressedHeld == 29);
    Check("the asks' reasons are no button", BandOf(117) == -1 && BandOf(123) == -1 && BandOf(-1) == -1);
    Check("only LB's four are LB", IsLbReason(2) && IsLbReason(31) && IsLbReason(60) && IsLbReason(89) &&
                                       !IsLbReason(0) && !IsLbReason(1) && !IsLbReason(117) && !IsLbReason(123));

    // The slots: a press (2, 60) or the down (89); LB up starts no guard.
    Slot s = Slot::Down;
    Check("pressed: the press's slot", SlotOf(kPressed, &s) && s == Slot::Press);
    Check("pressed and held: the press's slot", SlotOf(kPressedHeld, &s) && s == Slot::Press);
    Check("down: the down's slot", SlotOf(kDown, &s) && s == Slot::Down);
    Check("up: no slot", !SlotOf(kUp, &s));

    // What is learnable: a katana plan, not 0, not the light combo, for a guard reason.
    Check("a katana plan for LB pressed", Learnable(kPressed, kKatana, kGuard));
    Check("not on another thing", !Learnable(kPressed, 5, kGuard) && !Learnable(kPressed, -1, kGuard));
    Check("not the light combo", !Learnable(kPressed, kKatana, 0x74BF08798839B183ull) &&
                                     !Learnable(kDown, kKatana, 0x74BF08798839B184ull));
    Check("not 0", !Learnable(kDown, kKatana, 0));
    Check("not LB up", !Learnable(kUp, kKatana, kGuard));
    Check("not another button's reason", !Learnable(0, kKatana, kGuard) && !Learnable(117, kKatana, kGuard));

    // Learning: only in the mod's window, never the mod's own asks.
    const uint64_t t0 = 100000;
    Check("nothing learned at first", LearnedKey(Slot::Press) == 0 && LearnedKey(Slot::Down) == 0);
    Check("outside the window: not learned", !NoteGuardPlan(t0, kPressed, kKatana, kGuard, false) &&
                                                 LearnedKey(Slot::Press) == 0);
    ExpectGuard(t0);
    Check("the window is open", Expecting(t0 + 10) && Expecting(t0 + kExpectMs));
    Check("the window shuts", !Expecting(t0 + kExpectMs + 1));
    Check("the mod's own ask: not learned", !NoteGuardPlan(t0 + 5, kPressed, kKatana, kGuard, true) &&
                                                LearnedKey(Slot::Press) == 0);
    Check("the light combo in the window: not learned",
          !NoteGuardPlan(t0 + 5, kPressed, kKatana, 0x74BF08798839B183ull, false));
    Check("the press LEARNED", NoteGuardPlan(t0 + 10, kPressed, kKatana, kGuard, false) &&
                                   LearnedKey(Slot::Press) == kGuard && LearnedKey(Slot::Down) == 0);
    Check("the same again: not new", !NoteGuardPlan(t0 + 20, kPressedHeld, kKatana, kGuard, false));
    Check("the down LEARNED into its own slot", NoteGuardPlan(t0 + 30, kDown, kKatana, kGuardHeld, false) &&
                                                    LearnedKey(Slot::Down) == kGuardHeld &&
                                                    LearnedKey(Slot::Press) == kGuard);
    Check("past the window: not relearned", !NoteGuardPlan(t0 + kExpectMs + 5, kPressed, kKatana, 7, false) &&
                                                LearnedKey(Slot::Press) == kGuard);
    ExpectGuard(t0 + 1000);
    Check("another guard overwrites (another stance)", NoteGuardPlan(t0 + 1010, kPressed, kKatana, 0x99ull, false) &&
                                                          LearnedKey(Slot::Press) == 0x99ull);
    Learn().key[0].store(kGuard);

    // The keys asked: the press's, then the down's, no repeats.
    uint64_t keys[2] = {};
    Check("none learned: none asked", KeysToAsk(0, 0, keys) == 0);
    Check("the press alone", KeysToAsk(kGuard, 0, keys) == 1 && keys[0] == kGuard);
    Check("the down alone", KeysToAsk(0, kGuardHeld, keys) == 1 && keys[0] == kGuardHeld);
    Check("both: the press first", KeysToAsk(kGuard, kGuardHeld, keys) == 2 && keys[0] == kGuard &&
                                       keys[1] == kGuardHeld);
    Check("the same key once", KeysToAsk(kGuard, kGuard, keys) == 1);

    // The route: by key only when on, a key is known, the pad is not holding LB and the game's
    // guard is allowed at all.
    Check("asked", Choose(true, false, 1, false) == Route::Ask);
    Check("off: LB", Choose(false, false, 2, false) == Route::PadOff);
    Check("no key yet: LB (it teaches)", Choose(true, false, 0, false) == Route::PadNoKey);
    Check("the pad holds LB: LB again", Choose(true, false, 2, true) == Route::PadHolding);
    Check("no_katana.txt: nothing asked", Choose(true, true, 2, false) == Route::None &&
                                              Choose(false, true, 0, false) == Route::None);
    for (const Route r : {Route::Ask, Route::PadOff, Route::PadNoKey, Route::PadHolding, Route::None}) {
        Check("every route is named", std::string(RouteName(r)) != "?");
    }

    // The mod's hold: LB up refused on the guard's thing only, while it lasts.
    Hold h;
    const uintptr_t katana = 0xABC0, other = 0xDEF0;
    Check("no hold: nothing refused", !h.Holding(t0) && !h.RefuseUp(t0, kUp, katana, false));
    h.Begin(t0, 1600, katana);
    Check("held", h.Holding(t0) && h.Holding(t0 + 1599) && h.Left(t0 + 600) == 1000);
    Check("LB up on the katana: refused", h.RefuseUp(t0 + 10, kUp, katana, false));
    Check("LB up on another thing: not", !h.RefuseUp(t0 + 10, kUp, other, false));
    Check("other reasons: not", !h.RefuseUp(t0 + 10, kDown, katana, false) &&
                                    !h.RefuseUp(t0 + 10, kPressed, katana, false) &&
                                    !h.RefuseUp(t0 + 10, 117, katana, false));
    Check("the mod's own asks: not", !h.RefuseUp(t0 + 10, kUp, katana, true));
    Check("the hold ends", !h.Holding(t0 + 1600) && !h.RefuseUp(t0 + 1600, kUp, katana, false) &&
                               h.Left(t0 + 1700) == 0);
    h.Begin(t0, 1600, katana);
    h.Begin(t0 + 100, 150, katana, true);
    Check("again, keep longer: the block's hold stays", h.Left(t0 + 100) == 1500);
    h.Begin(t0 + 200, 150, katana, false);
    Check("again, not longer: the tap's hold", h.Left(t0 + 200) == 150);
    h.Begin(t0 + 300, 1600, katana);
    h.Begin(t0 + 400, 150, katana, true);
    Check("keep longer never cuts it short", h.Left(t0 + 400) == 1500);
    h.End();
    Check("End lets go at once (Mushin's focus)", !h.Holding(t0 + 401) && !h.RefuseUp(t0 + 401, kUp, katana, false));
    Check("a zero thing never refuses", [&] {
        Hold z;
        z.Begin(t0, 1000, 0);
        return !z.RefuseUp(t0 + 1, kUp, 0, false);
    }());

    // The log pace: the first 40, then one a second.
    Pace p;
    int taken = 0;
    for (int i = 0; i < 100; ++i) taken += p.Take(t0 + i) ? 1 : 0;
    Check("the first 40 lines", taken == kFirst);
    Check("then one a second", !p.Take(t0 + 500) && p.Take(t0 + 1039 + 1000) && !p.Take(t0 + 2100));

    // vr_input.txt block_direct: on with no file or no word; off turns it off; its own switch.
    namespace da = tsv::directask;
    da::Config c = da::Parse("");
    Check("block_direct on with no file", c.on[da::kBlockSwitch]);
    c = da::Parse("block_direct off\n");
    Check("block_direct off", !c.on[da::kBlockSwitch] && c.on[da::SwitchOf(da::XMove::Heavy)] &&
                                  c.on[da::SwitchOf(da::Action::Heal)]);
    c = da::Parse("heavy_direct off\n");
    Check("another word leaves it on", c.on[da::kBlockSwitch]);
    Check("its word and name", std::string(da::SwitchWord(da::kBlockSwitch)) == "block_direct" &&
                                   std::string(da::SwitchName(da::kBlockSwitch)).find("block") != std::string::npos);
    da::SetConfig(da::Parse("block_direct 0"));
    Check("OnBlock off for any thread", !da::OnBlock() && da::On(da::XMove::Heavy));
    da::SetConfig(da::Config{});
    Check("OnBlock on again", da::OnBlock());
    Check("the switches fit the bits", da::kSwitches <= 31);

    std::printf("%s (%d failed)\n", g_failed ? "FAILED" : "all passed", g_failed);
    return g_failed ? 1 : 0;
}
