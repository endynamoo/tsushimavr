// Offline checks for the head punch's knock-down (src/game/KnockDown.h, HeadKnock.h AskFor,
// the owner 2026-12-09: "a hard head punch knocks an enemy DOWN, a fall to the ground and get
// up"): the stun kind a hit record's flags carry, what each rank is asked for, the throw's way
// and speed, and hand_to_hand.txt's `head_knock down|stun`.
//
//   build\bin\knockdown_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/HeadKnock.h"
#include "game/KnockDown.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace kd = tsv::knockdown;
namespace hk = tsv::headknock;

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

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

// The knock-down's entry carries HitLog.cpp's hook at every start: refused until 2026-12-17.
void TestEntry() {
    const uint8_t game[12] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B};
    uint8_t now[12];
    std::memcpy(now, game, sizeof(now));
    Check("entry: the game's own", kd::EntryOf(now, game, sizeof(now)) == kd::Entry::Plain);
    now[0] = 0xE9;
    now[1] = 0x12;
    Check("entry: the mod's hook", kd::EntryOf(now, game, sizeof(now)) == kd::Entry::Hooked);
    now[0] = 0xFF;
    now[1] = 0x25;
    Check("entry: a far hook", kd::EntryOf(now, game, sizeof(now)) == kd::Entry::Hooked);
    now[0] = 0x40;
    Check("entry: other code", kd::EntryOf(now, game, sizeof(now)) == kd::Entry::Wrong);
    Check("entry: nothing read", kd::EntryOf(now, game, 0) == kd::Entry::Wrong);
}

void TestKinds() {
    using K = kd::Kind;
    Check("kind: no stun flag is none", kd::KindOf(0x03C00041) == K::None);
    Check("kind: the mod's own hits carry a Stumble (11C01041)", kd::KindOf(0x11C01041) == K::Stumble);
    Check("kind: 0x800 is Flinch", kd::KindOf(0x800) == K::Flinch);
    Check("kind: 0x1000 is Stumble", kd::KindOf(0x1000) == K::Stumble);
    Check("kind: 0x2000 is Throw", kd::KindOf(0x2000) == K::Throw);
    Check("kind: 0x8000 is Immobilize", kd::KindOf(0x8000) == K::Immobilize);
    Check("kind: 0x10000 is Dismount", kd::KindOf(0x10000) == K::Dismount);
    Check("kind: Throw wins over Flinch", kd::KindOf(0x2800) == K::Throw);
    Check("kind: the mod's flag alone is none", kd::KindOf(kd::kModHitFlag | 0x41) == K::None);
    Check("kind: names", std::string(kd::KindName(K::Throw)).find("Throw") == 0 &&
                             std::string(kd::KindName(K::None)) == "none");
    Check("status: 0 Staggered, 1 KnockedDown, 4 Burning",
          std::string(kd::StatusName(0)) == "Staggered" && std::string(kd::StatusName(1)) == "KnockedDown" &&
              std::string(kd::StatusName(4)) == "Burning" && std::string(kd::StatusName(40)) == "other");
    Check("probe: a stun is logged", kd::WorthLogging(0x2000, 0));
    Check("probe: a KnockedDown status is logged", kd::WorthLogging(0x100, 1u << kd::kKnockedDown));
    Check("probe: a Staggered status is logged", kd::WorthLogging(0x100, 1u << kd::kStaggered));
    Check("probe: the mod's own hit (its Stumble) is not", !kd::WorthLogging(0x11C01041, 0));
    Check("probe: a game Stumble is", kd::WorthLogging(0x01C01041, 0));
    Check("probe: a game combo hit's Flinch is not", !kd::WorthLogging(0x03C00841, 0));
    Check("probe: a plain hit is not", !kd::WorthLogging(0x03C00041, 0));
    Check("probe: a Throw by anyone is", kd::WorthLogging(kd::kModHitFlag | 0x2000, 0));
    Check("probe: Burning alone is not", !kd::WorthLogging(0x100, 1u << 4));
}

void TestAsk() {
    using eliteboss::Rank;
    hk::Settings s;
    Check("ask: down by default", s.mode == hk::Mode::Down);
    Check("ask: a normal enemy is thrown", hk::AskFor(s, Rank::Normal) == hk::Ask::Throw);
    Check("ask: an elite stumbles", hk::AskFor(s, Rank::Elite) == hk::Ask::Stumble);
    Check("ask: a boss asks nothing of the game's (his stagger stays)", hk::AskFor(s, Rank::Boss) == hk::Ask::Fallback);
    s.mode = hk::Mode::Stun;
    Check("ask: head_knock stun keeps the Stun and knock-back for all",
          hk::AskFor(s, Rank::Normal) == hk::Ask::Fallback && hk::AskFor(s, Rank::Elite) == hk::Ask::Fallback);
    Check("ask: names", std::string(hk::AskName(hk::Ask::Throw)).find("Throw") != std::string::npos);
    // The decision before it is unchanged: a boss is a Stagger, a normal enemy and an elite a Knock.
    hk::Settings d;
    Check("ask: the decision still knocks a normal enemy",
          hk::Decide(d, 170.0f, 40.0f, Rank::Normal, false, false) == hk::Result::Knock);
    Check("ask: and staggers a boss", hk::Decide(d, 170.0f, 40.0f, Rank::Boss, false, false) == hk::Result::Stagger);
}

void TestThrow() {
    Check("speed: at head_speed the light throw", Near(kd::ThrowSpeed(35.0f, 35.0f), 300.0f));
    Check("speed: under it still the light throw", Near(kd::ThrowSpeed(10.0f, 35.0f), 300.0f));
    Check("speed: 435 cm/s over it adds half", Near(kd::ThrowSpeed(435.0f, 35.0f), 500.0f));
    Check("speed: at most 800", Near(kd::ThrowSpeed(5000.0f, 35.0f), 800.0f));
    Check("speed: NaN is the light throw", Near(kd::ThrowSpeed(NAN, 35.0f), 300.0f));

    float way[2] = {};
    const float fist[3] = {0.0f, 300.0f, -50.0f};
    const float fromJin[2] = {100.0f, 0.0f};
    Check("way: along the fist on the ground", kd::WayOf(fist, fromJin, way) && Near(way[0], 0.0f) && Near(way[1], 1.0f));
    const float slow[3] = {1.0f, 1.0f, 400.0f};  // an uppercut: no way on the ground
    Check("way: a fist with no way on the ground: from Jin to him",
          kd::WayOf(slow, fromJin, way) && Near(way[0], 1.0f) && Near(way[1], 0.0f));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("way: a NaN fist: from Jin", kd::WayOf(bad, fromJin, way) && Near(way[0], 1.0f));
    const float none[2] = {0.0f, 0.0f};
    Check("way: neither: no way", !kd::WayOf(slow, none, way));
    Check("way: no fist at all: from Jin", kd::WayOf(nullptr, fromJin, way) && Near(way[0], 1.0f));
    const float diag[3] = {300.0f, -300.0f, 0.0f};
    Check("way: unit length", kd::WayOf(diag, fromJin, way) && Near(way[0] * way[0] + way[1] * way[1], 1.0f));

    float v[4] = {};
    const float east[2] = {1.0f, 0.0f};
    kd::ThrowVelocity(east, 500.0f, v);
    Check("throw: velocity along the way with the lift",
          Near(v[0], 500.0f) && Near(v[1], 0.0f) && Near(v[2], kd::kThrowLift) && v[3] == 0.0f);
    float w[4] = {};
    kd::StumbleWay(east, w);
    Check("stumble: the unit way, flat", Near(w[0], 1.0f) && w[2] == 0.0f && w[3] == 0.0f);
}

void TestConfig() {
    const unarmed::Config plain = unarmed::Parse(true, "");
    Check("config: head_knock down by default", plain.head.mode == hk::Mode::Down);
    const unarmed::Config stun = unarmed::Parse(true, "head_knock stun");
    Check("config: head_knock stun", stun.head.mode == hk::Mode::Stun && Near(stun.head.knock, 1.5f));
    const unarmed::Config down = unarmed::Parse(true, "head_knock stun\nhead_knock down");
    Check("config: head_knock down", down.head.mode == hk::Mode::Down);
    const unarmed::Config both = unarmed::Parse(true, "head_knock stun head_knock 3");
    Check("config: a mode and a distance", both.head.mode == hk::Mode::Stun && Near(both.head.knock, 3.0f));
    const unarmed::Config metres = unarmed::Parse(true, "head_knock 2");
    Check("config: a distance alone keeps down", metres.head.mode == hk::Mode::Down && Near(metres.head.knock, 2.0f));
    const unarmed::Config caps = unarmed::Parse(true, "HEAD_KNOCK STUN");
    Check("config: words in capitals", caps.head.mode == hk::Mode::Stun);
}

}  // namespace

int main() {
    TestEntry();
    TestKinds();
    TestAsk();
    TestThrow();
    TestConfig();
    std::printf("knockdown_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
