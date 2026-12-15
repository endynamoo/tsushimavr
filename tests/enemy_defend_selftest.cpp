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

void TestHears() {
    using enemydefend::HearsHits;
    // Bout 206: a Sniper (class 32) had 3 responses, none to being hit, and heard the hit; the
    // Halberdmen and Elite Swordsmen of bouts 203 and 206 never did.
    const int outcomeOnly[] = {0, 0, 0};
    const int withHit[] = {0, 2};
    const int withLanded[] = {1};
    Check("hears: only responses to an attack ending: no", !HearsHits(0, false, outcomeOnly, 3));
    Check("hears: a response to being hit: yes", HearsHits(0, false, withHit, 2));
    Check("hears: a response to his hit landing: yes", HearsHits(0, false, withLanded, 1));
    Check("hears: the data's bit 18: yes", HearsHits(enemydefend::kDataHearsBit, false, outcomeOnly, 3));
    Check("hears: another data bit: no", !HearsHits(1u << 17, false, outcomeOnly, 3));
    Check("hears: the node's byte: yes", HearsHits(0, true, nullptr, 0));
    Check("hears: no responses at all: no", !HearsHits(0, false, nullptr, 0));
    using enemydefend::ForAttackEnded;
    Check("ended: an attack on him ended, any stance", ForAttackEnded(0, -1, 5));
    Check("ended: his stance", ForAttackEnded(0, 2, 2) && !ForAttackEnded(0, 2, 3));
    Check("ended: being hit is not", !ForAttackEnded(2, -1, 0));
}

void TestTag() {
    using enemydefend::ChooseTag;
    using enemydefend::TagFrom;
    const uint64_t none = enemydefend::kNoTag;
    // Bout 206: both rows held no tag (logged 0), and the game's own hit was not seen yet.
    Check("tag: nothing anywhere is none", ChooseTag(none, 0, 0).from == TagFrom::None &&
                                               ChooseTag(none, 0, 0).tag == 0);
    Check("tag: a row's 0 is none", ChooseTag(0, 0, 0).from == TagFrom::None);
    Check("tag: the row first", ChooseTag(0x1234, 0x5678, 0x9ABC).tag == 0x1234 &&
                                    ChooseTag(0x1234, 0x5678, 0x9ABC).from == TagFrom::Row);
    Check("tag: else what the game's hit of it carried",
          ChooseTag(none, 0x5678, 0x9ABC).tag == 0x5678 &&
              ChooseTag(none, 0x5678, 0x9ABC).from == TagFrom::Seen);
    Check("tag: else borrowed", ChooseTag(none, none, 0x9ABC).tag == 0x9ABC &&
                                    ChooseTag(none, none, 0x9ABC).from == TagFrom::Borrowed);
    Check("tag: every source has words", enemydefend::TagFromText(TagFrom::Borrowed)[0] != '?' &&
                                             enemydefend::TagFromText(TagFrom::None)[0] != '?');
}

void TestDecide() {
    using enemydefend::Decide;
    using enemydefend::FoeNow;
    using enemydefend::Step;
    using enemydefend::kGraceMs;
    FoeNow f;
    Check("decide: no hits, nothing", Decide(f, 2, true) == Step::Nothing);
    f.hits = 1;
    f.sinceHitMs = 50;
    Check("decide: one of two, wait", Decide(f, 2, true) == Step::Wait);
    f.sinceHitMs = enemydefend::kSeriesMs + 1;
    Check("decide: one of two, long ago: over", Decide(f, 2, true) == Step::Over);
    f.sinceHitMs = 50;
    f.fired = true;
    Check("decide: a raised response fired: defends", Decide(f, 2, true) == Step::Defends);
    f.fired = false;
    f.hits = 2;
    Check("decide: two, within the grace, nothing to play: wait", Decide(f, 2, true) == Step::Wait);
    f.reactions = 3;
    Check("decide: two, reactions in his list: defends at once", Decide(f, 2, true) == Step::Defends);
    f.reactions = 0;
    f.sinceHitMs = kGraceMs;
    Check("decide: two, grace over, nothing: fallback", Decide(f, 2, true) == Step::Fallback);
    Check("decide: no fallback ready: over", Decide(f, 2, false) == Step::Over);
    Check("decide: game (most 0): never the fallback", Decide(f, 0, true) == Step::Over);
    f.reactSet = true;
    Check("decide: in a react mode: defends", Decide(f, 2, true) == Step::Defends);
    f.reactSet = false;
    f.hits = 1;
    Check("decide: most 1 decides after one hit", Decide(f, 1, true) == Step::Fallback);
    Check("decide: game looks after one hit", Decide(f, 0, true) == Step::Over);
    f.reactions = 1;
    Check("decide: game, his own reactions: defends", Decide(f, 0, true) == Step::Defends);
    using enemydefend::TakeBack;
    Check("take back: after the hold", TakeBack(enemydefend::kHoldMs, true, 0));
    Check("take back: not before", !TakeBack(enemydefend::kHoldMs - 1, true, 0));
    Check("take back: not the game's set", !TakeBack(enemydefend::kHoldMs * 2, false, 0));
    Check("take back: not in the game's react mode", !TakeBack(enemydefend::kHoldMs * 2, true, 6));
    // The guard rework (enemy_guards.txt ai): held while threatened.
    using enemydefend::TakeBackThreat;
    using enemydefend::kHoldMs;
    using enemydefend::kMostHoldMs;
    using enemydefend::kThreatQuietMs;
    Check("threat: the hold is 4 s again", kHoldMs == 4000);
    Check("threat: not before the hold", !TakeBackThreat(kHoldMs - 1, ~0ull, true, 0));
    Check("threat: quiet after the hold: back", TakeBackThreat(kHoldMs, kThreatQuietMs, true, 0));
    Check("threat: still threatened: held", !TakeBackThreat(kHoldMs + 3000, 200, true, 0));
    Check("threat: never past the most", TakeBackThreat(kMostHoldMs, 0, true, 0));
    Check("threat: not the game's set", !TakeBackThreat(kMostHoldMs, ~0ull, false, 0));
    Check("threat: not in the game's react mode", !TakeBackThreat(kMostHoldMs, ~0ull, true, 6));
    using enemydefend::Route;
    using enemydefend::RouteText;
    Check("route: every route has words",
          RouteText(Route::BeingHit)[0] != '?' && RouteText(Route::AttackEnded)[0] != '?' &&
              RouteText(Route::HisOwn)[0] != '?' && RouteText(Route::Fallback)[0] != '?' &&
              RouteText(Route::None)[0] != '?');
    // The grace leaves the game's own routes the first word: the 0x99 at the swing's end comes
    // well within it.
    Check("times: the grace is shorter than a count", kGraceMs < enemydefend::kSeriesMs);
    Check("times: a 0x99 for a hit comes within a count", enemydefend::kEndedMs < enemydefend::kSeriesMs);
}

}  // namespace

int main() {
    TestParse();
    TestRaised();
    TestMeet();
    TestPending();
    TestHears();
    TestTag();
    TestDecide();
    std::printf("enemy_defend_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
