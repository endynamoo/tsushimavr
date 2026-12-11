// Offline checks for Jin's down (src/game/JinDown.h): downed (life state 2) counts as his death
// for the hands and for the mod's defence. 2026-12-11, the owner: "I was able to keep my weapon
// in my hand and keep guarding, and that would keep me alive while I was also in a dying state."
//
//   build\bin\jin_down_selftest.exe

#include <cstdio>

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

}  // namespace

int main() {
    TestDown();
    TestLethalGuard();
    TestDownThenDeath();
    TestDownAndRevive();
    TestStraightDeath();
    std::printf("jin_down_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
