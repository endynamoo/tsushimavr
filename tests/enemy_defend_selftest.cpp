// Offline checks for enemies deciding to defend against real hits (src/game/EnemyDefend.h):
// enemy_defend.txt, raising a response's count, and which responses a real hit meets.
//   build\bin\enemy_defend_selftest.exe

#include <cstdio>

#include "game/EnemyDefend.h"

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

void TestParse() {
    using enemydefend::Parse;
    const auto none = Parse("", false);
    Check("parse: no file is on", none.on);
    Check("parse: no file, at most 2 hits", none.most == enemydefend::kDefaultMost && none.most == 2);
    const auto empty = Parse("", true);
    Check("parse: an empty file is the default", empty.on && empty.most == 2);
    Check("parse: off", !Parse("off", true).on);
    Check("parse: OFF with spaces", !Parse("  OFF\r\n", true).on);
    Check("parse: 0 is off", !Parse("0", true).on);
    Check("parse: off raises nothing", Parse("off", true).most == 0);
    const auto game = Parse("game\n", true);
    Check("parse: game keeps the tag", game.on);
    Check("parse: game, the game's own counts", game.most == 0);
    Check("parse: 1", Parse("1", true).on && Parse("1", true).most == 1);
    Check("parse: 3", Parse("3 # comment", true).most == 3);
    Check("parse: at most 9", Parse("40", true).most == enemydefend::kLargestMost);
    Check("parse: words are the default", Parse("hello", true).on && Parse("hello", true).most == 2);
}

void TestRaised() {
    using enemydefend::Raised;
    // The game's threshold 4 (fires on its 4th hit), at most 2 real hits.
    Check("raise: first hit counts as the 3rd", Raised(0, 4, 2) == 2);
    Check("raise: second hit fires (count 3 before the game's own +1)", Raised(3, 4, 2) == 3);
    Check("raise: never lowered", Raised(3, 4, 2) >= 3);
    Check("raise: never at the threshold", Raised(0, 4, 1) == 3);
    // Simulate the game: count, then fire at the threshold and start again.
    for (int most = 1; most <= 3; ++most) {
        int count = 0, hits = 0, fired = 0;
        const int threshold = 5;
        for (int hit = 1; hit <= 12; ++hit) {
            count = Raised(count, threshold, most);
            ++count;  // the game's inc dword [r12+rbx]
            ++hits;
            if (count >= threshold) {
                ++fired;
                char name[80];
                std::snprintf(name, sizeof(name), "raise: most %d fires every %d hit(s)", most, most);
                Check(name, hits == most);
                hits = 0;
                count = 0;  // the game's reset on firing
            }
        }
        char name[80];
        std::snprintf(name, sizeof(name), "raise: most %d fires %d times in 12 hits", most, 12 / most);
        Check(name, fired == 12 / most);
    }
    Check("raise: a threshold the game reaches as soon is left", Raised(0, 2, 2) == 0);
    Check("raise: threshold 1 is left", Raised(0, 1, 2) == 0);
    Check("raise: 0 most leaves it (the game's own counts)", Raised(1, 6, 0) == 1);
    Check("raise: a count already past is left", Raised(7, 4, 2) == 7);
    Check("raise: a nonsense threshold is left", Raised(0, 1 << 20, 2) == 0);
    Check("raise: a nonsense count is left", Raised(-3, 4, 2) == -3);
}

void TestMeet() {
    using enemydefend::KeysMeet;
    const uint64_t keys[] = {0x1111, 0x72D2011C77CEF48Full};
    const uint64_t blade[] = {0xAAAA, 0xBBBB};
    const uint64_t withAttack[] = {0xAAAA, 0x72D2011C77CEF48Full};
    const uint64_t none[] = {enemydefend::kNoTag};
    Check("meet: the blade's tags alone do not", !KeysMeet(keys, 2, blade, 2));
    Check("meet: the attack's tag does", KeysMeet(keys, 2, withAttack, 2));
    Check("meet: -1 is no tag", !KeysMeet(none, 1, none, 1));
    Check("meet: nothing to meet", !KeysMeet(keys, 0, withAttack, 2) && !KeysMeet(keys, 2, withAttack, 0));
    Check("meet: null lists", !KeysMeet(nullptr, 2, withAttack, 2) && !KeysMeet(keys, 2, nullptr, 2));
    using enemydefend::ForBeingHit;
    Check("for: being hit, any stance", ForBeingHit(2, -1, 7));
    Check("for: being hit, his stance", ForBeingHit(2, 3, 3));
    Check("for: being hit, another stance", !ForBeingHit(2, 3, 4));
    Check("for: an attack on him ended is not being hit", !ForBeingHit(0, -1, 0));
    Check("for: his own hit landing is not", !ForBeingHit(1, -1, 0));
    Check("tag: -1 is none", !enemydefend::UsableTag(enemydefend::kNoTag));
    Check("tag: 0 is none", !enemydefend::UsableTag(0));
    Check("tag: a hash is one", enemydefend::UsableTag(0x1EA08C9B5E44C7E2ull));
}

void TestPending() {
    using enemydefend::Pending;
    Check("pending: just made", Pending(1000, 1000));
    Check("pending: within a second", Pending(1000, 1900));
    Check("pending: too old", !Pending(1000, 1000 + enemydefend::kPendingMs + 1));
    Check("pending: none", !Pending(0, 5));
    Check("pending: the clock went back", !Pending(1000, 900));
}

}  // namespace

int main() {
    TestParse();
    TestRaised();
    TestMeet();
    TestPending();
    std::printf("enemy_defend_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
