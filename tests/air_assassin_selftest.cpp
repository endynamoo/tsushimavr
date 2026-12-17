// Offline checks for the air assassination (src/game/AirAssassin.h).
//
//   build\bin\air_assassin_selftest.exe

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>

#include "game/AirAssassin.h"
#include "game/Tanto.h"

using namespace tsv;
using namespace tsv::airassassin;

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

Foe At(uint64_t id, float x, float y, float z = 0.0f) {
    Foe f;
    f.id = id;
    f.feet[0] = x;
    f.feet[1] = y;
    f.feet[2] = z;
    return f;
}

struct Run {
    bool asked = false, struck = false, followed = false;
    int asks = 0;
    float flat = 0.0f, over = 0.0f;
    const char* why = "";
    uint64_t foe = 0;
};

// A leap from `at` at `vel`, the tanto out (or not), 60 images a second, steered as OnAir does.
Run Leap(const Settings& s, float at0, float z0, const float vel0[3], const Foe* foes, int n, bool armed = true,
         float ground = 0.0f, bool yesAtAsk = false) {
    Flight flight;
    Run r;
    float at[3] = {at0, 0.0f, z0}, vel[3] = {vel0[0], vel0[1], vel0[2]};
    const float dt = 1.0f / 60.0f;
    uint64_t now = 1000;
    for (int i = 0; i < 400; ++i, now += 17) {
        const bool airborne = at[2] > ground || i == 0;
        Image in;
        in.now = now;
        in.dt = dt;
        in.airborne = airborne;
        in.armed = armed;
        for (int k = 0; k < 3; ++k) in.at[k] = at[k];
        const Decision d = flight.Update(s, in, foes, n);
        if (d.act == Act::None) r.why = d.why;
        if (d.act != Act::None) {
            r.followed = true;
            r.foe = foes[d.foe].id;
        }
        if (d.act == Act::Ask || d.act == Act::Strike) {
            if (flight.MayAsk()) {
                flight.NoteAsk(now);
                ++r.asks;
            }
            r.asked = true;
            if (d.act == Act::Strike || yesAtAsk) {
                r.struck = true;
                r.flat = d.flat;
                r.over = d.over;
                flight.Spend();
            }
        }
        if (!airborne) {
            if (i > 5 && now > 1000 + 17 * 20 && at[2] <= ground) {
                // Twenty images on the ground after it, and nothing more.
                static int down = 0;
                if (++down > 20) {
                    down = 0;
                    break;
                }
            }
            continue;
        }
        float out[2];
        if (d.act == Act::Follow && vel[2] < 0.0f && SteerVelocity(at, vel, foes[d.foe].feet, s.accel, dt, out)) {
            vel[0] = out[0];
            vel[1] = out[1];
        }
        for (int k = 0; k < 2; ++k) at[k] += vel[k] * dt;
        at[2] += vel[2] * dt - 0.5f * kGravity * dt * dt;
        vel[2] -= kGravity * dt;
        if (at[2] < ground) at[2] = ground;
    }
    return r;
}

void TestKeys() {
    // The game's name hash (+0x4E0870): h = h * 101 + c.
    const auto hash = [](const char* s) {
        uint64_t h = 0;
        for (; *s; ++s) h = h * 101 + static_cast<uint8_t>(*s);
        return h;
    };
    Check("dfa_light", hash("dfa_light") == kDfaLight);
    Check("dfa_heavy", hash("dfa_heavy") == kDfaHeavy);
    Check("the ground's are its sisters", hash("dfg_light") == stabanim::kStealthA && hash("dfg_heavy") == stabanim::kStealthB);
    uint64_t out[kMostKeys];
    Check("asked in order", KeysFor(Settings{}, out) == 2 && out[0] == kDfaLight && out[1] == kDfaHeavy);
}

void TestWords() {
    const tanto::Config none = tanto::Parse(true, "");
    Check("no word: on", none.air == Settings{} && none.air.on && none.air.stab && none.air.land && none.saddle);
    const tanto::Config c = tanto::Parse(true, "air pull 120 air land off air reach 80 air keys FB18AC3F2E06A654 "
                                               "air accel 300\nsaddle off damage 0.7");
    Check("the words", c.air.pull == 120.0f && !c.air.land && c.air.reach == 80.0f && c.air.accel == 300.0f && c.air.on);
    Check("the key", c.air.keys[0] == 0xFB18AC3F2E06A654ull && c.air.keys[1] == 0);
    Check("the words around it", !c.saddle && c.damage == 0.7f);
    Check("air off", !tanto::Parse(true, "air off").air.on);
    Check("out of range: as it is", tanto::Parse(true, "air reach 5 air pull x").air == Settings{});
    Check("a lone word does no harm", tanto::Parse(true, "air").air == Settings{});
}

void TestFall() {
    Check("time to fall", std::fabs(TimeToFall(300.0f, 0.0f, 0.0f) - std::sqrt(0.4f)) < 0.001f);
    Check("under it already", TimeToFall(0.0f, -100.0f, 10.0f) == 0.0f);
    const float at[3] = {0, 0, 300}, vel[3] = {500, 0, 0}, feet[3] = {500.0f * std::sqrt(0.4f), 100, 0};
    Check("the miss", std::fabs(MissOf(at, vel, feet) - 100.0f) < 0.5f);
    float out[2];
    Check("steered", SteerVelocity(at, vel, feet, 900.0f, 1.0f / 60.0f, out) && out[1] > 0.0f && out[1] <= 15.01f);
    Check("gently: no more than the accel", std::hypot(out[0] - vel[0], out[1] - vel[1]) <= 15.01f);
    Check("not with no time left", !SteerVelocity(feet, vel, feet, 900.0f, 1.0f / 60.0f, out));
}

void TestLeap() {
    const float ahead[3] = {600, 0, 700};
    // The leap off the horse (bout 369, 08:51:14: up 713 cm/s, forward about 1000).
    const Foe under[] = {At(1, 650.0f, 60.0f)};
    Run r = Leap(Settings{}, 0.0f, 80.0f, ahead, under, 1);
    Check("an enemy under the landing is struck", r.struck && r.foe == 1 && r.flat <= 100.0f);
    Check("asked before the contact, and never more than the most", r.asks >= 1 && r.asks <= kMostAsks);
    const Foe beside[] = {At(1, 650.0f, 180.0f)};
    Settings still;
    still.accel = 0.0f;
    Check("1.8 m beside, no pull: missed", !Leap(still, 0.0f, 80.0f, ahead, beside, 1).struck);
    Check("the pull brings the landing onto him", Leap(Settings{}, 0.0f, 80.0f, ahead, beside, 1).struck);
    const Foe far[] = {At(1, 650.0f, 500.0f)};
    r = Leap(Settings{}, 0.0f, 80.0f, ahead, far, 1);
    Check("5 m beside: left alone", !r.followed && !r.struck);
    Check("the tanto sheathed: nothing", !Leap(Settings{}, 0.0f, 80.0f, ahead, under, 1, false).followed);
    Settings off;
    off.on = false;
    Check("air off: nothing", !Leap(off, 0.0f, 80.0f, ahead, under, 1).followed);
    Foe boss[] = {At(1, 650.0f, 60.0f)};
    boss[0].boss = true;
    Check("never a boss", !Leap(Settings{}, 0.0f, 80.0f, ahead, boss, 1).followed);
    const Foe two[] = {At(1, 650.0f, 200.0f), At(2, 650.0f, 20.0f)};
    Check("the nearer of two", Leap(Settings{}, 0.0f, 80.0f, ahead, two, 2).foe == 2);
    // A fall from a roof, straight down beside him.
    const float down[3] = {0, 0, 0};
    const Foe below[] = {At(3, 90.0f, 0.0f)};
    Check("a drop from a roof", Leap(Settings{}, 0.0f, 500.0f, down, below, 1).struck);
    Check("a step off a ledge of 60 cm is no drop", !Leap(Settings{}, 0.0f, 60.0f, down, below, 1).struck);
    const Foe above[] = {At(4, 0.0f, 0.0f, 400.0f)};
    Check("an enemy overhead is not under the landing", !Leap(Settings{}, 0.0f, 300.0f, down, above, 1).followed);
    Check("the game's yes ends it", Leap(Settings{}, 0.0f, 80.0f, ahead, under, 1, true, 0.0f, true).asks == 1);
}

void TestFlight() {
    Flight f;
    Image in;
    in.armed = true;
    in.dt = 1.0f / 60.0f;
    const Foe foe[] = {At(1, 10.0f, 0.0f)};
    // On the ground beside him: never.
    for (int i = 0; i < 60; ++i) {
        in.now = 1000 + 17 * i;
        if (f.Update(Settings{}, in, foe, 1).act != Act::None) Check("on the ground: never", false);
    }
    // Hanging (a climb reads as off the ground): not falling, never.
    in.airborne = true;
    in.at[2] = 400.0f;
    bool hung = true;
    for (int i = 0; i < 60; ++i) {
        in.now += 17;
        in.at[2] -= 0.5f;  // 30 cm/s down
        hung = hung && f.Update(Settings{}, in, foe, 1).act == Act::None;
    }
    Check("a slow climb down is no fall", hung);
    Check("a stab in the air counts", f.StabCounts(Settings{}, 100.0f));
    Check("not from beside him", !f.StabCounts(Settings{}, 10.0f));
    f.Spend();
    Check("one kill a flight", !f.StabCounts(Settings{}, 100.0f));
    in.airborne = false;
    in.now += 17;
    f.Update(Settings{}, in, foe, 1);
    in.airborne = true;
    in.now += 17;
    f.Update(Settings{}, in, foe, 1);
    Check("the next flight is new", f.StabCounts(Settings{}, 100.0f));
}

void TestShared() {
    float feet[3], accel = 0.0f;
    Check("nothing asked: no pull", !Steering(5000, feet, &accel) && !LandsSafe(5000));
    Live().x = 1.0f;
    Live().y = 2.0f;
    Live().z = 3.0f;
    Live().accel = 900.0f;
    Live().steerAt = 5000;
    Check("the pull, while fresh", Steering(5050, feet, &accel) && feet[1] == 2.0f && accel == 900.0f && !Steering(5200, feet, &accel));
    Live().killAt = 5000;
    Check("a kill from the air lands safely for a while", LandsSafe(7000) && !LandsSafe(9000));
}

void TestSaddle() {
    using tanto::State;
    Check("on foot: never put back by it", !tanto::RidingPutsBack(true, 0, State::Held) && !tanto::RidingPutsBack(false, 0, State::Held));
    Check("in the saddle it stays in the hand", !tanto::RidingPutsBack(true, 1, State::Held) &&
                                                    !tanto::RidingPutsBack(true, 1, State::Sliding) &&
                                                    !tanto::RidingPutsBack(true, 1, State::Inserting));
    Check("one left on the ground comes back", tanto::RidingPutsBack(true, 1, State::Dropped));
    Check("an image that cannot be read puts nothing back", !tanto::RidingPutsBack(true, -1, State::Held));
    Check("saddle off: as before", tanto::RidingPutsBack(false, 1, State::Held) && tanto::RidingPutsBack(false, -1, State::Sliding));
    Check("let go in the saddle: back, not lost", !tanto::FallsWhenLetGo(true, 1) && tanto::FallsWhenLetGo(true, 0) && !tanto::FallsWhenLetGo(false, 0));
    // The draw in the saddle, end to end: taken, pulled free, held, let go: back by itself.
    tanto::Draw draw;
    tanto::Draw::Input in;
    in.dt = 1.0f / 60.0f;
    in.known = in.handValid = true;
    in.length = 26.0f;
    in.take = in.grip = true;
    in.drop = tanto::FallsWhenLetGo(true, 1);
    in.away = tanto::RidingPutsBack(true, 1, draw.state());
    Check("taken in the saddle", draw.Update(in).event == tanto::Event::Took);
    in.take = false;
    bool freed = false;
    for (int i = 0; i < 60; ++i) {
        in.hand[2] = -0.6f * static_cast<float>(i);
        in.away = tanto::RidingPutsBack(true, 1, draw.state());
        freed = draw.Update(in).event == tanto::Event::Freed || freed;
    }
    Check("out of its sheath and held", freed && draw.state() == State::Held);
    in.grip = false;
    draw.Update(in);
    Check("let go there: on its way back", draw.state() == State::Returning);
}

}  // namespace

int main() {
    TestKeys();
    TestWords();
    TestFall();
    TestLeap();
    TestFlight();
    TestShared();
    TestSaddle();
    std::printf("air assassin: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
