// Offline checks for infinite_arrows.txt (src/game/InfiniteArrows.h): which counts are kept
// when the game lowers them.

#include <cstdio>

#include "game/InfiniteArrows.h"

using namespace tsv::infinitearrows;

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

constexpr uint64_t kShot = 0x1234;  // any reason but the refill

void TestParse() {
    Check("parse: no file is off", Parse(false, "all") == Mode::Off);
    Check("parse: an empty file is the arrows", Parse(true, "") == Mode::Arrows);
    Check("parse: other text is the arrows", Parse(true, "1\r\n") == Mode::Arrows);
    Check("parse: all is every ammo", Parse(true, "all") == Mode::AllAmmo &&
                                          Parse(true, " ALL\n") == Mode::AllAmmo &&
                                          Parse(true, "All ammo") == Mode::AllAmmo);
}

void TestKinds() {
    Check("kinds: the six arrows", Covers(Mode::Arrows, 0) && Covers(Mode::Arrows, 5));
    Check("kinds: not darts or bombs with arrows only",
          !Covers(Mode::Arrows, 6) && !Covers(Mode::Arrows, 18));
    Check("kinds: all ammo has darts and bombs",
          Covers(Mode::AllAmmo, 0) && Covers(Mode::AllAmmo, 6) && Covers(Mode::AllAmmo, 18));
    Check("kinds: never the ingredients",
          !Covers(Mode::AllAmmo, 19) && !Covers(Mode::AllAmmo, kKinds - 1));
    Check("kinds: nothing when off", !Covers(Mode::Off, 0));
    Check("kinds: nothing out of range", !Covers(Mode::AllAmmo, -1) && !Covers(Mode::Arrows, 99));
    Check("kinds: names", std::string(KindName(0)) == "ArrowNormal" &&
                              std::string(KindName(4)) == "ArrowExplosive" &&
                              std::string(KindName(18)) == "AmmoFireBlade" &&
                              std::string(KindName(19)) == "other" &&
                              std::string(KindName(-1)) == "other");
}

void TestKeep() {
    Check("keep: a shot keeps the count", Keep(Mode::Arrows, 0, 20, 19, false, kShot) == 20);
    Check("keep: a fire arrow too", Keep(Mode::Arrows, 1, 5, 4, false, kShot) == 5);
    Check("keep: down to 0 too", Keep(Mode::Arrows, 2, 1, 0, false, kShot) == 1);
    Check("keep: a pickup is written", Keep(Mode::Arrows, 0, 19, 25, false, kShot) == 25);
    Check("keep: off spends", Keep(Mode::Off, 0, 20, 19, false, kShot) == 19);
    Check("keep: a kunai is spent with arrows only",
          Keep(Mode::Arrows, 15, 4, 3, false, kShot) == 3);
    Check("keep: a kunai is kept with all", Keep(Mode::AllAmmo, 15, 4, 3, false, kShot) == 4);
    Check("keep: an ingredient is always spent",
          Keep(Mode::AllAmmo, 20, 100, 50, false, kShot) == 50);
    Check("keep: the horse's arrows are kept on a shot",
          Keep(Mode::Arrows, 0, 10, 9, true, kShot) == 10);
    Check("keep: the horse's go back to Jin",
          Keep(Mode::Arrows, 0, 10, 4, true, kRefillReason) == 4);
    Check("keep: Jin's own count is kept even with the refill's reason",
          Keep(Mode::Arrows, 0, 10, 4, false, kRefillReason) == 10);
}

void TestHookBytes() {
    // The hook is on `mov [rsp+0x80], ecx`, after `lea rax, [rbx+rbp*4]` and the read.
    Check("bytes: the count hook is on the store",
          kCountHook - kCountCheck == 8 && kCountBytes[8] == 0x89 && kCountBytes[15] == 0x3B);
    Check("bytes: the horse's hook is on the store",
          kSpilledHook - kSpilledCheck == 11 && kSpilledBytes[11] == 0x89 &&
              kSpilledBytes[18] == 0x3B);
    Check("bytes: both read through +0x80 and compare esi with ecx",
          kCountBytes[16] == 0xF1 && kSpilledBytes[19] == 0xF1);
}

}  // namespace

int main() {
    TestParse();
    TestKinds();
    TestKeep();
    TestHookBytes();
    std::printf("infinite_arrows: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
