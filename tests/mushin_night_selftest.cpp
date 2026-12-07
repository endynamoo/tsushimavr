// Offline checks for Mushin's night (src/game/MushinNight.h): mushin.txt's "night" words (and
// that Mushin.h's and the storm's words do not touch them, nor they theirs), the hour's ramp
// (the clock's own at weight 0, the target at 1, the shorter way, never a turn mid-ramp, the
// clock moving on), the override's steps (taken only when the game's is off, given back as it
// was), "night dark"'s values (the game's own at weight 0) and the flashes' gain.
//
//   build\bin\mushin_night_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/Mushin.h"
#include "game/MushinNight.h"
#include "game/MushinStorm.h"
#include "game/SteadyRender.h"

using namespace tsv::mushinnight;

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

// The distance between two hours on the clock's face (0..12).
float Apart(float a, float b) {
    const float d = Wrap(a - b);
    return d > 12.0f ? 24.0f - d : d;
}

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file, the defaults: on, midnight, moonlit",
          s.on && s.hour == kHourDefault && s.look == Look::Moonlit);
    Check("settings: the storm's times", s.riseMs == 1000 && s.easeMs == 2500);
    s = Parse(true, "");
    Check("settings: an empty mushin.txt is the defaults", s.on && s.hour == 0.0f);
    s = Parse(true, "night off");
    Check("settings: night off", !s.on);
    s = Parse(true, "night off\nnight on");
    Check("settings: the last word wins (night on)", s.on);
    s = Parse(true, "night dark");
    Check("settings: night dark", s.on && s.look == Look::Dark);
    s = Parse(true, "night dark night moonlit");
    Check("settings: night moonlit", s.look == Look::Moonlit);
    s = Parse(true, "night hour 22.5");
    Check("settings: night hour 22.5", s.hour == 22.5f);
    s = Parse(true, "night hour 24");
    Check("settings: night hour 24 is 0", s.hour == 0.0f);
    s = Parse(true, "night hour 25");
    Check("settings: an hour over 24 leaves the default", s.hour == kHourDefault);
    s = Parse(true, "night hour -3");
    Check("settings: a negative hour leaves the default", s.hour == kHourDefault);
    s = Parse(true, "night hour soon");
    Check("settings: a word for an hour leaves the default", s.hour == kHourDefault);
    s = Parse(true, "night rise 2 night ease 3.5");
    Check("settings: night rise and ease", s.riseMs == 2000 && s.easeMs == 3500);
    s = Parse(true, "night ease 60");
    Check("settings: an ease over 10 s leaves the default", s.easeMs == kEaseDefaultMs);
    s = Parse(true, "storm off bolts off night hour 2 storm 0.5");
    Check("settings: the storm's words leave the night alone", s.on && s.hour == 2.0f);
    const tsv::mushinstorm::Settings storm =
        tsv::mushinstorm::Parse(true, "night off night hour 2 night dark storm 0.5");
    Check("settings: the night's words leave the storm alone",
          storm.on && storm.dark == 0.5f && storm.bolts && storm.riseMs == 1000);
    const tsv::mushin::Settings plain = tsv::mushin::Parse(true, "slow 0.3");
    const tsv::mushin::Settings with =
        tsv::mushin::Parse(true, "slow 0.3 night hour 2 night dark night rise 1 night off");
    Check("settings: Mushin's own words are not touched by the night's",
          plain.slow == with.slow && plain.timeMs == with.timeMs &&
              plain.cooldownMs == with.cooldownMs && plain.damage == with.damage);
    Check("settings: the same", Same(Parse(true, "night dark"), Parse(true, "night dark")) &&
                                    !Same(Parse(true, "night dark"), Parse(true, "")));
}

void TestHour() {
    float h = -1.0f;
    Check("clock: a fraction is an hour", ClockHour(0.5f, &h) && Near(h, 12.0f));
    Check("clock: 1.0 is midnight", ClockHour(1.0f, &h) && Near(h, 0.0f));
    Check("clock: a value the game could not have is refused",
          !ClockHour(2.0f, &h) && !ClockHour(-0.5f, &h) && !ClockHour(NAN, &h));
    Check("wrap: into 0..24", Near(Wrap(25.0f), 1.0f) && Near(Wrap(-1.0f), 23.0f) &&
                                  Wrap(24.0f) == 0.0f && Wrap(NAN) == 0.0f);
    Check("way: 14:00 to midnight goes forward (10 h)", Way(14.0f, 0.0f) == 1);
    Check("way: 08:00 to midnight goes back (8 h)", Way(8.0f, 0.0f) == -1);
    Check("way: noon to midnight, a tie, goes forward", Way(12.0f, 0.0f) == 1);
    Check("span: 14:00 to midnight forward is 10 h", Near(Span(14.0f, 0.0f, 1), 10.0f));
    Check("span: 08:00 to midnight back is -8 h", Near(Span(8.0f, 0.0f, -1), -8.0f));
    Check("night hour: weight 0 is the clock's own, bit for bit",
          NightHour(14.25f, 0.0f, 0.0f, 1) == 14.25f && NightHour(7.5f, 22.0f, 0.0f, -1) == 7.5f);
    Check("night hour: weight 1 is the target", Near(NightHour(14.0f, 0.0f, 1.0f, 1), 0.0f) &&
                                                    Near(NightHour(8.0f, 0.0f, 1.0f, -1), 0.0f) &&
                                                    Near(NightHour(9.0f, 23.0f, 1.0f, -1), 23.0f));
    Check("night hour: halfway forward from 14:00 to midnight is 19:00",
          Near(NightHour(14.0f, 0.0f, 0.5f, 1), 19.0f));
    Check("night hour: halfway back from 08:00 to midnight is 04:00",
          Near(NightHour(8.0f, 0.0f, 0.5f, -1), 4.0f));
    // The ramp never jumps: small steps of the weight, small steps of the sun.
    for (float clock : {0.0f, 5.0f, 11.99f, 12.0f, 12.01f, 18.0f, 23.9f}) {
        for (float target : {0.0f, 2.0f, 21.0f, 23.5f}) {
            const int way = Way(clock, target);
            bool smooth = true;
            float last = NightHour(clock, target, 0.0f, way);
            for (int i = 1; i <= 200; ++i) {
                const float now = NightHour(clock, target, i / 200.0f, way);
                smooth = smooth && Apart(now, last) <= 12.0f / 200.0f + 1e-3f;
                last = now;
            }
            Check("night hour: no jump over the ramp", smooth && Near(Apart(last, target), 0.0f));
        }
    }
    // The clock moves on during the focus (slowly), past the target too: the way stays.
    {
        const float target = 0.0f;
        const int way = Way(11.9f, target);  // back 11.9 h is shorter than forward 12.1 h
        Check("way: 11:54 to midnight goes back", way == -1);
        bool smooth = true;
        float last = NightHour(11.9f, target, 0.5f, way);
        for (int i = 1; i <= 400; ++i) {
            const float clock = 11.9f + i * 0.001f;  // past noon: forward would now be shorter
            const float now = NightHour(clock, target, 0.5f, way);
            smooth = smooth && Apart(now, last) < 0.01f;
            last = now;
        }
        Check("night hour: the clock passing noon does not turn the sun round", smooth);
    }
    {
        // Already night: the clock at 23:59 going on past the 00:00 target.
        const int way = Way(23.98f, 0.0f);
        bool smooth = true;
        float last = NightHour(23.98f, 0.0f, 1.0f, way);
        for (int i = 1; i <= 100; ++i) {
            const float clock = Wrap(23.98f + i * 0.001f);
            const float now = NightHour(clock, 0.0f, 1.0f, way);
            smooth = smooth && Apart(now, last) < 0.01f;
            last = now;
        }
        Check("night hour: the clock passing the target stays at the target", smooth &&
                                                                       Near(Apart(last, 0.0f), 0.0f));
    }
}

void TestOverride() {
    Check("step: no night, nothing", Next(0.0f, false, 0, true) == Step::None);
    Check("step: the night begins, the game's off: taken", Next(0.1f, false, 0, true) == Step::Take);
    Check("step: the game's own override on: refused", Next(0.1f, false, 1, true) == Step::Refuse);
    Check("step: not found at the start: nothing", Next(1.0f, false, 0, false) == Step::None);
    Check("step: held: written", Next(0.5f, true, 1, true) == Step::Write);
    Check("step: held, the bytes gone: still written, then given back",
          Next(0.5f, true, 1, false) == Step::Write && Next(0.0f, true, 1, false) == Step::Release);
    Check("step: the ease over: given back", Next(0.0f, true, 1, true) == Step::Release);
    // A whole night on a model of the game's state: the byte and the hour are what they were.
    struct State {
        uint8_t byte = 0;
        float hour = 0.0f;
        float clock = 0.0f;  // a fraction of the day
    } game;
    game.hour = 7.25f;  // whatever the game left there
    game.clock = 14.5f / 24.0f;
    const State before = game;
    bool held = false;
    Kept kept;
    int way = 1;
    const float target = 0.0f;
    bool sunNeverJumps = true;
    bool wasNight = false;
    float lastSun = 14.5f;
    auto sun = [&]() { return game.byte ? game.hour : Wrap(game.clock * 24.0f); };
    tsv::mushinstorm::Envelope env;
    tsv::mushinstorm::Settings times;
    env.Begin(1000, times);
    for (uint64_t t = 1000; t <= 1000 + 8000; t += 16) {
        if (t >= 1000 + 3000 && env.Rising()) env.End(t, times, false);
        env.Over(t);
        const float w = env.Weight(t);
        float clockHour = 0.0f;
        ClockHour(game.clock, &clockHour);
        switch (Next(w, held, game.byte, true)) {
            case Step::Take:
                kept = {game.byte, game.hour};
                way = Way(clockHour, target);
                game.hour = NightHour(clockHour, target, w, way);
                game.byte = 1;
                held = true;
                break;
            case Step::Write: game.hour = NightHour(clockHour, target, w, way); break;
            case Step::Release:
                game.byte = kept.byte;
                game.hour = kept.hour;
                held = false;
                break;
            default: break;
        }
        const float now = sun();
        sunNeverJumps = sunNeverJumps && Apart(now, lastSun) < 0.6f;
        wasNight = wasNight || (game.byte && Apart(now, target) < 0.01f);
        lastSun = now;
        game.clock += 0.00001f;  // the world's clock goes on, untouched
    }
    Check("night: the sun went down to midnight", wasNight);
    Check("night: the sun went down and came back without a jump", sunNeverJumps);
    Check("night: the game's byte and hour are put back exactly",
          !held && game.byte == before.byte &&
              std::memcmp(&game.hour, &before.hour, sizeof(float)) == 0);
    Check("night: the clock was never written (it only went on)", game.clock > before.clock);
    Check("night: the sun is the clock's own again", Near(sun(), Wrap(game.clock * 24.0f)));
}

void TestDark() {
    bool exact = true;
    for (const Value& v : kDark) {
        for (float game : {0.0f, 1.0f, 5.0f, -3.0f, 100000.0f, 1.0e-7f}) {
            const float out = ApplyDark(v, game, 0.0f);
            exact = exact && std::memcmp(&out, &game, sizeof(float)) == 0;
        }
    }
    Check("dark: weight 0 is the game's own, bit for bit", exact);
    Check("dark: EXPOSURE_MAX 2 stops lower at full night",
          Near(ApplyDark(kDark[0], 5.0f, 1.0f), 3.0f) && Near(ApplyDark(kDark[0], 5.0f, 0.5f), 4.0f));
    Check("dark: moonlight dimmer", Near(ApplyDark(kDark[1], 1.0f, 1.0f), 0.35f));
    Check("dark: a value the game could not have is left",
          std::isnan(ApplyDark(kDark[1], NAN, 1.0f)) && ApplyDark(kDark[1], 1.0e9f, 1.0f) == 1.0e9f);
    Check("dark: the numbers are the set's",
          kExposureMax < tsv::steady::kCount && kMoonBrightness < tsv::steady::kCount &&
              std::strcmp(kDark[0].name, "EXPOSURE_MAX") == 0 &&
              std::strcmp(kDark[1].name, "MOON_BRIGHTNESS") == 0);
}

void TestFlash() {
    Check("flash gain: 1 by day, 4 at full night", FlashGain(0.0f) == 1.0f &&
                                                       Near(FlashGain(1.0f), kNightFlashGain) &&
                                                       Near(FlashGain(0.5f), 2.5f));
    const tsv::mushinstorm::Look& sky = tsv::mushinstorm::kLook[5];  // SKY_BRIGHTNESS
    const float day = tsv::mushinstorm::Apply(sky, 1.0f, 1.0f, 1.0f, 1.0f);
    const float night = tsv::mushinstorm::Apply(sky, 1.0f, 1.0f, 1.0f, 1.0f, FlashGain(1.0f));
    Check("flash gain: a strike brighter against the night", night > day * 3.0f);
    Check("flash gain: no flash, no change",
          tsv::mushinstorm::Apply(sky, 1.0f, 1.0f, 1.0f, 0.0f, FlashGain(1.0f)) ==
              tsv::mushinstorm::Apply(sky, 1.0f, 1.0f, 1.0f, 0.0f));
}

void TestAddresses() {
    Check("rip: the setter's store names the byte",
          RipTarget(kSetOverride, kSetOverrideLength, 0xB172DA) == kState + kOverrideAt);
    Check("rip: the hour's store names the hour",
          RipTarget(kSetHour, kSetHourLength, 0xB1A14C) == kState + kHourAt);
    Check("rip: the sun's update is given the state",
          RipTarget(kSunUpdateCall, kSunUpdateCallLength, 0xFE8B20) == kState);
    Check("rip: GetHourOfDay reads the clock",
          RipTarget(kGetHour, kGetHourLength, 0xB21EA8) == kState + kClockAt);
    Check("bytes: the sun's read is cmp byte [rsi], 0 then the clock and the hour at +4",
          kSunReadBytes[0] == 0x80 && kSunReadBytes[1] == 0x3E && kSunReadBytes[7] == 0xE0 &&
              kSunReadBytes[17] == 0x04);
}

}  // namespace

int main() {
    TestSettings();
    TestHour();
    TestOverride();
    TestDark();
    TestFlash();
    TestAddresses();
    std::printf("mushin_night_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
