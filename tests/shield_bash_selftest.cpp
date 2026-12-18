// Offline checks for the shield bash (src/game/ShieldBash.h, enemy_weapons.txt's shield_bash_*
// words): the grade by speed, the face-toward-target test, the stroke, the launch's numbers, the
// counter's rule and the block cooldown's hold; 2026-12-18: the body's run in the push
// (shield_bash_run), the lower launch, and the brace against enemies' bashes (ShieldBrace.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BlockCooldown.h"
#include "game/EnemyWeaponProbe.h"
#include "game/ShieldBash.h"
#include "game/ShieldBrace.h"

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
    Check("grade: the owner's numbers by default (launch 200 from 2026-12-18)",
          c.on && c.hit == 150.0f && c.launch == 200.0f && c.force == 1.0f && Near(c.damage, 0.1f) &&
              c.run == 1.0f && c.brace && c.bracePush == shieldbrace::kPushDefault);
    Check("grade: still is nothing", shieldbash::GradeOf(0.0f, c) == Grade::None);
    Check("grade: a nudge is nothing", shieldbash::GradeOf(149.0f, c) == Grade::None);
    Check("grade: a normal swing bumps", shieldbash::GradeOf(150.0f, c) == Grade::Hit &&
                                             shieldbash::GradeOf(199.0f, c) == Grade::Hit);
    Check("grade: from 200 it sends flying (the live 227, 376, 535 of 09:32 all would)",
          shieldbash::GradeOf(200.0f, c) == Grade::Launch && shieldbash::GradeOf(227.0f, c) == Grade::Launch &&
              shieldbash::GradeOf(376.0f, c) == Grade::Launch && shieldbash::GradeOf(535.0f, c) == Grade::Launch &&
              shieldbash::GradeOf(1200.0f, c) == Grade::Launch);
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
    c.run = 9.0f;
    c.bracePush = -5.0f;
    const shieldbash::Config v = shieldbash::Valid(c);
    Check("valid: held in range", v.hit == shieldbash::kSlowest && v.launch == shieldbash::kMostLaunch &&
                                      v.force == 0.0f && Near(v.damage, shieldbash::kDamageDefault) &&
                                      v.run == shieldbash::kMostRun && v.bracePush == 0.0f);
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
    const auto run = ParseSwitch(true, "take shield_bash_run 0.5 shield_brace_push 60");
    Check("words: shield_bash_run, shield_brace_push", Near(run.bash.run, 0.5f) && run.bash.bracePush == 60.0f &&
                                                           run.bash.brace);
    Check("words: noshield_brace", !ParseSwitch(true, "take noshield_brace").bash.brace &&
                                       ParseSwitch(true, "take noshield_brace").bash.on);
    Check("words: run and brace out of range ignored",
          ParseSwitch(true, "take shield_bash_run 7 shield_brace_push 400").bash == shieldbash::Config{});
    Check("words: the shield trims stay", ParseSwitch(true, "take shield_roll 30 shield_bash_hit 180").shieldRoll == 30.0f &&
                                              ParseSwitch(true, "take shield_roll 30 shield_bash_hit 180").bash.hit == 180.0f);
    char text[2048];
    Check("words: described with take",
          enemyweapons::DescribeSwitch(plain, text, sizeof(text)) > 0 &&
              std::strstr(text, "shield bashes") != nullptr && std::strstr(text, "200") != nullptr &&
              std::strstr(text, "shield_bash_run") != nullptr && std::strstr(text, "shield_brace_push") != nullptr);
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
    // The test feeds the grade: a hook at 45 deg pushes 300 along its face, 640 face first: both
    // launch from 200 (2026-12-18); a slow nudge of 170 bumps.
    const shieldbash::Config c;
    const float nudge[3] = {170.0f, 0.0f, 0.0f};
    Check("facing: grade by the push along its face",
          shieldbash::GradeOf(shieldbash::FaceInto(n, hook, centre, ahead).push, c) == Grade::Launch &&
              shieldbash::GradeOf(shieldbash::FaceInto(n, fast, centre, ahead).push, c) == Grade::Launch &&
              shieldbash::GradeOf(shieldbash::FaceInto(n, nudge, centre, ahead).push, c) == Grade::Hit);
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
    // The tall shield (mass 2.2) at kImpulseRef (450): impulse 1, the parry kick's 4 m.
    const float tall = shieldbash::Impulse(450.0f, 2.2f, c);
    Check("launch: the tall shield at kImpulseRef is 1", Near(tall, 1.0f));
    shieldbash::Config low;
    low.launch = 20.0f;
    Check("launch: the impulse is not by shield_bash_launch (a low launch sends no farther)",
          Near(shieldbash::Impulse(450.0f, 2.2f, low), tall) &&
              Near(shieldbash::LaunchDistance(shieldbash::Impulse(3000.0f, 2.2f, low), low),
                   shieldbash::kLaunchCm * shieldbash::kMostImpulse, 0.5f));
    Check("launch: a launch at 200 with the round shield is still a clear 2 m",
          shieldbash::LaunchDistance(shieldbash::Impulse(200.0f, 1.3f, c), c) >= 200.0f - 0.5f);
    Check("launch: 4 m", Near(shieldbash::LaunchDistance(tall, c), 400.0f, 0.5f));
    Check("launch: the game's Throw at 600 cm/s", Near(shieldbash::ThrowSpeed(tall, c), 600.0f, 0.5f) &&
                                                     Near(shieldbash::ThrowLift(tall), 200.0f));
    // Harder: farther; the round shield (1.3) needs a harder swing for the same; the buckler less.
    const float hard = shieldbash::Impulse(800.0f, 2.2f, c);
    const float round = shieldbash::Impulse(450.0f, 1.3f, c);
    Check("launch: harder goes farther", hard > tall && Near(hard, 800.0f / 450.0f) &&
                                             shieldbash::LaunchDistance(hard, c) > shieldbash::LaunchDistance(tall, c));
    Check("launch: by the shield's mass", round < tall && Near(round, 1.3f / 2.2f));
    Check("launch: at most 8 m at force 1", shieldbash::LaunchDistance(shieldbash::kMostImpulse, c) <= 800.0f + 0.5f);
    Check("launch: held in range", Near(shieldbash::Impulse(5000.0f, 2.2f, c), shieldbash::kMostImpulse) &&
                                       Near(shieldbash::Impulse(450.0f, 0.1f, c), shieldbash::kLeastImpulse));
    Check("launch: an unknown mass is the tall shield's", Near(shieldbash::Impulse(450.0f, NAN, c), 1.0f));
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
    Check("describe: the words", std::strstr(text, "150") != nullptr && std::strstr(text, "200") != nullptr &&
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
    Check("toward: a push at him sends him flying (from 200)",
          f.ok && Near(f.push, 473.0f, 0.5f) && shieldbash::GradeOf(f.push, c) == Grade::Launch);
    Check("toward: past him is none", !shieldbash::PushToward(side, him).ok);
    Check("toward: away from him is none", !shieldbash::PushToward(back, him).ok);
    Check("toward: on a slant counts by its share", shieldbash::PushToward(slant, him).ok && Near(shieldbash::PushToward(slant, him).push, 300.0f, 0.5f));
    Check("toward: a lift is none", !shieldbash::PushToward(lift, him).ok);
    Check("toward: still is none", !shieldbash::PushToward(still, him).ok);
    Check("toward: his place not known is none", !shieldbash::PushToward(push, still).ok);
}

// 2026-12-18: the body's run in the push (shield_bash_run).
void TestRun() {
    float out[3];
    const float run[3] = {300.0f, 0.0f, -50.0f};  // the game's run, downhill
    Check("run: the body's run counts on the ground", Near(shieldbash::BodyShare(run, 1.0f, out), 300.0f) &&
                                                          Near(out[0], 300.0f) && out[2] == 0.0f);
    Check("run: shield_bash_run scales it", Near(shieldbash::BodyShare(run, 0.5f, out), 150.0f) && Near(out[0], 150.0f));
    Check("run: shield_bash_run 0 leaves it out", shieldbash::BodyShare(run, 0.0f, out) == 0.0f && out[0] == 0.0f);
    const float teleport[3] = {5000.0f, 0.0f, 0.0f};
    Check("run: a teleport is no run", shieldbash::BodyShare(teleport, 1.0f, out) == 0.0f && out[0] == 0.0f);
    const float fall[3] = {0.0f, 0.0f, -900.0f};
    Check("run: a fall is no run", shieldbash::BodyShare(fall, 1.0f, out) == 0.0f);
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("run: not a number is none", shieldbash::BodyShare(bad, 1.0f, out) == 0.0f && out[0] == 0.0f);
    Check("run: no body is none", shieldbash::BodyShare(nullptr, 1.0f, out) == 0.0f);
    // The owner's case: the shield held still and forward, a run at 272 cm/s into him: the push
    // toward him is the run's, a launch at the default 200; at a walk (120) nothing.
    const shieldbash::Config c;
    const float him[3] = {80.0f, 0.0f, 0.0f};
    const float game[3] = {272.0f, 0.0f, 0.0f}, walk[3] = {120.0f, 0.0f, 0.0f};
    shieldbash::BodyShare(game, c.run, out);
    const shieldbash::Facing f = shieldbash::PushToward(out, him);
    Check("run: a run into him with the shield still launches", f.ok && shieldbash::GradeOf(f.push, c) == Grade::Launch);
    shieldbash::BodyShare(walk, c.run, out);
    Check("run: a walk into him does nothing", shieldbash::GradeOf(shieldbash::PushToward(out, him).push, c) == Grade::None);
    // A run past him (he is to the side) is no bash.
    const float side[3] = {0.0f, 80.0f, 0.0f};
    shieldbash::BodyShare(game, c.run, out);
    Check("run: running past him is none", !shieldbash::PushToward(out, side).ok);
}

// 2026-12-18: the brace against an enemy's bash (ShieldBrace.h).
void TestBrace() {
    using shieldbrace::Kind;
    Check("brace kind: red", shieldbrace::KindOf(-1, false) == Kind::Red);
    Check("brace kind: a shield's blow", shieldbrace::KindOf(0, true) == Kind::ShieldBlow &&
                                             shieldbrace::KindOf(-1, true) == Kind::ShieldBlow);
    Check("brace kind: an ordinary strike", shieldbrace::KindOf(0, false) == Kind::Plain &&
                                                shieldbrace::KindOf(1, false) == Kind::Plain &&
                                                shieldbrace::KindOf(99, false) == Kind::Plain);
    Check("brace kind: bashes", shieldbrace::IsBash(Kind::Red) && shieldbrace::IsBash(Kind::ShieldBlow) &&
                                    !shieldbrace::IsBash(Kind::Plain));
    // Its face toward +X at the origin; him at 100 cm.
    const float n[3] = {1.0f, 0.0f, 0.0f}, centre[3] = {0.0f, 0.0f, 130.0f};
    const float ahead[3] = {100.0f, 0.0f, 0.0f}, slant[3] = {100.0f, 100.0f, 0.0f}, wide[3] = {30.0f, 100.0f, 0.0f},
                behind[3] = {-100.0f, 10.0f, 0.0f}, far[3] = {400.0f, 0.0f, 0.0f};
    shieldbrace::Facing f = shieldbrace::Faces(n, centre, ahead);
    Check("brace face: straight at him", f.ok && Near(f.off, 0.0f, 0.1f) && Near(f.distance, 100.0f));
    f = shieldbrace::Faces(n, centre, slant);
    Check("brace face: 45 deg off braces", f.ok && Near(f.off, 45.0f, 0.1f));
    f = shieldbrace::Faces(n, centre, wide);
    Check("brace face: 73 deg off does not", !f.ok && std::strstr(f.why, "turned") != nullptr);
    f = shieldbrace::Faces(n, centre, behind);
    Check("brace face: him behind it", !f.ok && std::strstr(f.why, "away") != nullptr);
    f = shieldbrace::Faces(n, centre, far);
    Check("brace face: too far", !f.ok && std::strstr(f.why, "far") != nullptr);
    const float flat[3] = {0.2f, 0.0f, 0.98f}, tilted[3] = {0.7f, 0.0f, 0.7f}, none[3] = {0.0f, 0.0f, 0.0f};
    Check("brace face: held flat braces nothing", !shieldbrace::Faces(flat, centre, ahead).ok);
    Check("brace face: tilted 45 deg still braces", shieldbrace::Faces(tilted, centre, ahead).ok);
    Check("brace face: no face", !shieldbrace::Faces(none, centre, ahead).ok);
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("brace face: him not known", !shieldbrace::Faces(n, centre, bad).ok);
    const float onTop[3] = {0.5f, 0.0f, 0.0f};
    Check("brace face: him on top of it", shieldbrace::Faces(n, centre, onTop).ok);
    // Why not.
    const shieldbrace::Facing ok = shieldbrace::Faces(n, centre, ahead);
    Check("brace: a facing shield braces a bash", shieldbrace::WhyNot(true, true, Kind::Red, ok) == nullptr &&
                                                      shieldbrace::WhyNot(true, true, Kind::ShieldBlow, ok) == nullptr);
    Check("brace: never an ordinary strike", shieldbrace::WhyNot(true, true, Kind::Plain, ok) != nullptr);
    Check("brace: noshield_brace", std::strstr(shieldbrace::WhyNot(false, true, Kind::Red, ok), "noshield_brace") != nullptr);
    Check("brace: no shield", std::strstr(shieldbrace::WhyNot(true, false, Kind::Red, ok), "no shield") != nullptr);
    Check("brace: its face away", shieldbrace::WhyNot(true, true, Kind::Red, shieldbrace::Faces(n, centre, behind)) != nullptr);
    // The impact.
    Check("brace push: a sword's is shield_brace_push", Near(shieldbrace::PushCm(40.0f, 1.0f), 40.0f));
    Check("brace push: a heavy weapon's more", Near(shieldbrace::PushCm(40.0f, 1.7f), 68.0f));
    Check("brace push: at most kMostPush", shieldbrace::PushCm(150.0f, 1.8f) == shieldbrace::kMostPush);
    Check("brace push: 0 is none", shieldbrace::PushCm(0.0f, 1.0f) == 0.0f && shieldbrace::PushCm(NAN, 1.0f) == 0.0f);
    Check("brace push: an unknown weight is a sword's", Near(shieldbrace::PushCm(40.0f, NAN), 40.0f));
    Check("brace arm: by the weight, at most kMostArm", Near(shieldbrace::ArmCm(1.0f), shieldbrace::kArmCm) &&
                                                            shieldbrace::ArmCm(1.7f) <= shieldbrace::kMostArm &&
                                                            shieldbrace::ArmCm(1.7f) > shieldbrace::ArmCm(1.0f));
    float away[2];
    const float him[3] = {100.0f, 0.0f, 0.0f}, me[3] = {0.0f, 0.0f, 0.0f};
    Check("brace away: from him to the player", shieldbrace::Away(him, me, away) && Near(away[0], -1.0f) &&
                                                    Near(away[1], 0.0f));
    Check("brace away: on top of each other is none", !shieldbrace::Away(me, me, away));
    // The arm's knock-back: out to its farthest at kArmPeak, back by kArmSettle.
    shieldbrace::Shove s;
    const float way[3] = {-1.0f, 0.0f, 0.0f};
    float o[3];
    Check("shove: none before it starts", !s.At(0.0, o) && o[0] == 0.0f);
    s.Start(way, 14.0f, 10.0);
    Check("shove: none before its start time", !s.At(9.9, o));
    Check("shove: starts at 0", s.At(10.0, o) && Near(o[0], 0.0f));
    Check("shove: farthest at the peak", s.At(10.0 + shieldbrace::kArmPeak, o) && Near(o[0], -14.0f, 0.05f));
    float mid[3];
    s.At(10.0 + 0.2, mid);
    Check("shove: on its way back", mid[0] > -14.0f && mid[0] < -0.5f);
    Check("shove: back by kArmSettle", s.At(10.0 + shieldbrace::kArmSettle - 0.001, o) && std::fabs(o[0]) < 0.3f &&
                                           !s.At(10.0 + shieldbrace::kArmSettle + 0.01, o) && o[0] == 0.0f);
    Check("shove: never past kMostArm", (s.Start(way, 99.0f, 0.0), s.At(shieldbrace::kArmPeak, o)) &&
                                            Near(o[0], -shieldbrace::kMostArm, 0.05f));
    s.Start(way, NAN, 0.0);
    Check("shove: not a number is none", !s.At(0.01, o));
}

}  // namespace

int main() {
    TestRun();
    TestBrace();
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
