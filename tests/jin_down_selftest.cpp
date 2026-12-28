// Offline checks for Jin's down (src/game/JinDown.h): downed (life state 2) counts as his death
// for the hands and for the mod's defence. 2026-12-11, the owner: "I was able to keep my weapon
// in my hand and keep guarding, and that would keep me alive while I was also in a dying state."
//
//   build\bin\jin_down_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/GameMove.h"
#include "game/JinDown.h"
#include "game/SwingGate.h"
#include "game/ThrowRelease.h"

using namespace tsv;
namespace jd = tsv::jindown;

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

// As realhit::Update reads him: downed is life state 2 with no health, dead is life state 3.
struct Jin {
    bool dead;
    bool downed;
};
Jin Read(int32_t life, float health) {
    const bool dead = gamemove::JinDead(true, life, health);
    const bool downed = life == gamemove::kDowned && !(health > 0.0f);
    return {dead, downed};
}

void TestDown() {
    const Jin alive = Read(0, 120.0f), downed = Read(2, 0.0f), dead = Read(3, 0.0f);
    Check("alive is not down", !jd::Down(alive.dead, alive.downed));
    Check("downed is down", jd::Down(downed.dead, downed.downed));
    Check("downed is not dead", !downed.dead);
    Check("dead is down", jd::Down(dead.dead, dead.downed));
    // The swing path shuts for a down as for a death (RealHit.cpp FollowTrack gets `out`).
    Check("a down shuts the swings",
          swinggate::WhyShut(jd::Down(downed.dead, downed.downed), true, true, false, true, true,
                             true) == swinggate::Shut::Dead);
    Check("alive keeps the swings open",
          swinggate::WhyShut(jd::Down(alive.dead, alive.downed), true, true, false, true, true,
                             true) == swinggate::Shut::Open);
}

void TestLethalGuard() {
    // Genjutsu spares the killing hit while he is alive (life 0): before the down begins.
    Check("lethal guard while alive", jd::LethalGuardMay(true, 0));
    Check("no lethal guard once downed", !jd::LethalGuardMay(true, gamemove::kDowned));
    Check("no lethal guard once dead", !jd::LethalGuardMay(true, gamemove::kDead));
    Check("lethal guard when the life state is not read", jd::LethalGuardMay(false, 2));
}

void TestDownThenDeath() {
    jd::Watch w;
    weapon::DeathEdge edge;  // CameraProbe.cpp feeds it the down: the weapons let go
    int drops = 0;
    const auto step = [&](int32_t life, float health) {
        const Jin j = Read(life, health);
        drops += edge.Update(jd::Down(j.dead, j.downed));
        return w.Update(j.dead, j.downed);
    };
    Check("alive: nothing", step(0, 50.0f) == jd::Event::None);
    Check("hit to 0: downed: down", step(2, 0.0f) == jd::Event::Down);
    Check("the weapons let go at the down", drops == 1);
    Check("still downed: nothing", step(2, 0.0f) == jd::Event::None);
    Check("watch says down", w.down());
    Check("then dead: died", step(3, 0.0f) == jd::Event::Died);
    Check("no second let-go at the death", drops == 1);
    Check("dead: nothing more", step(3, 0.0f) == jd::Event::None);
    const jd::Event up = step(0, 200.0f);
    Check("a reload or revive after the death: up", up == jd::Event::Up);
    Check("up after a death", w.upAfterDeath());
    Check("the sword given back after a death", jd::GivesBack(up, w.upAfterDeath(), false));
    Check("spirit.txt hard keeps them", !jd::GivesBack(up, w.upAfterDeath(), true));
    Check("a new down lets go again", step(2, 0.0f) == jd::Event::Down && drops == 2);
}

void TestDownAndRevive() {
    jd::Watch w;
    w.Update(false, false);
    Check("downed: down", w.Update(false, true) == jd::Event::Down);
    const jd::Event up = w.Update(false, false);  // the game's revive: alive with some health
    Check("revived: up", up == jd::Event::Up);
    Check("not after a death", !w.upAfterDeath());
    Check("no give-back after a down alone: the force pull brings them",
          !jd::GivesBack(up, w.upAfterDeath(), false));
    Check("no give-back without an up", !jd::GivesBack(jd::Event::None, true, false));
}

void TestStraightDeath() {
    jd::Watch w;
    w.Update(false, false);
    Check("dead at once: down", w.Update(true, false) == jd::Event::Down);
    Check("then nothing", w.Update(true, false) == jd::Event::None);
    const jd::Event up = w.Update(false, false);
    Check("back: up after a death", up == jd::Event::Up && w.upAfterDeath());
}

// The down is the dying (2026-12-18): the hands let go at the down with final death only.
void TestHandsInDown() {
    Check("downed, final death: the hands let go in the down", jd::HandsLetGoInDown(true, true));
    Check("downed, a revive possible: as before (at the death)", !jd::HandsLetGoInDown(true, false));
    Check("not downed: nothing here", !jd::HandsLetGoInDown(false, true));
}

bool Near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

void TestFling() {
    // A weapon 40 cm in front (+X) of his root, its blade along the world's Z... lying along +Y.
    const float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, 200, 0, 1};
    const float place[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 140, 200, 120, 1};
    jd::Toss mid;  // 0.5, 0.5: no turn
    float v[3] = {10, 0, 0}, spin[3] = {0, 0, 0};
    jd::Fling(place, root, mid, v, spin);
    Check("fling: away from his body on the flat", Near(v[0], 10 + 220 + 90) && Near(v[1], 0, 0.5f));
    Check("fling: up", Near(v[2], 260 + 60));
    Check("fling: the hand's own speed kept", v[0] > 300);
    // The tumble about the level line across the blade (its Z = world +Y here: across is X).
    Check("fling: tumbles end over end, 4 to 8 rad/s", Near(std::fabs(spin[0]), 6.0f) && Near(spin[1], 0.0f));
    // Over his middle: along its own X instead.
    const float middle[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 101, 201, 120, 1};
    float w[3] = {0, 0, 0}, ws[3] = {0, 0, 0};
    jd::Fling(middle, root, mid, w, ws);
    Check("fling: over his middle, along its own X", Near(w[0], 0, 0.5f) && Near(w[1], 310));
    // Upright blade (Z up): no level line across it, no tumble added.
    Check("fling: a blade straight up gets no tumble", Near(ws[0], 0) && Near(ws[1], 0));
    // The turn: up to about 35 degrees either way, the speed along the ground 220 to 400.
    uint32_t seed = 12345u;
    bool inRange = true;
    for (int i = 0; i < 200; ++i) {
        const jd::Toss t = jd::NextToss(&seed);
        inRange = inRange && t.r1 >= 0.0f && t.r1 <= 1.0f && t.r2 >= 0.0f && t.r2 <= 1.0f;
        float u[3] = {0, 0, 0}, us[3] = {0, 0, 0};
        jd::Fling(place, root, t, u, us);
        const float flat = std::hypot(u[0], u[1]);
        const float angle = std::atan2(u[1], u[0]);
        inRange = inRange && flat >= 219.0f && flat <= 401.0f && std::fabs(angle) <= 0.61f && u[2] >= 259.0f &&
                  u[2] <= 381.0f;
    }
    Check("fling: 200 tosses within the katana's ranges", inRange);
}

void TestDownBlows() {
    jd::DownBlows b;
    const int32_t down = 5000;
    Check("blows: the first one counts", b.Blow(down, 0xA0, 7, 1000));
    Check("blows: the same attack's other requests do not", !b.Blow(down, 0xA0, 7, 1001) &&
                                                             !b.Blow(down, 0xA0, 7, 1500));
    Check("blows: the same striker within 150 ms with another id: the same blow", !b.Blow(down, 0xA0, 8, 1600));
    Check("blows: another striker counts", b.Blow(down, 0xB0, 7, 1601));
    Check("blows: the first striker's next attack counts", b.Blow(down, 0xA0, 9, 2000));
    Check("blows: three in this down", b.Count(down) == 3);
    Check("blows: none in another down", b.Count(down + 1) == 0);
    Check("blows: a new down starts afresh", b.Blow(down + 9000, 0xA0, 9, 2100) && b.Count(down + 9000) == 1);
    Check("blows: the last down's are gone", b.Count(down) == 0);
    // 8 strikers remembered, then the oldest forgotten.
    jd::DownBlows c;
    for (uintptr_t k = 1; k <= 9; ++k) c.Blow(1, k * 0x10, 1, 10000 + k * 1000);
    Check("blows: nine strikers, nine blows", c.Count(1) == 9);
    Check("blows: the newest still remembered", !c.Blow(1, 9 * 0x10, 1, 20000));
}

void TestCut() {
    Check("cut: none without blows", jd::CutTicks(0, 1.5f) == 0);
    Check("cut: none with down_blow 0", jd::CutTicks(3, 0.0f) == 0);
    Check("cut: 1.5 s a blow", jd::CutTicks(1, 1.5f) == 2160 && jd::CutTicks(2, 1.5f) == 4320);
    Check("cut: at most a minute", jd::CutTicks(1000, 10.0f) == 60 * 1440);
    Check("end: never stays never", jd::EndAfterCut(jd::kNever, 2160) == jd::kNever);
    Check("end: no cut, as the game's", jd::EndAfterCut(9000, 0) == 9000);
    // The game's 3.5 s down from 1000: ends at 6040; two blows of 1.5 s: at 1720 (0.5 s left).
    const int32_t end = 1000 + 5040;
    Check("end: two blows of 1.5 s leave 0.5 s", jd::EndAfterCut(end, jd::CutTicks(2, 1.5f)) == 1000 + 720);
    Check("end: down_blow end: past at once", jd::EndAfterCut(end, jd::CutTicks(1, 10.0f)) < 1000);
    Check("end: no wrap below the clock's least", jd::EndAfterCut(INT32_MIN + 5, 100) == INT32_MIN);
    // `down <s>`: the down's length at most.
    Check("length: 0 ends it as it begins", jd::EndByLength(end, 1000, 0.0f) == 1000);
    Check("length: half a second", jd::EndByLength(end, 1000, 0.5f) == 1720);
    Check("length: longer than the game's leaves the game's", jd::EndByLength(end, 1000, 10.0f) == end);
    Check("length: never stays never", jd::EndByLength(jd::kNever, 1000, 0.0f) == jd::kNever);
    Check("length: not a number leaves the game's", jd::EndByLength(end, 1000, NAN) == end && jd::EndByLength(end, 1000, -1.0f) == end);
    Check("length: a clock near its end does not wrap", jd::EndByLength(INT32_MAX - 10, INT32_MAX - 5000, 10.0f) == INT32_MAX - 10);
}

void TestDownHit() {
    using H = jd::DownHit;
    Check("hit: alive: as before", jd::OnDownHit(false, true, false, true, -1) == H::Pass);
    Check("hit: downed, a revive possible: as before", jd::OnDownHit(true, false, false, true, -1) == H::Pass);
    Check("hit: the down's own killing hit goes to the game", jd::OnDownHit(true, true, true, false, -1) == H::Game);
    Check("hit: the down's own even if it looked like an enemy's", jd::OnDownHit(true, true, true, true, 0) == H::Game);
    Check("hit: not an attack's (a fall, fire): as before", jd::OnDownHit(true, true, false, false, -1) == H::Pass);
    Check("hit: a pair's kill move: the game's", jd::OnDownHit(true, true, false, true, 0) == H::Pair);
    Check("hit: an enemy's blow on the downed: dropped", jd::OnDownHit(true, true, false, true, -1) == H::Drop);
    Check("hit: names", std::string(jd::DownHitName(H::Drop)) == "dropped");
}

}  // namespace

int main() {
    TestHandsInDown();
    TestFling();
    TestDownBlows();
    TestCut();
    TestDownHit();
    TestDown();
    TestLethalGuard();
    TestDownThenDeath();
    TestDownAndRevive();
    TestStraightDeath();
    std::printf("jin_down_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
