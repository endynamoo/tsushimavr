// Offline checks for straight to the title (src/game/SplashSkip.h): skip_splash.txt, the boot
// states' names and the one redirect (SplashMovie -> WaitAllSound).
//
//   build\bin\splash_skip_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "game/SplashSkip.h"

using namespace tsv::splashskip;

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

bool On(const char* text, int* bad = nullptr) {
    int b = 0;
    const bool on = Parse(text, &b).on;
    if (bad) *bad = b;
    return on;
}

void TestFile() {
    int bad = -1;
    Check("file: no file is on (the default)", Settings{}.on);
    Check("file: empty is on", On("", &bad) && bad == 0);
    Check("file: blank lines are on", On("\r\n\n  \t\n", &bad) && bad == 0);
    Check("file: off", !On("off", &bad) && bad == 0);
    Check("file: off with a line end", !On("off\r\n", &bad) && bad == 0);
    Check("file: OFF in any case", !On("OFF") && !On("Off"));
    Check("file: off with spaces around", !On("  off \t"));
    Check("file: on", On("on", &bad) && bad == 0);
    Check("file: a comment is nothing", On("# off would play the splash", &bad) && bad == 0);
    Check("file: off with a comment after it", !On("off   # the splash again", &bad) && bad == 0);
    Check("file: the last word wins (off, on)", On("off\non"));
    Check("file: the last word wins (on, off)", !On("on\noff"));
    Check("file: a word not understood changes nothing", On("splash", &bad) && bad == 1);
    Check("file: two words on a line are not understood", On("off now", &bad) && bad == 1);
    Check("file: a bad line beside off", !On("maybe\noff\n", &bad) && bad == 1);
    Check("file: offf is not off", On("offf", &bad) && bad == 1);
    Check("file: no count asked", !Parse("off", nullptr).on);
    Check("file: the flashbacks are skipped by default", !Settings{}.flashbacks && !Parse("", nullptr).flashbacks &&
                                                           !Parse("off", nullptr).flashbacks);
    Check("file: flashbacks plays them, the splash as it was",
          Parse("flashbacks", nullptr).flashbacks && Parse("flashbacks", nullptr).on &&
              Parse("off\nflashbacks", nullptr).flashbacks && !Parse("off\nflashbacks", nullptr).on);
    // The names in movies/cutscene.
    Check("movies: the two flashbacks", IsFlashback("v_t_dfa_micro_flashback") && IsFlashback("v_t_poison_micro_flashback"));
    Check("movies: every other plays", !IsFlashback("splash_pc") && !IsFlashback("v_credits") &&
                                           !IsFlashback("v_t_moonbasic_cutscene") && !IsFlashback("v_gp_ghosts_mask_b10_micro_fb") &&
                                           !IsFlashback("v_gp_iki_cove_defend_kazumasa_flashback") && !IsFlashback("") &&
                                           !IsFlashback(nullptr));
}

void TestStates() {
    // The order of the game's table at +0x14A2810 (GhostOfTsushima.exe v1053.9.1110.1020).
    const char* const names[] = {"Pending",      "Start",        "BeginSound",
                                 "SplashMovie",  "WaitAllSound", "WaitTrophies",
                                 "WaitKickStarter", "Finalize",  "Done"};
    for (int i = 0; i <= kDone; ++i) {
        Check("states: the game's names in its order", std::strcmp(StateName(i), names[i]) == 0);
    }
    Check("states: SplashMovie is 3", kSplashMovie == 3 && kWaitAllSound == 4);
    Check("states: BeginSound comes before the movie", kBeginSound + 1 == kSplashMovie);
    Check("states: Finalize then Done", kFinalize == 7 && kDone == 8);
    Check("states: below the table", std::strcmp(StateName(-1), "?") == 0);
    Check("states: above the table", std::strcmp(StateName(9), "?") == 0);
}

void TestRedirect() {
    Check("redirect: on: the movie becomes WaitAllSound", Redirect(kSplashMovie, true) == kWaitAllSound);
    Check("redirect: off: the movie stays", Redirect(kSplashMovie, false) == kSplashMovie);
    for (int s = kPending; s <= kDone; ++s) {
        if (s == kSplashMovie) continue;
        Check("redirect: on: every other state is the game's", Redirect(s, true) == s);
        Check("redirect: off: every state is the game's", Redirect(s, false) == s);
    }
    Check("redirect: a state not known is left", Redirect(42, true) == 42 && Redirect(-1, true) == -1);
    // What the game then does: WaitAllSound's entry is not the movie's, and the redirect never
    // asks for the movie again (a loop of skips is not possible).
    Check("redirect: never asks for the movie", Redirect(Redirect(kSplashMovie, true), true) != kSplashMovie);
    Check("redirect: never goes back", Redirect(kSplashMovie, true) > kSplashMovie);
    // Defaults: the file's default is the skip.
    Check("redirect: the default skips", Redirect(kSplashMovie, Parse("", nullptr).on) == kWaitAllSound);
    Check("redirect: off plays the movie", Redirect(kSplashMovie, Parse("off", nullptr).on) == kSplashMovie);
}

}  // namespace

int main() {
    TestFile();
    TestStates();
    TestRedirect();
    std::printf("splash_skip_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
