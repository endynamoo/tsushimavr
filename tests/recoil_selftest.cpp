// Offline checks for the recoil of the drawn blade and the hand on a block or a parry
// (src/game/Recoil.h), and the clash it is felt with (src/game/Clash.h Scaled).

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

#include "game/BladeBlock.h"
#include "game/Clash.h"
#include "game/Recoil.h"

using namespace tsv::recoil;
using tsv::blade::Guard;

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

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

Hit HitBy(Guard guard, Weapon weapon, float speed = kSpeed, bool twoHands = false,
          float lever = -1.0f) {
    Hit hit;
    hit.guard = guard;
    hit.weapon = weapon;
    hit.speed = speed;
    hit.twoHands = twoHands;
    hit.lever = lever;
    return hit;
}

float Length(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

void TestClassOf() {
    Check("class: a katana and sabers are swords",
          ClassOf(7, 0.0f) == Weapon::Sword && ClassOf(8, 0.0f) == Weapon::Sword &&
              ClassOf(49, 90.0f) == Weapon::Sword);
    Check("class: spears, halberds and glaives are poles",
          ClassOf(15, 0.0f) == Weapon::Pole && ClassOf(16, 255.0f) == Weapon::Pole &&
              ClassOf(53, 0.0f) == Weapon::Pole && ClassOf(48, 0.0f) == Weapon::Pole);
    Check("class: the brutes' maces and axes are heavy",
          ClassOf(33, 0.0f) == Weapon::Heavy && ClassOf(50, 120.0f) == Weapon::Heavy);
    Check("class: shields", ClassOf(17, 0.0f) == Weapon::Shield &&
                                ClassOf(18, 0.0f) == Weapon::Shield &&
                                ClassOf(56, 0.0f) == Weapon::Shield);
    Check("class: not known, by its length",
          ClassOf(-1, 100.0f) == Weapon::Sword && ClassOf(-1, 255.0f) == Weapon::Pole &&
              ClassOf(-1, kNan) == Weapon::Sword && ClassOf(999, 0.0f) == Weapon::Sword);
    Check("class: heavier weapons push harder",
          Mass(Weapon::Heavy) > Mass(Weapon::Shield) && Mass(Weapon::Shield) > Mass(Weapon::Pole) &&
              Mass(Weapon::Pole) > Mass(Weapon::Sword) && Mass(Weapon::Sword) == 1.0f);
}

void TestPlan() {
    // A block with one hand, by a sword at a plain cut's speed: the old push, and 6 cm.
    const Kick base = Plan(HitBy(Guard::Block, Weapon::Sword));
    Check("plan: a sword's block turns 30 degrees", std::fabs(base.angle - 30 * kDegree) < 1e-4f);
    Check("plan: and pushes the hand 12 cm", std::fabs(base.shift - 12.0f) < 1e-3f);
    Check("plan: back in 0.4 s, critically damped",
          std::fabs(base.settle - 0.4f) < 1e-5f && base.damping == 1.0f &&
              std::fabs(base.spring - kSettleTimes / 0.4f) < 1e-3f);
    Check("plan: felt as before", std::fabs(base.felt - 1.0f) < 1e-5f);
    // The same angles as the old push, by the guard.
    for (const Guard guard : {Guard::Block, Guard::Soft, Guard::Perfect}) {
        for (const bool both : {false, true}) {
            Check("plan: a sword turns 30/18 of the old one-hand push",
                  std::fabs(Plan(HitBy(guard, Weapon::Sword, kSpeed, both)).angle -
                            Legacy(guard, false).angle * (30.0f / 18.0f) *
                                (both ? kBothHands : 1.0f)) < 1e-4f);
        }
    }
    const Kick soft = Plan(HitBy(Guard::Soft, Weapon::Sword));
    const Kick perfect = Plan(HitBy(Guard::Perfect, Weapon::Sword));
    Check("plan: a block recoils most, a perfect parry least",
          base.angle > soft.angle && soft.angle > perfect.angle && base.shift > soft.shift &&
              soft.shift > perfect.shift && perfect.angle > 0.0f);
    Check("plan: a perfect parry snaps back soonest",
          perfect.settle < soft.settle && soft.settle < base.settle &&
              std::fabs(perfect.settle - 0.24f) < 1e-4f);
    const Kick both = Plan(HitBy(Guard::Block, Weapon::Sword, kSpeed, true));
    Check("plan: both hands take 25% of it",
          std::fabs(both.angle - 0.75f * base.angle) < 1e-4f &&
              std::fabs(both.shift - 0.75f * base.shift) < 1e-4f);
    // By the weapon.
    float last = 0.0f;
    for (const Weapon weapon : {Weapon::Sword, Weapon::Pole, Weapon::Shield, Weapon::Heavy}) {
        const Kick kick = Plan(HitBy(Guard::Soft, weapon));
        Check("plan: a heavier weapon, more", kick.shift > last && kick.angle <= kMost);
        last = kick.shift;
    }
    const Kick heavy = Plan(HitBy(Guard::Block, Weapon::Heavy));
    Check("plan: a brute's club, blocked with one hand: as far as it goes",
          std::fabs(heavy.angle - kMost) < 1e-5f && std::fabs(heavy.shift - 1.7f * 12.0f) < 1e-3f);
    Check("plan: and felt more, up to 1.6",
          std::fabs(heavy.felt - 1.6f) < 1e-5f &&
              Plan(HitBy(Guard::Block, Weapon::Pole)).felt > 1.0f);
    // By its speed.
    const Kick slow = Plan(HitBy(Guard::Block, Weapon::Sword, 300.0f));
    const Kick fast = Plan(HitBy(Guard::Block, Weapon::Sword, 1200.0f));
    const Kick fastest = Plan(HitBy(Guard::Block, Weapon::Sword, 5000.0f));
    const Kick unknown = Plan(HitBy(Guard::Block, Weapon::Sword, 0.0f));
    const Kick nan = Plan(HitBy(Guard::Block, Weapon::Sword, kNan));
    Check("plan: faster, more", slow.shift < base.shift && fast.shift > base.shift);
    Check("plan: from 0.75 to 1.5 times",
          std::fabs(slow.shift - 0.75f * 12.0f) < 1e-3f &&
              std::fabs(fastest.shift - 1.5f * 12.0f) < 1e-3f && fastest.felt <= 1.5f + 1e-5f &&
              slow.felt >= 0.6f);
    Check("plan: a speed that is not known counts as a plain cut",
          unknown.shift == base.shift && nan.shift == base.shift && nan.angle == base.angle);
    // By where they met.
    const Kick nearHilt = Plan(HitBy(Guard::Soft, Weapon::Sword, kSpeed, false, 10.0f));
    const Kick nearTip = Plan(HitBy(Guard::Soft, Weapon::Sword, kSpeed, false, 75.0f));
    const Kick middle = Plan(HitBy(Guard::Soft, Weapon::Sword, kSpeed, false, kLever));
    Check("plan: near the tip it turns more, and the hand moves less",
          nearTip.angle > middle.angle && middle.angle > nearHilt.angle &&
              nearTip.shift < middle.shift && middle.shift < nearHilt.shift);
    Check("plan: in the middle, as if not known", std::fabs(middle.angle - soft.angle) < 1e-5f &&
                                                      std::fabs(middle.shift - soft.shift) < 1e-4f);
    // recoil.txt.
    const Kick strong = Plan(HitBy(Guard::Soft, Weapon::Sword), 2.0f);
    const Kick slower = Plan(HitBy(Guard::Block, Weapon::Sword), 1.0f, 0.5f);
    Check("plan: its strength", std::fabs(strong.shift - 2.0f * soft.shift) < 1e-4f &&
                                    std::fabs(strong.angle - 2.0f * soft.angle) < 1e-4f);
    Check("plan: its time back", std::fabs(slower.settle - 0.5f) < 1e-5f &&
                                     slower.spring < base.spring);
    const Kick most = Plan(HitBy(Guard::Block, Weapon::Heavy, 5000.0f), 3.0f);
    Check("plan: never further than the most",
          most.angle == kMost && most.shift == kMostShift);
    Check("plan: nothing without a guard, or at strength 0",
          Plan(HitBy(Guard::None, Weapon::Heavy)).angle == 0.0f &&
              Plan(HitBy(Guard::Block, Weapon::Heavy), 0.0f).shift == 0.0f &&
              Plan(HitBy(Guard::Block, Weapon::Heavy), -1.0f).angle == 0.0f);
    Check("plan: recoil.txt's numbers are kept sensible",
          ValidStrength(kNan) == 1.0f && ValidStrength(9.0f) == 3.0f &&
              ValidStrength(-2.0f) == 0.0f && ValidSettle(kNan) == kSettle &&
              ValidSettle(0.01f) == 0.15f && ValidSettle(5.0f) == 0.6f &&
              ValidSettle(0.25f) == 0.25f);
    Check("plan: the spring's most, from 1 per s",
          std::fabs(PeakOf(1.0f) - 0.36788f) < 1e-4f && std::fabs(PeakOf(0.8f) - 0.4240f) < 1e-3f);
}

// One push, followed at a frame rate: how far, how soon, and how it comes back.
struct Course {
    float turn = 0.0f, shift = 0.0f;  // the most
    float when = 0.0f;                // s, at the most shift
    float under = 0.0f;               // the most past the middle, the other way (cm)
    float over = -1.0f;               // s until it ended
    float within = -1.0f;             // s until within 5% of the most, for good
    bool along = true;                // the shift only along the push
};

Course Follow(const Kick& kick, float rate, const float way[3], const float push[3]) {
    Course course;
    Recoil r;
    r.Push(way, push, kick);
    float turn[3], shift[3];
    const float dt = 1.0f / rate;
    for (int i = 1; i <= static_cast<int>(2.0f * rate); ++i) {
        const bool on = r.Update(dt, turn, shift);
        const float t = static_cast<float>(i) * dt;
        const float size = Length(shift);
        if (size > course.shift) {
            course.shift = size;
            course.when = t;
        }
        course.turn = std::fmax(course.turn, Length(turn));
        const float onto = (shift[0] * push[0] + shift[1] * push[1] + shift[2] * push[2]) /
                           Length(push);
        course.under = std::fmax(course.under, -onto);
        course.along = course.along && std::fabs(std::fabs(onto) - size) < 1e-3f;
        if (course.within < 0.0f && t > course.when && size < 0.05f * course.shift) {
            course.within = t;
        }
        if (!on) {
            course.over = t;
            break;
        }
    }
    return course;
}

void TestCourse() {
    const float way[3] = {0, 0, 1}, push[3] = {900, 0, 0};
    const Kick kick = Plan(HitBy(Guard::Block, Weapon::Sword));
    Course at72;
    for (const float rate : {72.0f, 90.0f, 120.0f, 240.0f}) {
        const Course course = Follow(kick, rate, way, push);
        if (rate == 72.0f) {
            at72 = course;
        }
        Check("course: the hand goes as far as planned",
              std::fabs(course.shift - kick.shift) < 0.06f * kick.shift);
        Check("course: the blade turns as far as planned",
              std::fabs(course.turn - kick.angle) < 0.06f * kick.angle);
        Check("course: sharply", course.when > 0.02f && course.when < 0.08f);
        Check("course: and only along the push", course.along);
        Check("course: it does not swing past the player's hand", course.under < 0.01f);
        Check("course: back within 5% in about its time",
              course.within > 0.8f * kick.settle && course.within < 1.15f * kick.settle);
        Check("course: and then over, within 0.8 s",
              course.over > course.within && course.over < 0.8f);
        Check("course: the same at any frame rate",
              std::fabs(course.shift - at72.shift) < 0.03f * kick.shift);
    }
    const Kick perfect = Plan(HitBy(Guard::Perfect, Weapon::Sword, kSpeed, true));
    const Course snap = Follow(perfect, 90.0f, way, push);
    Check("course: a perfect parry hardly moves, and snaps back",
          snap.shift < 3.5f && snap.within < 0.27f && snap.over < 0.55f);
    const Kick longest = Plan(HitBy(Guard::Block, Weapon::Heavy, 5000.0f), 3.0f, 99.0f);
    const Course heavy = Follow(longest, 90.0f, way, push);
    Check("course: even the slowest is over within 1.2 s", heavy.over > 0.0f && heavy.over < 1.2f);
    Check("course: and never past the most",
          heavy.shift <= kMostShift + 1e-3f && heavy.turn <= kMost + 1e-4f);
}

void TestDirections() {
    const float way[3] = {0, 0, 1};
    const Kick kick = Plan(HitBy(Guard::Block, Weapon::Sword));
    float turn[3], shift[3];
    {
        Recoil r;
        const float push[3] = {0, 1200, 0};
        Check("way: across the blade", r.Push(way, push, kick));
        r.Update(0.05f, turn, shift);
        // way x push = -X: the tip goes the way of the push.
        float tip[3] = {0, 0, 1};
        tsv::nativeweight::Turn(turn, tip);
        Check("way: the tip goes with the push", tip[1] > 0.2f && std::fabs(tip[0]) < 1e-4f);
        Check("way: and so does the hand", shift[1] > 3.0f && std::fabs(shift[0]) < 1e-4f &&
                                               std::fabs(shift[2]) < 1e-4f);
    }
    {
        Recoil r;
        const float thrust[3] = {0, 0, -900};
        Check("way: a thrust along the blade still pushes the hand", r.Push(way, thrust, kick));
        r.Update(0.05f, turn, shift);
        Check("way: back along it, without a turn",
              shift[2] < -3.0f && Length(turn) < 1e-6f);
    }
    {
        Recoil r;
        const float none[3] = {}, bad[3] = {kNan, 0, 0}, push[3] = {900, 0, 0};
        Kick nothing;
        nothing.spring = 10.0f;
        Kick wild = kick;
        wild.spring = kNan;
        Kick far = kick;
        far.shift = 50.0f;
        Check("way: nothing by nothing, or what cannot be read",
              !r.Push(way, none, kick) && !r.Push(none, push, kick) && !r.Push(way, bad, kick) &&
                  !r.Push(bad, push, kick) && !r.Push(way, push, nothing) &&
                  !r.Push(way, push, wild) && !r.Push(way, push, far));
        Check("way: so nothing moved", !r.Update(0.01f, turn, shift) && shift[0] == 0.0f);
        r.Push(way, push, kick);
        r.Update(0.02f, turn, shift);
        Check("way: a gap ends it", !r.Update(0.5f, turn, shift) && shift[0] == 0.0f &&
                                        !r.Update(0.01f, turn, shift));
    }
    {
        // Pushes one after another add up, but never past the most.
        Recoil many;
        const float push[3] = {900, 0, 0};
        const Kick heavy = Plan(HitBy(Guard::Block, Weapon::Heavy, 2000.0f), 2.0f);
        float most = 0.0f, mostTurn = 0.0f;
        for (int i = 0; i < 40; ++i) {
            many.Push(way, push, heavy);
            many.Update(1.0f / 90.0f, turn, shift);
            most = std::fmax(most, Length(shift));
            mostTurn = std::fmax(mostTurn, Length(turn));
        }
        Check("way: many pushes have an end",
              most <= kMostShift + 1e-3f && most > 0.9f * kMostShift &&
                  mostTurn <= kMost + 1e-4f);
        int frames = 0;
        while (many.Update(1.0f / 90.0f, turn, shift) && frames < 200) {
            ++frames;
        }
        Check("way: and then come back", frames > 10 && frames < 90);
    }
}

void TestLever() {
    // A sword along the world's X, its grip's middle 14 cm behind its place.
    const float sword[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 40, -70, 130, 1};
    const float at[3] = {40 + 50, -70 + 3, 130 - 2};
    Check("lever: how far along the blade from the grip",
          std::fabs(LeverOf(sword, -14.0f, at) - 64.0f) < 1e-3f);
    const float bad[3] = {kNan, 0, 0};
    Check("lever: not known", LeverOf(sword, -14.0f, bad) < 0.0f &&
                                  TurnShare(-1.0f) == 1.0f && ShiftShare(kNan) == 1.0f);
}

void TestFelt() {
    using namespace tsv::clash;
    for (const Guard guard : {Guard::Block, Guard::Soft, Guard::Perfect}) {
        bool same = true, more = true, within = true;
        for (float age = 0.0f; age < 0.8f; age += 0.003f) {
            const float plain = Strength(age, guard);
            same = same && Scaled(age, guard, 1.0f) == plain;
            more = more && Scaled(age, guard, 1.6f) >= plain;
            const float strong = Scaled(age, guard, 2.0f);
            within = within && strong >= 0.0f && strong <= 1.0f;
        }
        Check("felt: as before at 1", same);
        Check("felt: a heavy weapon more", more);
        Check("felt: never more than full", within);
        Check("felt: a light one less, at once",
              std::fabs(Scaled(0.0f, guard, 0.6f) - 0.6f) < 1e-5f);
        Check("felt: a number that cannot be read is 1",
              Scaled(0.05f, guard, kNan) == Strength(0.05f, guard));
    }
    Check("felt: nothing without a guard", Scaled(0.0f, Guard::None, 2.0f) == 0.0f);
}

}  // namespace

int main() {
    TestClassOf();
    TestPlan();
    TestCourse();
    TestDirections();
    TestLever();
    TestFelt();
    std::printf("recoil: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
