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
    Settings s;  // speed x4, at least 6, gusts x2 (the defaults until 2026-12-07)
    s.speed = 4.0f;
    s.gust = 2.0f;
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

// The owner (bout 207): "more magic, maybe spin leaves and the environment around us like a
// tornado"; and a toggled Mushin holds the gust while it is on.
void TestSwirlAndRing() {
    Settings s = Parse(false, "");
    Check("swirl: on by default, a turn in 1.5 s", s.swirlMs == kSwirlDefaultMs && s.swirlMs == 1500);
    Check("swirl: the hold waits for the focus by default", s.holdWhileOn);
    Check("leaves: none by default", s.leafCount == 0 && Near(s.radius, 300.0f) &&
                                         Near(s.ringDown, 100.0f) &&
                                         s.leavesEveryMs == kLeavesEveryDefaultMs);
    s = Parse(true, "swirl 2 hold fixed radius 5 ring 0.5 leaves 1A2B leaves 0x3C4D leaves every 0.3");
    Check("swirl: seconds a turn", s.swirlMs == 2000);
    Check("swirl: hold fixed", !s.holdWhileOn);
    Check("leaves: radius in m", Near(s.radius, 500.0f));
    Check("leaves: ring height in m", Near(s.ringDown, 50.0f));
    Check("leaves: two IDs", s.leafCount == 2 && s.leaves[0] == 0x1A2B && s.leaves[1] == 0x3C4D);
    Check("leaves: every", s.leavesEveryMs == 300);
    s = Parse(true, "swirl 0");
    Check("swirl: 0 is none", s.swirlMs == 0);
    s = Parse(true, "swirl off speed 5");
    Check("swirl: off is none, the next word read", s.swirlMs == 0 && Near(s.speed, 5.0f));
    s = Parse(true, "swirl 0.1 radius 100 ring 9 leaves every 0.001");
    Check("swirl: out of range keeps the defaults",
          s.swirlMs == kSwirlDefaultMs && Near(s.radius, kRadiusDefault) &&
              Near(s.ringDown, kRingDownDefault) && s.leavesEveryMs == kLeavesEveryDefaultMs);
    s = Parse(true, "leaves 1 leaves 2 leaves 3 leaves 4 leaves 5 leaves 0 leaves FFFFFFFFFFFFFFFF");
    Check("leaves: at most four, never 0 or -1", s.leafCount == kMostLeaves && s.leaves[3] == 4);
    Check("settings: the same", Same(Parse(true, "swirl 2"), Parse(true, "swirl 2")));
    Check("settings: not the same", !Same(Parse(true, "swirl 2"), Parse(true, "swirl 3")) &&
                                        !Same(Parse(true, "leaves 1"), Parse(true, "leaves 2")));

    // The swirl turns at a steady rate, a whole turn in `swirl`.
    s = Parse(true, "swirl 1.5");
    Check("swirl: 0 at the start", SwirlAngle(0, s) == 0.0f);
    Check("swirl: a quarter turn", Near(SwirlAngle(375, s), kPi / 2.0f));
    Check("swirl: half a turn", Near(SwirlAngle(750, s), kPi));
    Check("swirl: a whole turn is back", Near(SwirlAngle(1500, s), 0.0f));
    Check("swirl: steady", Near(SwirlAngle(1875, s), kPi / 2.0f));
    float biggest = 0.0f;
    for (uint64_t ms = 1; ms < 1500; ++ms) {
        biggest = std::fmax(biggest, SwirlAngle(ms, s) - SwirlAngle(ms - 1, s));
    }
    Check("swirl: no jump within a turn", biggest < 0.01f);
    Check("swirl: none is 0", SwirlAngle(700, Parse(true, "swirl 0")) == 0.0f);
    // The swirl at full weight blows the world's wind exactly round.
    Wind game;
    game.dir[0] = 1.0f;
    game.speed = 1.0f;
    game.gust = 1.0f;
    const Wind quarter = Push(game, 0.0f + SwirlAngle(375, s), 1.0f, 1.0f, s);
    Check("swirl: the wind a quarter round", Near(Way(quarter), kPi / 2.0f));

    // The hold lasts while the focus is on, then eases as usual.
    s = Parse(true, "rise 0.5 hold 4 ease 3");
    Check("hold: no focus is the fixed hold", HoldMs(s, 0) == 4000 && LengthMs(s) == 7500);
    Check("hold: a short focus keeps the fixed hold", HoldMs(s, 3000) == 4000);
    Check("hold: a long focus holds on", HoldMs(s, 20500) == 20000);
    Check("hold: full while the focus is on", Envelope(20000, s, 20500) == 1.0f);
    Check("hold: then it eases", Envelope(22000, s, 20500) < 1.0f && Envelope(22000, s, 20500) > 0.0f);
    Check("hold: over 3 s after the focus", !Over(23499, s, 20500) && Over(23500, s, 20500));
    Check("hold: fixed ignores the focus", HoldMs(Parse(true, "hold 4 hold fixed"), 20500) == 4000);
    // Toggled on and off: the hold follows where the focus was last seen, with no jump.
    float last = Envelope(0, s, 0);
    float jump = 0.0f;
    for (uint64_t ms = 1; ms <= 30000; ++ms) {
        const uint64_t focus = ms < 12000 ? ms : 12000;  // on until 12 s
        const float e = Envelope(ms, s, focus);
        jump = std::fmax(jump, std::fabs(e - last));
        last = e;
    }
    Check("hold: continuous with a toggled focus", jump < 0.01f);
    Check("hold: over after the toggled focus", Over(30000, s, 12000));

    // The ring: three points round the eyes, the radius away, below the eyes, a third apart.
    s = Parse(true, "radius 3 ring 1");
    const float eye[3] = {1000.0f, 2000.0f, 170.0f};
    float a[3], b[3], c[3];
    RingPoint(eye, 0.0f, 0, s, a);
    RingPoint(eye, 0.0f, 1, s, b);
    RingPoint(eye, 0.0f, 2, s, c);
    Check("ring: the first east of Jin", Near(a[0], 1300.0f) && Near(a[1], 2000.0f));
    Check("ring: below the eyes", Near(a[2], 70.0f) && Near(b[2], 70.0f));
    auto dist = [&](const float* p) {
        return std::sqrt((p[0] - eye[0]) * (p[0] - eye[0]) + (p[1] - eye[1]) * (p[1] - eye[1]));
    };
    Check("ring: all the radius away", Near(dist(a), 300.0f, 0.01f) && Near(dist(b), 300.0f, 0.01f) &&
                                           Near(dist(c), 300.0f, 0.01f));
    Check("ring: a third of a turn apart",
          Near(std::atan2(b[1] - eye[1], b[0] - eye[0]), 2.0f * kPi / 3.0f, 1e-3f));
    float d[3];
    RingPoint(eye, kPi / 2.0f, 0, s, d);
    Check("ring: turns with the swirl", Near(d[0], 1000.0f, 0.01f) && Near(d[1], 2300.0f, 0.01f));
}

void TestWake() {
    // The blend: none standing or below the start, all at kTrailFullSpeed and up, rising between.
    Check("wake: standing, none", TrailBlend(0.0f, 1.0f) == 0.0f);
    Check("wake: a sway, none", TrailBlend(kTrailStartSpeed, 1.0f) == 0.0f);
    Check("wake: full at 400 cm/s", Near(TrailBlend(kTrailFullSpeed, 1.0f), 1.0f));
    Check("wake: full above", Near(TrailBlend(900.0f, 1.0f), 1.0f));
    const float mid = TrailBlend(0.5f * (kTrailStartSpeed + kTrailFullSpeed), 1.0f);
    Check("wake: half way, half", Near(mid, 0.5f));
    Check("wake: rises with speed", TrailBlend(150.0f, 1.0f) < TrailBlend(250.0f, 1.0f) &&
                                        TrailBlend(250.0f, 1.0f) < TrailBlend(350.0f, 1.0f));
    Check("wake: wind trail scales it", Near(TrailBlend(900.0f, 0.4f), 0.4f));
    Check("wake: wind trail 0, none", TrailBlend(900.0f, 0.0f) == 0.0f);
    Check("wake: not a number, none", TrailBlend(std::nanf(""), 1.0f) == 0.0f);

    // Behind the travel: running +x, the wind blows -x; +y, -y.
    float h = 0.0f;
    const float runX[2] = {500.0f, 0.0f};
    Check("wake: running +x trails -x", TrailHeading(runX, &h) && Near(std::fabs(h), kPi));
    const float runY[2] = {0.0f, 300.0f};
    Check("wake: running +y trails -y", TrailHeading(runY, &h) && Near(h, -0.5f * kPi));
    const float still[2] = {0.0f, 0.0f};
    Check("wake: standing, no heading", !TrailHeading(still, &h));

    // The way: blend 0 the gaze's, 1 behind him, between on the inner arc.
    Check("wake: blend 0 keeps the gaze", Near(BlendWay(0.3f, 2.0f, 0.0f), 0.3f));
    Check("wake: blend 1 trails", Near(BlendWay(0.3f, 2.0f, 1.0f), 2.0f));
    Check("wake: half of 0 and 90 deg is 45", Near(BlendWay(0.0f, 0.5f * kPi, 0.5f), 0.25f * kPi));
    // The swirl passing the far side of the trail: no flip (a small change in, a small change out).
    float most = 0.0f;
    float last = BlendWay(0.0f, kPi, 0.3f);
    for (int k = 1; k <= 720; ++k) {
        const float way = 2.0f * kPi * k / 720.0f;
        const float now = BlendWay(way, kPi, 0.3f);
        float d = std::fabs(now - last);
        if (d > kPi) d = 2.0f * kPi - d;
        if (d > most) most = d;
        last = now;
    }
    Check("wake: a swirl round the trail turns smoothly", most < 0.05f);
    Check("wake: exactly opposite, the larger share",
          Near(BlendWay(0.0f, kPi, 0.5f), kPi) && Near(BlendWay(0.0f, kPi, 0.49f), 0.0f, 0.05f));

    // Stronger with the wake: the rise over the game's speed grows, the game's wind is untouched.
    Settings s;
    Wind game;
    game.dir[0] = 1.0f;
    game.speed = 1.0f;
    game.gust = 1.0f;
    const Wind pushed = PushSwirl(game, 1.0f, 1.0f, 1.0f, s);
    Check("wake: blend 0, the push as it was",
          Near(Trailed(game, pushed, 0.0f).speed, pushed.speed));
    Check("wake: blend 1, the rise x1.5",
          Near(Trailed(game, pushed, 1.0f).speed - game.speed,
               (pushed.speed - game.speed) * (1.0f + kTrailBoost)));
    Check("wake: no push, no boost", Near(Trailed(game, game, 1.0f).speed, game.speed));
    // The way pushed: behind his travel at full blend, the swirl's at none.
    const float trailWay = BlendWay(0.7f, -2.0f, 1.0f);
    Check("wake: the wind blows behind him",
          Near(Way(PushSwirl(game, trailWay, 1.0f, 1.0f, s)), -2.0f));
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
    TestSwirlAndRing();
    TestWake();
    TestGameSide();
    std::printf("mushin_wind_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
