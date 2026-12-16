// Offline checks for a long menu press and the game's focus (src/xr/MenuHold.h,
// src/platform/FocusKeep.h): which window messages the focus guard keeps from the game, and the
// one line a long press's watch writes (2026-12-16: Virtual Desktop's long press, the desktop's
// foreground to another app, the game's own pause with its map, the loop under the headset's rate).
//
//   build\bin\menu_hold_selftest.exe

#include <cstdio>
#include <string>

#include "platform/FocusKeep.h"
#include "xr/MenuHold.h"

using namespace tsv;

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

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

void TestFocusKeep() {
    using focuskeep::Decide;
    using focuskeep::Verdict;
    Check("keep: WM_NCACTIVATE FALSE never reaches the game (the leak of 2026-12-16)",
          Decide(focuskeep::kNcActivate, 0) == Verdict::KeepPaint);
    Check("keep: WM_NCACTIVATE TRUE reaches the game (its focus comes back)",
          Decide(focuskeep::kNcActivate, 1) == Verdict::Pass);
    Check("keep: WM_ACTIVATE WA_INACTIVE kept", Decide(focuskeep::kActivate, 0) == Verdict::Keep);
    Check("keep: WM_ACTIVATE WA_INACTIVE with the minimised word kept",
          Decide(focuskeep::kActivate, 0x00010000u) == Verdict::Keep);
    Check("keep: WM_ACTIVATE WA_ACTIVE passes", Decide(focuskeep::kActivate, 1) == Verdict::Pass);
    Check("keep: WM_ACTIVATE WA_CLICKACTIVE passes", Decide(focuskeep::kActivate, 2) == Verdict::Pass);
    Check("keep: WM_KILLFOCUS kept", Decide(focuskeep::kKillFocus, 0) == Verdict::Keep);
    Check("keep: WM_ACTIVATEAPP kept", Decide(focuskeep::kActivateApp, 0) == Verdict::Keep);
    Check("keep: WM_SIZE passes", Decide(0x0005, 0) == Verdict::Pass);
    Check("keep: WM_SETFOCUS passes", Decide(0x0007, 0) == Verdict::Pass);
    Check("keep: a deactivation is WM_NCACTIVATE FALSE",
          focuskeep::IsDeactivation(focuskeep::kNcActivate, 0));
    Check("keep: WM_NCACTIVATE TRUE is no deactivation",
          !focuskeep::IsDeactivation(focuskeep::kNcActivate, 1));
    Check("keep: WM_KILLFOCUS is not counted (the game never reads it)",
          !focuskeep::IsDeactivation(focuskeep::kKillFocus, 0));
    Check("keep: names", std::string(focuskeep::Name(focuskeep::kNcActivate)) == "WM_NCACTIVATE");
}

void TestShortPress() {
    menuhold::Watch w;
    Check("short: a 156 ms press starts nothing", !w.Released(1000, 156, 0, true, "GhostOfTsushima.exe"));
    Check("short: no watch", !w.Active());
    std::string line;
    Check("short: no line", !w.Due(20000, 90.0, &line));
}

// Bout of 2026-12-16 12:10:05, as it went: the press let go at 1203 ms with the right stick's
// touch, the foreground to the terminal 1.96 s later, the game's pause and map, the loop at 72/s.
void TestTheBoutAsItWent() {
    menuhold::Watch w;
    const uint64_t t = 100000;
    Check("bout: a 1203 ms press starts a watch", w.Released(t, 1203, 1, true, "GhostOfTsushima.exe"));
    Check("bout: watching", w.Active());
    w.Foreground(t + 1962, false, "WindowsTerminal.exe");
    w.GameMenu(t + 1921, true, "PauseMenu");
    for (int i = 0; i < 576; ++i) w.Loop(t + i * 14);  // 72/s for 8 s
    std::string line;
    Check("bout: no line before 8 s", !w.Due(t + 7999, 90.0, &line));
    Check("bout: the line at 8 s", w.Due(t + 8000, 90.0, &line));
    Check("bout: the hold", Has(line, "menu hold: 1203 ms, a long press"));
    Check("bout: the runtime's", Has(line, "Virtual Desktop opens its menu at about 1.2 s"));
    Check("bout: the other input", Has(line, "1 other input let go in the same poll"));
    Check("bout: the foreground", Has(line, "went to WindowsTerminal.exe after 2.0 s (still away, 1 change)"));
    Check("bout: no activation kept", Has(line, "the game's window kept its activation"));
    Check("bout: the session", Has(line, "the XR session stayed focused"));
    Check("bout: the game's pause", Has(line, "the game's own menu OPENED after 1.9 s (PauseMenu)"));
    Check("bout: the loop", Has(line, "the loop 72.0/s of 90 Hz"));
    Check("bout: not smooth", Has(line, "NOT smooth: the game's pause came up and the loop fell"));
    Check("bout: the watch is over", !w.Active());
    Check("bout: one line only", !w.Due(t + 9000, 90.0, &line));
    std::printf("%s\n", line.c_str());
}

// The same press with the guard: the activation lost once and kept from the game, no pause.
void TestTheFix() {
    menuhold::Watch w;
    const uint64_t t = 5000;
    w.Released(t, 1234, 0, true, "GhostOfTsushima.exe");
    w.Foreground(t + 1500, false, "WindowsTerminal.exe");
    w.Kept(t + 1500, 1);
    w.Foreground(t + 6200, true, "GhostOfTsushima.exe");
    for (int i = 0; i < 720; ++i) w.Loop(t + i * 11);  // 90/s
    std::string line;
    Check("fix: the line", w.Due(t + 8000, 90.0, &line));
    Check("fix: no other input named", !Has(line, "other input"));
    Check("fix: away and back", Has(line, "went to WindowsTerminal.exe after 1.5 s and came back after 6.2 s (2 changes)"));
    Check("fix: kept", Has(line, "lost its activation 1 time, kept from the game (its focus held)"));
    Check("fix: no pause", Has(line, "the game's own pause stayed shut"));
    Check("fix: smooth", Has(line, "the loop 90.0/s of 90 Hz: smooth"));
    std::printf("%s\n", line.c_str());
}

void TestSessionAndCut() {
    menuhold::Watch w;
    const uint64_t t = 1000;
    w.Released(t, 1210, 0, false, "WindowsTerminal.exe");
    w.Session(t + 500, false, "visible");
    w.Session(t + 2500, true, "focused");
    std::string line;
    // A second long press 4 s later: the first is written, cut short, and a new watch starts.
    Check("cut: the second press starts a watch", w.Released(t + 4000, 1205, 0, true, "GhostOfTsushima.exe"));
    Check("cut: the first line is due at once", w.Due(t + 4001, 90.0, &line));
    Check("cut: marked", Has(line, "in the 4.0 s after (cut short by the next long press)"));
    Check("cut: already away", Has(line, "the desktop's foreground was already on WindowsTerminal.exe"));
    Check("cut: the session", Has(line, "the XR session went visible after 0.5 s and was focused again after 2.5 s"));
    Check("cut: the loop unknown is not smooth", Has(line, "NOT smooth: the loop under the headset's rate"));
    Check("cut: the second still watching", w.Active());
    Check("cut: the second's line at its 8 s", !w.Due(t + 11999, 90.0, &line) && w.Due(t + 12000, 90.0, &line));
    Check("cut: the second's hold", Has(line, "menu hold: 1205 ms"));
    Check("cut: the second saw nothing", Has(line, "stayed on the game") && Has(line, "stayed focused"));
}

void TestGameMenuEdges() {
    menuhold::Watch w;
    w.GameMenu(10, true, "PauseMenu");  // before any watch: nothing
    w.Released(100, 1500, 0, true, "GhostOfTsushima.exe");
    w.GameMenu(300, false, "");
    w.GameMenu(400, true, "");
    w.GameMenu(500, true, "WorldMap");  // only the first opening counts
    std::string line;
    w.Due(8100, 0.0, &line);  // no rate known yet: 90 Hz kept
    Check("menu: the first opening, no name read", Has(line, "OPENED after 0.3 s (a screen not read)"));
    Check("menu: the rate kept from before", Has(line, "of 90 Hz"));
}

}  // namespace

int main() {
    TestFocusKeep();
    TestShortPress();
    TestTheBoutAsItWent();
    TestTheFix();
    TestSessionAndCut();
    TestGameMenuEdges();
    std::printf("menu_hold_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
