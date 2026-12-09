// Offline checks for Mushin's Resolve drain (src/game/Mushin.h ResolveDrain, the owner
// 2026-12-08: "one full Resolve drains in about 3 seconds ... Five swings should take about 5
// Resolve, maybe 4 if you're fast enough") and its speed (src/game/MushinSpeed.h: twice the
// sprint, only his ground run, back at once on every end).
//
//   build\bin\mushin_drain_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/Mushin.h"
#include "game/MushinSpeed.h"

using namespace tsv::mushin;
namespace sp = tsv::mushinspeed;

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

bool Near(double a, double b, double within = 1e-3) { return std::fabs(a - b) < within; }

FocusInput Ready(uint64_t now) {
    FocusInput in;
    in.now = now;
    in.on = true;
    in.scabbard = true;
    in.stored = true;
    return in;
}

struct Run {
    bool started = false;
    double spent = 0.0;   // what the focus took
    float left = 0.0f;    // Resolve left
    End ended = End::None;
    uint64_t endedAt = 0; // ms after the start
    int swings = 0;
    double byTime = 0.0, bySwings = 0.0;
    bool stepsOk = true;  // every spend a whole number of kSpendStep (or the last of it)
};

// A focus begun at t=1000 with `have` Resolve (known unless `known` is false), the sword drawn
// right after, a draw-cut handed on at each of `strikes` (s after the start), run for `seconds`
// at 90 images a second.
Run Chain(const Settings& s, float have, const std::vector<double>& strikes, double seconds,
          bool known = true) {
    Run r;
    Focus f;
    FocusInput in = Ready(990);
    in.resolveKnown = known;
    in.resolve = have;
    f.Update(in, s);
    in.now = 1000;
    in.click = true;
    FocusOutput out = f.Update(in, s);
    r.started = out.started;
    in.click = false;
    in.stored = false;
    in.held = true;
    in.resolve -= out.spend;
    r.spent += out.spend;
    size_t next = 0;
    const int images = static_cast<int>(seconds * 90.0);
    for (int i = 1; i <= images && f.active(); ++i) {
        const double t = i / 90.0;
        in.now = 1000 + static_cast<uint64_t>(t * 1000.0 + 0.5);
        in.struck = next < strikes.size() && t >= strikes[next];
        if (in.struck) ++next;
        out = f.Update(in, s);
        if (out.spend > 0.0f) {
            const double steps = out.spend / kSpendStep;
            if (!Near(steps, std::round(steps), 1e-3) && out.ended != End::Resolve) {
                r.stepsOk = false;
            }
        }
        r.spent += out.spend;
        in.resolve -= out.spend;
        if (out.ended != End::None) {
            r.ended = out.ended;
            r.endedAt = in.now - 1000;
            break;
        }
    }
    r.left = in.resolve;
    r.swings = f.drain().swings();
    r.byTime = f.drain().byTime();
    r.bySwings = f.drain().bySwings();
    return r;
}

// Bout 240 (2026-12-08 18:58:18.955 on): five draw-cut strikes, about 9.5 s for the chain.
const std::vector<double> kBout240 = {1.70, 4.00, 6.02, 7.58, 8.95};
// A fast chain: a kill every 1.4 s (the settle and the strike's own time), the first at 0.7 s.
const std::vector<double> kFast = {0.7, 2.1, 3.5, 4.9, 6.3};

void TestSettings() {
    Settings s = Parse(true, "");
    Check("settings: drain 3 s per Resolve by default", Near(s.drain, 3.0));
    Check("settings: 0.35 Resolve per draw-cut by default", Near(s.swing, 0.35));
    Check("settings: no swing_rate by default", Near(s.swingRate, 0.0));
    Check("settings: speed 2 by default", Near(s.speed, 2.0));
    Check("settings: 1 Resolve to begin", Near(s.resolve, 1.0));
    s = Parse(true, "drain 4.5 swing 0.5 swing_rate 2.5 speed 1.5");
    Check("settings: drain, swing, swing_rate, speed",
          Near(s.drain, 4.5) && Near(s.swing, 0.5) && Near(s.swingRate, 2.5) && Near(s.speed, 1.5));
    s = Parse(true, "drain 0 speed 1 swing 0");
    Check("settings: drain 0, speed 1 and swing 0 are off",
          Near(s.drain, 0.0) && Near(s.speed, 1.0) && Near(s.swing, 0.0));
    s = Parse(true, "drain 0.1 speed 9 swing 50 swing_rate 500");
    Check("settings: out of range keeps the defaults",
          Near(s.drain, 3.0) && Near(s.speed, 2.0) && Near(s.swing, 0.35) && Near(s.swingRate, 0.0));
    s = Parse(true, "speed 0.5");
    Check("settings: speed under 1 keeps the default", Near(s.speed, 2.0));
    Check("end: its name", std::strcmp(EndName(End::Resolve), "Resolve ran out") == 0);
}

void TestDrain() {
    const Settings s = Parse(true, "");
    {
        const Run r = Chain(s, 9.0f, kBout240, 9.5);
        std::printf("bout 240's chain (9.5 s, 5 draw-cuts): %.2f by time + %.2f by draw-cuts, "
                    "%.2f spent\n", r.byTime, r.bySwings, r.spent);
        Check("drain: bout 240's chain began with nothing taken at the start", r.started);
        Check("drain: bout 240's chain: 5 draw-cuts counted", r.swings == 5);
        Check("drain: bout 240's chain costs about 5 (4.6 to 5.3)",
              r.byTime + r.bySwings > 4.6 && r.byTime + r.bySwings < 5.3);
        Check("drain: by time 9.5 / 3", Near(r.byTime, 9.5 / 3.0, 0.03));
        Check("drain: by draw-cuts 5 x 0.35", Near(r.bySwings, 1.75, 1e-3));
        Check("drain: spent what it owed, to within one step",
              r.spent <= r.byTime + r.bySwings + 1e-3 &&
                  r.spent > r.byTime + r.bySwings - kSpendStep - 1e-3);
        Check("drain: taken in 0.1 steps", r.stepsOk);
        Check("drain: still on with Resolve left", r.ended == End::None && Near(r.left, 9.0 - r.spent));
    }
    {
        const Run r = Chain(s, 9.0f, kFast, 6.5);
        std::printf("a fast chain (6.5 s, 5 draw-cuts): %.2f by time + %.2f by draw-cuts, %.2f "
                    "spent\n", r.byTime, r.bySwings, r.spent);
        Check("drain: a fast chain costs about 4 (3.6 to 4.3)",
              r.byTime + r.bySwings > 3.6 && r.byTime + r.bySwings < 4.3);
    }
    {
        // No swings: 1 Resolve per 3 s, so 2 Resolve end it after about 6 s, at 0.
        const Run r = Chain(s, 2.0f, {}, 20.0);
        Check("drain: it ends when Resolve runs out", r.ended == End::Resolve);
        Check("drain: ... after about 6 s (5.7 to 6.1)", r.endedAt >= 5700 && r.endedAt <= 6100);
        Check("drain: ... at 0", Near(r.left, 0.0, 1e-4));
        Check("drain: ... having taken all 2", Near(r.spent, 2.0, 1e-4));
    }
    {
        // Swings bring the end sooner: 1.2 Resolve, a draw-cut at 0.5 and 1.0 s.
        const Run r = Chain(s, 1.2f, {0.5, 1.0}, 20.0);
        Check("drain: draw-cuts bring the end sooner (under 2 s)",
              r.ended == End::Resolve && r.endedAt < 2000 && Near(r.left, 0.0, 1e-4));
    }
    {
        // infinite_resolve.txt (or a standoff): Resolve not known, nothing taken, never ends by it.
        const Run r = Chain(s, 2.0f, kBout240, 20.0, false);
        Check("drain: infinite Resolve: nothing spent", Near(r.spent, 0.0));
        Check("drain: infinite Resolve: never ends by Resolve", r.ended == End::None);
        Check("drain: infinite Resolve: the tally is kept for the log",
              r.byTime > 6.0 && Near(r.bySwings, 1.75, 1e-3));
    }
    {
        // Not enough to begin.
        Focus f;
        FocusInput in = Ready(990);
        in.resolveKnown = true;
        in.resolve = 0.9f;
        f.Update(in, s);
        in.now = 1000;
        in.click = true;
        const FocusOutput out = f.Update(in, s);
        Check("drain: under 1 Resolve it does not begin",
              !out.started && out.refused == Refuse::Resolve);
    }
    {
        // swing_rate instead: each draw-cut makes the drain 22% faster, no flat cost.
        const Settings rate = Parse(true, "swing 0 swing_rate 22");
        const Run r = Chain(rate, 9.0f, kBout240, 9.5);
        std::printf("swing_rate 22: bout 240's chain %.2f\n", r.byTime + r.bySwings);
        Check("drain: swing_rate 22 makes bout 240's chain about 5 too",
              r.byTime + r.bySwings > 4.6 && r.byTime + r.bySwings < 5.3 && Near(r.bySwings, 0.0));
        const Settings small = Parse(true, "swing 0 swing_rate 2.5");
        const Run lit = Chain(small, 9.0f, kBout240, 9.5);
        std::printf("swing_rate 2.5 (the literal reading): bout 240's chain %.2f\n",
                    lit.byTime + lit.bySwings);
        Check("drain: swing_rate 2.5 alone stays near the time cost (3.2 to 3.6)",
              lit.byTime > 3.2 && lit.byTime < 3.6);
    }
    {
        // drain 0: the old cost, once.
        const Settings old = Parse(true, "drain 0 swing 0");
        const Run r = Chain(old, 3.0f, kBout240, 9.5);
        Check("drain: drain 0 takes 1 at the start and nothing after",
              Near(r.spent, 1.0) && r.ended == End::None);
    }
    {
        // A second focus starts its own tally.
        Focus f;
        FocusInput in = Ready(990);
        in.resolveKnown = true;
        in.resolve = 9.0f;
        f.Update(in, s);
        in.now = 1000;
        in.click = true;
        f.Update(in, s);
        in.click = false;
        in.stored = false;
        in.held = true;
        in.now = 1500;
        in.struck = true;
        f.Update(in, s);
        in.struck = false;
        in.held = false;
        in.stored = true;  // sheathed: ends it
        in.now = 1600;
        const FocusOutput end = f.Update(in, s);
        Check("drain: sheathing ends the first", end.ended == End::Sheathed && f.drain().swings() == 1);
        in.now = 2500;
        f.Update(in, s);
        in.now = 2510;
        in.click = true;
        const FocusOutput again = f.Update(in, s);
        Check("drain: a new focus begins a new tally",
              again.started && f.drain().swings() == 0 && Near(f.drain().byTime(), 0.0));
    }
}

// --- The speed ------------------------------------------------------------------------------------

sp::In Ground(float dt) {
    sp::In in;
    in.focus = true;
    in.speed = 2.0f;
    in.onFoot = true;
    in.walkGround = true;
    in.run = 450.0f;
    in.sprint = 600.0f;
    in.dt = dt;
    return in;
}

// Runs `seconds` of steps at `cmps`, returns the speed made (cm/s) on the last one.
float Steps(sp::Stretch& st, const sp::In& in, float cmps, float seconds) {
    float made = 0.0f;
    const int n = static_cast<int>(seconds / in.dt);
    for (int i = 0; i < n; ++i) {
        float step[2] = {cmps * in.dt, 0.0f};
        st.Update(step, in);
        made = step[0] / in.dt;
    }
    return made;
}

void TestSpeed() {
    const float dt = 1.0f / 90.0f;
    Check("speed: lift: a run up to the sprint", Near(sp::Lift(450.0f, 450.0f, 600.0f), 600.0 / 450.0));
    Check("speed: lift: a sprint stays", Near(sp::Lift(600.0f, 450.0f, 600.0f), 1.0));
    Check("speed: lift: a walk no more than a run's", Near(sp::Lift(150.0f, 450.0f, 600.0f), 600.0 / 450.0));
    Check("speed: lift: not known is 1", Near(sp::Lift(450.0f, 0.0f, 0.0f), 1.0));
    {
        sp::Stretch st;
        const float made = Steps(st, Ground(dt), 600.0f, 1.0f);
        Check("speed: sprinting: twice the sprint (1200 cm/s)", Near(made, 1200.0, 15.0));
        Check("speed: ... scaled", st.gate() == sp::Gate::Scaled);
    }
    {
        sp::Stretch st;
        const float made = Steps(st, Ground(dt), 450.0f, 1.0f);
        Check("speed: running: twice the sprint too (1200 cm/s)", Near(made, 1200.0, 15.0));
    }
    {
        sp::Stretch st;
        sp::In in = Ground(dt);
        in.run = in.sprint = 0.0f;
        const float made = Steps(st, in, 600.0f, 1.0f);
        Check("speed: the gait not known: twice his speed", Near(made, 1200.0, 15.0));
    }
    {
        sp::Stretch st;
        Steps(st, Ground(dt), 600.0f, 1.0f);
        float step[2] = {600.0f * dt, 0.0f};
        sp::In in = Ground(dt);
        in.walkGround = false;  // a jump, a fall, a landing, a dodge's or a roll's skill
        const float k = st.Update(step, in);
        Check("speed: a jump (not his walk/run's solve): left as it is",
              Near(k, 1.0) && Near(step[0], 600.0f * dt) && st.gate() == sp::Gate::NotWalk);
        Check("speed: ... the scale is 1 at once", Near(st.scale(), 1.0));
    }
    {
        sp::Stretch st;
        Steps(st, Ground(dt), 600.0f, 1.0f);
        float step[2] = {1000.0f * dt, 0.0f};  // a dodge's first step, far over the sprint
        const float k = st.Update(step, Ground(dt));
        Check("speed: a dodge's step (a game move): left as it is",
              Near(k, 1.0) && Near(step[0], 1000.0f * dt) && st.gate() == sp::Gate::GameMove);
    }
    {
        sp::Stretch st;
        Steps(st, Ground(dt), 600.0f, 1.0f);
        sp::In in = Ground(dt);
        in.dash = true;
        float step[2] = {600.0f * dt, 0.0f};
        Check("speed: the strike dash: left as it is",
              Near(st.Update(step, in), 1.0) && st.gate() == sp::Gate::Dash);
        in = Ground(dt);
        in.pair = true;
        step[0] = 600.0f * dt;
        Check("speed: a pair or a finisher (the game's move): left as it is",
              Near(st.Update(step, in), 1.0) && st.gate() == sp::Gate::Pair);
        in = Ground(dt);
        in.onFoot = false;
        step[0] = 600.0f * dt;
        Check("speed: riding or climbing: left as it is",
              Near(st.Update(step, in), 1.0) && st.gate() == sp::Gate::NotFoot);
    }
    {
        sp::Stretch st;
        sp::In in = Ground(dt);
        in.speed = 1.0f;
        Check("speed: speed 1 is off", Near(Steps(st, in, 600.0f, 1.0f), 600.0, 0.5));
    }
    {
        // Eased in, never a jump.
        sp::Stretch st;
        float step[2] = {600.0f * dt, 0.0f};
        const float k = st.Update(step, Ground(dt));
        Check("speed: eased in (the first step well under x2)", k < 1.2f);
    }
    // Restored on every end: the focus over, the very next step is the game's.
    const End ends[] = {End::Off, End::Death, End::Cutscene, End::Menu, End::Standoff,
                        End::Sheathed, End::Kicked, End::Resolve};
    for (End e : ends) {
        const Settings s = Parse(true, "");
        Focus f;
        FocusInput in = Ready(990);
        in.resolveKnown = true;
        in.resolve = e == End::Resolve ? 1.0f : 9.0f;
        f.Update(in, s);
        in.now = 1000;
        in.click = true;
        f.Update(in, s);
        in.click = false;
        in.stored = false;
        in.held = true;
        in.now = 1200;
        f.Update(in, s);  // the sword seen drawn (a sheathe ends it only after)
        sp::Stretch st;
        sp::In g = Ground(dt);
        g.focus = f.active();
        Steps(st, g, 600.0f, 0.5f);
        const bool wasScaled = st.scale() > 1.5f;
        FocusOutput out;
        for (int i = 1; i <= 900 && out.ended == End::None; ++i) {
            in.now = 1500 + static_cast<uint64_t>(i * 11);
            in.on = e != End::Off;
            in.dead = e == End::Death;
            in.cutscene = e == End::Cutscene;
            in.menu = e == End::Menu;
            in.standoff = e == End::Standoff;
            if (e == End::Sheathed) {
                in.held = false;
                in.stored = true;
            }
            if (e == End::Kicked) {
                in.held = false;
                in.click = (i % 2) == 1;
            }
            out = f.Update(in, s);
            in.resolve -= out.spend;
        }
        g.focus = f.active();
        float step[2] = {600.0f * dt, 0.0f};
        const float k = st.Update(step, g);
        char name[128];
        std::snprintf(name, sizeof(name), "speed: restored at once when it ends (%s)", EndName(e));
        Check(name, wasScaled && out.ended == e && !f.active() && Near(k, 1.0) &&
                        Near(st.scale(), 1.0) && Near(step[0], 600.0f * dt));
    }
}

}  // namespace

int main() {
    TestSettings();
    TestDrain();
    TestSpeed();
    std::printf("mushin_drain_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
