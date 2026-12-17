// Offline checks for the shield bash (src/game/ShieldBash.h, enemy_weapons.txt's shield_bash_*
// words): the grade by speed, the face-toward-target test, the stroke, the launch's numbers, the
// counter's rule and the block cooldown's hold.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BlockCooldown.h"
#include "game/EnemyWeaponProbe.h"
#include "game/ShieldBash.h"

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

bool Near(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

using shieldbash::Grade;

void TestGrade() {
    const shieldbash::Config c;
    Check("grade: the owner's numbers by default",
          c.on && c.hit == 150.0f && c.launch == 700.0f && c.force == 1.0f && Near(c.damage, 0.1f));
    Check("grade: still is nothing", shieldbash::GradeOf(0.0f, c) == Grade::None);
    Check("grade: a nudge is nothing", shieldbash::GradeOf(149.0f, c) == Grade::None);
    Check("grade: a normal swing bumps", shieldbash::GradeOf(150.0f, c) == Grade::Hit &&
                                             shieldbash::GradeOf(300.0f, c) == Grade::Hit &&
                                             shieldbash::GradeOf(449.0f, c) == Grade::Hit);
    Check("grade: a super hard swing sends flying",
          shieldbash::GradeOf(700.0f, c) == Grade::Launch && shieldbash::GradeOf(1200.0f, c) == Grade::Launch);
    Check("grade: the back's push (below 0) is nothing", shieldbash::GradeOf(-600.0f, c) == Grade::None);
    Check("grade: not a number is nothing", shieldbash::GradeOf(NAN, c) == Grade::None &&
                                                shieldbash::GradeOf(INFINITY, c) == Grade::None);
    shieldbash::Config off;
    off.on = false;
    Check("grade: noshield_bash is nothing", shieldbash::GradeOf(900.0f, off) == Grade::None);
    shieldbash::Config tuned;
    tuned.hit = 250.0f;
    tuned.launch = 700.0f;
    Check("grade: tuned", shieldbash::GradeOf(240.0f, tuned) == Grade::None &&
                              shieldbash::GradeOf(500.0f, tuned) == Grade::Hit &&
                              shieldbash::GradeOf(700.0f, tuned) == Grade::Launch);
    shieldbash::Config every;
    every.hit = 300.0f;
    every.launch = 100.0f;  // below the bump's: every bash launches
    Check("grade: a launch below the bump's launches every bash",
          shieldbash::GradeOf(299.0f, every) == Grade::None && shieldbash::GradeOf(300.0f, every) == Grade::Launch);
    Check("grade: names", std::strcmp(shieldbash::GradeName(Grade::Hit), "a BUMP") == 0 &&
                              std::strcmp(shieldbash::GradeName(Grade::Launch), "a LAUNCH") == 0);
}

void TestValid() {
    shieldbash::Config c;
    c.hit = 5.0f;
    c.launch = 99999.0f;
    c.force = -1.0f;
    c.damage = NAN;
    const shieldbash::Config v = shieldbash::Valid(c);
    Check("valid: held in range", v.hit == shieldbash::kSlowest && v.launch == shieldbash::kMostLaunch &&
                                      v.force == 0.0f && Near(v.damage, shieldbash::kDamageDefault));
}

void TestWords() {
    using enemyweapons::ParseSwitch;
    const auto plain = ParseSwitch(true, "take\n");
    Check("words: the shipped file bashes with the owner's numbers",
          plain.shields && plain.bash == shieldbash::Config{});
    const auto tuned = ParseSwitch(true, "take shield_bash_hit 200\nshield_bash_launch 600 shield_bash_force 1.5 "
                                         "shield_bash_damage 0.25\n");
    Check("words: read", tuned.bash.on && tuned.bash.hit == 200.0f && tuned.bash.launch == 600.0f &&
                             tuned.bash.force == 1.5f && Near(tuned.bash.damage, 0.25f));
    Check("words: a change is a change (read live)", !(tuned == plain));
    const auto off = ParseSwitch(true, "take noshield_bash");
    Check("words: noshield_bash", !off.bash.on && off.shields);
    const auto wild = ParseSwitch(true, "take shield_bash_hit 5000 shield_bash_launch 1 shield_bash_force 9 "
                                        "shield_bash_damage -2");
    Check("words: out of range ignored", wild.bash == shieldbash::Config{});
    Check("words: the shield trims stay", ParseSwitch(true, "take shield_roll 30 shield_bash_hit 180").shieldRoll == 30.0f &&
                                              ParseSwitch(true, "take shield_roll 30 shield_bash_hit 180").bash.hit == 180.0f);
    char text[2048];
    Check("words: described with take",
          enemyweapons::DescribeSwitch(plain, text, sizeof(text)) > 0 &&
              std::strstr(text, "shield bashes") != nullptr && std::strstr(text, "700") != nullptr);
    Check("words: described noshield_bash",
          enemyweapons::DescribeSwitch(off, text, sizeof(text)) > 0 && std::strstr(text, "noshield_bash") != nullptr);
    Check("words: no bash said with noshields",
          enemyweapons::DescribeSwitch(ParseSwitch(true, "take noshields"), text, sizeof(text)) > 0 &&
              std::strstr(text, "bashes") == nullptr);
    char small[64];
    Check("words: a short buffer is safe", enemyweapons::DescribeSwitch(plain, small, sizeof(small)) > 0 &&
                                               std::strlen(small) < sizeof(small));
}

// A shield standing up (its Z up), its outer face (its -Y) toward the world's +X: rows X (across,
// the world's +Y), Y (its inner side, toward the world's -X), Z (up), its handle at (100, 0, 120).
void Frame(float out[16]) {
    const float m[16] = {0, 1, 0, 0,    // X: along the world's +Y
                         -1, 0, 0, 0,   // Y: its inner side, toward the world's -X
                         0, 0, 1, 0,    // Z: up
                         100, 0, 120, 1};
    std::memcpy(out, m, sizeof(m));
}

void TestFace() {
    float frame[16];
    Frame(frame);
    float n[3];
    Check("face: its outer face is -Y", shieldbash::OuterFace(frame, n) && Near(n[0], 1.0f) && Near(n[1], 0.0f) &&
                                            Near(n[2], 0.0f));
    float none[16] = {};
    Check("face: no frame, no face", !shieldbash::OuterFace(none, n));
    shieldbash::Face f;
    f.low = -27.0f;
    f.high = 53.0f;
    f.mid = 13.0f;
    f.across = 24.0f;
    float local[shieldbash::kFacePoints][3], world[shieldbash::kFacePoints][3];
    shieldbash::FaceLocal(f, local);
    for (int i = 0; i < shieldbash::kFacePoints; ++i) shieldbash::ToWorld(local[i], frame, world[i]);
    Check("face: its middle", Near(world[0][0], 100.0f) && Near(world[0][1], 0.0f) && Near(world[0][2], 133.0f));
    Check("face: its rims across", Near(world[1][1], -24.0f) && Near(world[2][1], 24.0f) &&
                                       Near(world[1][2], 133.0f) && Near(world[2][2], 133.0f));
    Check("face: its ends", Near(world[3][2], 93.0f) && Near(world[4][2], 173.0f));
}

void TestFacing() {
    const float n[3] = {1.0f, 0.0f, 0.0f};  // its outer face toward +X
    const float centre[3] = {100.0f, 0.0f, 133.0f};
    const float ahead[3] = {112.0f, 5.0f, 130.0f};
    // Driven face first into him.
    const float shove[3] = {400.0f, 0.0f, 0.0f};
    shieldbash::Facing f = shieldbash::FaceInto(n, shove, centre, ahead);
    Check("facing: face first", f.ok && Near(f.push, 400.0f) && Near(f.off, 0.0f, 0.1f) && Near(f.ahead, 12.0f));
    // A hook: 45 degrees off its face still drives it.
    const float hook[3] = {300.0f, 300.0f, 0.0f};
    f = shieldbash::FaceInto(n, hook, centre, ahead);
    Check("facing: a hook 45 deg off", f.ok && Near(f.off, 45.0f, 0.1f) && Near(f.push, 300.0f));
    // 70 degrees off: its rim leads.
    const float swipe[3] = {std::cos(70.0f * 0.0174533f) * 500.0f, std::sin(70.0f * 0.0174533f) * 500.0f, 0.0f};
    f = shieldbash::FaceInto(n, swipe, centre, ahead);
    Check("facing: 70 deg off, the rim leads", !f.ok && std::strstr(f.why, "rim") != nullptr);
    // Edge on: swept along its face.
    const float edge[3] = {0.0f, 600.0f, 0.0f};
    f = shieldbash::FaceInto(n, edge, centre, ahead);
    Check("facing: edge on", !f.ok && Near(f.push, 0.0f) && std::strstr(f.why, "not its face") != nullptr);
    // Its back leads (pulled back into someone behind it).
    const float pull[3] = {-500.0f, 0.0f, 0.0f};
    const float behindAt[3] = {85.0f, 0.0f, 133.0f};
    f = shieldbash::FaceInto(n, pull, centre, behindAt);
    Check("facing: the back leads", !f.ok && f.push < 0.0f && std::strstr(f.why, "back") != nullptr);
    // Face first, but what it met is behind its face (through its handle's side).
    f = shieldbash::FaceInto(n, shove, centre, behindAt);
    Check("facing: met behind its face", !f.ok && Near(f.ahead, -15.0f) && std::strstr(f.why, "behind") != nullptr);
    // Its rim's thickness: a few cm behind still counts.
    const float rimAt[3] = {95.0f, 0.0f, 133.0f};
    Check("facing: within its rim", shieldbash::FaceInto(n, shove, centre, rimAt).ok);
    const float still[3] = {0.0f, 0.0f, 0.5f};
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    const float fast[3] = {640.0f, 0.0f, 0.0f};
    Check("facing: not moving", !shieldbash::FaceInto(n, still, centre, ahead).ok);
    Check("facing: no face", !shieldbash::FaceInto(zero, shove, centre, ahead).ok);
    Check("facing: no point asked", shieldbash::FaceInto(n, shove, centre, nullptr).ok);
    // The test feeds the grade: a hook at 45 deg pushes 300 along its face (a bump), the same
    // speed face first 424 (still a bump), 640 face first a bump too (a launch from 700).
    const shieldbash::Config c;
    Check("facing: grade by the push along its face",
          shieldbash::GradeOf(shieldbash::FaceInto(n, hook, centre, ahead).push, c) == Grade::Hit &&
              shieldbash::GradeOf(shieldbash::FaceInto(n, fast, centre, ahead).push, c) == Grade::Hit);
}

void TestStroke() {
    shieldbash::Stroke s;
    s.Update(100.0f, 150.0f);
    Check("stroke: none below shield_bash_hit", !s.live() && !s.fast() && s.number() == 0);
    s.Update(200.0f, 150.0f);
    Check("stroke: starts at shield_bash_hit", s.live() && s.fast() && s.number() == 1 && s.May(7));
    s.Update(420.0f, 150.0f);
    s.Hit(7);
    Check("stroke: each person once", !s.May(7) && s.May(8) && s.hits() == 1 && Near(s.peak(), 420.0f));
    s.Update(100.0f, 150.0f);
    Check("stroke: on above half", s.live() && !s.fast());
    s.Update(60.0f, 150.0f);
    Check("stroke: ends below half", !s.live());
    Check("stroke: an answer an image late still sees whom it hit", !s.May(7) && s.May(8));
    s.Update(300.0f, 150.0f);
    Check("stroke: the next stroke hits him again", s.live() && s.number() == 2 && s.May(7) && s.hits() == 0);
    for (uint64_t who = 10; who < 20; ++who) s.Hit(who);
    Check("stroke: at most kMost", s.hits() == shieldbash::Stroke::kMost && !s.May(99));
    Check("stroke: nobody is 0", !s.May(0));
    s.Update(NAN, 150.0f);
    Check("stroke: not a number ends it", !s.live() && !s.fast());
}

void TestLaunch() {
    const shieldbash::Config c;
    // The tall shield (mass 2.2) at shield_bash_launch: impulse 1, the parry kick's 4 m.
    const float tall = shieldbash::Impulse(700.0f, 2.2f, c);
    Check("launch: the tall shield at shield_bash_launch is 1", Near(tall, 1.0f));
    Check("launch: 4 m", Near(shieldbash::LaunchDistance(tall, c), 400.0f, 0.5f));
    Check("launch: the game's Throw at 600 cm/s", Near(shieldbash::ThrowSpeed(tall, c), 600.0f, 0.5f) &&
                                                     Near(shieldbash::ThrowLift(tall), 200.0f));
    // Harder: farther; the round shield (1.3) needs a harder swing for the same; the buckler less.
    const float hard = shieldbash::Impulse(1400.0f, 2.2f, c);
    const float round = shieldbash::Impulse(700.0f, 1.3f, c);
    Check("launch: harder goes farther", hard > tall && Near(hard, 2.0f) &&
                                             shieldbash::LaunchDistance(hard, c) > shieldbash::LaunchDistance(tall, c));
    Check("launch: by the shield's mass", round < tall && Near(round, 700.0f * 1.3f / (700.0f * 2.2f)));
    Check("launch: held in range", Near(shieldbash::Impulse(5000.0f, 2.2f, c), shieldbash::kMostImpulse) &&
                                       Near(shieldbash::Impulse(450.0f, 0.1f, c), shieldbash::kLeastImpulse));
    Check("launch: an unknown mass is the tall shield's", Near(shieldbash::Impulse(700.0f, NAN, c), 1.0f));
    Check("launch: the throw at most an explosion's", shieldbash::ThrowSpeed(shieldbash::kMostImpulse, c) <=
                                                          shieldbash::kThrowMost &&
                                                      shieldbash::ThrowLift(shieldbash::kMostImpulse) <= 300.0f);
    shieldbash::Config strong;
    strong.force = 2.0f;
    Check("launch: force doubles it", Near(shieldbash::LaunchDistance(tall, strong), 800.0f, 0.5f));
    shieldbash::Config none;
    none.force = 0.0f;
    Check("launch: force 0 is a hard hit, no flight", shieldbash::LaunchDistance(tall, none) == 0.0f &&
                                                          shieldbash::ThrowSpeed(tall, none) == 0.0f);
    // Its way: the shield's motion on the ground; straight up, from the player to him.
    float way[2];
    const float fromPlayer[2] = {0.0f, 50.0f};
    const float sideways[3] = {300.0f, 300.0f, 50.0f};
    const float up[3] = {20.0f, 0.0f, 600.0f};
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    Check("launch way: along the shield's motion (a sideways bash sends him sideways)",
          shieldbash::LaunchWay(sideways, fromPlayer, way) && Near(way[0], 0.7071f) && Near(way[1], 0.7071f));
    Check("launch way: a bash straight up goes from the player to him",
          shieldbash::LaunchWay(up, fromPlayer, way) && Near(way[0], 0.0f) && Near(way[1], 1.0f));
    Check("launch way: none", !shieldbash::LaunchWay(zero, nullptr, way));
}

void TestCounterAndCooldown() {
    using shieldbash::CounterWhyNot;
    Check("counter: a parry just now counters", CounterWhyNot(true, false, true, 0) == nullptr &&
                                                    CounterWhyNot(true, false, true, 250) == nullptr);
    Check("counter: a block held still does not", CounterWhyNot(true, false, false, 0) != nullptr);
    Check("counter: noshield_bash", CounterWhyNot(false, false, true, 0) != nullptr);
    Check("counter: Jin down or in a game's move", CounterWhyNot(true, true, true, 0) != nullptr);
    Check("counter: too long ago", CounterWhyNot(true, false, true, 251) != nullptr);

    // The block cooldown (BlockCooldown.h, 50 ms): the counter's own parry starts it at 1000. The
    // counter is answered then and is never held (CounterWhyNot asks nothing of it); a bash 30 ms
    // later is held (no hit, the stroke spent), the next stroke lands.
    const uint64_t blocked = 1000;
    const uint32_t ms = blockcooldown::kDefaultMs;
    Check("cooldown: the counter at the block itself", CounterWhyNot(true, false, true, 0) == nullptr &&
                                                           blockcooldown::Holds(blocked, blocked, ms));
    shieldbash::Stroke s;
    s.Update(400.0f, 150.0f);
    const bool heldAt30 = blockcooldown::Holds(blocked + 30, blocked, ms);
    if (heldAt30) s.Spend();  // as RealHit.cpp ShieldBashMeet does with BluntTarget's "held"
    Check("cooldown: a bash 30 ms after the block is held", heldAt30 && s.spent());
    Check("cooldown: the held stroke hits nobody more", !s.May(7) && !s.May(8));
    s.Update(420.0f, 150.0f);
    Check("cooldown: all through that stroke, past the cooldown",
          !blockcooldown::Holds(blocked + 80, blocked, ms) && !s.May(7));
    s.Update(40.0f, 150.0f);
    s.Update(500.0f, 150.0f);
    Check("cooldown: the next stroke lands", s.number() == 2 && !s.spent() && s.May(7) &&
                                                 !blockcooldown::Holds(blocked + 200, blocked, ms));
    Check("cooldown: block_cooldown 0 holds no bash", !blockcooldown::Holds(blocked + 1, blocked, 0));
}

void TestTally() {
    shieldbash::Tally t;
    Check("tally: the first call starts the clock", !t.Due(1000));
    t.bumps = 2;
    t.launches = 1;
    Check("tally: not before 10 s", !t.Due(10999));
    Check("tally: due at 10 s", t.Due(11000) && t.Total() == 3);
    t.Clear(11000);
    Check("tally: cleared", t.Total() == 0 && !t.Due(40000));
    t.held = 1;
    Check("tally: a held bash is said", t.Due(40000));
}

void TestDescribe() {
    char text[512];
    shieldbash::Describe(shieldbash::Config{}, text, sizeof(text));
    Check("describe: the words", std::strstr(text, "150") != nullptr && std::strstr(text, "700") != nullptr &&
                                     std::strstr(text, "counters") != nullptr);
    shieldbash::Config off;
    off.on = false;
    shieldbash::Describe(off, text, sizeof(text));
    Check("describe: noshield_bash", std::strstr(text, "guards only") != nullptr);
}

// 2026-12-17 (bout 369): a bash by the push toward the person, whatever part of the shield leads.
void TestToward() {
    const float him[3] = {100.0f, 0.0f, 0.0f};
    const float push[3] = {473.0f, 0.0f, 0.0f}, side[3] = {0.0f, 473.0f, 0.0f}, back[3] = {-300.0f, 0.0f, 0.0f},
                slant[3] = {300.0f, 300.0f, 0.0f}, lift[3] = {50.0f, 0.0f, 600.0f}, still[3] = {0.0f, 0.0f, 0.0f};
    const shieldbash::Config c;
    const shieldbash::Facing f = shieldbash::PushToward(push, him);
    Check("toward: a push at him bumps", f.ok && Near(f.push, 473.0f, 0.5f) && shieldbash::GradeOf(f.push, c) == Grade::Hit);
    Check("toward: past him is none", !shieldbash::PushToward(side, him).ok);
    Check("toward: away from him is none", !shieldbash::PushToward(back, him).ok);
    Check("toward: on a slant counts by its share", shieldbash::PushToward(slant, him).ok && Near(shieldbash::PushToward(slant, him).push, 300.0f, 0.5f));
    Check("toward: a lift is none", !shieldbash::PushToward(lift, him).ok);
    Check("toward: still is none", !shieldbash::PushToward(still, him).ok);
    Check("toward: his place not known is none", !shieldbash::PushToward(push, still).ok);
}

}  // namespace

int main() {
    TestToward();
    TestGrade();
    TestValid();
    TestWords();
    TestFace();
    TestFacing();
    TestStroke();
    TestLaunch();
    TestCounterAndCooldown();
    TestTally();
    TestDescribe();
    std::printf("shield_bash_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
