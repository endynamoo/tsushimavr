// Offline checks for magnetic blocks (src/game/MagneticBlock.h): the capture test (the blade's
// segment against the attack's path, and its orientation), the grade at the hit, the pull, the
// push, the chip, physical_blocks.txt's words, and the haptic thud (xr/Haptics.h Thud).

#include <cmath>
#include <cstdio>
#include <string>

#include "game/BladeBlock.h"
#include "game/MagneticBlock.h"
#include "game/ParriesOnly.h"
#include "xr/Haptics.h"

using namespace tsv;
using blade::Guard;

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

bool Near(float a, float b, float within = 0.05f) { return std::fabs(a - b) <= within; }

void TestWords() {
    const magblock::Settings none = magblock::Parse("");
    Check("words: the defaults", none.radius == 25.0f && none.strength == 1.0f && none.push == 8.0f &&
                                     none.hold && none.chip == 4.0f);
    const magblock::Settings all = magblock::Parse(
        "MAGNET_RADIUS 30\r\nmagnet_strength 0.5\npush_cm 10\nhold_blocks off\nchip 2.5\n");
    Check("words: each one", all.radius == 30.0f && all.strength == 0.5f && all.push == 10.0f && !all.hold &&
                                 all.chip == 2.5f);
    const magblock::Settings mixed = magblock::Parse("guard magnet_radius 20 parries_only hold_blocks on");
    Check("words: beside the other words", mixed.radius == 20.0f && mixed.hold);
    Check("words: guard still brings plain blocks back", !blade::ParseParriesOnly("guard magnet_radius 20"));
    Check("words: hold_blocks is not the word blocks", blade::ParseParriesOnly("hold_blocks on"));
    const magblock::Settings wide = magblock::Parse("magnet_radius 999 magnet_strength 7 push_cm -3 chip 80");
    Check("words: kept where they make sense",
          wide.radius == magblock::kMostRadius && wide.strength == 1.0f && wide.push == 0.0f &&
              wide.chip == magblock::kMostChip);
    const magblock::Settings bad = magblock::Parse("magnet_radius x push_cm 9cm hold_blocks maybe chip nan");
    Check("words: not a number keeps the default",
          bad.radius == 25.0f && bad.push == 8.0f && bad.hold && bad.chip == 4.0f);
    Check("words: no = off, 1 = on", !magblock::Parse("hold_blocks no").hold &&
                                         magblock::Parse("hold_blocks 0 hold_blocks 1").hold);
    Check("words: the log line", magblock::Text(none) ==
                                     "magnet 25 cm (a held guard 35), strength 1.00, push 8 cm, hold_blocks on, chip 4.0%");
}

void TestCaptureRadius() {
    const float soft = blade::kSoftSwing;  // 840
    Check("radius: a guard held still captures 1.4 times as far",
          Near(magblock::CaptureRadius(25.0f, 0.0f, soft), 35.0f));
    Check("radius: below moving is still", Near(magblock::CaptureRadius(25.0f, 90.0f, soft), 35.0f));
    Check("radius: a swing at the soft parry's speed: the radius",
          Near(magblock::CaptureRadius(25.0f, soft, soft), 25.0f) &&
              Near(magblock::CaptureRadius(25.0f, 3000.0f, soft), 25.0f));
    Check("radius: half way between", Near(magblock::CaptureRadius(25.0f, 470.0f, soft), 30.0f));
    Check("radius: off at 0", magblock::CaptureRadius(0.0f, 0.0f, soft) == 0.0f);
    Check("radius: not a number swing is still", Near(magblock::CaptureRadius(25.0f, NAN, soft), 35.0f));
}

// The capture test on real segments: the attack's blade (the first) moving down through the
// player's blade held across it (the second).
void TestCaptureSegments() {
    blade::Motion motion;
    const float way[3] = {1.0f, 0.0f, 0.0f};  // the enemy's blade lies along X
    const float start[3] = {-50.0f, 0.0f, 120.0f};
    for (int i = 0; i < 5; ++i) {
        const float hilt[3] = {start[0], start[1], start[2] - 10.0f * static_cast<float>(i)};
        motion.Add(0.01 * i, hilt, way);  // down at 1000 cm/s
    }
    const float a0[3] = {-50.0f, 0.0f, 80.0f}, a1[3] = {50.0f, 0.0f, 80.0f};
    // The player's blade along Y, 12 cm in front of it: across the cut, square to its way down.
    const float b0[3] = {0.0f, -40.0f, 80.0f}, b1[3] = {0.0f, 40.0f, 92.0f};
    const blade::Crossing across = blade::Cross(motion, a0, a1, b0, b1);
    Check("segments: the gap is the nearest places' (cm)", Near(across.distance, 6.0f, 0.2f));
    Check("segments: gap points from the player's blade to the attack's",
          across.gap[2] < -5.0f && Near(std::sqrt(across.gap[0] * across.gap[0] + across.gap[1] * across.gap[1] +
                                                  across.gap[2] * across.gap[2]),
                                        across.distance, 0.01f));
    Check("segments: square to the attack's way down", across.off < 10.0f);
    const magblock::Capture held = magblock::Captures(across.distance, across.off, 0.0f, 25.0f, blade::kSoftSwing);
    Check("segments: a held guard across the cut captures it", held.met());
    // The same blade turned to point down, along the cut: no block however near.
    const float c0[3] = {0.0f, 0.0f, 60.0f}, c1[3] = {0.0f, 0.0f, 140.0f};
    const blade::Crossing along = blade::Cross(motion, a0, a1, c0, c1);
    Check("segments: a blade along the cut's way is far from square", along.off > 80.0f);
    Check("segments: along it captures nothing",
          magblock::Captures(along.distance, along.off, 0.0f, 25.0f, blade::kSoftSwing).why == magblock::Why::Along);
    // Across it but 40 cm out: too far for a swing, too far for a held guard (35).
    const float d0[3] = {0.0f, -40.0f, 120.0f}, d1[3] = {0.0f, 40.0f, 120.0f};
    const blade::Crossing far = blade::Cross(motion, a0, a1, d0, d1);
    Check("segments: 40 cm out is too far",
          Near(far.distance, 40.0f, 0.2f) &&
              magblock::Captures(far.distance, far.off, 0.0f, 25.0f, blade::kSoftSwing).why == magblock::Why::Far);
    Check("segments: 30 cm out: a held guard captures it, a swing does not",
          magblock::Captures(30.0f, 5.0f, 0.0f, 25.0f, blade::kSoftSwing).met() &&
              !magblock::Captures(30.0f, 5.0f, 2000.0f, 25.0f, blade::kSoftSwing).met());
    Check("segments: roughly across: 55 degrees off still captures, 56 not",
          magblock::Captures(10.0f, 55.0f, 0.0f, 25.0f, blade::kSoftSwing).met() &&
              !magblock::Captures(10.0f, 56.0f, 0.0f, 25.0f, blade::kSoftSwing).met());
    Check("segments: no crossing captures nothing",
          magblock::Captures(1.0e9f, 0.0f, 0.0f, 25.0f, blade::kSoftSwing).why == magblock::Why::NoBlade &&
              magblock::Captures(NAN, 0.0f, 0.0f, 25.0f, blade::kSoftSwing).why == magblock::Why::NoBlade);
    Check("segments: the magnet off at radius 0",
          magblock::Captures(1.0f, 0.0f, 0.0f, 0.0f, blade::kSoftSwing).why == magblock::Why::Off);
}

void TestAtTheHit() {
    const magblock::Capture in = magblock::Captures(10.0f, 5.0f, 0.0f, 25.0f, blade::kSoftSwing);
    const magblock::Capture out = magblock::Captures(50.0f, 5.0f, 0.0f, 25.0f, blade::kSoftSwing);
    Check("grade: parries stay parries", magblock::AtTheHit(Guard::Soft, true, true, out) == Guard::Soft &&
                                             magblock::AtTheHit(Guard::Perfect, true, true, in) == Guard::Perfect);
    Check("grade: a held guard in the path blocks (hold_blocks)",
          magblock::AtTheHit(Guard::Block, true, true, in) == Guard::Block);
    Check("grade: the magnet makes a near miss a block",
          magblock::AtTheHit(Guard::None, true, true, in) == Guard::Block);
    Check("grade: a held guard out of the path blocks nothing (parries only)",
          magblock::AtTheHit(Guard::Block, true, true, out) == Guard::None);
    Check("grade: hold_blocks off: parries only as before",
          magblock::AtTheHit(Guard::Block, true, false, in) == Guard::None &&
              magblock::AtTheHit(Guard::None, true, false, in) == Guard::None);
    Check("grade: plain blocks (the word guard): kept, and a capture blocks",
          magblock::AtTheHit(Guard::Block, false, false, out) == Guard::Block &&
              magblock::AtTheHit(Guard::None, false, false, in) == Guard::Block &&
              magblock::AtTheHit(Guard::None, false, true, out) == Guard::None);
}

// The session of 2026-12-16 (08:37 to 09:48): the 16 hits that parries only let through with the
// blade near the path, as (cm apart, the blade's swing cm/s). With the magnet, 9 are blocks; the
// 7 from 37.4 cm out stay hits.
void TestTheSession() {
    const float hits[16][2] = {{8.4f, 455},  {9.9f, 970},   {37.4f, 173}, {53.1f, 1252}, {54.9f, 1088}, {25.4f, 171},
                               {49.8f, 101}, {29.6f, 327},  {23.4f, 2045}, {5.7f, 749},  {21.2f, 1483}, {21.5f, 1696},
                               {58.5f, 199}, {44.9f, 115},  {53.3f, 898}, {20.0f, 343}};
    int blocks = 0;
    for (const auto& h : hits) {
        const magblock::Capture c = magblock::Captures(h[0], 20.0f, h[1], 25.0f, blade::kSoftSwing);
        blocks += magblock::AtTheHit(Guard::Block, true, true, c) == Guard::Block;
    }
    Check("session: 9 of the 16 near hits become blocks", blocks == 9);
}

void TestPullToward() {
    const float gap[3] = {0.0f, 0.0f, -20.0f};
    float out[3];
    magblock::PullToward(gap, 1.0f, 35.0f, out);
    Check("pull: to the touch, along the gap", Near(out[2], -18.5f) && Near(out[0], 0.0f) && Near(out[1], 0.0f));
    magblock::PullToward(gap, 0.5f, 35.0f, out);
    Check("pull: strength is the share of the gap", Near(out[2], -9.25f));
    magblock::PullToward(gap, 1.0f, 10.0f, out);
    Check("pull: never past its most", Near(out[2], -10.0f));
    const float touching[3] = {1.0f, 0.0f, 0.0f};
    magblock::PullToward(touching, 1.0f, 35.0f, out);
    Check("pull: touching already: none", out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);
    magblock::PullToward(gap, 0.0f, 35.0f, out);
    Check("pull: strength 0: none", out[2] == 0.0f);
    const float bad[3] = {NAN, 0.0f, 0.0f};
    magblock::PullToward(bad, 1.0f, 35.0f, out);
    Check("pull: not a number: none", out[0] == 0.0f && out[2] == 0.0f);
}

void TestPull() {
    magblock::Pull pull;
    const float target[3] = {0.0f, 0.0f, -20.0f};
    float out[3];
    float dt = 1.0f / 90.0f;
    for (int i = 0; i < 3; ++i) pull.Update(dt, target, 35.0f, out);
    Check("pull: under way in three images (at 90 Hz)", out[2] < -10.0f && out[2] > -20.0f);
    for (int i = 0; i < 6; ++i) pull.Update(dt, target, 35.0f, out);
    Check("pull: there in 0.1 s", out[2] < -18.5f);
    float back = 0.0f;
    int images = 0;
    while (images < 60) {
        pull.Update(dt, nullptr, 35.0f, out);
        ++images;
        back = pull.Size();
        if (back == 0.0f) break;
    }
    Check("pull: back to the hand after it (within 0.6 s), and nothing left", back == 0.0f && images <= 54);
    for (int i = 0; i < 30; ++i) pull.Update(dt, target, 5.0f, out);
    Check("pull: capped at its most", Near(pull.Size(), 5.0f, 0.01f));
    pull.Update(0.5f, target, 35.0f, out);
    Check("pull: a gap (a menu) starts it again", pull.Size() == 0.0f && out[2] == 0.0f);
}

void TestPush() {
    Check("push: a sword's block is push_cm", Near(magblock::PushCm(8.0f, Guard::Block, 1.0f), 8.0f));
    Check("push: less for a parry, least for a perfect one",
          Near(magblock::PushCm(8.0f, Guard::Soft, 1.0f), 6.0f) &&
              Near(magblock::PushCm(8.0f, Guard::Perfect, 1.0f), 4.0f));
    Check("push: heavier for a brute's club, at most 1.5 times (12)",
          Near(magblock::PushCm(8.0f, Guard::Block, 1.7f), 12.0f) &&
              Near(magblock::PushCm(8.0f, Guard::Block, 1.25f), 10.0f));
    Check("push: never under half (4)", Near(magblock::PushCm(8.0f, Guard::Perfect, 0.5f), 4.0f));
    Check("push: none for no guard or push 0",
          magblock::PushCm(8.0f, Guard::None, 1.0f) == 0.0f && magblock::PushCm(0.0f, Guard::Block, 1.0f) == 0.0f);
    Check("push: within 4 to 12 cm for every grade and weapon at push_cm 8", [] {
        for (Guard g : {Guard::Block, Guard::Soft, Guard::Perfect}) {
            for (float m : {1.0f, 1.25f, 1.35f, 1.7f}) {
                const float p = magblock::PushCm(8.0f, g, m);
                if (!(p >= 4.0f && p <= 12.0f)) return false;
            }
        }
        return true;
    }());
}

void TestChip() {
    Check("chip: 4% of the most health for a sword", Near(magblock::ChipDamage(4.0f, 1.0f, 150.0f, 100.0f), 6.0f));
    Check("chip: more for a heavy weapon", Near(magblock::ChipDamage(4.0f, 1.7f, 150.0f, 100.0f), 10.2f));
    Check("chip: never the last point", Near(magblock::ChipDamage(4.0f, 1.0f, 150.0f, 3.0f), 2.0f) &&
                                            magblock::ChipDamage(4.0f, 1.0f, 150.0f, 1.0f) == 0.0f);
    Check("chip: 0 is none", magblock::ChipDamage(0.0f, 1.0f, 150.0f, 100.0f) == 0.0f);
    Check("chip: not known is none", magblock::ChipDamage(4.0f, 1.0f, 0.0f, 100.0f) == 0.0f &&
                                         magblock::ChipDamage(4.0f, 1.0f, NAN, 100.0f) == 0.0f);
}

void TestCounts() {
    magblock::Counts c;
    Check("counts: none at first", !c.Any());
    c.Add(Guard::Block);
    c.Add(Guard::Soft);
    c.Add(Guard::Perfect);
    c.Add(Guard::None);
    c.captured = 1;
    Check("counts: each kind", c.attacks == 4 && c.Met() == 3 && c.through == 1 && c.Any());
    Check("counts: the line", magblock::CountsText(c).find("4 attack(s) on the guard: 3 met (1 blocked, 1 of them by "
                                                           "the magnet; 2 parried, 1 perfect), 1 through") == 0);
}

void TestThud() {
    clash::Ring ring{0.3f, 0.05f, 0.1f, 0.5f};
    const clash::Ring same = haptics::Thud(ring, 0.0f);
    Check("thud: no push, the ring as it was", same.hit == 0.5f && same.strength == 0.3f && same.length == 0.1f);
    const clash::Ring full = haptics::Thud(ring, 12.0f);
    Check("thud: a 12 cm push is a full hit lasting the push's way back",
          Near(full.hit, 1.0f) && full.length >= 0.16f && full.strength >= 0.7f - 1e-4f);
    const clash::Ring small = haptics::Thud(ring, 4.0f);
    Check("thud: a small push still thuds", small.hit >= 0.7f && small.hit < full.hit);
}

void TestNewest() {
    blade::Recent recent;
    blade::Crossing c;
    Check("newest: none yet", !recent.Newest(1.0, &c));
    blade::Crossing a;
    a.distance = 12.0f;
    recent.Add(1.0, a);
    Check("newest: the last one", recent.Newest(1.1, &c) && c.distance == 12.0f);
    Check("newest: too old", !recent.Newest(1.3, &c));
}

}  // namespace

int main() {
    TestWords();
    TestCaptureRadius();
    TestCaptureSegments();
    TestAtTheHit();
    TestTheSession();
    TestPullToward();
    TestPull();
    TestPush();
    TestChip();
    TestCounts();
    TestThud();
    TestNewest();
    std::printf("magnetic block: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
