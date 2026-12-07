// Offline checks for Mushin's storm (src/game/MushinStorm.h): mushin.txt's "storm" and "bolts"
// words (and that Mushin.h's own words do not touch them, nor they Mushin.h's), the sky's ramps
// (up over the rise, back over the ease or at once, never a jump), the look made from the
// game's values and its exact restore at weight 0, the strikes' flashes, waits and places
// (near the enemies, never on Jin), and the parameters' numbers against SteadyRender.h's set.
//
//   build\bin\mushin_storm_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Mushin.h"
#include "game/MushinStorm.h"
#include "game/SteadyRender.h"

using namespace tsv::mushinstorm;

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

bool Near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) < tolerance; }

float Flat(float dx, float dy) { return std::sqrt(dx * dx + dy * dy); }

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file, the defaults: on, bolts on",
          s.on && s.bolts && s.dark == kDarkDefault && s.effect == 0);
    Check("settings: the default times", s.riseMs == 1000 && s.easeMs == 2500 &&
                                             s.everyLeastMs == 1000 && s.everyMostMs == 3000);
    Check("settings: the default distances", s.nearCm == 1500.0f && s.clearCm == 400.0f);
    s = Parse(true, "");
    Check("settings: an empty mushin.txt is the defaults", s.on && s.bolts);
    s = Parse(true, "storm off");
    Check("settings: storm off", !s.on && s.bolts);
    s = Parse(true, "storm off\nstorm on");
    Check("settings: the last word wins (storm on)", s.on);
    s = Parse(true, "storm 0.5");
    Check("settings: storm 0.5 is half as dark", s.on && s.dark == 0.5f);
    s = Parse(true, "storm 2");
    Check("settings: storm over 1 leaves the default", s.dark == kDarkDefault);
    s = Parse(true, "storm rise 2 storm ease 3.5");
    Check("settings: storm rise and ease", s.riseMs == 2000 && s.easeMs == 3500);
    s = Parse(true, "storm rise 60");
    Check("settings: a rise over 10 s leaves the default", s.riseMs == kRiseDefaultMs);
    s = Parse(true, "storm rain off");
    Check("settings: storm rain off keeps the storm", s.on && !s.rain && s.bolts);
    s = Parse(true, "storm rain off storm rain on");
    Check("settings: storm rain on", s.rain);
    Check("settings: the game's Thunder asked by default", Parse(false, "").rain);
    s = Parse(true, "bolts off");
    Check("settings: bolts off keeps the sky", s.on && !s.bolts);
    s = Parse(true, "bolts every 0.5 2");
    Check("settings: bolts every 0.5 2", s.everyLeastMs == 500 && s.everyMostMs == 2000);
    s = Parse(true, "bolts every 3 1");
    Check("settings: bolts every with most under least leaves the default",
          s.everyLeastMs == 1000 && s.everyMostMs == 3000);
    s = Parse(true, "bolts every 0.1 1");
    Check("settings: bolts every under 0.3 s leaves the default", s.everyLeastMs == 1000);
    s = Parse(true, "bolts near 20 bolts clear 3");
    Check("settings: bolts near 20, clear 3", s.nearCm == 2000.0f && s.clearCm == 300.0f);
    s = Parse(true, "bolts near 2");
    Check("settings: bolts near under 5 m leaves the default", s.nearCm == kNearDefault);
    s = Parse(true, "bolts near 6 bolts clear 5");
    Check("settings: a clear wider than half the near is cut to half of it",
          s.nearCm == 600.0f && s.clearCm == 300.0f);
    s = Parse(true, "bolts effect 0x1A2B3C4D5E6F7788");
    Check("settings: bolts effect <hex>", s.effect == 0x1A2B3C4D5E6F7788ull);
    s = Parse(true, "bolts effect nothex");
    Check("settings: a bad effect leaves none", s.effect == 0);
    // Mushin.h's words do not reach the storm, and the storm's words do not reach Mushin.h.
    const char* both =
        "slow 0.2\nlightning 0.5\nlightning every 2\nwind 1\nstorm 0.4\nbolts every 2 4\n"
        "bolts near 10\nstrike dive\n";
    s = Parse(true, both);
    Check("settings: the storm's words beside Mushin's", s.on && s.dark == 0.4f &&
                                                          s.everyLeastMs == 2000 &&
                                                          s.everyMostMs == 4000 &&
                                                          s.nearCm == 1000.0f);
    const tsv::mushin::Settings m = tsv::mushin::Parse(true, both);
    Check("settings: Mushin's own words are untouched by the storm's",
          m.slow == 0.2f && m.lightning == 0.5f && m.lightningEvery == 2 && m.wind == 1.0f);
    const tsv::mushin::Settings plain = tsv::mushin::Parse(true, "storm off bolts every 1 3");
    const tsv::mushin::Settings none = tsv::mushin::Parse(true, "");
    Check("settings: the storm's words change nothing of Mushin's",
          plain.slow == none.slow && plain.lightning == none.lightning &&
              plain.lightningEvery == none.lightningEvery && plain.wind == none.wind &&
              plain.damage == none.damage && plain.timeMs == none.timeMs);
    Check("settings: Same", Same(Parse(true, both), Parse(true, both)) &&
                                !Same(Parse(true, "storm off"), Parse(false, "")));
}

void TestEnvelope() {
    const Settings s = Parse(false, "");
    Envelope e;
    Check("envelope: nothing before a begin", e.Weight(5000) == 0.0f && !e.On() && e.Over(5000));
    e.End(5000, s, false);
    Check("envelope: an end without a begin does nothing", !e.On());
    e.Begin(1000, s);
    Check("envelope: 0 as it begins", e.Weight(1000) == 0.0f && e.Rising() && e.On());
    Check("envelope: half way at half the rise", Near(e.Weight(1500), 0.5f));
    Check("envelope: full at the rise", e.Weight(2000) == 1.0f && e.Weight(60000) == 1.0f);
    Check("envelope: never over while it is on", !e.Over(60000));
    // Up smoothly: never a step of more than 1% in 5 ms.
    bool smooth = true;
    for (uint64_t t = 1000; t < 2000; t += 5) {
        smooth = smooth && std::fabs(e.Weight(t + 5) - e.Weight(t)) < 0.01f;
    }
    Check("envelope: the rise has no jump", smooth);
    e.End(10000, s, false);
    Check("envelope: the ease starts from full", e.Weight(10000) == 1.0f && !e.Rising());
    Check("envelope: half way at half the ease", Near(e.Weight(11250), 0.5f));
    Check("envelope: not over before the ease", !e.Over(12000));
    Check("envelope: 0 and over at the ease", e.Weight(12500) == 0.0f && e.Over(12500));
    Check("envelope: off after it is over", !e.On() && e.Weight(20000) == 0.0f);
    // A quick end (a cutscene, a menu, death).
    e.Begin(0, s);
    e.End(5000, s, true);
    Check("envelope: a quick end is over in 0.4 s", e.Weight(5200) > 0.0f && e.Over(5400));
    // An end in the middle of the rise eases from where it was.
    e.Begin(0, s);
    const float mid = e.Weight(500);
    e.End(500, s, false);
    Check("envelope: an end mid-rise starts from the weight there was",
          Near(e.Weight(500), mid) && e.Weight(510) < mid);
    // A begin in the middle of the ease rises from where it was.
    const float easing = e.Weight(1500);
    e.Begin(1500, s);
    Check("envelope: a begin mid-ease rises from the weight there was",
          Near(e.Weight(1500), easing) && e.Weight(1600) > easing && e.Rising());
    Check("envelope: and reaches full", e.Weight(2500) == 1.0f);
    e.End(3000, s, false);
    e.End(3100, s, true);
    Check("envelope: a second end does not restart the ease", Near(e.Weight(4250), 0.5f));
    // A zero rise is full at once.
    Settings zero = s;
    zero.riseMs = 0;
    zero.easeMs = 0;
    Envelope z;
    z.Begin(100, zero);
    Check("envelope: a zero rise is full at once", z.Weight(100) == 1.0f);
    z.End(200, zero, false);
    Check("envelope: a zero ease is over at once", z.Over(200));
}

void TestLook() {
    const float games[] = {0.067f, 8.0f, 1.0f, 0.0f, 100000.0f, -3.25f, 0.37f, 2500.0f, 1e-7f};
    // Weight 0 and no flash: the game's own value, bit for bit, for every parameter.
    bool exact = true;
    for (const Look& l : kLook) {
        for (float g : games) {
            const float out = Apply(l, g, 0.0f, 1.0f, 0.0f);
            exact = exact && std::memcmp(&out, &g, 4) == 0;
        }
    }
    Check("look: weight 0 is the game's own value, bit for bit", exact);
    const Look density = {kCloudDensity, "CLOUD_DENSITY", Op::AtLeast, 0.8f, 0.0f};
    Check("look: at least: the storm's cover", Near(Apply(density, 0.067f, 1.0f, 1.0f, 0.0f), 0.8f));
    Check("look: at least never lowers the game's", Apply(density, 0.9f, 1.0f, 1.0f, 0.0f) == 0.9f);
    Check("look: half way at weight 0.5",
          Near(Apply(density, 0.0f, 0.5f, 1.0f, 0.0f), 0.4f));
    Check("look: storm 0.5 is half as far", Near(Apply(density, 0.0f, 1.0f, 0.5f, 0.0f), 0.4f));
    const Look sky = {kSky, "SKY_BRIGHTNESS", Op::Times, 0.5f, 5.0f};
    Check("look: times", Near(Apply(sky, 1.0f, 1.0f, 1.0f, 0.0f), 0.5f));
    Check("look: a darker game sky stays darker",
          Apply(sky, 0.3f, 1.0f, 1.0f, 0.0f) <= 0.3f);
    const Look fog = {kVolfogScattering, "VOLFOG_SCATTERING", Op::Add, 2.0f, 0.0f};
    Check("look: add", Near(Apply(fog, -1.0f, 1.0f, 1.0f, 0.0f), 1.0f));
    Check("look: a flash brightens the flash's parameters",
          Near(Apply(sky, 1.0f, 1.0f, 1.0f, 1.0f), 3.0f));
    Check("look: a flash leaves the others", Apply(density, 0.067f, 1.0f, 1.0f, 1.0f) ==
                                                 Apply(density, 0.067f, 1.0f, 1.0f, 0.0f));
    const float bad = std::nanf("");
    Check("look: a value that is not one is left alone",
          std::isnan(Apply(density, bad, 1.0f, 1.0f, 1.0f)) &&
              Apply(density, 1e9f, 1.0f, 1.0f, 0.0f) == 1e9f);
    // The storm only darkens: every Times under 1 at full weight, for a positive game value.
    bool darker = true;
    for (const Look& l : kLook) {
        if (l.op == Op::Times && l.value < 1.0f) {
            darker = darker && Apply(l, 1.0f, 1.0f, 1.0f, 0.0f) < 1.0f;
        }
    }
    Check("look: the light's scales are all under 1", darker);
}

void TestParameters() {
    bool inSet = true, unique = true, named = true;
    for (int i = 0; i < kLookCount; ++i) {
        inSet = inSet && kLook[i].id >= 0 && kLook[i].id < tsv::steady::kCount;
        named = named && kLook[i].name && kLook[i].name[0];
        for (int j = i + 1; j < kLookCount; ++j) unique = unique && kLook[i].id != kLook[j].id;
    }
    Check("parameters: in the set's 353", inSet);
    Check("parameters: each once", unique);
    Check("parameters: each named (checked in the exe at the start)", named);
    Check("parameters: the found mask fits", kLookCount <= 32);
    // A set as the game's blend leaves it: the storm writes into it, and the next blend copies
    // the game's values again; at weight 0 the storm writes nothing, so the set is the game's.
    static uint8_t set[tsv::steady::kResultBytes];
    static uint8_t game[tsv::steady::kResultBytes];
    for (int id = 0; id < tsv::steady::kCount; ++id) {
        uint8_t* e = set + static_cast<size_t>(id) * tsv::steady::kEntry;
        const float v = 0.25f * static_cast<float>(id % 7);
        const int32_t type = tsv::steady::Float;
        std::memcpy(e, &v, 4);
        std::memcpy(e + tsv::steady::kIdAt, &id, 4);
        std::memcpy(e + tsv::steady::kTypeAt, &type, 4);
    }
    std::memcpy(game, set, sizeof(set));
    Check("parameters: the test set looks like one", tsv::steady::LooksLikeSet(set));
    auto write = [&](float weight, float flash) {
        for (const Look& l : kLook) {
            if (!tsv::steady::EntryIs(set, l.id, tsv::steady::Float)) continue;
            uint8_t* at = set + static_cast<size_t>(l.id) * tsv::steady::kEntry;
            float g = 0.0f;
            std::memcpy(&g, at, 4);
            const float out = Apply(l, g, weight, 1.0f, flash);
            std::memcpy(at, &out, 4);
        }
    };
    write(1.0f, 0.5f);
    Check("parameters: the storm changes the set", std::memcmp(set, game, sizeof(set)) != 0);
    std::memcpy(set, game, sizeof(set));  // the next blend
    write(0.0f, 0.0f);
    Check("parameters: after the storm, the set is the game's, byte for byte",
          std::memcmp(set, game, sizeof(set)) == 0);
}

void TestWeather() {
    // Asked once as the storm rises, taken away as it eases, never twice in a storm.
    Check("weather: asked as the storm rises", WeatherAsk(true, true, true, false, false) == Ask::Add);
    Check("weather: not asked again in the same storm",
          WeatherAsk(true, true, true, false, true) == Ask::None);
    Check("weather: nothing while it stands", WeatherAsk(true, true, true, true, true) == Ask::None);
    Check("weather: taken away as the storm eases",
          WeatherAsk(false, true, true, true, true) == Ask::Remove);
    Check("weather: taken away when storm rain off comes mid-storm",
          WeatherAsk(true, false, true, true, true) == Ask::Remove);
    Check("weather: not asked with storm rain off", WeatherAsk(true, false, true, false, false) ==
                                                        Ask::None);
    Check("weather: not asked when its code did not match",
          WeatherAsk(true, true, false, false, false) == Ask::None);
    Check("weather: taken away even when its code is unusable now",
          WeatherAsk(false, true, false, true, true) == Ask::Remove);
    Check("weather: nothing when none stands and the storm eases",
          WeatherAsk(false, true, true, false, true) == Ask::None);
    Check("weather: Thunder is the 8th kind, over the game's priorities",
          kThunder == 7 && kRequestPriority > 2 && kRequestMode == 2 && kRequestBlend == 1);
    // The constructor's store: mov [rip+disp], rbx at +0x7FD5A0 lands on the maker's pointer.
    int32_t disp = 0;
    std::memcpy(&disp, kWeatherMakerStoreBytes + 3, 4);
    Check("weather: the pointer's store points at +0x34D7A80",
          kWeatherMakerStore + sizeof(kWeatherMakerStoreBytes) + disp == kWeatherMaker);
}

void TestFlash() {
    bool inRange = true;
    float peak = 0.0f;
    uint64_t peakAt = 0;
    for (uint64_t t = 0; t < 1000; ++t) {
        const float f = Flash(t);
        inRange = inRange && f >= 0.0f && f <= 1.0f;
        if (f > peak) {
            peak = f;
            peakAt = t;
        }
    }
    Check("flash: always 0..1", inRange);
    Check("flash: its brightest is the second flash, full", Near(peak, 1.0f) && peakAt >= 200 &&
                                                                 peakAt < 260);
    Check("flash: lit at once", Flash(15) > 0.3f);
    Check("flash: a flicker between", Flash(100) < Flash(15));
    Check("flash: out after its time", Flash(kFlashMs) == 0.0f && Flash(5000) == 0.0f);
}

void TestStrikes() {
    const Settings s = Parse(false, "");
    Check("wait: the least at roll 0", NextWait(s, 0.0f) == 1000);
    Check("wait: the most at roll 1", NextWait(s, 1.0f) == 3000);
    Check("wait: a bad roll is the least", NextWait(s, std::nanf("")) == 1000);
    // No enemy: round Jin, between clear and near.
    bool ring = true;
    for (int i = 0; i < 200; ++i) {
        const float r = static_cast<float>(i) / 200.0f;
        const Strike at = PickStrike(nullptr, 0, s, r, r * 0.7f, 1.0f - r);
        const float d = Flat(at.dx, at.dy);
        ring = ring && at.foe == -1 && d >= s.clearCm - 0.5f && d <= s.nearCm + 0.5f;
    }
    Check("strike: no enemy: round Jin, between 4 and 15 m", ring);
    // Enemies: beside one of those within near, never on Jin.
    const Foe foes[] = {{600.0f, 0.0f, 20.0f}, {0.0f, -900.0f, -40.0f}, {4000.0f, 0.0f, 0.0f},
                        {50.0f, 30.0f, 0.0f}};
    bool beside = true, clear = true, farOut = true;
    Rolls rolls(12345);
    for (int i = 0; i < 2000; ++i) {
        const Strike at = PickStrike(foes, 4, s, rolls.Next(), rolls.Next(), rolls.Next());
        clear = clear && Flat(at.dx, at.dy) >= s.clearCm - 0.5f;
        farOut = farOut && at.foe != 2;  // 40 m away: not the action
        if (at.foe == 0 || at.foe == 1) {
            const float from = Flat(at.dx - foes[at.foe].dx, at.dy - foes[at.foe].dy);
            beside = beside && from >= kBesideLeast - 0.5f && from <= kBesideMost + 0.5f &&
                     at.dz == foes[at.foe].dz;
        }
    }
    Check("strike: beside the enemy it is called on (1.5 to 4.5 m)", beside);
    Check("strike: never within 4 m of Jin", clear);
    Check("strike: an enemy beyond 15 m is not the action", farOut);
    const Strike first = PickStrike(foes, 4, s, 0.0f, 0.0f, 0.0f);
    const Strike second = PickStrike(foes, 4, s, 0.5f, 0.0f, 0.0f);  // 3 within 15 m
    Check("strike: the roll picks the enemy", first.foe == 0 && second.foe == 1);
    // An enemy at Jin's feet (in the clinch): the strike is pushed out to clear.
    const Foe clinch[] = {{0.0f, 0.0f, 0.0f}};
    const Strike pushed = PickStrike(clinch, 1, s, 0.0f, 0.25f, 0.0f);
    Check("strike: an enemy in the clinch: pushed out to 4 m", pushed.foe == 0 &&
                                                                  Near(Flat(pushed.dx, pushed.dy),
                                                                       s.clearCm, 0.5f));
    const Foe bad[] = {{std::nanf(""), 0.0f, 0.0f}};
    const Strike skipped = PickStrike(bad, 1, s, 0.5f, 0.5f, 0.5f);
    Check("strike: an enemy with no place is not used", skipped.foe == -1 &&
                                                            Flat(skipped.dx, skipped.dy) >= s.clearCm);
    Check("rumble: 0.6 at 4 m, 0.2 at 15 m and beyond",
          Near(Rumble(400.0f, s), 0.6f) && Near(Rumble(1500.0f, s), 0.2f) &&
              Near(Rumble(9000.0f, s), 0.2f) && Rumble(800.0f, s) < 0.6f &&
              Rumble(800.0f, s) > Rumble(1200.0f, s));
    Rolls a(7), b(7);
    bool same = true, range = true;
    for (int i = 0; i < 1000; ++i) {
        const float x = a.Next();
        same = same && x == b.Next();
        range = range && x >= 0.0f && x < 1.0f;
    }
    Check("rolls: the same seed, the same rolls, all 0..1", same && range);
}

}  // namespace

int main() {
    TestSettings();
    TestEnvelope();
    TestLook();
    TestParameters();
    TestWeather();
    TestFlash();
    TestStrikes();
    std::printf("mushin_storm_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
