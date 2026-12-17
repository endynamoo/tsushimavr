// Offline checks for Sumigakure, the onryō's ink smoke (src/game/Sumigakure.h; docs/JUTSU-TREE.md 2.3):
// sumigakure.txt, how long it lasts, what ends it, the enemies' noticing in it, its look and its wisps.
//
//   build\bin\sumigakure_selftest.exe

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#include "game/Sneak.h"
#include "game/Sumigakure.h"

namespace su = tsv::sumigakure;
namespace rl = tsv::realm;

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

bool Near(double a, double b, double within) { return std::fabs(a - b) <= within; }

void TestSettings() {
    Check("file: none is the old Kemuri", !su::Parse(false, "").on);
    const su::Settings d = su::Parse(true, "");
    Check("file: empty is Sumigakure with its defaults",
          d.on && Near(d.timeS, 8.0, 1e-6) && Near(d.notice, 0.05, 1e-6) && Near(d.nearCm, 200.0, 1e-3) && d.sprintEnds &&
              d.strikeEnds && Near(d.edge, 0.35, 1e-6) && d.hands && d.wisps == 16 && d.rank == 1 && d.badLines == 0);
    Check("file: `off`", !su::Parse(true, "off\n").on && su::Parse(true, "on\n").on);
    const su::Settings s = su::Parse(true, "time 10\nnotice 0.2\nnear 3.5  # metres\nsprint 0\nstrike 0\nedge=0.5\n"
                                           "hands 0\nwisps 8\nRANK 2\n");
    Check("file: every word", s.on && Near(s.timeS, 10.0, 1e-6) && Near(s.notice, 0.2, 1e-6) &&
                                  Near(s.nearCm, 350.0, 1e-3) && !s.sprintEnds && !s.strikeEnds && Near(s.edge, 0.5, 1e-6) &&
                                  !s.hands && s.wisps == 8 && s.rank == 2 && s.badLines == 0);
    const su::Settings bad = su::Parse(true, "time 0\nnotice 2\nnear -1\nwisps 99\nrank 4\nink\ntime 5 s\n");
    Check("file: out of range or unknown: the defaults kept, counted",
          bad.on && Near(bad.timeS, 5.0, 1e-6) && Near(bad.notice, 0.05, 1e-6) && Near(bad.nearCm, 200.0, 1e-3) &&
              bad.wisps == 16 && bad.rank == 1 && bad.badLines == 6 && bad.firstBad == "time 0");
}

void TestDuration() {
    su::Settings s = su::Parse(true, "");
    Check("time: 8 s with one hand", su::DurationMs(s, 1.0f) == 8000);
    Check("time: 12 s with two", su::DurationMs(s, 1.5f) == 12000);
    Check("time: a power that means nothing: one hand's", su::DurationMs(s, std::numeric_limits<float>::infinity()) == 8000);
    s.rank = 2;
    Check("time: II 14 s", su::DurationMs(s, 1.0f) == 14000);
    s.timeS = 20.0f;
    Check("time: II never shortens the file's", su::DurationMs(s, 1.0f) == 20000);
}

su::Cloak::In At(uint64_t now) {
    su::Cloak::In in;
    in.now = now;
    in.speed = 200.0f;
    return in;
}

void TestCloak() {
    su::Settings s = su::Parse(true, "");
    su::Cloak c;
    Check("cloak: down at first", !c.up() && c.Update(At(1000), s) == su::End::None);
    c.Begin(1000, 8000);
    Check("cloak: up", c.up() && c.openAt() == 1000 && c.until() == 9000 && c.closeAt() == 0);
    Check("cloak: goes on", c.Update(At(5000), s) == su::End::None && c.up());
    Check("cloak: ends at its time, once", c.Update(At(9000), s) == su::End::Time && !c.up() && c.closeAt() == 9000 &&
                                               !c.cut() && c.Update(At(9100), s) == su::End::None);
    c.Begin(10000, 8000);
    su::Cloak::In in = At(10200);
    in.struck = true;
    Check("cloak: the last swing's hit does not end it", c.Update(in, s) == su::End::None);
    in.now = 10600;
    Check("cloak: a strike ends it", c.Update(in, s) == su::End::Struck);
    su::Settings kept = s;
    kept.strikeEnds = false;
    c.Begin(11000, 8000);
    in.now = 12000;
    Check("cloak: `strike 0`", c.Update(in, kept) == su::End::None);
    in = At(12100);
    in.cast = true;
    Check("cloak: another art ends it", c.Update(in, s) == su::End::Cast);
    // A sprint, when it lasts.
    c.Begin(20000, 8000);
    in = At(21000);
    in.speed = 600.0f;
    Check("cloak: a blink is no sprint", c.Update(in, s) == su::End::None);
    in.now = 21100;
    in.speed = 200.0f;
    c.Update(in, s);
    in.speed = 600.0f;
    in.now = 21400;
    Check("cloak: the sprint's time starts over", c.Update(in, s) == su::End::None);
    in.now = 21700;
    Check("cloak: not yet a sprint", c.Update(in, s) == su::End::None);
    in.now = 21760;
    Check("cloak: a sprint ends it", c.Update(in, s) == su::End::Sprint);
    su::Settings two = s;
    two.rank = 2;
    c.Begin(30000, 14000);
    in.now = 31000;
    c.Update(in, two);
    in.now = 33000;
    Check("cloak: II a sprint does not", c.Update(in, two) == su::End::None);
    // A cast again: its time starts over, the ink stays in.
    c.Begin(34000, 8000);
    Check("cloak: cast again", c.openAt() == 30000 && c.until() == 42000);
    in = At(34100);
    in.dead = true;
    Check("cloak: gone at once when the onryo falls", c.Update(in, s) == su::End::Dead && c.cut());
    c.Begin(50000, 8000);
    in = At(51000);
    in.scene = true;
    Check("cloak: gone at once in a cutscene", c.Update(in, s) == su::End::Scene && c.cut());
    c.Begin(60000, 8000);
    in = At(61000);
    in.on = false;
    Check("cloak: its file gone", c.Update(in, s) == su::End::Off);
    in = At(70000);
    c.Begin(70000, 8000);
    in.now = 72000;
    in.speed = -1.0f;
    Check("cloak: a speed not known is no sprint", c.Update(in, s) == su::End::None);
    Check("cloak: its sprint is the sneaking's", Near(su::kSprintCmS, tsv::sneak::kSprintSpeed, 1e-3));
}

void TestNotice() {
    Check("notice: far: the ink's", Near(su::NoticeIn(0.5f, 0.05f, 900.0f, 200.0f), 0.05, 1e-6));
    Check("notice: within 2 m: as always", Near(su::NoticeIn(0.5f, 0.05f, 150.0f, 200.0f), 0.5, 1e-6));
    Check("notice: never raised", Near(su::NoticeIn(0.1f, 0.4f, 900.0f, 200.0f), 0.1, 1e-6));
    Check("notice: a distance not read is far", Near(su::NoticeIn(0.5f, 0.05f, NAN, 200.0f), 0.05, 1e-6));
    Check("notice: nonsense changes nothing", Near(su::NoticeIn(0.5f, NAN, 900.0f, 200.0f), 0.5, 1e-6));
    Check("notice: 0 stops it", su::NoticeIn(0.5f, 0.0f, 900.0f, 200.0f) == 0.0f);
}

void TestLook() {
    Check("ink: in smoothly", su::InkWeight(1000, 0, false, 1000) == 0.0f && su::InkWeight(1000, 0, false, 1175) > 0.4f &&
                                  Near(su::InkWeight(1000, 0, false, 1400), 1.0, 1e-6));
    Check("ink: out slower", su::InkWeight(1000, 9000, false, 9350) > 0.4f && su::InkWeight(1000, 9000, false, 9701) == 0.0f);
    Check("ink: a cut is at once", su::InkWeight(1000, 9000, true, 9001) == 0.0f);
    const su::Settings s = su::Parse(true, "");
    const rl::Look l = su::InkLook(s);
    Check("look: the world itself untouched", l.dark == 0.0f && l.grade[0] == 1.0f && l.grade[1] == 1.0f && l.grade[2] == 1.0f);
    Check("look: the edges and the hands", Near(l.edge, 0.35, 1e-6) && l.inkEdge == 1.0f && l.dim < 1.0f && l.red[0] < 0.1f);
    Check("look: `hands 0`", su::InkLook(su::Parse(true, "hands 0\n")).inkEdge == 0.0f);
    Check("look: the realm's own has no ink on the hands", rl::Look().inkEdge == 0.0f);
    // Through the painter's projection, the same scene in both eyes.
    static rl::Scene scene;
    scene.strength = 1.0f;
    scene.look = l;
    scene.ink = true;
    const float feet[3] = {100.0f, 200.0f, 300.0f};
    scene.particleCount = su::Wisps(feet, s.wisps, 1.5f, scene.particle);
    const float camera[16] = {0.5f, 0, -0.866f, 0, 0, 1, 0, 0, 0.866f, 0, 0.5f, 0, 0, 200.0f, 460.0f, 1};
    static rl::Shown shown;
    Check("look: shown", rl::Project(scene, camera, 1.0f, 1.0f, &shown) && shown.ink && shown.inkEdge == 1.0f &&
                             shown.dark == 0.0f && Near(shown.edge, 0.35, 1e-6) && shown.particleCount == s.wisps);
}

void TestWisps() {
    const float feet[3] = {100.0f, 200.0f, 300.0f};
    rl::Particle a[su::kWispsMost], b[su::kWispsMost];
    Check("wisps: as many as asked", su::Wisps(feet, 16, 2.0f, a) == 16 && su::Wisps(feet, 99, 2.0f, b) == su::kWispsMost &&
                                         su::Wisps(feet, -1, 2.0f, b) == 0);
    su::Wisps(feet, 16, 2.0f, b);
    bool same = true, round = true, low = true, faint = true;
    for (float t = 0.0f; t < 14.0f; t += 0.13f) {
        su::Wisps(feet, 16, t, a);
        for (int i = 0; i < 16; ++i) {
            const float dx = a[i].at[0] - feet[0], dy = a[i].at[1] - feet[1], up = a[i].at[2] - feet[2];
            const float r = std::sqrt(dx * dx + dy * dy);
            round = round && r >= su::kWispRingCm - 0.1f && r < 150.0f;
            low = low && up > 0.0f && up <= su::kWispTopCm && up + a[i].size < 135.0f;
            faint = faint && a[i].alpha >= -1e-4f && a[i].alpha <= 0.6f && a[i].size > 0.0f;
        }
    }
    su::Wisps(feet, 16, 2.0f, a);
    for (int i = 0; i < 16; ++i) same = same && a[i].at[0] == b[i].at[0] && a[i].alpha == b[i].alpha;
    Check("wisps: the same for the same time (both eyes)", same);
    Check("wisps: round the feet, not on them", round);
    Check("wisps: below the eyes", low);
    Check("wisps: never solid", faint);
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("wisps: none without a place or a time", su::Wisps(bad, 16, 1.0f, a) == 0 && su::Wisps(feet, 16, -1.0f, a) == 0);
}

}  // namespace

int main() {
    TestSettings();
    TestDuration();
    TestCloak();
    TestNotice();
    TestLook();
    TestWisps();
    std::printf("sumigakure_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
