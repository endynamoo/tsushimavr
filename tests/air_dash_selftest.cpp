// Offline checks for the air dash (src/game/AirDash.h).
//
//   build\bin\air_dash_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/AirAssassin.h"
#include "game/AirDash.h"

using namespace tsv::airdash;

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

// The strike by itself: only there, `auto` s after arriving, and not once it struck.
void Auto() {
    for (const float wait : {0.12f, 0.0f, 4.0f}) {
        Settings s;
        s.autoStrike = wait;
        Dash d;
        d.Begin(7, 1000, 140.0f, s, true, 0.0f);
        Image in;
        in.airborne = in.trigger = in.armed = in.foe = true;
        in.feet[0] = 900.0f;
        in.now = 1010;
        d.Update(in);
        Check("auto: not on the way", !d.arrived() && !d.AutoDue(1010) && !d.AutoDue(1900));
        in.at[0] = 900.0f - 140.0f;
        in.at[2] = s.over;
        in.now = 1200;
        d.Update(in);
        Check("auto: there", d.arrived());
        if (wait >= 4.0f) {
            Check("auto: 4 is never", !d.AutoDue(1200) && !d.AutoDue(2900));
        } else {
            const uint64_t due = 1200 + static_cast<uint64_t>(wait * 1000.0f);
            Check("auto: due after its wait", d.AutoDue(due) && (wait == 0.0f || !d.AutoDue(due - 1)));
            d.Struck(due);
            Check("auto: not after a strike", !d.AutoDue(due + 10));
        }
    }
}

void Words() {
    tsv::airassassin::Settings s;
    const std::string words[] = {"air", "dash", "reach", "900", "air", "dash", "slow", "0.5", "air", "dash", "off",
                                 "air", "pull", "300", "air", "dash", "speed", "9999"};
    const int n = static_cast<int>(sizeof(words) / sizeof(words[0]));
    for (int i = 0; i < n; ++i) {
        if (words[i] == "air") i += tsv::airassassin::ParseWords(words, n, i, &s);
    }
    Check("words: reach", s.dash.reach == 900.0f);
    Check("words: slow", s.dash.slow == 0.5f);
    {
        tsv::airassassin::Settings a;
        const std::string own[] = {"air", "dash", "auto", "0.8"};
        tsv::airassassin::ParseWords(own, 4, 0, &a);
        Check("words: auto", a.dash.autoStrike == 0.8f && Settings{}.autoStrike == 0.0f);
    }
    Check("words: off", !s.dash.on && s.on);
    Check("words: the fall's own after the dash's", s.pull == 300.0f);
    Check("words: out of range is left", s.dash.speed == Settings{}.speed);
    tsv::airassassin::Settings t;
    Check("words: a change is seen", s != t);
}

void Who() {
    const Settings s;
    const float me[3] = {0.0f, 0.0f, 300.0f};
    // Looked at, 8 m; another nearer, 45 degrees off.
    Foe foes[] = {At(1, 300.0f, 300.0f), At(2, 800.0f, 60.0f), At(3, -100.0f, 0.0f)};
    Choice c = Pick(s, me, true, 0.0f, foes, 3);
    Check("pick: the one looked at before a nearer one", c.foe == 1 && c.gazed && c.inReach == 3);
    foes[1].blocked = true;
    c = Pick(s, me, true, 0.0f, foes, 3);
    Check("pick: behind a wall: the nearest ahead", c.foe == 0 && !c.gazed);
    c = Pick(s, me, true, 3.14159f, foes, 3);
    Check("pick: the gaze the other way", c.foe == 2 && c.gazed);
    c = Pick(s, me, false, 0.0f, foes, 3);
    Check("pick: no gaze known: the nearest", c.foe == 2 && !c.gazed);
    const Foe far[] = {At(1, 1300.0f, 0.0f), At(2, 0.0f, 400.0f), At(3, 300.0f, 0.0f, 600.0f)};
    c = Pick(s, me, true, 0.0f, far, 3);
    Check("pick: too far, behind, too high: nobody", c.foe == -1 && c.inReach == 1);
    const Foe line[] = {At(1, 1000.0f, 20.0f), At(2, 400.0f, 25.0f)};
    c = Pick(s, me, true, 0.0f, line, 2);
    Check("pick: two in one line: the near one", c.foe == 1);
}

void Where() {
    const float me[3] = {1000.0f, 0.0f, 300.0f}, feet[3] = {0.0f, 0.0f, 0.0f};
    float to[3];
    ArrivalPoint(me, feet, 140.0f, 40.0f, true, 3.14159f, to);
    Check("arrival: on the samurai's side", to[0] == 140.0f && to[1] == 0.0f && to[2] == 40.0f);
    const float close[3] = {100.0f, 0.0f, 10.0f};
    ArrivalPoint(close, feet, 140.0f, 40.0f, true, 3.14159f, to);
    Check("arrival: never drawn back out", to[0] == 100.0f);
    const float above[3] = {5.0f, 0.0f, 400.0f};
    ArrivalPoint(above, feet, 140.0f, 40.0f, true, 0.0f, to);
    Check("arrival: right above: in front, not inside", std::fabs(to[0] + 84.0f) < 0.1f);
}

// A dash from `start` at an enemy at the origin, 60 images a second, flown as DashFlight does it:
// through the velocity and the ballistic step at `clock` times the real dt.
struct Run {
    End end = End::None;
    bool arrived = false;
    uint64_t ms = 0, arrivedMs = 0;
    float at[3] = {};
    float fastest = 0.0f, closest = 1.0e9f, slowest = 1.0f;
    float top = -1.0e9f, steepest = 0.0f;  // the highest; the fastest down on the leap
    float bend = 0.0f;                     // how far its fall is off gravity's, cm/s2 at most
};
Run Fly(const Settings& s, const float start[3], float clock, uint64_t letGoAt = ~0ull, uint64_t strikeAt = ~0ull,
        bool wall = false, float foeSpeed = 0.0f) {
    Run r;
    Dash d;
    float at[3] = {start[0], start[1], start[2]}, feet[3] = {0.0f, 0.0f, 0.0f};
    uint64_t now = 5000;
    d.Begin(7, now, s.stand, s, true, 3.14159f);
    const float dt = 1.0f / 60.0f, g = -1500.0f;
    float left = 0.0f, vz = 0.0f, was = NAN;
    for (int i = 0; i < 400; ++i) {
        const uint64_t t = now - 5000;
        Image in;
        in.now = now;
        in.airborne = at[2] > 0.0f;
        in.trigger = t < letGoAt;
        in.armed = in.foe = true;
        for (int k = 0; k < 3; ++k) {
            in.at[k] = at[k];
            in.feet[k] = feet[k];
        }
        if (t >= strikeAt) d.Struck(now);
        const Step step = d.Update(in);
        r.slowest = std::fmin(r.slowest, d.Scale(now));
        if (step.arrived) {
            r.arrived = true;
            r.arrivedMs = t;
        }
        if (!d.live()) {
            r.end = d.end();
            r.ms = t;
            break;
        }
        float move[3] = {}, vel[3] = {};
        if (step.began > 0.0f) left = step.began;
        if (step.flies) {
            ArcStep(at, step.to, left, s.gravity, dt, move);
            left -= dt;
            vz = move[2] / dt;
            if (std::isfinite(was) && left > 2.0f * dt && foeSpeed == 0.0f && !wall) {
                r.bend = std::fmax(r.bend, std::fabs((vz - was) / dt + s.gravity));
            }
            was = vz;
            r.steepest = std::fmin(r.steepest, vz);
        } else {  // there: he falls on, to the ground
            vz += g * dt;
            move[2] = std::fmax(vz * dt, -at[2]);
        }
        const float game = dt * clock;
        if (!VelocityFor(move, game, g, vel)) break;
        float made = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const float p = (vel[k] + (k == 2 ? 0.5f * g * game : 0.0f)) * game;
            if (wall && k == 0 && at[0] + p < 500.0f) continue;
            at[k] += p;
            made += p * p;
        }
        r.top = std::fmax(r.top, at[2]);
        r.fastest = std::fmax(r.fastest, std::sqrt(made) / dt);
        feet[0] += foeSpeed * dt;
        r.closest = std::fmin(r.closest, std::hypot(at[0] - feet[0], at[1] - feet[1]));
        now += i % 3 == 0 ? 16 : 17;
    }
    for (int k = 0; k < 3; ++k) r.at[k] = at[k];
    return r;
}

void Flights() {
    const Settings s;
    const float start[3] = {1100.0f, 0.0f, 350.0f};
    Run r = Fly(s, start, 1.0f);
    Check("dash: 11 m, there within 1.15 s", r.arrived && r.arrivedMs < 1150);
    Check("leap: up first, then down", r.top > start[2] + 20.0f && r.top < start[2] + 250.0f);
    Check("leap: gravity bends it all the way", r.bend < 40.0f);
    Check("leap: no faster than a leap", r.fastest < 1700.0f);
    Check("dash: not inside him, at striking distance", r.closest > 80.0f && r.closest < 100.0f + s.early * s.speed + 20.0f);
    Check("leap: he does not hang there: on his feet at the end", r.at[2] < 1.0f);
    {
        // Nearly above him, 6 m up: a fall, never thrown down faster than gravity does it.
        const float high[3] = {250.0f, 0.0f, 600.0f};
        const Run f = Fly(s, high, 1.0f);
        Check("leap: from high a plain fall", f.arrived && f.bend < 40.0f && f.top <= 601.0f &&
                                                  f.steepest > -std::sqrt(2.0f * 1500.0f * 560.0f) - 30.0f);
        const float flat[3] = {400.0f, 0.0f, 60.0f};
        const Run n = Fly(s, flat, 0.35f);
        Check("leap: a near one is hopped at", n.arrived && n.arrivedMs >= 230 && n.arrivedMs < 420 && n.top > 65.0f);
    }
    Check("dash: no strike: the time runs out at 2 s", r.end == End::TimeOver && r.ms >= 2000 && r.ms < 2050);
    Check("dash: the world at 0.35", r.slowest == s.slow);
    const Run slow = Fly(s, start, 0.35f);
    Check("dash: the same on the slowed clock", slow.arrived && slow.arrivedMs == r.arrivedMs);
    r = Fly(s, start, 1.0f, 200);
    Check("dash: let go on the way ends it", r.end == End::LetGo && !r.arrived && r.ms < 400);
    r = Fly(s, start, 1.0f, 1400);
    Check("dash: let go there changes nothing", r.end == End::TimeOver);
    r = Fly(s, start, 1.0f, ~0ull, 1200);
    Check("dash: the strike ends it", r.end == End::Struck && r.ms >= 1200 && r.ms < 1230);
    r = Fly(s, start, 1.0f, ~0ull, ~0ull, true);
    Check("dash: a wall ends it", r.end == End::InTheWay && !r.arrived);
    r = Fly(s, start, 1.0f, ~0ull, ~0ull, false, 150.0f);
    Check("dash: one who walks is followed", r.arrived && r.end == End::TimeOver && r.at[0] > 200.0f);
}

void Slow() {
    const Settings s;
    Dash d;
    Check("slow: none before", d.Scale(1000) == 1.0f);
    d.Begin(1, 1000, 140.0f, s, true, 0.0f);
    Check("slow: eased in", d.Scale(1000) == 1.0f && d.Scale(1060) < 0.8f && d.Scale(1060) > 0.5f);
    Check("slow: held", d.Scale(1500) == s.slow);
    Dash hit = d;
    hit.Struck(1500);
    Check("slow: real time at once when it connects", hit.Scale(1500) == 1.0f && !hit.live());
    Image in;
    in.armed = true;
    in.now = 1500;
    in.airborne = in.trigger = true;
    in.at[0] = 1000.0f;
    d.Update(in);  // the enemy is gone
    Check("slow: eased back after a miss", d.end() == End::Gone && d.Scale(1500) == s.slow && d.Scale(1750) == 1.0f);
    Settings none;
    none.slow = 1.0f;
    Dash plain;
    plain.Begin(1, 1000, 140.0f, none, true, 0.0f);
    Check("slow: `slow 1` is none", plain.Scale(1500) == 1.0f);
}

void Start() {
    const Settings s;
    Air a;
    a.Update(false, 1000);
    Check("start: not on the ground", !a.Ready(s, 1000, true, -500.0f));
    a.Update(true, 1100);
    Check("start: not in the first moment", !a.Ready(s, 1150, true, 700.0f));
    Check("start: in a jump, rising too", a.Ready(s, 1260, true, 700.0f));
    Check("start: no jump, not falling: a step or a climb", !a.Ready(s, 1500, false, 0.0f));
    Check("start: a fall off a roof", a.Ready(s, 1500, false, -600.0f));
    a.Spend();
    a.Update(false, 1600);
    a.Update(true, 1630);
    Check("start: a flicker of the ground is the same flight", !a.Ready(s, 1990, true, 0.0f));
    a.Update(false, 2000);
    a.Update(true, 2400);
    Check("start: the next flight has its own", a.Ready(s, 2600, true, 0.0f));
}

void Trigger() {
    KeepTrigger k;
    Check("trigger: on the ground the game's", !k.Update(true, false));
    Check("trigger: held into the air: kept", k.Update(true, true));
    Check("trigger: still kept once landed", k.Update(true, false));
    Check("trigger: let go", !k.Update(false, false));
    Check("trigger: the next press on the ground the game's", !k.Update(true, false));
}

void Resting() {
    const float fast[3] = {1500.0f, 0.0f, 900.0f};
    float out[3];
    Rest(fast, out);
    Check("rest: what is left of the speed", std::fabs(out[0] - kRestSpeed) < 0.1f && out[2] == 0.0f);
}

}  // namespace

int main() {
    Words();
    Auto();
    Who();
    Where();
    Flights();
    Slow();
    Start();
    Trigger();
    Resting();
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
