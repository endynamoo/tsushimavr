// Offline checks for damage by power and body part (src/game/DamagePower.h): the game's
// MeleeDamage as the base, the swing's power, the body part, the cap, the file's words and the
// stat's place.
//   build\bin\damage_power_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/DamagePower.h"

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

bool Near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

const float kNan = std::numeric_limits<float>::quiet_NaN();

damagepower::Swing Cut(float speed, float height) {
    damagepower::Swing s;
    s.speed = speed;
    s.height = height;
    return s;
}

void TestPlace() {
    using namespace damagepower;
    Check("place: MeleeDamage is stat 0x77 at +0x4584", kMeleeDamageAt == 0x4584u);
    Check("place: its scale is the next float", kMeleeDamageScaleAt == kMeleeDamageAt + 4u);
    Check("place: the getter's bytes end in its read of +0x43A8",
          sizeof(kGetterBytes) == 30 && kGetterBytes[21] == 0xF3 && kGetterBytes[26] == 0xA8 &&
              kGetterBytes[27] == 0x43 && kGetterBytes[28] == 0x00);
    uint32_t rel = 0;
    for (int i = 0; i < 4; ++i) {
        rel |= static_cast<uint32_t>(kGetterBytes[17 + i]) << (8 * i);
    }
    Check("place: the getter calls +0x846CE0 first",
          kGetterBytes[16] == 0xE8 && kGetter + 21u + rel == 0x846CE0u);
    Check("place: a sane MeleeDamage", SaneMelee(75.0f) && SaneMelee(1.0f) && !SaneMelee(0.0f) &&
                                           !SaneMelee(-5.0f) && !SaneMelee(kNan) &&
                                           !SaneMelee(1.0e6f));
}

void TestPower() {
    using namespace damagepower;
    const Config c;
    Check("power: a soft cut never does the whole",
          Near(PowerOf(c, 900.0f, false), kSoft) && PowerOf(c, 2400.0f, false) < 1.0f);
    Check("power: a firm cut is the whole", Near(PowerOf(c, kCutFirm, false), 1.0f));
    Check("power: a hard cut is the most, and no more",
          Near(PowerOf(c, kCutHard, false), kMost) && Near(PowerOf(c, 9000.0f, false), kMost));
    Check("power: it rises with speed",
          PowerOf(c, 1500.0f, false) < PowerOf(c, 2000.0f, false) &&
              PowerOf(c, 3000.0f, false) < PowerOf(c, 4000.0f, false));
    Check("power: thrusts have their own scale",
          Near(PowerOf(c, kThrustFirm, true), 1.0f) && Near(PowerOf(c, 250.0f, true), kSoft) &&
              Near(PowerOf(c, 1200.0f, true), kMost) && PowerOf(c, 600.0f, false) < 1.0f);
    Check("power: not a number is soft", Near(PowerOf(c, kNan, false), kSoft));
    Swing s = Cut(kCutFirm, 110.0f);
    s.twoHands = true;
    Check("power: two hands a little more", Near(Power(c, s), kTwoHandGain));
    s.speed = kCutHard;
    Check("power: two hands at most kTwoHandMost",
          Power(c, s) <= kTwoHandMost + 1e-4f && Power(c, s) > kMost);
    s = Cut(1200.0f, 110.0f);
    s.twoHands = true;
    Check("power: a soft two-hand poke is still not the whole", Power(c, s) < 1.0f);
    s = Cut(kCutSoft, 110.0f);
    s.heavy = true;
    Check("power: a heavy swing at least kHeavyLeast", Near(Power(c, s), kHeavyLeast));
    s.speed = 20000.0f;
    Check("power: a heavy swing at most kHeavyMost", Near(Power(c, s), kHeavyMost) ||
                                                         Power(c, s) < kHeavyMost);
    s.speed = kCutHard;
    Check("power: heavy above a hard light one", Power(c, s) > kMost);
    s.thrust = true;
    s.speed = kThrustFirm;
    Check("power: a thrust is never heavy", Near(Power(c, s), 1.0f));
}

void TestParts() {
    using namespace damagepower;
    Check("parts: the head", PartAt(170.0f) == Part::Head && PartAt(160.0f) == Part::Head);
    Check("parts: the neck", PartAt(150.0f) == Part::Neck && PartAt(145.0f) == Part::Neck &&
                                 PartAt(159.9f) == Part::Neck);
    Check("parts: the body", PartAt(144.9f) == Part::Body && PartAt(85.0f) == Part::Body);
    Check("parts: the legs", PartAt(84.9f) == Part::Legs && PartAt(20.0f) == Part::Legs);
    Check("parts: not a number is the body", PartAt(kNan) == Part::Body);
    const Config c;
    Check("parts: head over neck over body over legs",
          PartScale(c, Part::Head) > PartScale(c, Part::Neck) &&
              PartScale(c, Part::Neck) > PartScale(c, Part::Body) &&
              PartScale(c, Part::Body) > PartScale(c, Part::Legs));
    Check("parts: names", std::strcmp(Name(Part::Neck), "neck") == 0 &&
                              std::strcmp(Name(Part::Legs), "legs") == 0);
}

void TestAmount() {
    using namespace damagepower;
    const Config c;
    // The game's MeleeDamage 75 (an adult Jin's): a firm body cut is half of it.
    Result r = Compute(c, 75.0f, 25.0f, Cut(kCutFirm, 110.0f));
    Check("amount: a firm body cut is kStrength of MeleeDamage", r.melee && Near(r.amount, 37.5f));
    r = Compute(c, 75.0f, 25.0f, Cut(900.0f, 110.0f));
    Check("amount: a soft cut 0.4 of that", Near(r.amount, 15.0f));
    r = Compute(c, 75.0f, 25.0f, Cut(kCutHard, 110.0f));
    Check("amount: a hard cut 1.5 of that", Near(r.amount, 56.25f));
    r = Compute(c, 75.0f, 25.0f, Cut(kCutFirm, 170.0f));
    Check("amount: the head twice", r.part == Part::Head && Near(r.amount, 75.0f));
    r = Compute(c, 75.0f, 25.0f, Cut(kCutFirm, 150.0f));
    Check("amount: the neck 1.6 times", r.part == Part::Neck && Near(r.amount, 60.0f));
    r = Compute(c, 75.0f, 25.0f, Cut(kCutFirm, 50.0f));
    Check("amount: the legs 0.7", r.part == Part::Legs && Near(r.amount, 26.25f));
    // It follows the upgrades: twice the MeleeDamage, twice the damage.
    Check("amount: it grows with MeleeDamage",
          Near(Compute(c, 150.0f, 25.0f, Cut(3000.0f, 120.0f)).amount,
               2.0f * Compute(c, 75.0f, 25.0f, Cut(3000.0f, 120.0f)).amount));
    // A hard heavy swing to the head: capped.
    Swing s = Cut(kCutHard, 170.0f);
    s.heavy = true;
    r = Compute(c, 75.0f, 25.0f, s);
    Check("amount: capped at kCap", r.capped && Near(r.factor, kCap) && Near(r.amount, 112.5f));
    s = Cut(kCutHard, 170.0f);
    r = Compute(c, 75.0f, 25.0f, s);
    Check("amount: a hard head cut is just at the cap", !r.capped && Near(r.factor, kCap));
    // Without the game's number: the weapon's own amount, as before.
    r = Compute(c, kNan, 25.0f, Cut(kCutFirm, 110.0f));
    Check("amount: no MeleeDamage, the weapon's", !r.melee && Near(r.amount, 25.0f));
    r = Compute(c, 0.0f, 25.0f, Cut(kCutFirm, 110.0f));
    Check("amount: a MeleeDamage of 0 is not one", !r.melee && Near(r.amount, 25.0f));
    r = Compute(c, kNan, kNan, Cut(kNan, kNan));
    Check("amount: nothing known is still at least 1", r.amount >= 1.0f && std::isfinite(r.amount));
    Check("amount: always at least 1", Compute(c, 1.0f, 1.0f, Cut(0.0f, 50.0f)).amount >= 1.0f);
    // The log's words.
    char words[320];
    s = Cut(3100.0f, 150.0f);
    s.twoHands = true;
    r = Compute(c, 63.0f, 25.0f, s);
    Describe(c, s, r, 63.0f, words, sizeof(words));
    Check("describe: power, part, base and the game's number",
          std::strstr(words, "power 1.") && std::strstr(words, "both hands") &&
              std::strstr(words, "neck at 150 cm") && std::strstr(words, "MeleeDamage 63.0"));
}

void TestParse() {
    using namespace damagepower;
    Check("parse: empty is the defaults, on", Parse("") == Config{} && Parse("").on);
    Check("parse: off", !Parse("off").on && !Parse("  OFF\n").on);
    const Config c = Parse("strength 0.75\nsoft 0.3, most 1.8 heavy 2.5\nhead 2.5 neck 1.4 legs 0.6 cap 4");
    Check("parse: every word", c.on && Near(c.strength, 0.75f) && Near(c.soft, 0.3f) &&
                                   Near(c.most, 1.8f) && Near(c.heavy, 2.5f) && Near(c.head, 2.5f) &&
                                   Near(c.neck, 1.4f) && Near(c.legs, 0.6f) && Near(c.cap, 4.0f));
    const Config bad = Parse("strength 9 soft -1 most 0.5 legs 3 cap x head");
    Check("parse: out of range keeps the defaults", bad == Config{});
    Check("parse: the tuned numbers count",
          Near(Compute(Parse("strength 1"), 75.0f, 25.0f, Cut(kCutFirm, 110.0f)).amount, 75.0f));
}

}  // namespace

int main() {
    TestPlace();
    TestPower();
    TestParts();
    TestAmount();
    TestParse();
    std::printf("damage_power_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
