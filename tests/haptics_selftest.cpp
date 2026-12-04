// Offline checks for the one haptics policy (src/xr/Haptics.h): the categories (a telegraph
// is never felt), haptics.txt's words, the guard's badness and the clash it makes (a worse
// guard is stronger and longer), the damage scaling, the hit landed, and the twist feel.

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <string>

#include "game/BladeBlock.h"
#include "game/Clash.h"
#include "xr/Haptics.h"

using namespace tsv::haptics;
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

void TestCategories() {
    const Settings normal;
    Settings off;
    off.on = false;
    Settings loud;
    loud.contact = loud.impact = loud.damage = 2.0f;
    const Settings* all[] = {&normal, &off, &loud};
    for (const Settings* s : all) {
        Check("telegraph: never felt", Shape(Category::Telegraph, 1.0f, 200000000, *s).amplitude == 0.0f);
        Check("telegraph: never felt, even taken",
              Shape(Category::Telegraph, 1.0f, 200000000, *s, true).amplitude == 0.0f);
        Check("telegraph: no gain", GainOf(Category::Telegraph, *s) == 0.0f);
        const Pulse menu = Shape(Category::Menu, 0.5f, 40000000, *s);
        Check("menu: as asked", menu.amplitude == 0.5f && menu.ns == 40000000);
        const Pulse take = Shape(Category::Interaction, 0.35f, 25000000, *s);
        Check("interaction: as asked", take.amplitude == 0.35f && take.ns == 25000000);
    }
    Check("contact: as asked at 1", Shape(Category::Contact, 0.3f, 20000000, normal).amplitude == 0.3f);
    Check("impact: as asked at 1", Shape(Category::Impact, 0.8f, 25000000, normal).amplitude == 0.8f);
    Check("off: no contact", Shape(Category::Contact, 0.3f, 20000000, off).amplitude == 0.0f);
    Check("off: no impact", Shape(Category::Impact, 1.0f, 20000000, off).amplitude == 0.0f);
    Check("off: no damage", Shape(Category::Impact, 1.0f, 20000000, off, true).amplitude == 0.0f);
    const Pulse twice = Shape(Category::Impact, 0.4f, 20000000, loud);
    Check("gain 2: twice as strong", std::fabs(twice.amplitude - 0.8f) < 1e-6f);
    Check("gain 2: and longer", twice.ns == 30000000);
    Check("gain 2: never past 1", Shape(Category::Impact, 0.9f, 20000000, loud).amplitude == 1.0f);
    Settings quiet;
    quiet.impact = 0.0f;
    quiet.damage = 1.0f;
    Check("impact 0: no clash", Shape(Category::Impact, 1.0f, 20000000, quiet).amplitude == 0.0f);
    Check("impact 0: the damage still", Shape(Category::Impact, 1.0f, 20000000, quiet, true).amplitude == 1.0f);
    Check("nothing asked: nothing", Shape(Category::Menu, 0.0f, 20000000, normal).amplitude == 0.0f &&
                                        Shape(Category::Menu, kNan, 20000000, normal).amplitude == 0.0f &&
                                        Shape(Category::Menu, 0.5f, 0, normal).amplitude == 0.0f);
    Check("names", std::string(Name(Category::Telegraph)) == "telegraph");
}

void TestParse() {
    const Settings none = Parse("");
    Check("parse: no file is all on at 1",
          none.on && none.contact == 1.0f && none.impact == 1.0f && none.damage == 1.0f);
    const Settings words = Parse("contact 0.5\nimpact 1.5\r\ndamage 0\n");
    Check("parse: the words", words.on && words.contact == 0.5f && words.impact == 1.5f &&
                                  words.damage == 0.0f);
    Check("parse: off", !Parse("off\n").on);
    Check("parse: OFF, any case", !Parse("  OFF  ").on);
    Check("parse: off and numbers", !Parse("contact 2 off").on && Parse("contact 2 off").contact == 2.0f);
    Check("parse: clamped to 0..2", Parse("impact 9").impact == 2.0f && Parse("impact -3").impact == 0.0f);
    Check("parse: a word with no number keeps its default", Parse("impact damage 0.5").impact == 1.0f &&
                                                                Parse("impact damage 0.5").damage == 0.5f);
    Check("parse: a comment", Parse("# off\ncontact 0.25 # half\n").on &&
                                  Parse("# off\ncontact 0.25 # half\n").contact == 0.25f);
    Check("parse: unknown words", Parse("loud 3 impact 0.7").impact == 0.7f);
}

GuardFeel Feel(Guard guard, float off, float along, float swing, bool twoHands) {
    GuardFeel g;
    g.guard = guard;
    g.off = off;
    g.along = along;
    g.swing = swing;
    g.twoHands = twoHands;
    return g;
}

// The peak (the hit), the ring right after it, and how long it lasts, of a clash.
struct Felt {
    float hit, ring, length, energy;
};

Felt FeltOf(const GuardFeel& g, float weight) {
    const tsv::clash::Ring ring = ImpactRing(g, weight);
    Felt f{tsv::clash::StrengthOf(0.0f, ring), tsv::clash::StrengthOf(tsv::clash::kHit + 0.001f, ring),
           ring.length, 0.0f};
    for (float t = 0.0f; t < 1.0f; t += 0.001f) f.energy += tsv::clash::StrengthOf(t, ring) * 0.001f;
    return f;
}

bool Stronger(const Felt& a, const Felt& b) {  // a is felt more than b, every way
    return a.hit > b.hit && a.ring > b.ring && a.length > b.length && a.energy > b.energy;
}

void TestGuard() {
    const GuardFeel best = Feel(Guard::Perfect, 0.0f, 0.1f, 3000.0f, true);
    const GuardFeel worst = Feel(Guard::Block, 45.0f, 1.0f, 0.0f, false);
    Check("badness: the best guard is 0", Badness(best) < 1e-6f);
    Check("badness: the worst block is near 1", Badness(worst) > 0.9f);
    Check("badness: nothing worse than none at all", Badness(Feel(Guard::None, 90.0f, 1.0f, 0.0f, false)) == 1.0f);
    Check("badness: none known is middling", std::fabs(Badness(Feel(Guard::Soft, -1, -1, -1, true)) - 0.38f) < 0.01f);
    Check("badness: not a number counts as middling", Badness(Feel(Guard::Block, kNan, kNan, kNan, false)) > 0.0f &&
                                                          Badness(Feel(Guard::Block, kNan, kNan, kNan, false)) < 1.0f);
    // Each part alone: worse is more.
    const GuardFeel mid = Feel(Guard::Soft, 20.0f, 0.5f, 1200.0f, true);
    GuardFeel g = mid;
    g.off = 40.0f;
    Check("badness: further from square", Badness(g) > Badness(mid));
    g = mid;
    g.along = 0.9f;
    Check("badness: nearer the tip", Badness(g) > Badness(mid));
    g = mid;
    g.swing = 200.0f;
    Check("badness: a slower swing into it", Badness(g) > Badness(mid));
    g = mid;
    g.twoHands = false;
    Check("badness: one hand", Badness(g) > Badness(mid));
    g = mid;
    g.guard = Guard::Block;
    Check("badness: a block, not a parry", Badness(g) > Badness(mid));
    g = mid;
    g.along = 0.1f;
    Check("badness: near the guard is strong", Badness(g) < Badness(mid));

    // The mapping: a worse guard is a stronger, longer shake, at any weight.
    for (float weight : {0.5f, 1.0f, 1.7f, 2.5f}) {
        Check("clash: a worse guard is stronger", Stronger(FeltOf(worst, weight), FeltOf(best, weight)));
        Check("clash: a middling guard between", Stronger(FeltOf(mid, weight), FeltOf(best, weight)) &&
                                                     Stronger(FeltOf(worst, weight), FeltOf(mid, weight)));
    }
    GuardFeel tip = mid;
    tip.along = 0.95f;
    Check("clash: at the tip, stronger than at the middle", Stronger(FeltOf(tip, 1.0f), FeltOf(mid, 1.0f)));
    GuardFeel skew = mid;
    skew.off = 44.0f;
    Check("clash: skewed, stronger than square", Stronger(FeltOf(skew, 1.0f), FeltOf(mid, 1.0f)));
    const Felt good = FeltOf(best, 1.0f);
    Check("clash: a good guard is still felt", good.hit >= 0.4f && good.length >= 0.1f);
    const Felt bad = FeltOf(worst, 2.5f);
    Check("clash: never past 1", bad.hit <= 1.0f && bad.ring <= 1.0f);
    Check("clash: the worst under a heavy blow is full", bad.hit == 1.0f);
    Check("clash: and it ends", tsv::clash::StrengthOf(bad.length + 0.01f, ImpactRing(worst, 2.5f)) == 0.0f);

    Check("hands: two, the left nearly as strong", OtherHand(true) >= 0.7f && OtherHand(true) < 1.0f);
    Check("hands: one, the holding hand stronger", OtherHand(false) < OtherHand(true) && OtherHand(false) > 0.0f);
}

void TestDamage() {
    Attack sword;
    Check("weight: a sword's cut is 1", std::fabs(Weight(sword) - 1.0f) < 1e-6f);
    Attack heavy;
    heavy.mass = 1.7f;
    Check("weight: a heavy weapon more", Weight(heavy) > Weight(sword));
    Attack fast;
    fast.speed = 1600.0f;
    Check("weight: a fast one more", Weight(fast) > Weight(sword));
    Attack blocked;
    blocked.blockDamage = 62.5f;  // a heavy attack, recorded (Broken.h)
    Check("weight: the game's block damage of a heavy attack", Weight(blocked) >= 2.4f);
    blocked.blockDamage = 5.0f;
    Check("weight: a light block damage does not make it lighter", Weight(blocked) == Weight(sword));
    Attack big;
    big.heavy = true;
    Check("weight: the game's heavy attack", Weight(big) > Weight(sword));
    Attack red;
    red.unblockable = true;
    Check("weight: unblockable", Weight(red) >= 2.0f);
    Attack bad;
    bad.mass = kNan;
    bad.speed = kNan;
    bad.blockDamage = kNan;
    Check("weight: not numbers", Weight(bad) == 1.0f);
    Check("weight: in range", Weight(Attack{100.0f}) == kHeaviest && Weight(Attack{0.01f}) == kLightest);

    // A big hit blocked is a big shake, at any guard.
    const GuardFeel good = Feel(Guard::Perfect, 5.0f, 0.2f, 2500.0f, true);
    const GuardFeel poor = Feel(Guard::Block, 35.0f, 0.8f, 100.0f, false);
    for (const GuardFeel* g : {&good, &poor}) {
        Check("clash: heavier is stronger", Stronger(FeltOf(*g, Weight(heavy)), FeltOf(*g, Weight(sword))));
        Attack light;
        light.mass = 0.5f;
        Check("clash: lighter is weaker", Stronger(FeltOf(*g, Weight(sword)), FeltOf(*g, Weight(light))));
    }

    // Damage taken: a heavy thud, by the damage.
    Check("thud: none for none", DamageThud(0.0f, 100.0f).amplitude == 0.0f &&
                                     DamageThud(kNan, 100.0f).amplitude == 0.0f &&
                                     DamageThud(-5.0f, 100.0f).amplitude == 0.0f);
    const Pulse small = DamageThud(5.0f, 100.0f);
    const Pulse large = DamageThud(30.0f, 100.0f);
    Check("thud: a small hit is felt", small.amplitude >= 0.5f && small.ns >= 40000000);
    Check("thud: more damage is stronger and longer", large.amplitude > small.amplitude && large.ns > small.ns);
    Check("thud: short", large.ns <= 100000000);
    Check("thud: never past 1", DamageThud(1000.0f, 100.0f).amplitude == 1.0f);
    Check("thud: by the share of his health", DamageThud(10.0f, 200.0f).amplitude < DamageThud(10.0f, 100.0f).amplitude);
    Check("thud: health not known", DamageThud(10.0f, 0.0f).amplitude == DamageThud(10.0f, 100.0f).amplitude);

    // A hit landed: by the damage dealt, a tail on a kill.
    const HitFeel scratch = Landed(0.05f, false);
    const HitFeel deep = Landed(0.45f, false);
    const HitFeel kill = Landed(0.3f, true);
    Check("hit: a scratch is felt", scratch.hit.amplitude >= kHitLeast && scratch.hit.ns == kHitNs);
    Check("hit: more damage is stronger", deep.hit.amplitude > scratch.hit.amplitude);
    Check("hit: a kill at full", kill.hit.amplitude == 1.0f);
    Check("hit: no tail without a kill", deep.tail.amplitude == 0.0f && deep.tail.ns == 0);
    Check("hit: a kill's tail, longer", kill.tail.amplitude > 0.0f && kill.tail.ns > kill.hit.ns);
    Check("hit: not known is middling", Landed(-1.0f, false).hit.amplitude > kHitLeast &&
                                            Landed(-1.0f, false).hit.amplitude < 1.0f);
}

// The hand turning at `twist` rad/s about the blade (along -Z), and `across` rad/s across it.
void Spin(float twist, float across, float spin[3]) {
    spin[0] = across;  // about X: the tip goes up or down
    spin[1] = 0.0f;
    spin[2] = -twist;  // about -Z: along the blade
}

const float kAxis[3] = {0.0f, 0.0f, -1.0f};

// Pulses in `seconds` of a steady motion, at 90 updates a second.
int Count(TwistFeel* feel, float twist, float across, float seconds, TwistFeel::Kind kind) {
    float spin[3];
    Spin(twist, across, spin);
    int n = 0;
    for (float t = 0.0f; t < seconds; t += 1.0f / 90.0f) {
        const Pulse p = feel->Update(1.0f / 90.0f, spin, kAxis, nullptr);
        n += p.amplitude > 0.0f && feel->last() == kind ? 1 : 0;
    }
    return n;
}

void TestTwist() {
    // SpinOf: a quarter turn about Y in 0.1 s is 15.7 rad/s about Y.
    const float a[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float s = std::sin(0.25f * 3.14159265f), c = std::cos(0.25f * 3.14159265f);
    const float b[4] = {0.0f, s, 0.0f, c};
    float spin[3];
    Check("spin: read", SpinOf(a, b, 0.1f, spin));
    Check("spin: about Y", std::fabs(spin[1] - 15.70796f) < 0.01f && std::fabs(spin[0]) < 1e-4f &&
                               std::fabs(spin[2]) < 1e-4f);
    const float nb[4] = {-b[0], -b[1], -b[2], -b[3]};
    Check("spin: the other sign of the same turn", SpinOf(a, nb, 0.1f, spin) && std::fabs(spin[1] - 15.70796f) < 0.01f);
    Check("spin: still", SpinOf(a, a, 0.011f, spin) && spin[0] == 0.0f && spin[1] == 0.0f && spin[2] == 0.0f);
    Check("spin: no time", !SpinOf(a, b, 0.0f, spin) && !SpinOf(a, b, 0.5f, spin));

    TwistFeel feel;
    Check("twist: held still, nothing", Count(&feel, 0.0f, 0.0f, 2.0f, TwistFeel::Kind::Tick) == 0 &&
                                            feel.last() == TwistFeel::Kind::None);
    feel.Reset();
    Check("twist: a slow drift, nothing", Count(&feel, 0.8f, 0.0f, 3.0f, TwistFeel::Kind::Tick) == 0);
    feel.Reset();
    // A steady twist of 4 rad/s for 1 s is 229 degrees: about 9 ticks of 25.
    const int ticks = Count(&feel, 4.0f, 0.0f, 1.0f, TwistFeel::Kind::Tick);
    Check("twist: the edge turning ticks", ticks >= 6 && ticks <= 10);
    TwistConfig config;
    Check("twist: faint", config.tick.amplitude <= 0.3f && config.burst.amplitude <= 0.4f &&
                              config.air.amplitude <= 0.3f);
    Check("twist: short", config.tick.ns <= 25000000 && config.burst.ns <= 25000000 && config.air.ns <= 25000000);

    // Never constant: a very fast twist is still at most one pulse each gap.
    feel.Reset();
    int any = 0, updates = 0;
    Spin(30.0f, 0.0f, spin);
    for (float t = 0.0f; t < 1.0f; t += 1.0f / 90.0f, ++updates) {
        any += feel.Update(1.0f / 90.0f, spin, kAxis, nullptr).amplitude > 0.0f ? 1 : 0;
    }
    Check("twist: never constant", any <= static_cast<int>(1.0f / config.gap) + 1 && any < updates / 3);

    // A quick change of the twist is a burst, at once.
    feel.Reset();
    Count(&feel, 0.0f, 0.0f, 0.2f, TwistFeel::Kind::Burst);
    Spin(8.0f, 0.0f, spin);
    Pulse first{};
    for (int i = 0; i < 4 && !(first.amplitude > 0.0f); ++i) first = feel.Update(1.0f / 90.0f, spin, kAxis, nullptr);
    Check("twist: a quick change is a burst", first.amplitude > 0.0f && feel.last() == TwistFeel::Kind::Burst);
    Check("twist: a burst is stronger than a tick", first.amplitude > config.tick.amplitude);
    // A slow change is not.
    feel.Reset();
    Count(&feel, 0.0f, 0.0f, 0.2f, TwistFeel::Kind::Burst);
    int bursts = 0;
    for (int i = 0; i < 90; ++i) {
        Spin(2.0f * static_cast<float>(i) / 90.0f, 0.0f, spin);  // 2 rad/s per s
        feel.Update(1.0f / 90.0f, spin, kAxis, nullptr);
        bursts += feel.last() == TwistFeel::Kind::Burst ? 1 : 0;
    }
    Check("twist: a slow change is no burst", bursts == 0);

    // The swing through the air: a few ticks at the start of a fast swing, then quiet.
    feel.Reset();
    Check("air: a slow swing, nothing", Count(&feel, 0.0f, 3.0f, 1.0f, TwistFeel::Kind::Air) == 0);  // 270 cm/s
    feel.Reset();
    const int air = Count(&feel, 0.0f, 12.0f, 1.0f, TwistFeel::Kind::Air);  // 1080 cm/s
    Check("air: a fast swing is felt", air >= 1);
    Check("air: only at its start", air <= static_cast<int>(config.airMost / config.gap) + 1);
    Check("air: the tip's speed", std::fabs(feel.tipSpeed() - 1080.0f) < 1.0f);
    const int again = Count(&feel, 0.0f, 12.0f, 1.0f, TwistFeel::Kind::Air);
    Check("air: not again in the same swing", again == 0);
    Count(&feel, 0.0f, 1.0f, 0.2f, TwistFeel::Kind::Air);
    Check("air: the next swing counts", Count(&feel, 0.0f, 12.0f, 1.0f, TwistFeel::Kind::Air) >= 1);
    // The hand's own speed counts for the tip.
    feel.Reset();
    Spin(0.0f, 0.0f, spin);
    const float move[3] = {800.0f, 0.0f, 0.0f};
    feel.Update(1.0f / 90.0f, spin, kAxis, move);
    Check("air: the hand's speed", std::fabs(feel.tipSpeed() - 800.0f) < 1.0f);
    // A gap or garbage starts again.
    Check("twist: a gap is nothing", feel.Update(0.5f, spin, kAxis, nullptr).amplitude == 0.0f);
    const float bad[3] = {kNan, 0.0f, 0.0f};
    Check("twist: not numbers", feel.Update(1.0f / 90.0f, bad, kAxis, nullptr).amplitude == 0.0f);
}

}  // namespace

int main() {
    TestCategories();
    TestParse();
    TestGuard();
    TestDamage();
    TestTwist();
    std::printf("haptics: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
