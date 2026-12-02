// Offline checks for the right stick click and D-pad (src/xr/StickShift.h), and for
// pulling back on the horse (src/xr/HorseBack.h).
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

int main() {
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

    std::printf("stickshift: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
