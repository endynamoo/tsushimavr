// Offline checks for the right stick click and D-pad (src/xr/StickShift.h), for pulling
// back on the horse (src/xr/HorseBack.h), and for steering it (src/xr/RideSteer.h).
//
//   build\bin\stick_shift_selftest.exe

#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "xr/HorseBack.h"
#include "xr/RideSteer.h"
#include "xr/StickShift.h"

using tsv::xr::Dpad;
using tsv::xr::StickShift;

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

// Runs at 72 updates a second and remembers what happened on the way.
struct Player {
    StickShift shift;
    StickShift::Output last;
    uint64_t now = 100000;
    int recenters = 0;
    bool sawR3 = false;
    bool sawDpad = false;
    bool sawBlock = false;

    void Run(int ms, bool click, float x, float y) {
        for (const uint64_t end = now + ms; now < end; now += 14) {
            last = shift.Update(click, x, y, now);
            recenters += last.recenter ? 1 : 0;
            sawR3 = sawR3 || last.r3;
            sawDpad = sawDpad || last.dpad != Dpad::None;
            sawBlock = sawBlock || last.blockMove;
        }
    }
};

}  // namespace

// Bout 28: a gallop click tilted the stick back (-0.35, -0.79) and the horse stopped.
void TestGallopClick() {
    using tsv::xr::HorseBack;
    HorseBack back;
    const float dt = 1.0f / 72.0f;
    back.Update(true, 800.0f, 0.0f, 1.0f, dt);
    HorseBack::Output out = back.Update(true, 800.0f, -0.35f, -0.79f, dt, true);
    Check("gallop click: not a pull", back.mode() == HorseBack::Mode::Off && out.y < -0.5f);
    out = back.Update(true, 800.0f, -0.35f, -0.79f, dt, false);
    Check("gallop click: still held back after it, not a pull until let go",
          back.mode() == HorseBack::Mode::Off);
    back.Update(true, 800.0f, 0.0f, 0.0f, dt);
    back.Update(true, 800.0f, 0.0f, -1.0f, dt);
    Check("a real pull after letting go still stops", back.mode() == HorseBack::Mode::Stopping);
}

int main() {
    TestGallopClick();
    {
        Player p;
        p.Run(500, false, 0.0f, 1.0f);
        Check("walking is untouched", !p.sawBlock && !p.sawDpad && !p.sawR3 && !p.recenters);
    }
    {
        Player p;
        p.Run(200, true, 0.0f, 0.0f);
        Check("no R3 before release", !p.sawR3);
        p.Run(50, false, 0.0f, 0.0f);
        Check("tap sends R3", p.last.r3);
        p.Run(200, false, 0.0f, 0.0f);
        Check("R3 ends", !p.last.r3 && !p.recenters && !p.sawDpad);
    }
    {
        Player p;
        p.Run(700, true, 0.0f, 0.0f);
        Check("no recenter before 0.8 s", p.recenters == 0);
        p.Run(2000, true, 0.0f, 0.0f);
        Check("holding recenters once", p.recenters == 1);
        p.Run(200, true, 1.0f, 0.0f);
        Check("no D-pad after a recenter", !p.sawDpad && !p.sawBlock);
        p.Run(300, false, 0.0f, 0.0f);
        Check("no R3 after a recenter", !p.sawR3);
    }
    {
        Player p;
        p.Run(300, false, 0.0f, 1.0f);
        p.Run(200, true, 0.0f, 1.0f);
        p.Run(50, false, 0.0f, 1.0f);
        Check("R3 while walking still works", p.last.r3);
        Check("R3 while walking keeps walking", !p.sawBlock && !p.sawDpad);
    }
    {
        Player p;
        p.Run(300, false, 0.0f, 1.0f);
        p.Run(1000, true, 0.0f, 1.0f);
        Check("recenter while walking keeps walking",
              p.recenters == 1 && !p.sawBlock && !p.sawDpad);
    }
    const struct {
        float x, y;
        Dpad expected;
    } pushes[] = {{0.0f, 1.0f, Dpad::Up},      {0.0f, -1.0f, Dpad::Down},
                  {-1.0f, 0.0f, Dpad::Left},   {1.0f, 0.0f, Dpad::Right},
                  {-0.8f, 0.5f, Dpad::Left},   {0.4f, -0.9f, Dpad::Down}};
    for (const auto& push : pushes) {
        Player p;
        p.Run(100, true, 0.0f, 0.0f);
        p.Run(100, true, push.x, push.y);
        Check("push gives its direction", p.last.dpad == push.expected);
        Check("push does not move Jin", p.last.blockMove);
        p.Run(3000, true, push.x, push.y);
        Check("direction can be held", p.last.dpad == push.expected);
        Check("no recenter during a push", p.recenters == 0);
        p.Run(100, true, push.x * 0.5f, push.y * 0.5f);
        p.Run(100, true, 0.0f, 0.0f);
        Check("centring releases it", p.last.dpad == Dpad::None && !p.last.blockMove);
        p.Run(100, true, -push.x, -push.y);
        Check("a second push works", p.last.dpad != Dpad::None && p.last.dpad != push.expected);
        p.Run(100, false, -push.x, -push.y);
        Check("letting go releases it", p.last.dpad == Dpad::None);
        Check("no step until the stick is centred", p.last.blockMove);
        p.Run(50, false, 0.0f, 0.0f);
        p.Run(100, false, 0.0f, 1.0f);
        Check("walking returns", !p.last.blockMove);
        p.Run(2000, true, 0.0f, 1.0f);
        Check("only a new hold recenters", p.recenters == 1);
        Check("a D-pad press never sends R3", !p.sawR3);
    }
    {
        Player p;
        p.Run(100, true, 0.0f, 0.0f);
        p.Run(100, true, 1.0f, 0.0f);
        p.Run(100, true, 0.6f, 0.9f);
        Check("direction stays put until released", p.last.dpad == Dpad::Right);
        p.Run(100, true, 0.1f, 0.0f);
        p.Run(100, true, 0.5f, 0.0f);
        Check("a small push is not a press", p.last.dpad == Dpad::None);
    }

    // Pulling back on the horse, at several update rates.
    for (const float rate : {60.0f, 72.0f, 120.0f}) {
        using tsv::xr::HorseBack;
        using Mode = HorseBack::Mode;
        const float dt = 1.0f / rate;
        const auto run = [&](HorseBack& horse, float seconds, float speed, float x, float y,
                             bool riding = true) {
            HorseBack::Output last{};
            for (int i = 0; i < static_cast<int>(seconds * rate + 0.5f); ++i) {
                last = horse.Update(riding, speed, x, y, dt);
            }
            return last;
        };
        const auto same = [](const HorseBack::Output& o, float x, float y) {
            return o.x == x && o.y == y && !o.blockClick;
        };
        {
            HorseBack horse;
            Check("forward is not changed", same(run(horse, 1.0f, 450.0f, 0.0f, 1.0f), 0.0f, 1.0f));
            for (const float x : {-1.0f, 1.0f}) {
                Check("nor is sideways", same(run(horse, 1.0f, 450.0f, x, -0.2f), x, -0.2f));
                Check("nor is a back diagonal",
                      same(run(horse, 1.0f, 450.0f, x * 0.7f, -0.7f), x * 0.7f, -0.7f));
            }
            Check("nor is a small pull", same(run(horse, 1.0f, 450.0f, 0.0f, -0.4f), 0.0f, -0.4f));
            Check("nor is being on foot",
                  same(run(horse, 1.0f, 450.0f, 0.0f, -1.0f, false), 0.0f, -1.0f));
        }
        {
            // A gallop: no stick while it slows down, then a light push straight back.
            HorseBack horse;
            for (const float speed : {900.0f, 600.0f, 300.0f, 100.0f}) {
                const HorseBack::Output o = run(horse, 0.5f, speed, 0.1f, -1.0f);
                Check("no stick or click while it moves",
                      horse.mode() == Mode::Stopping && o.x == 0.0f && o.y == 0.0f &&
                          o.blockClick);
            }
            run(horse, 0.1f, 10.0f, 0.1f, -1.0f);
            Check("a moment at rest is not a stop", horse.mode() == Mode::Stopping);
            const HorseBack::Output o = run(horse, 0.2f, 10.0f, 0.1f, -1.0f);
            Check("then it walks", horse.mode() == Mode::Walking && o.blockClick);
            Check("with a light push",
                  std::hypot(o.x, o.y) >= 0.35f && std::hypot(o.x, o.y) < 0.40f);
            Check("the same way as the stick", std::fabs(o.x / o.y - 0.1f / -1.0f) < 1e-4f);
            run(horse, 5.0f, 160.0f, 0.1f, -1.0f);
            Check("its own walk does not stop it",
                  horse.mode() == Mode::Walking && horse.moving());
            run(horse, 0.2f, 160.0f, 0.8f, -0.8f);
            Check("a little off straight keeps going", horse.mode() == Mode::Walking);
            Check("sideways gives the stick back",
                  same(run(horse, 0.1f, 160.0f, 1.0f, -0.2f), 1.0f, -0.2f));
            run(horse, 0.1f, 160.0f, 0.0f, -1.0f);
            Check("another pull stops it first", horse.mode() == Mode::Stopping);
            Check("letting go ends it",
                  same(run(horse, 0.1f, 160.0f, 0.0f, 0.0f), 0.0f, 0.0f) &&
                      horse.mode() == Mode::Off);
        }
        {
            HorseBack horse;
            run(horse, 0.3f, 0.0f, 0.0f, -1.0f);
            Check("from a stop it walks almost at once", horse.mode() == Mode::Walking);
        }
        // It finds the push this horse needs, for several thresholds.
        for (const float needs : {0.30f, 0.45f, 0.60f}) {
            HorseBack horse;
            float speed = 0.0f, most = 0.0f, last = 0.0f, jump = 0.0f, first = 0.0f;
            const auto pull = [&](float seconds) {
                for (int i = 0; i < static_cast<int>(seconds * rate); ++i) {
                    const HorseBack::Output o = horse.Update(true, speed, 0.0f, -1.0f, dt);
                    const float push = std::hypot(o.x, o.y);
                    if (push > 0.0f) {
                        if (last > 0.0f) {
                            jump = std::fmax(jump, std::fabs(push - last));
                        } else {
                            first = push;
                        }
                        last = push;
                        most = std::fmax(most, push);
                    }
                    speed = push >= needs ? std::fmin(160.0f, speed + 300.0f * dt)
                                          : std::fmax(0.0f, speed - 400.0f * dt);
                }
            };
            pull(4.0f);
            const float found = horse.push();
            Check("it finds the push that moves it", horse.moving() && speed > 100.0f);
            Check("and goes little further", found < std::fmax(needs, 0.35f) + 0.10f);
            Check("without a jump", jump < 0.01f);
            pull(3.0f);
            Check("then holds it", horse.push() == found && last == found);
            run(horse, 0.2f, 0.0f, 0.0f, 0.0f);
            speed = last = 0.0f;
            pull(2.0f);
            Check("next time it starts just below",
                  first >= 0.35f && first <= found - 0.04f + 0.01f + (found < 0.40f ? 0.05f : 0.0f));
            Check("and still gets there", horse.moving());
            Check("never past the limit", most <= 0.70f + 1e-4f);
        }
        {
            HorseBack horse;
            const HorseBack::Output o = run(horse, 20.0f, 0.0f, 0.0f, -1.0f);
            Check("a horse that never moves gets no more than the limit",
                  !horse.moving() && std::fabs(std::hypot(o.x, o.y) - 0.70f) < 1e-4f);
            run(horse, 0.2f, 0.0f, 0.0f, 0.0f);
            const HorseBack::Output again = run(horse, 0.25f, 0.0f, 0.0f, -1.0f);
            Check("and that is not remembered", std::hypot(again.x, again.y) < 0.40f);
        }
        {
            HorseBack horse;
            run(horse, 3.8f, 450.0f, 0.0f, -1.0f);
            Check("it keeps trying for a while", horse.mode() == Mode::Stopping);
            Check("then gives the stick back",
                  same(run(horse, 1.0f, 450.0f, 0.0f, -1.0f), 0.0f, -1.0f));
            Check("until the player lets go",
                  same(run(horse, 5.0f, 0.0f, 0.0f, -1.0f), 0.0f, -1.0f));
            run(horse, 0.1f, 0.0f, 0.0f, 0.0f);
            run(horse, 0.1f, 450.0f, 0.0f, -1.0f);
            Check("and pulls again", horse.mode() == Mode::Stopping);
        }
        {
            // Nothing starts in the middle of a pull: getting on, or after a gap.
            HorseBack horse;
            run(horse, 0.5f, 0.0f, 0.0f, -1.0f, false);
            Check("getting on with the stick back does nothing",
                  same(run(horse, 1.0f, 0.0f, 0.0f, -1.0f), 0.0f, -1.0f));
            run(horse, 0.1f, 0.0f, 0.0f, 0.0f);
            run(horse, 0.1f, 450.0f, 0.0f, -1.0f);
            Check("a new pull does", horse.mode() == Mode::Stopping);
            Check("a gap ends it", same(horse.Update(true, 450.0f, 0.0f, -1.0f, 2.0f), 0.0f, -1.0f));
            Check("until the next pull",
                  same(run(horse, 1.0f, 450.0f, 0.0f, -1.0f), 0.0f, -1.0f));
        }
        {
            HorseBack horse;
            run(horse, 0.2f, 450.0f, 0.0f, -1.0f);
            Check("an unreadable speed gives the stick back",
                  same(horse.Update(true, NAN, 0.0f, -1.0f, dt), 0.0f, -1.0f));
            Check("bad time does too",
                  same(horse.Update(true, 450.0f, 0.0f, -1.0f, NAN), 0.0f, -1.0f));
            horse.Update(true, 450.0f, NAN, -1.0f, dt);
            Check("a bad stick does not start it", horse.mode() == Mode::Off);
        }
    }

    // Steering the horse with the left stick alone (RideSteer.h). The game's goal is the
    // view's heading plus the stick's angle; after TurnStick it must be the horse's.
    {
        const float pi = 3.14159265f;
        const auto angle = [](float x, float y) { return std::atan2(-x, y); };
        const auto wrap = [pi](float a) { return std::remainder(a, 2.0f * pi); };
        for (const float view : {-3.0f, -1.2f, 0.0f, 0.7f, 2.9f}) {
            for (const float horse : {-2.5f, 0.0f, 1.0f, 3.1f}) {
                for (const float stick : {0.0f, 0.5f, 1.5708f, -1.5708f, 3.0f}) {
                    const float x = -std::sin(stick) * 0.8f, y = std::cos(stick) * 0.8f;
                    float tx = 0.0f, ty = 0.0f;
                    tsv::xr::TurnStick(x, y, wrap(horse - view), &tx, &ty);
                    const float goal = view + angle(tx, ty);
                    Check("the game steers from the horse, not the view",
                          std::fabs(wrap(goal - (horse + stick))) < 1.0e-3f);
                    Check("the push keeps its size", std::fabs(std::hypot(tx, ty) - 0.8f) < 1.0e-4f);
                }
            }
        }
        // Looking around does not turn the horse: the goal stays put as the view turns.
        float firstGoal = 0.0f;
        for (int i = 0; i < 20; ++i) {
            const float view = -1.5f + 0.15f * static_cast<float>(i);
            float tx = 0.0f, ty = 0.0f;
            tsv::xr::TurnStick(0.0f, 1.0f, wrap(0.4f - view), &tx, &ty);
            const float goal = wrap(view + angle(tx, ty));
            if (i == 0) {
                firstGoal = goal;
            }
            Check("looking around keeps the goal", std::fabs(wrap(goal - firstGoal)) < 1.0e-3f);
        }
        float tx = 0.0f, ty = 0.0f;
        tsv::xr::TurnStick(0.3f, 0.4f, NAN, &tx, &ty);
        Check("no angle leaves the stick", tx == 0.3f && ty == 0.4f);
        tsv::xr::TurnStick(0.0f, 0.0f, 1.0f, &tx, &ty);
        Check("no push stays none", tx == 0.0f && ty == 0.0f);
        Check("the stick alone by default", tsv::xr::kHorseByStickOnly);
    }

    // Holding a heading (RideAim). A game horse that turns toward its goal, quickly and
    // up to 80 degrees a second, as logged on 2026-12-02, with the game's goal the view's
    // heading plus the sent stick's angle.
    {
        using tsv::xr::RideAim;
        using tsv::xr::SteerTuning;
        const float pi = 3.14159265f, deg = pi / 180.0f;
        const auto wrap = [pi](float a) { return std::remainder(a, 2.0f * pi); };
        const auto angle = [](float x, float y) { return std::atan2(-x, y); };
        const auto push = [](float a, float* x, float* y) {
            *x = -std::sin(a);
            *y = std::cos(a);
        };
        struct Horse {
            float heading = 0.0f;
            void Step(float goal, float drift, float dt) {
                const float most = 80.0f * 0.0174532925f;
                const float gap = std::remainder(goal - heading, 6.28318531f);
                const float turn = std::fmax(-most, std::fmin(most, 6.0f * gap));
                heading = std::remainder(heading + (turn + drift) * dt, 6.28318531f);
            }
        };
        const float dt = 1.0f / 72.0f;
        const SteerTuning tuning;

        // AimStick: the game's goal comes out as the aim, and the push keeps its size.
        for (const float view : {-3.0f, -1.2f, 0.0f, 0.7f, 2.9f}) {
            for (const float aim : {-2.5f, 0.0f, 1.0f, 3.1f}) {
                float tx = 0.0f, ty = 0.0f;
                tsv::xr::AimStick(0.3f, 0.6f, aim, view, &tx, &ty);
                Check("the sent stick points to the aim",
                      std::fabs(wrap(view + angle(tx, ty) - aim)) < 1.0e-3f);
                Check("the aimed push keeps its size",
                      std::fabs(std::hypot(tx, ty) - std::hypot(0.3f, 0.6f)) < 1.0e-4f);
            }
        }
        {
            float tx = 0.0f, ty = 0.0f;
            tsv::xr::AimStick(0.3f, 0.4f, NAN, 1.0f, &tx, &ty);
            Check("no aim leaves the stick", tx == 0.3f && ty == 0.4f);
        }

        // The bug: a thumb 15 degrees left of straight, steered from the horse's own
        // heading, kept the goal 15 degrees ahead of it, and the horse went round.
        {
            Horse old;
            float x = 0.0f, y = 0.0f;
            push(15.0f * deg, &x, &y);
            float turned = 0.0f;
            for (int i = 0; i < 72 * 10; ++i) {
                const float view = 0.3f;
                float tx = 0.0f, ty = 0.0f;
                tsv::xr::TurnStick(x, y, wrap(old.heading - view), &tx, &ty);
                const float before = old.heading;
                old.Step(view + angle(tx, ty), 0.0f, dt);
                turned += wrap(old.heading - before);
            }
            Check("steered from the horse, a 15-degree thumb goes round", turned > 2.0f * pi);
        }
        // Now the same thumb holds the heading, with a wobble, while looking around.
        for (const float bias : {-9.0f, -5.0f, 0.0f, 7.0f, 9.0f}) {
            Horse horse;
            horse.heading = 1.0f;
            RideAim aim;
            float worst = 0.0f;
            for (int i = 0; i < 72 * 10; ++i) {
                const float t = static_cast<float>(i) * dt;
                const float wobble = 0.8f * deg * std::sin(2.0f * pi * 6.0f * t);
                float x = 0.0f, y = 0.0f;
                push(bias * deg + wobble, &x, &y);
                const float view = 0.8f * std::sin(t);  // looking around
                const float goal = aim.Update(x, y, horse.heading, dt, tuning);
                float tx = x, ty = y;
                tsv::xr::AimStick(x, y, goal, view, &tx, &ty);
                horse.Step(view + angle(tx, ty), 0.0f, dt);
                worst = std::fmax(worst, std::fabs(wrap(horse.heading - 1.0f)));
            }
            Check("a thumb near straight keeps the horse straight", worst < 0.5f * deg);
            Check("near straight it is holding", aim.state() == RideAim::State::Straight);
        }
        // Drift (the game or the ground turning it 10 degrees a second) is steered back.
        {
            Horse horse;
            RideAim aim;
            float worst = 0.0f;
            for (int i = 0; i < 72 * 10; ++i) {
                const float goal = aim.Update(0.0f, 1.0f, horse.heading, dt, tuning);
                horse.Step(goal, 10.0f * deg, dt);
                worst = std::fmax(worst, std::fabs(wrap(horse.heading)));
            }
            Check("drift is steered back", worst < 3.0f * deg);
        }
        // A push to the side turns it, more the further to the side.
        {
            float lastTurn = 0.0f;
            for (const float side : {25.0f, 45.0f, 60.0f, 90.0f}) {
                Horse horse;
                RideAim aim;
                for (int i = 0; i < 72 * 2; ++i) {
                    float x = 0.0f, y = 0.0f;
                    push(side * deg, &x, &y);
                    horse.Step(aim.Update(x, y, horse.heading, dt, tuning), 0.0f, dt);
                }
                const float turn = wrap(horse.heading);
                Check("a push to the left turns left", turn > 0.0f);
                Check("further to the side turns more", turn > lastTurn);
                lastTurn = turn;
                Check("it is turning", aim.state() == RideAim::State::Turning);
            }
            Check("a full push to the side turns as fast as the horse can",
                  lastTurn > 130.0f * deg && lastTurn < 190.0f * deg);
            // The power 1.25 of the share past the band (bouts 26 to 28): 45 degrees is
            // ((45-10)/(90-10))^1.25 of the rate.
            Check("the turn rate past the band",
                  std::fabs(tsv::xr::TurnRate(45.0f * deg, tuning) -
                            tuning.rate * std::pow(35.0f / 80.0f, 1.25f)) < 1.0e-4f);
            Check("none within the band", tsv::xr::TurnRate(-9.0f * deg, tuning) == 0.0f);
            Check("a push to the right turns right",
                  tsv::xr::TurnRate(-60.0f * deg, tuning) < 0.0f);
            Check("it starts from nothing at the band",
                  tsv::xr::TurnRate(11.0f * deg, tuning) < 0.03f);
        }
        // Back to straight after a turn: it holds about where the horse is, no further.
        {
            Horse horse;
            RideAim aim;
            float x = 0.0f, y = 0.0f;
            push(90.0f * deg, &x, &y);
            for (int i = 0; i < 72; ++i) {
                horse.Step(aim.Update(x, y, horse.heading, dt, tuning), 0.0f, dt);
            }
            const float before = horse.heading;
            for (int i = 0; i < 72 * 2; ++i) {
                horse.Step(aim.Update(0.0f, 1.0f, horse.heading, dt, tuning), 0.0f, dt);
            }
            Check("after a turn it settles within a few degrees",
                  std::fabs(wrap(horse.heading - before)) < 6.0f * deg);
            Check("and holds", aim.state() == RideAim::State::Straight);
            // The aim never runs far ahead of the horse.
            RideAim ahead;
            ahead.Update(0.0f, 1.0f, 0.0f, dt, tuning);
            for (int i = 0; i < 72 * 3; ++i) {
                ahead.Update(x, y, 0.0f, dt, tuning);  // a horse that does not turn
            }
            Check("the aim stays within the lead",
                  std::fabs(ahead.aim()) <= tuning.lead + 1.0e-4f);
        }
        // Letting go a moment keeps the heading; longer starts a new one.
        {
            RideAim aim;
            aim.Update(0.0f, 1.0f, 0.5f, dt, tuning);
            Check("a small push is left alone",
                  std::isnan(aim.Update(0.05f, 0.1f, 0.6f, 0.2f, tuning)));
            aim.Update(0.0f, 1.0f, 0.6f, dt, tuning);
            Check("a short let-go keeps the heading", std::fabs(aim.aim() - 0.5f) < 1.0e-5f);
            aim.Update(0.0f, 0.0f, 0.6f, 0.2f, tuning);
            aim.Update(0.0f, 0.0f, 0.6f, 0.2f, tuning);
            aim.Update(0.0f, 1.0f, 0.6f, dt, tuning);
            Check("a long let-go starts from the horse", std::fabs(aim.aim() - 0.6f) < 1.0e-5f);
            // Pulling back is HorseBack's, and turning round the old steering's.
            Check("a pull back is left alone",
                  std::isnan(aim.Update(0.1f, -1.0f, 0.6f, dt, tuning)));
            Check("and lets go", aim.state() == RideAim::State::Off);
            Check("a push to the side is not a pull back",
                  std::isfinite(aim.Update(-1.0f, -0.2f, 0.6f, dt, tuning)));
            SteerTuning off;
            off.rate = 0.0f;
            Check("a rate of 0 is off", std::isnan(aim.Update(0.0f, 1.0f, 0.6f, dt, off)));
            Check("no horse is off", std::isnan(aim.Update(0.0f, 1.0f, NAN, dt, tuning)));
            Check("a long gap is off", std::isnan(aim.Update(0.0f, 1.0f, 0.6f, 0.8f, tuning)));
            // Across +-180 degrees.
            RideAim round;
            round.Update(0.0f, 1.0f, 3.1f, dt, tuning);
            float x = 0.0f, y = 0.0f;
            push(90.0f * deg, &x, &y);
            for (int i = 0; i < 36; ++i) {
                round.Update(x, y, 3.1f, dt, tuning);
            }
            Check("the aim wraps past 180 degrees",
                  round.aim() < 0.0f &&
                      std::fabs(wrap(round.aim() - 3.1f)) <= tuning.lead + 1.0e-4f);
        }
        Check("the band's range", tsv::xr::ValidBand(0.0f) && tsv::xr::ValidBand(20.0f) &&
                                      !tsv::xr::ValidBand(-1.0f) && !tsv::xr::ValidBand(60.0f));
        Check("the rate's range", tsv::xr::ValidRate(0.0f) && tsv::xr::ValidRate(90.0f) &&
                                      !tsv::xr::ValidRate(5.0f) && !tsv::xr::ValidRate(400.0f));
        Check("the lead's range", tsv::xr::ValidLead(30.0f) && !tsv::xr::ValidLead(1.0f) &&
                                      !tsv::xr::ValidLead(120.0f));
    }

    std::printf("stickshift: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
