// Offline checks for Mushin's wind (src/game/MushinWind.h): mushin_wind.txt's words, the gust's
// time (up, held, eased back, over), the wind it makes from the game's (its way along the gaze,
// its speed and gusts, never calmer), the breath's place, and the game's entries and spawn it
// relies on (with SteadyRender.h's set).
//
//   build\bin\mushin_wind_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/MushinWind.h"
#include "game/SteadyRender.h"

using namespace tsv::mushinwind;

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

float Way(const Wind& w) { return std::atan2(w.dir[1], w.dir[0]); }
float Length(const Wind& w) { return std::sqrt(w.dir[0] * w.dir[0] + w.dir[1] * w.dir[1]); }

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file is on, the defaults", s.on && s.speed == kSpeedDefault &&
                                                       s.least == kLeastDefault &&
                                                       s.gust == kGustDefault && s.breath == 0);
    Check("settings: the default times", s.riseMs == kRiseDefaultMs && s.holdMs == kHoldDefaultMs &&
                                             s.easeMs == kEaseDefaultMs);
    s = Parse(true, "");
    Check("settings: an empty file is on too", s.on);
    s = Parse(true, "off");
    Check("settings: off", !s.on);
    s = Parse(true, "speed 6\nleast 10, gust 3\r\nrise 0.25 hold 2 ease 1.5");
    Check("settings: speed", Near(s.speed, 6.0f));
    Check("settings: least", Near(s.least, 10.0f));
    Check("settings: gust", Near(s.gust, 3.0f));
    Check("settings: rise in ms", s.riseMs == 250);
    Check("settings: hold in ms", s.holdMs == 2000);
    Check("settings: ease in ms", s.easeMs == 1500);
    Check("settings: still on", s.on);
    s = Parse(true, "speed 0.5 gust 50 least 500 hold 31 rise -1");
    Check("settings: out of range keeps the defaults",
          s.speed == kSpeedDefault && s.gust == kGustDefault && s.least == kLeastDefault &&
              s.holdMs == kHoldDefaultMs && s.riseMs == kRiseDefaultMs);
    s = Parse(true, "breath 0x00ABCDEF12345678");
    Check("settings: breath hex with 0x", s.breath == 0x00ABCDEF12345678ull);
    s = Parse(true, "breath 1F");
    Check("settings: breath hex", s.breath == 0x1F);
    s = Parse(true, "breath FFFFFFFFFFFFFFFF");
    Check("settings: breath -1 (the game's none) is none", s.breath == 0);
    s = Parse(true, "breath nope");
    Check("settings: breath not hex is none", s.breath == 0);
    s = Parse(true, "mouth 20 5");
    Check("settings: mouth", Near(s.mouthForward, 20.0f) && Near(s.mouthDown, 5.0f));
    s = Parse(true, "mouth 90 5 speed 5");
    Check("settings: mouth out of range kept, the next word read",
          Near(s.mouthForward, kMouthForwardDefault) && Near(s.speed, 5.0f));
    s = Parse(true, "speed");
    Check("settings: a word without its number", s.speed == kSpeedDefault && s.on);
}

void TestEnvelope() {
    const Settings s = Parse(true, "rise 0.5 hold 4 ease 3");
    Check("envelope: 0 at the start", Envelope(0, s) == 0.0f);
    Check("envelope: half way up is half", Near(Envelope(250, s), 0.5f));
    Check("envelope: rising", Envelope(100, s) < Envelope(200, s) && Envelope(200, s) < Envelope(400, s));
    Check("envelope: full at the end of the rise", Envelope(500, s) == 1.0f);
    Check("envelope: full while held", Envelope(2000, s) == 1.0f && Envelope(4499, s) == 1.0f);
    Check("envelope: easing back", Envelope(4600, s) < 1.0f && Envelope(4600, s) > 0.9f);
    Check("envelope: half way back is half", Near(Envelope(4500 + 1500, s), 0.5f));
    Check("envelope: falling", Envelope(5000, s) > Envelope(6000, s) && Envelope(6000, s) > Envelope(7000, s));
    Check("envelope: 0 at the end", Envelope(7500, s) == 0.0f && Envelope(100000, s) == 0.0f);
    Check("envelope: the length", LengthMs(s) == 7500);
    Check("envelope: not over before the end", !Over(7499, s));
    Check("envelope: over at the end", Over(7500, s));
    // Continuous: no step bigger than a frame's worth anywhere (a jump would snap the trees).
    float last = Envelope(0, s);
    float biggest = 0.0f;
    for (uint64_t ms = 1; ms <= 8000; ++ms) {
        const float e = Envelope(ms, s);
        biggest = std::fmax(biggest, std::fabs(e - last));
        Check("envelope: between 0 and 1", e >= 0.0f && e <= 1.0f);
        last = e;
    }
    Check("envelope: continuous", biggest < 0.01f);
    // Smooth at the edges: the slope is about 0 as it starts and as it ends.
    Check("envelope: soft start", Envelope(10, s) < 0.002f);
    Check("envelope: soft end", Envelope(7490, s) < 0.0001f);
    // No rise or no ease: straight to full, or straight back.
    const Settings sharp = Parse(true, "rise 0 hold 1 ease 0");
    Check("envelope: no rise is full at once", Envelope(0, sharp) == 1.0f);
    Check("envelope: no ease ends at once", Envelope(1000, sharp) == 0.0f && Over(1000, sharp));
    const Settings none = Parse(true, "rise 0 hold 0 ease 0");
    Check("envelope: all 0 is over at once", Over(0, none) && Envelope(0, none) == 0.0f);
}

void TestAngles() {
    Check("angle: half way", Near(LerpAngle(0.0f, 1.0f, 0.5f), 0.5f));
    Check("angle: none of the way", Near(LerpAngle(0.3f, 2.0f, 0.0f), 0.3f));
    // From 170 to -170 degrees goes through 180, not through 0.
    const float a = 170.0f * kPi / 180.0f, b = -170.0f * kPi / 180.0f;
    const float mid = LerpAngle(a, b, 0.5f);
    Check("angle: the short way round", Near(std::cos(mid), -1.0f));
    const float back = LerpAngle(b, a, 0.5f);
    Check("angle: the short way round, back", Near(std::cos(back), -1.0f));
    Check("angle: all the way", Near(std::cos(LerpAngle(a, b, 1.0f)), std::cos(b)) &&
                                    Near(std::sin(LerpAngle(a, b, 1.0f)), std::sin(b)));
}

void TestPush() {
    const Settings s;  // speed x4, at least 6, gusts x2
    Wind game;
    game.dir[0] = 0.0f;  // the game's wind blows north (+y), length 2
    game.dir[1] = 2.0f;
    game.dir[2] = 0.25f;
    game.speed = 3.0f;
    game.gust = 1.5f;
    const float east = 0.0f;
    Wind w = Push(game, east, 0.0f, 1.0f, s);
    Check("push: weight 0 is the game's wind", std::memcmp(&w, &game, sizeof(w)) == 0);
    w = Push(game, east, 1.0f, 0.0f, s);
    Check("push: strength 0 is the game's wind", std::memcmp(&w, &game, sizeof(w)) == 0);
    w = Push(game, east, 1.0f, 1.0f, s);
    Check("push: full turns it to the gaze", Near(Way(w), east));
    Check("push: the length is the game's", Near(Length(w), 2.0f));
    Check("push: z is left alone", w.dir[2] == 0.25f);
    Check("push: full speed is 4 times", Near(w.speed, 12.0f));
    Check("push: full gusts are 2 times", Near(w.gust, 3.0f));
    w = Push(game, east, 0.5f, 1.0f, s);
    Check("push: half way turns half (45 degrees)", Near(Way(w), kPi / 4.0f));
    Check("push: half way speed", Near(w.speed, 7.5f));
    Check("push: half way gusts", Near(w.gust, 2.25f));
    w = Push(game, east, 1.0f, 0.5f, s);
    Check("push: strength scales like the weight", Near(w.speed, 7.5f) && Near(Way(w), kPi / 4.0f));
    w = Push(game, east, 2.0f, 1.0f, s);
    Check("push: more than full is full", Near(w.speed, 12.0f));
    // A calm game: at least `least`.
    Wind calm = game;
    calm.speed = 0.5f;
    w = Push(calm, east, 1.0f, 1.0f, s);
    Check("push: at least the least speed", Near(w.speed, kLeastDefault));
    // A storm stronger than the gust is never calmed.
    Wind storm = game;
    storm.speed = 50.0f;
    const Settings low = Parse(true, "speed 1 least 0");
    w = Push(storm, east, 1.0f, 1.0f, low);
    Check("push: never calmer than the game's", w.speed >= storm.speed);
    // No way of its own: the gaze at once, length 1.
    Wind still = game;
    still.dir[0] = still.dir[1] = 0.0f;
    w = Push(still, 1.0f, 0.1f, 1.0f, s);
    Check("push: no way of its own takes the gaze", Near(Way(w), 1.0f) && Near(Length(w), 1.0f));
    // A gaze that is not a number changes nothing.
    w = Push(game, std::nanf(""), 1.0f, 1.0f, s);
    Check("push: a bad gaze changes nothing", std::memcmp(&w, &game, sizeof(w)) == 0);
    // Over a whole gust the wind ends exactly where the game's is.
    const Wind end = Push(game, east, Envelope(LengthMs(s), s), 1.0f, s);
    Check("push: back to the game's at the end", std::memcmp(&end, &game, sizeof(end)) == 0);
}

void TestSane() {
    Wind w;
    w.speed = 1.0f;
    w.gust = 1.0f;
    Check("sane: a usual wind", Sane(w));
    w.speed = std::nanf("");
    Check("sane: not a number", !Sane(w));
    w.speed = -1.0f;
    Check("sane: a negative speed", !Sane(w));
    w.speed = 1.0f;
    w.dir[1] = INFINITY;
    Check("sane: an endless way", !Sane(w));
}

void TestMouth() {
    const Settings s = Parse(true, "mouth 12 9");
    const float eye[3] = {100.0f, 200.0f, 170.0f};
    float at[3] = {};
    Mouth(eye, kPi / 2.0f, s, at);  // looking north
    Check("mouth: in front along the gaze", Near(at[0], 100.0f) && Near(at[1], 212.0f));
    Check("mouth: below the eyes", Near(at[2], 161.0f));
    Mouth(eye, 0.0f, s, at);  // east
    Check("mouth: east", Near(at[0], 112.0f) && Near(at[1], 200.0f));
}

void TestGameSide() {
    using namespace tsv;
    // The wind's entries are in the blended set's 353, and their types are what is written.
    Check("game: the entries are in the set", kWindDirection < steady::kCount &&
                                                  kWindSpeed < steady::kCount &&
                                                  kGustAmplitude < steady::kCount);
    Check("game: the set's place", kEnvSet == 0x33A85B0 + steady::kResult);
    // A set laid out as the game's: the checks pass for the wind's three, and fail for another type.
    static uint8_t set[steady::kResultBytes] = {};
    for (int id = 0; id < steady::kCount; ++id) {
        const int32_t type = id == kWindDirection ? steady::Vector : steady::Float;
        std::memcpy(set + id * steady::kEntry + steady::kIdAt, &id, 4);
        std::memcpy(set + id * steady::kEntry + steady::kTypeAt, &type, 4);
    }
    Check("game: the set looks like one", steady::LooksLikeSet(set));
    Check("game: WIND_DIRECTION is a Vector", steady::EntryIs(set, kWindDirection, steady::Vector));
    Check("game: WIND_SPEED is a Float", steady::EntryIs(set, kWindSpeed, steady::Float));
    Check("game: GUST_AMPLITUDE is a Float", steady::EntryIs(set, kGustAmplitude, steady::Float));
    Check("game: a wrong type is refused", !steady::EntryIs(set, kWindSpeed, steady::Vector));
    // The spawn's first bytes: mov [rsp+8], rbx; push rdi; sub rsp, 0x50.
    Check("game: the spawn's prologue", kTriggerAtBytes[0] == 0x48 && kTriggerAtBytes[5] == 0x57 &&
                                            kTriggerAtBytes[9] == 0x50);
}

}  // namespace

int main() {
    TestSettings();
    TestEnvelope();
    TestAngles();
    TestPush();
    TestSane();
    TestMouth();
    TestGameSide();
    std::printf("mushin_wind_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
