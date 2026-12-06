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

void TestCountRead() {
    // The bank the setter picks (+0x52C99A): 1 the second, 2 the third, anything else the first.
    Check("banks: by the byte", Bank(0) == 0xC50 && Bank(1) == 0x2F40 && Bank(2) == 0x4AE0 &&
                                    Bank(3) == 0xC50);
    Check("banks: the kunai's count", CountAt(0, 15) == 0x1CF52B0 + 0xC50 + 8 + 60 &&
                                          CountAt(1, 17) == 0x1CF52B0 + 0x2F40 + 8 + 68);
    // The checked bytes hold the three banks and the two tests' displacements to +0x1D865F8.
    Check("banks: the bytes hold the banks",
          kBankPickBytes[6] == 0x40 && kBankPickBytes[7] == 0x2F && kBankPickBytes[12] == 0xE0 &&
              kBankPickBytes[13] == 0x4A && kBankPickBytes[39] == 0x50 &&
              kBankPickBytes[40] == 0x0C);
    const auto target = [](uint32_t at, const uint8_t* bytes) {
        const int32_t rel = static_cast<int32_t>(bytes[2] | (bytes[3] << 8) | (bytes[4] << 16) |
                                                 (static_cast<uint32_t>(bytes[5]) << 24));
        return static_cast<uint32_t>(static_cast<int64_t>(at) + 7 + rel);
    };
    Check("banks: both tests read the byte", target(kBankOne, kBankOneBytes) == kBankByte &&
                                                 target(kBankTwo, kBankTwoBytes) == kBankByte &&
                                                 kBankOneBytes[6] == 1 && kBankTwoBytes[6] == 2);
    const auto call = [](uint32_t at, const uint8_t* bytes) {
        const int32_t rel = static_cast<int32_t>(bytes[1] | (bytes[2] << 8) | (bytes[3] << 16) |
                                                 (static_cast<uint32_t>(bytes[4]) << 24));
        return static_cast<uint32_t>(static_cast<int64_t>(at) + 5 + rel);
    };
    Check("banks: the setter calls both tests",
          call(kBankPick, kBankPickBytes) == kBankOne &&
              call(kBankPick + 31, kBankPickBytes + 31) == kBankTwo);
    Check("banks: the pick ends where the count is read", kBankPick + sizeof(kBankPickBytes) ==
                                                              kCountCheck);
}

}  // namespace

int main() {
    TestParse();
    TestKinds();
    TestKeep();
    TestHookBytes();
    TestCountRead();
    std::printf("infinite_arrows: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
