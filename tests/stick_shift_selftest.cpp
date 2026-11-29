// Offline checks for the right stick click and D-pad (src/xr/StickShift.h).
//
//   build\bin\stick_shift_selftest.exe

#include <cstdio>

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

    std::printf("stickshift: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
