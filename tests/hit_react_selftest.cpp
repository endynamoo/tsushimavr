// Offline checks for hit reactions, stage 1 (src/game/HitReact.h, docs/HIT-REACTIONS.md):
// 1. hit_react.txt's words; no file is probe.
// 2. The strength: 0 under the floor, rising steadily, 1 at the knee, capped at 1.5; size tables.
// 3. The spring: 0 at the start, its peak near a quarter period, exactly 0 by 0.45 s at 3 Hz.
// 4. The world clock: slow motion stretches it, a pause holds it (RagdollDrive.h Clock).
// 5. A punch along +X moves the skull toward +X; the neck follows less; joints outside the block
//    are unchanged to the bit.
// 6. NaN in, nothing written; a joint moved over 40 cm refused.
// 7. Two jobs at the same age (both eyes) give the same pose; nothing accumulates.
// 8. The by-name block check: Jin's own block passes, a shifted or foreign one fails.
// 9. Stacking stays at or under 1.3 x max.
// 10. The write check: a write that shows sticks, one that does not is caught.
// Stage 2, the body (src/game/HitReactBody.h):
// 11. Its words (body, shoulder, body_hz; body 0 shoulder 0 is no body reactions).
// 12. The way: a slice across the body drags along the edge; one drawn along the steel loses
//     that part; a thrust or a punch pushes along its motion.
// 13. The by-name map: Jin's own rig passes; a missing, reordered, resized or foreign one fails.
// 14. The pose check: a body passes; a joint far off, or a clavicle off its chest, fails.
// 15. The bone: a belly cut strikes the low spine, a chest cut the chest (the spine below at
//     half), a shoulder cut pulls that shoulder (the spine at half), a thrust never a shoulder,
//     a thigh the low spine at 30%; the power and the stiffness scale it.
// 16. The turn: the chest moves with the push; the joints below the struck one are unchanged to
//     the bit; a shoulder's pull leaves the other arm unchanged to the bit; NaN and 40 cm refused.
// 17. Three slices in a combo stay at or under 1.3 x max; the reaction ends exactly; both eyes
//     at the same age match.

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <vector>

#include "game/HitReact.h"
#include "game/HitReactBody.h"
#include "game/RagdollDrive.h"  // Clock

using namespace tsv::hitreact;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}
bool Near(float a, float b, float t) { return std::fabs(a - b) <= t; }

void TestWords() {
    Settings none = Parse(false, "");
    Check("no file: probe", none.mode == Mode::Probe);
    Check("off", Parse(true, "off").mode == Mode::Off);
    Check("on", Parse(true, "on").mode == Mode::On);
    Check("an empty file: probe", Parse(true, "").mode == Mode::Probe);
    Settings t = Parse(true, "on head 10 max 15 knee 600 hz 4 # tuned");
    Check("tuning words", t.mode == Mode::On && t.head == 10.0f && t.most == 15.0f && t.knee == 600.0f && t.hz == 4.0f);
    Settings bad = Parse(true, "probe head 99 knee 10 hz 0");
    Check("out-of-range numbers keep the defaults", bad.head == 12.0f && bad.knee == 500.0f && bad.hz == 3.0f);
    char line[512];
    Check("describe", Describe(t, line, sizeof(line)) > 0 && std::strstr(line, "WRITES") != nullptr);
}

void TestStrength() {
    const Settings s;
    Check("a tap does nothing", Strength(100.0f, s.floor, s.knee) == 0.0f);
    Check("just under the floor", Strength(149.9f, s.floor, s.knee) == 0.0f);
    Check("1 at the knee", Near(Strength(500.0f, s.floor, s.knee), 1.0f, 1e-5f));
    float last = -1.0f;
    bool rising = true, capped = true;
    for (float v = 150.0f; v <= 20000.0f; v += 10.0f) {
        const float k = Strength(v, s.floor, s.knee);
        rising = rising && k >= last;
        capped = capped && k <= 1.5f;
        last = k;
    }
    Check("rises steadily", rising);
    Check("never over 1.5", capped);
    Check("near 1.5 when very fast", Strength(1.0e5f, s.floor, s.knee) > 1.49f);
    Check("continuous at the knee", Near(Strength(500.1f, s.floor, s.knee), 1.0f, 1e-3f));
    Check("NaN speed: nothing", Strength(NAN, s.floor, s.knee) == 0.0f);
    // The doc's example: 600 cm/s, about 1.08; 12.7 deg at the skull, 4.5 at the neck.
    const float k = Strength(600.0f, s.floor, s.knee);
    Check("600 cm/s", Near(k, 1.077f, 0.01f));
    Check("the skull's peak", Near(PeakAt(s, k, 1.0f, 0) / kDegree, 12.9f, 0.2f));
    Check("the neck's peak", Near(PeakAt(s, k, 1.0f, 1) / kDegree, 4.5f, 0.1f));
    Check("the cap", Near(PeakAt(s, 1.5f, 0.5f, 0) / kDegree, s.most, 1e-4f));
    Check("no strength, no peak", PeakAt(s, 0.0f, 1.0f, 0) == 0.0f);
    Check("a brute is stiffer", SizeFor("Brute", 0) == 2.2f && SizeFor("OniBrute", 0) == 2.2f);
    Check("a shieldman", SizeFor("Shieldman", 0) == 1.2f && SizeFor("Samurai", 0) == 1.2f);
    Check("an elite and a boss", SizeFor("Skirmisher", 1) == 1.5f && SizeFor("Skirmisher", 2) == 2.5f);
    Check("normal", SizeFor("Skirmisher", 0) == 1.0f && SizeFor(nullptr, 0) == 1.0f);
}

void TestSpring() {
    const Settings s;
    Check("0 at the start", SpringAt(0.0f, s.hz, s.zeta) == 0.0f);
    Check("0 before", SpringAt(-0.1f, s.hz, s.zeta) == 0.0f);
    Check("small just after (no pop)", SpringAt(0.002f, s.hz, s.zeta) < 0.1f);
    float most = 0.0f, at = 0.0f;
    for (float t = 0.0f; t < 0.5f; t += 0.0005f) {
        const float g = SpringAt(t, s.hz, s.zeta);
        if (g > most) {
            most = g;
            at = t;
        }
    }
    Check("peak 1", Near(most, 1.0f, 1e-3f));
    Check("peak near a quarter period", at > 0.04f && at <= 0.25f / s.hz + 0.005f);
    float under = 0.0f;
    for (float t = at; t < 0.45f; t += 0.0005f) under = std::fmin(under, SpringAt(t, s.hz, s.zeta));
    Check("one small overshoot back", under < -0.05f && under > -0.35f);
    Check("under 0.1 deg of an 18 deg peak by 0.44 s",
          std::fabs(SpringAt(0.44f, s.hz, s.zeta)) * 18.0f < 0.1f);
    Check("exactly 0 by 0.45 s", SpringAt(0.45f, s.hz, s.zeta) == 0.0f && SpringEnd(s.hz) <= 0.4501f);
    float worst = 0.0f;
    for (float t = 0.0f; t < 0.46f; t += 0.0005f) {
        worst = std::fmax(worst, std::fabs(SpringAt(t + 0.0005f, s.hz, s.zeta) - SpringAt(t, s.hz, s.zeta)));
    }
    Check("smooth (no step over 2% a half ms)", worst < 0.02f);
}

void TestClock() {
    const Settings s;
    // Real time: 90 jobs a second for 0.3 s.
    tsv::ragdoll::Clock real, slow, paused;
    float ageReal = 0.0f, ageSlow = 0.0f, agePaused = 0.0f;
    for (int i = 0; i <= 27; ++i) {
        const double wall = 10.0 + i / 90.0;
        ageReal += real.Next(wall, 1.0f, 0.25f);
        ageSlow += slow.Next(wall, 0.1f, 0.25f);   // Mushin's x0.10
        agePaused += paused.Next(wall, 0.0f, 0.25f);
    }
    Check("real time", Near(ageReal, 0.3f, 0.002f));
    Check("slow motion stretches it", Near(ageSlow, 0.03f, 0.001f));
    Check("a pause holds it", agePaused == 0.0f);
    Check("still at the peak's side in slow motion", SpringAt(ageSlow, s.hz, s.zeta) > 0.5f);
    tsv::ragdoll::Clock gap;
    gap.Next(1.0, 1.0f, 0.25f);
    Check("no catch-up after a stall", gap.Next(3.0, 1.0f, 0.25f) == 0.0f);
}

// A synthetic rig: 20 joints, a head block 5..14 (neck base 5, skull 8) standing up +Z.
constexpr int kJoints = 20, kFirst = 5, kSkull = 8, kLast = 14;
std::vector<float> Rig() {
    std::vector<float> m(kJoints * 16, 0.0f);
    for (int j = 0; j < kJoints; ++j) {
        float* r = m.data() + j * 16;
        r[0] = r[5] = r[10] = r[15] = 1.0f;
        r[12] = 0.5f * j;
        r[13] = 0.0f;
        r[14] = j < kFirst ? 100.0f + 5.0f * j : j <= kSkull ? 150.0f + 3.0f * (j - kFirst) : 160.0f + 2.0f * (j - kSkull);
    }
    return m;
}

// The whole write as the hook does it, on a copy of the rig's block, for an age.
bool Pose(std::vector<float>* rig, const Impulse* imps, int n, const Settings& s) {
    const int size = kLast - kFirst + 1, skull = kSkull - kFirst;
    float* block = rig->data() + kFirst * 16;
    std::vector<float> game(block, block + size * 16), buf = game;
    float pivots[kLinks][3];
    std::memcpy(pivots[0], game.data() + skull * 16 + 12, sizeof(pivots[0]));
    std::memcpy(pivots[1], game.data() + 12, sizeof(pivots[1]));
    float delta[kLinks][9], angle[kLinks];
    if (!Turns(imps, n, s, delta, angle)) return false;
    if (!ApplyTurns(buf.data(), game.data(), size, skull, delta, pivots)) return false;
    std::memcpy(block, buf.data(), buf.size() * sizeof(float));
    return true;
}

Impulse Punch(const std::vector<float>& rig, const float way[3], float strength, const Settings& s, float age) {
    Impulse m;
    m.used = true;
    const float* face = rig.data() + (kSkull + 2) * 16 + 12;  // a little above the skull
    const float at[3] = {face[0] - 8.0f, face[1], face[2]};      // in front of it, against +X
    float pivots[kLinks][3];
    std::memcpy(pivots[0], rig.data() + kSkull * 16 + 12, sizeof(pivots[0]));
    std::memcpy(pivots[1], rig.data() + kFirst * 16 + 12, sizeof(pivots[1]));
    Aim(&m, at, way, pivots);
    for (int l = 0; l < kLinks; ++l) m.peak[l] = PeakAt(s, strength, 1.0f, l);
    m.age = age;
    return m;
}

void TestWrite() {
    const Settings s;
    const float x[3] = {1.0f, 0.0f, 0.0f};
    const std::vector<float> game = Rig();
    std::vector<float> rig = game;
    const Impulse m = Punch(game, x, 1.0f, s, 0.06f);
    Check("aimed", m.aimed && m.hasAxis[0] && m.hasAxis[1]);
    Check("written", Pose(&rig, &m, 1, s));
    const float* top0 = game.data() + kLast * 16 + 12;
    const float* top1 = rig.data() + kLast * 16 + 12;
    Check("the head's top moves toward +X", top1[0] - top0[0] > 1.0f);
    Check("not sideways", Near(top1[1], top0[1], 1e-3f));
    const float* neck0 = game.data() + (kSkull - 1) * 16 + 12;
    const float* neck1 = rig.data() + (kSkull - 1) * 16 + 12;
    Check("the neck follows, less", neck1[0] - neck0[0] > 0.0f && neck1[0] - neck0[0] < top1[0] - top0[0]);
    Check("the neck's base stays (its own pivot)",
          std::memcmp(game.data() + kFirst * 16 + 12, rig.data() + kFirst * 16 + 12, 12) == 0);
    Check("outside the block unchanged to the bit",
          std::memcmp(game.data(), rig.data(), kFirst * 16 * sizeof(float)) == 0 &&
              std::memcmp(game.data() + (kLast + 1) * 16, rig.data() + (kLast + 1) * 16,
                          (kJoints - kLast - 1) * 16 * sizeof(float)) == 0);
    // Joint lengths kept (rigid turns).
    const float* a0 = game.data() + kSkull * 16 + 12;
    const float* a1 = rig.data() + kSkull * 16 + 12;
    const float d0 = std::hypot(top0[0] - a0[0], top0[1] - a0[1], top0[2] - a0[2]);
    const float d1 = std::hypot(top1[0] - a1[0], top1[1] - a1[1], top1[2] - a1[2]);
    Check("rigid", Near(d0, d1, 1e-3f));
    // The doc's example size: a 600 cm/s punch moves the face a few cm.
    std::vector<float> doc = game;
    const Impulse p = Punch(game, x, Strength(600.0f, s.floor, s.knee), s, 0.063f);
    Pose(&doc, &p, 1, s);
    const float* face0 = game.data() + kLast * 16 + 12;
    const float* face1 = doc.data() + kLast * 16 + 12;
    const float moved = std::hypot(face1[0] - face0[0], face1[1] - face0[1], face1[2] - face0[2]);
    Check("subtle: a few cm at the top of the head", moved > 2.0f && moved < 8.0f);
    // The other way.
    std::vector<float> back = game;
    const float minusX[3] = {-1.0f, 0.0f, 0.0f};
    const Impulse b = Punch(game, minusX, 1.0f, s, 0.06f);
    Pose(&back, &b, 1, s);
    Check("a punch along -X moves it toward -X", back[kLast * 16 + 12] < game[kLast * 16 + 12] - 1.0f);
    // At age 0 and after the end: nothing turns.
    std::vector<float> start = game;
    const Impulse z = Punch(game, x, 1.0f, s, 0.0f);
    Check("age 0: nothing to write", !Pose(&start, &z, 1, s));
    const Impulse e = Punch(game, x, 1.0f, s, 0.5f);
    Check("over", Over(e, s) && !Over(m, s));
    // A push straight through the pivots turns nothing about them.
    Impulse through;
    const float up[3] = {0.0f, 0.0f, 1.0f};
    float pivots[kLinks][3] = {{0, 0, 0}, {0, 0, -10}};
    const float at[3] = {0.0f, 0.0f, 10.0f};
    Aim(&through, at, up, pivots);
    Check("through the pivot: no axis", !through.hasAxis[0] && !through.hasAxis[1]);
}

void TestGuards() {
    const Settings s;
    const float x[3] = {1.0f, 0.0f, 0.0f};
    std::vector<float> game = Rig();
    game[(kSkull + 3) * 16 + 2] = NAN;  // a NaN in his pose
    std::vector<float> rig = game;
    const Impulse m = Punch(Rig(), x, 1.0f, s, 0.06f);
    Check("NaN in: nothing written", !Pose(&rig, &m, 1, s));
    Check("NaN in: the pose untouched", std::memcmp(game.data(), rig.data(), game.size() * sizeof(float)) == 0);
    // A joint far from the pivot moved over 40 cm: refused.
    std::vector<float> far = Rig();
    far[kLast * 16 + 14] = 600.0f;  // 4.4 m above his skull
    std::vector<float> farCopy = far;
    Settings big = s;
    big.most = 30.0f;
    big.head = 30.0f;
    const Impulse f = Punch(Rig(), x, 1.5f, big, 0.06f);
    Check("over 40 cm moved: refused", !Pose(&farCopy, &f, 1, big));
    // A broken world matrix.
    const float flat[16] = {0};
    float out[3];
    const float p[3] = {1, 2, 3};
    Check("a degenerate world matrix", !WorldToModel(flat, p, out));
}

void TestEyes() {
    const Settings s;
    const float x[3] = {1.0f, 0.0f, 0.0f};
    const std::vector<float> game = Rig();
    std::vector<float> left = game, right = game;
    const Impulse m = Punch(game, x, 1.0f, s, 0.08f);
    Pose(&left, &m, 1, s);
    Pose(&right, &m, 1, s);
    Check("both eyes the same pose", std::memcmp(left.data(), right.data(), left.size() * sizeof(float)) == 0);
    // The game rewrites the buffer each job: the same age on a fresh pose gives the same again.
    std::vector<float> again = game;
    Pose(&again, &m, 1, s);
    Check("nothing accumulates", std::memcmp(left.data(), again.data(), left.size() * sizeof(float)) == 0);
}

void TestFrames() {
    // A turned (90 deg about Z), scaled and moved world matrix: back and forth.
    const float world[16] = {0, 2, 0, 0, -2, 0, 0, 0, 0, 0, 2, 0, 100, 200, 300, 1};
    const float p[3] = {3.0f, -4.0f, 5.0f};
    float w[3], back[3];
    tsv::deathprobe::ModelToWorld(world, p, w);
    Check("world to model", WorldToModel(world, w, back) && Near(back[0], p[0], 1e-3f) &&
                                Near(back[1], p[1], 1e-3f) && Near(back[2], p[2], 1e-3f));
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float d[3];
    Check("a direction ignores the place", WorldToModel(world, dir, d, false) && Near(d[1], -0.5f, 1e-5f));
}

void TestBlock() {
    // Jin's 655 names (any unique values), his block 12..493 sorted, his body (the rest) sorted.
    std::vector<uint64_t> jin(kJinJoints);
    for (int i = 0; i < kJinJoints; ++i) jin[i] = 0x1000 + static_cast<uint64_t>(i) * 7919u;
    std::vector<uint64_t> block(jin.begin() + kJinNeck, jin.begin() + kJinLastHead + 1);
    std::sort(block.begin(), block.end());
    std::vector<uint64_t> body(jin.begin(), jin.begin() + kJinNeck);
    body.insert(body.end(), jin.begin() + kJinLastHead + 1, jin.end());
    std::sort(body.begin(), body.end());
    Check("Jin's body is 173 joints", static_cast<int>(body.size()) == kJinBody);
    const uint64_t neck = jin[kJinNeck], skull = jin[kJinSkull], last = jin[kJinLastHead];
    const auto check = [&](const std::vector<uint64_t>& rig) {
        return CheckBlock(rig.data(), static_cast<int>(rig.size()), block.data(), kJinBlock, body.data(), kJinBody,
                          neck, skull, last);
    };
    Block own = check(jin);
    Check("Jin's own block passes", own.ok() && own.first == 12 && own.skull == 17 && own.last == 493 &&
                                        own.size == 482 && own.shared == 1.0f && own.covered == 1.0f &&
                                        own.own == 0 && own.body == 0);
    // An enemy's 653-joint rig: the same names, two fewer joints elsewhere, shifted by 3.
    std::vector<uint64_t> enemy(653, 0);
    for (int i = 0; i < 653; ++i) enemy[i] = 0x900000 + i;
    for (int i = kJinNeck; i <= kJinLastHead; ++i) enemy[i + 3] = jin[i];
    Block shifted = check(enemy);
    Check("the same block, shifted in his rig, passes", shifted.ok() && shifted.first == 15 && shifted.last == 496);

    // The live 656-joint enemy rig (2026-12-11, tsushimavr.log): head block 9-531 (skull 14), 523
    // joints, 87% of its names Jin's: the old 90% rule refused every punch. Built here as 455 of
    // Jin's 482 head joints in order plus 68 of his own (helmet, beard, ...) spread through it.
    std::vector<uint64_t> live(656);
    for (int i = 0; i < 656; ++i) live[i] = 0xA00000 + i;  // his own body joints: none of Jin's names
    {
        int at = 9, jinAt = kJinNeck, ownLeft = 68, mine = 0;
        while (at <= 531) {
            // Jin's neck..skull first (9..14 = Jin's 12..17), then one of his own after every 6th.
            const bool takeOwn = at > 14 && at < 531 && ownLeft > 0 && (at % 7 == 0);
            if (takeOwn) {
                live[at++] = 0xB00000 + mine++;
                --ownLeft;
            } else if (jinAt <= kJinLastHead) {
                if (at == 531) jinAt = kJinLastHead;  // the last head joint closes the block
                live[at++] = jin[jinAt++];
            } else {
                live[at++] = 0xB00000 + mine++;
            }
        }
    }
    const Block liveBlock = check(live);
    Check("the live 656-joint rig's block passes", liveBlock.ok() && liveBlock.first == 9 && liveBlock.skull == 14 &&
                                                       liveBlock.last == 531 && liveBlock.size == 523 &&
                                                       liveBlock.body == 0);
    Check("the live rig: under 90% of its names Jin's, over 85% of Jin's head in it",
          liveBlock.shared < 0.90f && liveBlock.covered >= kNamesCovered && liveBlock.own > 0);

    // A body joint of Jin's (his hand) inside the block: refused, even with every head joint there.
    std::vector<uint64_t> hand = enemy;
    hand[200] = jin[540];
    const Block withHand = check(hand);
    Check("a body joint of Jin's in the block fails", !withHand.ok() && withHand.why == BlockWhy::Body &&
                                                          withHand.body == 1);
    // A range shifted into the body: the neck's name a few joints too early takes in Jin's spine.
    std::vector<uint64_t> early = enemy;
    std::swap(early[kJinNeck + 3], early[kJinNeck - 2]);
    early[kJinNeck - 1] = jin[kJinNeck - 1];  // Jin's spine joint, now inside the range
    const Block intoBody = check(early);
    Check("a range shifted into the body fails", !intoBody.ok() && intoBody.why == BlockWhy::Body);
    // 60 of Jin's head joints missing (his own instead): 88% of Jin's head in it passes; 80 missing fails.
    std::vector<uint64_t> some = enemy;
    for (int i = 0; i < 60; ++i) some[100 + i] = 0x777000 + i;
    const Block most = check(some);
    Check("88% of Jin's head joints passes", most.ok() && Near(most.covered, 0.876f, 0.01f) && most.own == 60);
    for (int i = 60; i < 80; ++i) some[100 + i] = 0x777000 + i;
    const Block few = check(some);
    Check("83% of Jin's head joints fails", !few.ok() && few.why == BlockWhy::Names && Near(few.covered, 0.834f, 0.01f));
    // The last joint's name far off: a block too big.
    std::vector<uint64_t> big = enemy;
    std::swap(big[kJinLastHead + 3], big[640]);
    const Block wide = check(big);
    Check("a block too big fails", !wide.ok() && wide.why == BlockWhy::Size);
    // A shifted range: the last head joint's name near the neck (a short block).
    std::vector<uint64_t> shortRig = enemy;
    std::swap(shortRig[kJinLastHead + 3], shortRig[300]);
    const Block small = check(shortRig);
    Check("a short block fails", !small.ok() && small.why == BlockWhy::Size);
    // No neck by name (an animal's rig).
    std::vector<uint64_t> beast(122);
    for (int i = 0; i < 122; ++i) beast[i] = 0x5000 + i;
    Check("no neck by name", check(beast).why == BlockWhy::NoNeck);
    // Out of order.
    std::vector<uint64_t> order = enemy;
    std::swap(order[kJinNeck + 3], order[kJinLastHead + 3]);
    Check("out of order", check(order).why == BlockWhy::Order);
    // The distance check.
    std::vector<float> rig = Rig();
    int which = -1;
    const float far = FarthestFromSkull(rig.data() + kFirst * 16, kLast - kFirst + 1, kSkull - kFirst, &which);
    Check("all near the skull", far < kNearSkullCm && which >= 0);
    rig[(kLast)*16 + 14] += 60.0f;
    Check("a joint 60 cm off fails",
          FarthestFromSkull(rig.data() + kFirst * 16, kLast - kFirst + 1, kSkull - kFirst, &which) > kNearSkullCm &&
              which == kLast - kFirst);
}

void TestStack() {
    const Settings s;
    const float x[3] = {1.0f, 0.0f, 0.0f};
    const std::vector<float> game = Rig();
    Impulse three[3];
    for (int i = 0; i < 3; ++i) three[i] = Punch(game, x, 1.5f, s, 0.063f);
    float delta[kLinks][9], angle[kLinks];
    Turns(three, 3, s, delta, angle);
    Check("three at the cap stay at 1.3 x max", angle[0] <= kStackCap * s.most * kDegree + 1e-5f &&
                                                     angle[0] > s.most * kDegree);
    Impulse one = three[0];
    Turns(&one, 1, s, delta, angle);
    Check("one alone is at most max", angle[0] <= s.most * kDegree + 1e-5f);
    // Opposite punches cancel.
    const float minusX[3] = {-1.0f, 0.0f, 0.0f};
    Impulse pair[2] = {Punch(game, x, 1.0f, s, 0.06f), Punch(game, minusX, 1.0f, s, 0.06f)};
    Turns(pair, 2, s, delta, angle);
    Check("opposite punches cancel", angle[0] < 1e-4f);
    Impulse unused[2];
    Check("no impulses: nothing", !Turns(unused, 2, s, delta, angle));
}

void TestWriteCheck() {
    WriteCheck sticks;
    for (int i = 0; i < 12; ++i) sticks.Add(0.2f, 4.0f, 4.1f);
    Check("a write that shows sticks", sticks.Known() && sticks.Sticks() && sticks.checks() == 10 &&
                                           Near(sticks.written(), 4.1f, 1e-4f) && Near(sticks.drawn(), 4.0f, 1e-4f));
    WriteCheck undone;
    for (int i = 0; i < 10; ++i) undone.Add(2.0f, 0.0f, 2.0f);  // the palette is the game's: 2 cm off ours
    Check("a write that does not show is caught", undone.Known() && !undone.Sticks());
    WriteCheck tiny;
    for (int i = 0; i < 20; ++i) tiny.Add(0.1f, 0.1f, 0.3f);  // too small a write to tell
    Check("tiny writes do not count", !tiny.Known() && tiny.checks() == 0);
    WriteCheck nan;
    nan.Add(NAN, 1.0f, 4.0f);
    Check("NaN does not count", nan.checks() == 0);
}

// --- Stage 2: the body --------------------------------------------------------------------------

namespace bodytest {

using tsv::hitreact::body::Rig;
using tsv::hitreact::body::RigWhy;
using tsv::hitreact::body::MapRig;
using tsv::hitreact::body::CheckPose;
using tsv::hitreact::body::PlaceIn;
using tsv::hitreact::body::Kind;
using tsv::hitreact::body::WayOf;
using tsv::hitreact::body::AmountOf;
using tsv::hitreact::body::Enabled;
using tsv::hitreact::body::Impulse;
using tsv::hitreact::body::Aim;
using tsv::hitreact::body::Turns;
using tsv::hitreact::body::Over;
using tsv::hitreact::body::ApplyTurns;
using tsv::hitreact::body::kLinks;
using tsv::hitreact::body::kSpineLinks;
using tsv::hitreact::body::kNames;
using tsv::hitreact::body::kJinIndex;
using tsv::hitreact::body::kJinRegionFirst;
using tsv::hitreact::body::kJinRegionLast;
using tsv::hitreact::body::kLow;
using tsv::hitreact::body::kChest;
using tsv::hitreact::body::kClavL;
using tsv::hitreact::body::kClavR;
using tsv::hitreact::body::kUpperL;
using tsv::hitreact::body::kUpperR;
using tsv::hitreact::body::kLinkChest;
using tsv::hitreact::body::kLinkMid;
using tsv::hitreact::body::kLinkLow;
using tsv::hitreact::body::kLinkLeft;
using tsv::hitreact::body::kLinkRight;

// A 655-joint rig named as Jin's (hash i + 0x1000) and an upright body in model cm (z up).
std::vector<uint64_t> JinHashes() {
    std::vector<uint64_t> h(kJinJoints);
    for (int i = 0; i < kJinJoints; ++i) h[i] = 0x1000u + static_cast<uint64_t>(i);
    return h;
}
Rig Map(const std::vector<uint64_t>& his) {
    const std::vector<uint64_t> jin = JinHashes();
    return MapRig(his.data(), static_cast<int>(his.size()), jin.data(), kJinJoints);
}
Rig JinRig() { return Map(JinHashes()); }
void Place(std::vector<float>* pose, int i, float x, float y, float z) {
    float* m = pose->data() + static_cast<size_t>(i) * 16;
    std::memset(m, 0, 64);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m[12] = x;
    m[13] = y;
    m[14] = z;
}
// The region (Jin's 5..594) of an upright body.
std::vector<float> Body() {
    std::vector<float> all(static_cast<size_t>(kJinJoints) * 16);
    for (int i = 0; i < kJinJoints; ++i) Place(&all, i, 0.0f, 0.0f, 105.0f);
    Place(&all, 5, 0, 0, 100);
    Place(&all, 6, 0, 0, 105);
    Place(&all, 7, 0, 0, 111);
    Place(&all, 8, 0, 0, 116);
    Place(&all, 9, 0, 0, 120);
    Place(&all, 10, 0, 0, 124);
    for (int i = 11; i < 498; ++i) Place(&all, i, 0, 0, 150);
    Place(&all, 498, 0, -10, 138);
    Place(&all, 499, 0, -22, 138);
    for (int i = 500; i <= 537; ++i) Place(&all, i, 0, -40, 115);
    for (int i = 538; i < 545; ++i) Place(&all, i, 0, 0, 130);
    Place(&all, 545, 0, 10, 138);
    Place(&all, 546, 0, 22, 138);
    for (int i = 547; i <= 585; ++i) Place(&all, i, 0, 40, 115);
    return std::vector<float>(all.begin() + static_cast<size_t>(kJinRegionFirst) * 16,
                              all.begin() + static_cast<size_t>(kJinRegionLast + 1) * 16);
}
void Pivots(const Rig& r, const std::vector<float>& region, float pivots[kLinks][3], float uppers[2][3]) {
    for (int l = 0; l < kLinks; ++l) std::memcpy(pivots[l], PlaceIn(region.data(), r.Pivot(l) - r.first()), 12);
    std::memcpy(uppers[0], PlaceIn(region.data(), r.at[kUpperL] - r.first()), 12);
    std::memcpy(uppers[1], PlaceIn(region.data(), r.at[kUpperR] - r.first()), 12);
}
Impulse Blow(const Settings& s, const Rig& r, const std::vector<float>& region, Kind kind, const float at[3],
             const float way[3], float amount) {
    Impulse m;
    m.used = true;
    m.kind = kind;
    m.amount = amount;
    float pivots[kLinks][3], uppers[2][3];
    Pivots(r, region, pivots, uppers);
    Aim(&m, s, at, way, pivots, uppers);
    return m;
}
// The region turned by these impulses at their ages; false when refused.
bool Turned(const Settings& s, const Rig& r, const std::vector<float>& game, const Impulse* imps, int n,
            std::vector<float>* out, float angle[kLinks]) {
    float pivots[kLinks][3], uppers[2][3], delta[kLinks][9];
    Pivots(r, game, pivots, uppers);
    Turns(imps, n, s, delta, angle);
    *out = game;
    return ApplyTurns(out->data(), game.data(), r, delta, pivots);
}

void TestWords() {
    const Settings none = Parse(false, "");
    Check("body: defaults small", none.torso == 4.0f && none.torsoMost == 7.0f && none.shoulder == 6.0f &&
                                      none.shoulderMost == 10.0f && none.bodyHz == 2.0f && Enabled(none));
    const Settings t = Parse(true, "on body 3 shoulder 5 body_hz 2.5");
    Check("body: tuning words", t.mode == Mode::On && t.torso == 3.0f && t.shoulder == 5.0f && t.bodyHz == 2.5f);
    Check("body: body 0 shoulder 0 is none", !Enabled(Parse(true, "on body 0 shoulder 0")));
    const Settings bad = Parse(true, "body 99 shoulder 50 body_hz 0");
    Check("body: out of range keeps the defaults", bad.torso == 4.0f && bad.shoulder == 6.0f && bad.bodyHz == 2.0f);
    char line[512];
    Describe(t, line, sizeof(line));
    Check("body: described", std::strstr(line, "a struck body yields 3 deg") != nullptr &&
                                 std::strstr(line, "WRITES") != nullptr);
}

void TestWay() {
    const float blade[3] = {0, 0, 1};  // the blade upright
    const float across[3] = {600, 0, 0};
    float w[3];
    Check("way: a slice across the body", WayOf(Kind::Slice, across, blade, w) && Near(w[0], 1.0f, 1e-4f));
    // A draw: mostly along the steel, a little across: the drag (across) wins over the steel.
    const float draw[3] = {200, 0, 600};
    Check("way: a draw cut drags with the edge", WayOf(Kind::Slice, draw, blade, w) && w[0] > 0.7f && w[2] < 0.5f);
    float d[3] = {200, 0, 600};
    tsv::headfollow::Normalize(d);
    Check("way: the thrust pushes along its motion",
          WayOf(Kind::Thrust, draw, blade, w) && Near(w[0], d[0], 1e-4f) && Near(w[2], d[2], 1e-4f));
    const float none[3] = {0, 0, 0};
    Check("way: no blade known, the motion", WayOf(Kind::Slice, draw, none, w) && Near(w[2], d[2], 1e-4f));
    const float along[3] = {0, 0, 600};
    Check("way: straight along the steel, the motion", WayOf(Kind::Slice, along, blade, w) && Near(w[2], 1.0f, 1e-4f));
    Check("way: no motion, none", !WayOf(Kind::Punch, none, blade, w));
}

void TestMap() {
    const std::vector<uint64_t> h = JinHashes();
    const Rig jin = JinRig();
    Check("map: Jin's own rig passes", jin.ok() && jin.first() == 5 && jin.last() == 594 && jin.at[kChest] == 10 &&
                                           jin.at[kClavR] == 545 && Near(jin.shared, 1.0f, 1e-6f) &&
                                           Near(jin.covered, 1.0f, 1e-6f) && jin.own == 0);
    Check("map: link blocks", jin.Pivot(kLinkChest) == 10 && jin.BlockLast(kLinkChest) == 590 &&
                                  jin.Pivot(kLinkLow) == 5 && jin.BlockLast(kLinkLow) == 594 &&
                                  jin.Pivot(kLinkLeft) == 498 && jin.BlockLast(kLinkLeft) == 537);
    // A rig with two fewer face joints (an enemy's 653): everything shifts by 2 after the head.
    std::vector<uint64_t> enemy(h);
    enemy.erase(enemy.begin() + 100, enemy.begin() + 102);
    const Rig e = Map(enemy);
    Check("map: an enemy's 653 by name", e.ok() && e.at[kChest] == 10 && e.at[kClavL] == 496 && e.last() == 592);
    // The live 656-joint rig (2026-12-11): its head block 9-531 (skull 14), 523 joints, 455 of
    // Jin's 482 head joints and 68 of its own (87% of its names Jin's). Built from Jin's: 3 fewer
    // joints before the neck, 27 of Jin's head joints gone and 68 of his own in, 37 fewer leg joints.
    std::vector<uint64_t> live;
    live.push_back(h[0]);
    for (int i = 4; i < 12; ++i) live.push_back(h[i]);  // Jin's 1, 2, 3 gone: the neck at 9
    for (int i = 12; i <= 493; ++i) {
        const bool gone = i > 17 && i < 493 && (i % 17) == 0;  // 27 of Jin's face joints
        if (!gone) live.push_back(h[i]);
        if (i > 17 && i < 493 && (i % 7) == 0 && live.size() < 600) live.push_back(0x9000u + static_cast<uint64_t>(i));
    }
    int ownHead = 0;
    for (uint64_t v : live) ownHead += v >= 0x9000u ? 1 : 0;
    while (ownHead < 68) live.insert(live.begin() + 300, 0xA000u + static_cast<uint64_t>(ownHead++));
    const int lastHead = static_cast<int>(live.size()) - 1;
    for (int i = 494; i < kJinJoints; ++i) {
        if (!(i >= 600 && i < 637)) live.push_back(h[i]);  // 37 leg joints gone
    }
    Check("map: the live rig's layout", live.size() == 656 && lastHead == 531 && live[9] == h[12] && live[14] == h[17]);
    const Rig l = Map(live);
    Check("map: the live 656-joint rig passes", l.ok() && l.at[kLow] == 2 && l.at[kChest] == 7 &&
                                                    l.at[kClavL] == 536 && l.shared < 0.90f && l.own == 68 &&
                                                    l.covered >= 0.85f);
    // A shifted range: his last spine joint after two leg joints takes Jin's legs into the region.
    std::vector<uint64_t> shifted(h);
    std::rotate(shifted.begin() + 594, shifted.begin() + 595, shifted.begin() + 597);  // 595, 596, then 594
    const Rig sh = Map(shifted);
    Check("map: a region shifted into the legs fails", sh.why == RigWhy::Foreign && sh.failed == 0 && sh.foreign == 2);
    // An arm block shifted onto the chest: the left clavicle's last joint after the right clavicle.
    std::vector<uint64_t> arm(h);
    std::rotate(arm.begin() + 537, arm.begin() + 538, arm.begin() + 541);  // 538..540 before 537
    const Rig sa = Map(arm);
    Check("map: an arm block taking another's joints fails", sa.why == RigWhy::Foreign && sa.failed == 1);
    std::vector<uint64_t> missing(h);
    missing[546] = 0x99999;
    Check("map: no right upper arm fails", Map(missing).why == RigWhy::Missing);
    std::vector<uint64_t> swapped(h);
    std::swap(swapped[498], swapped[545]);
    Check("map: shoulders out of order fail", Map(swapped).why == RigWhy::Order);
    std::vector<uint64_t> fat(h);
    fat.insert(fat.begin() + 520, 20, 0x5000u);  // 20 of his own in the left arm: 60 of Jin's 40
    const Rig f = Map(fat);
    Check("map: an arm block too big fails", f.why == RigWhy::Size && f.failed == 1);
    std::vector<uint64_t> few(h);
    for (int i = 20; i < 120; ++i) few[i] = 0x7000u + static_cast<uint64_t>(i);  // 100 strangers: 83% of Jin's
    Check("map: too few of Jin's joints fails", Map(few).why == RigWhy::Names);
    std::vector<uint64_t> some(h);
    for (int i = 20; i < 80; ++i) some[i] = 0x7000u + static_cast<uint64_t>(i);  // 60 of his own: 90%
    Check("map: his own joints allowed", Map(some).ok());
}

void TestPose() {
    const Rig r = JinRig();
    std::vector<float> body = Body();
    int tip = -1, bad = -1;
    float cm = 0.0f;
    Check("pose: a body passes", CheckPose(r, body.data(), &tip, &bad, &cm) && tip >= 498 - 5 && tip <= 585 - 5);
    std::vector<float> far = body;
    far[static_cast<size_t>(300) * 16 + 12] = 500.0f;
    Check("pose: a joint 5 m off fails", !CheckPose(r, far.data(), &tip, &bad, &cm) && bad == 305);
    std::vector<float> loose = body;
    loose[static_cast<size_t>(498 - 5) * 16 + 13] = -60.0f;
    Check("pose: a clavicle off its chest fails", !CheckPose(r, loose.data(), &tip, &bad, &cm) && bad == 498);
    std::vector<float> nan = body;
    nan[static_cast<size_t>(200) * 16 + 14] = NAN;
    Check("pose: NaN fails", !CheckPose(r, nan.data(), &tip, &bad, &cm));
}

void TestBone() {
    const Settings s;
    const Rig r = JinRig();
    const std::vector<float> body = Body();
    const float x[3] = {1, 0, 0};
    const float belly[3] = {-8, 0, 101};
    Impulse m = Blow(s, r, body, Kind::Slice, belly, x, 1.0f);
    Check("bone: a belly cut strikes the low spine", m.struck == kLinkLow && m.side < 0 && m.peak[kLinkChest] == 0.0f &&
                                                       Near(m.peak[kLinkLow] / kDegree, 4.0f, 1e-3f));
    const float chest[3] = {-8, 0, 125};
    m = Blow(s, r, body, Kind::Slice, chest, x, 1.0f);
    Check("bone: a chest cut, the spine below at half",
          m.struck == kLinkChest && m.side < 0 && Near(m.peak[kLinkChest] / kDegree, 4.0f, 1e-3f) &&
              Near(m.peak[kLinkMid] / kDegree, 2.0f, 1e-3f) && Near(m.peak[kLinkLow] / kDegree, 1.0f, 1e-3f));
    const float shoulder[3] = {-6, -20, 137};
    m = Blow(s, r, body, Kind::Slice, shoulder, x, 1.0f);
    Check("bone: a left shoulder cut pulls the left shoulder",
          m.side == 0 && Near(m.peak[kLinkLeft] / kDegree, 6.0f, 1e-3f) && m.peak[kLinkRight] == 0.0f &&
              Near(m.peak[kLinkChest] / kDegree, 2.0f, 1e-3f) && m.hasAxis[kLinkLeft]);
    const float right[3] = {-6, 21, 137};
    Check("bone: the right one, the right", Blow(s, r, body, Kind::Punch, right, x, 1.0f).side == 1);
    Check("bone: a thrust never pulls a shoulder", Blow(s, r, body, Kind::Thrust, shoulder, x, 1.0f).side < 0);
    const float thigh[3] = {-8, 10, 60};
    m = Blow(s, r, body, Kind::Slice, thigh, x, 1.0f);
    Check("bone: a thigh, the low spine at 30%", m.limb && m.struck == kLinkLow &&
                                                     Near(m.peak[kLinkLow] / kDegree, 1.2f, 1e-3f));
    m = Blow(s, r, body, Kind::Slice, chest, x, 10.0f);
    Check("bone: capped at max", Near(m.peak[kLinkChest] / kDegree, 7.0f, 1e-3f));
    Settings noShoulder;
    noShoulder.shoulder = 0.0f;
    Check("bone: shoulder 0 pulls none", Blow(noShoulder, r, body, Kind::Slice, shoulder, x, 1.0f).side < 0);
    // Power and stiffness.
    Check("amount: a tap does nothing", AmountOf(s, 100.0f, 1.0f, 1.0f) == 0.0f);
    Check("amount: power scales", AmountOf(s, 500.0f, 1.5f, 1.0f) > AmountOf(s, 500.0f, 0.5f, 1.0f));
    Check("amount: power clamped", Near(AmountOf(s, 500.0f, 9.0f, 1.0f), 1.5f, 1e-4f) &&
                                       Near(AmountOf(s, 500.0f, NAN, 1.0f), 1.0f, 1e-4f));
    Check("amount: a brute turns less", AmountOf(s, 700.0f, 1.0f, SizeFor("Brute", 0)) < AmountOf(s, 700.0f, 1.0f, 1.0f));
}

void TestTurn() {
    const Settings s;
    const Rig r = JinRig();
    const std::vector<float> body = Body();
    const float x[3] = {1, 0, 0};
    const float chest[3] = {-8, 0, 125};
    Impulse m = Blow(s, r, body, Kind::Slice, chest, x, 1.0f);
    m.age = 0.12f;  // near the peak at 2 Hz
    std::vector<float> out;
    float angle[kLinks];
    Check("turn: written", Turned(s, r, body, &m, 1, &out, angle) && angle[kLinkChest] > 0.0f);
    const auto place = [&](const std::vector<float>& v, int jin) { return PlaceIn(v.data(), jin - 5); };
    Check("turn: the head goes with the push (+X)", place(out, 17)[0] > place(body, 17)[0] + 0.5f);
    Check("turn: the shoulders go too", place(out, 499)[0] > place(body, 499)[0] + 0.3f);
    // Only the chest struck (the spine below given nothing): joints 5..9 to the bit.
    Settings chestOnly = s;
    Impulse c = m;
    c.peak[kLinkMid] = c.peak[kLinkLow] = 0.0f;
    Turned(chestOnly, r, body, &c, 1, &out, angle);
    Check("turn: below the chest unchanged to the bit",
          std::memcmp(out.data(), body.data(), static_cast<size_t>(10 - 5) * 64) == 0);
    // A left shoulder's pull alone: the right arm and the spine to the bit.
    const float shoulder[3] = {-6, -20, 137};
    Impulse l = Blow(s, r, body, Kind::Slice, shoulder, x, 1.0f);
    l.age = 0.07f;
    for (int k = 0; k < kSpineLinks; ++k) l.peak[k] = 0.0f;
    Check("turn: a shoulder's pull", Turned(s, r, body, &l, 1, &out, angle) && angle[kLinkLeft] > 0.0f &&
                                         place(out, 520)[0] > place(body, 520)[0] + 0.5f);
    Check("turn: the right arm unchanged to the bit",
          std::memcmp(place(out, 545) - 12, place(body, 545) - 12, static_cast<size_t>(585 - 545 + 1) * 64) == 0);
    Check("turn: the chest unchanged to the bit", std::memcmp(place(out, 10) - 12, place(body, 10) - 12, 64) == 0);
    // NaN in the pose: refused. A huge turn: refused by the 40 cm guard.
    std::vector<float> nan = body;
    nan[static_cast<size_t>(300) * 16 + 3] = NAN;
    Check("turn: NaN refused", !Turned(s, r, nan, &m, 1, &out, angle));
    Impulse huge = m;
    huge.peak[kLinkLow] = 60.0f * kDegree;
    Settings loose = s;
    loose.torsoMost = 180.0f;
    Check("turn: over 40 cm refused", !Turned(loose, r, body, &huge, 1, &out, angle));
}

void TestStackAndTime() {
    const Settings s;
    const Rig r = JinRig();
    const std::vector<float> body = Body();
    const float x[3] = {1, 0, 0};
    const float chest[3] = {-8, 0, 125};
    Impulse three[3];
    for (Impulse& m : three) {
        m = Blow(s, r, body, Kind::Slice, chest, x, 10.0f);
        m.age = 0.12f;
    }
    float delta[kLinks][9], angle[kLinks];
    Turns(three, 3, s, delta, angle);
    Check("stack: three slices at or under 1.3 x max", angle[kLinkChest] <= 1.3f * s.torsoMost * kDegree + 1e-5f &&
                                                           angle[kLinkChest] > s.torsoMost * kDegree);
    Impulse m = Blow(s, r, body, Kind::Slice, chest, x, 1.0f);
    m.age = 0.0f;
    Turns(&m, 1, s, delta, angle);
    Check("time: nothing at the start", angle[kLinkChest] == 0.0f);
    m.age = SpringEnd(s.bodyHz);
    Check("time: over exactly at the end", Over(m, s));
    Turns(&m, 1, s, delta, angle);
    Check("time: 0 at the end", angle[kLinkChest] == 0.0f);
    m.age = 0.2f;
    std::vector<float> a, b;
    Turned(s, r, body, &m, 1, &a, angle);
    Turned(s, r, body, &m, 1, &b, angle);
    Check("eyes: the same age, the same pose", a == b);
}

}  // namespace bodytest

}  // namespace

int main() {
    TestWords();
    TestStrength();
    TestSpring();
    TestClock();
    TestWrite();
    TestGuards();
    TestEyes();
    TestFrames();
    TestBlock();
    TestStack();
    TestWriteCheck();
    bodytest::TestWords();
    bodytest::TestWay();
    bodytest::TestMap();
    bodytest::TestPose();
    bodytest::TestBone();
    bodytest::TestTurn();
    bodytest::TestStackAndTime();
    std::printf("hit_react_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
