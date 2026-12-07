// Offline checks for two hands on one weapon (src/game/TwoHand.h): the katana and the tanto,
// either hand first, the hands fitting even on the tanto's short handle, a hand letting go,
// and the direction solved from both hands. Bout 227: "If the hands fit and you can grip them,
// you should be able to two-hand it, even if it's a little tanto."
//
//   build\bin\two_hand_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/TwoHand.h"

using namespace tsv;
namespace w = tsv::weapon;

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

// The katana's hilt (HiltAnchor.h: its end at -20, the right hand to about 6) and the main
// hand's middle at 1.75; the tanto's handle (Tanto.h: about -9.4 to its guard at 0), the hand
// at its middle.
constexpr w::HandleSpan kKatana{-20.0f, 6.0f};
constexpr float kKatanaMain = 1.75f;
constexpr w::HandleSpan kTanto{-9.4f, 0.0f};
constexpr float kTantoMain = -4.7f;

w::TwoHandInput Held(int main, float mainAt) {
    w::TwoHandInput in;
    in.held = true;
    in.main = main;
    in.mainAt = mainAt;
    in.known[0] = in.known[1] = true;
    in.free[0] = in.free[1] = true;
    in.grip[main] = true;
    in.dt = 1.0f / 90.0f;
    return in;
}

void Run(w::TwoHand* t, w::TwoHandInput in, const w::HandleSpan& span, int images,
         w::TwoEvent* last = nullptr) {
    for (int i = 0; i < images; ++i) {
        const w::TwoEvent e = t->Update(in, span);
        if (last && e != w::TwoEvent::None) {
            *last = e;
        }
    }
}

void TestFit() {
    Check("fit: the katana's hilt takes two fists", w::HandsFit(kKatana, kKatanaMain));
    Check("fit: so does the tanto's, the support hand over its pommel end", w::HandsFit(kTanto, kTantoMain));
    const float at = w::SupportSpot(kTanto, kTantoMain, -9.0f);
    Check("fit: the tanto's support spot is a fist below the main hand",
          std::isfinite(at) && at <= kTantoMain - w::kSpread + 1e-4f && at >= kTanto.from - w::kOverhang);
    Check("fit: a handle too short for two fists", !w::HandsFit(w::HandleSpan{-3.0f, 0.0f}, -1.5f));
    const float k = w::SupportSpot(kKatana, kKatanaMain, -12.0f);
    Check("fit: the katana's support where the palm is", std::fabs(k + 12.0f) < 1e-4f);
    const float near = w::SupportSpot(kKatana, kKatanaMain, 0.0f);
    Check("fit: never on the main hand's fist", std::fabs(near - kKatanaMain) >= w::kSpread - 1e-4f);
}

// One rule, whichever hand holds it first: the other hand's grip at the handle joins it.
void TestJoin(const char* what, const w::HandleSpan& span, float mainAt, float palmAt) {
    for (int main = 0; main < 2; ++main) {
        const int other = 1 - main;
        char name[160];
        w::TwoHand t;
        w::TwoHandInput in = Held(main, mainAt);
        in.palm[other][0] = 3.0f;
        in.palm[other][2] = palmAt;
        Run(&t, in, span, 10);
        std::snprintf(name, sizeof(name), "%s, main %d: no grip, no second hand", what, main);
        Check(name, !t.hold());
        in.grip[other] = true;
        w::TwoEvent e = w::TwoEvent::None;
        Run(&t, in, span, 1, &e);
        std::snprintf(name, sizeof(name), "%s, main %d: the other grip at the handle joins", what, main);
        Check(name, e == w::TwoEvent::Joined && t.hold() && t.main() == main && t.support() == other);
        Run(&t, in, span, 30);
        std::snprintf(name, sizeof(name), "%s, main %d: all the way on", what, main);
        Check(name, t.weight() == 1.0f);
        // The support hand lets go: one hand again, smoothly.
        in.grip[other] = false;
        e = w::TwoEvent::None;
        Run(&t, in, span, 1, &e);
        std::snprintf(name, sizeof(name), "%s, main %d: the support hand lets go", what, main);
        Check(name, e == w::TwoEvent::Left && !t.hold() && t.weight() > 0.5f);
        Run(&t, in, span, 40);
        std::snprintf(name, sizeof(name), "%s, main %d: and glides off", what, main);
        Check(name, t.weight() == 0.0f);
        // A grip that went down away from the handle and is brought there joins nothing.
        in.palm[other][0] = 40.0f;
        in.grip[other] = true;
        Run(&t, in, span, 1);
        in.palm[other][0] = 3.0f;
        Run(&t, in, span, 1);
        std::snprintf(name, sizeof(name), "%s, main %d: a grip already down joins nothing", what, main);
        Check(name, !t.hold());
        // Again, then the main hand lets go.
        in.grip[other] = false;
        Run(&t, in, span, 1);
        in.grip[other] = true;
        Run(&t, in, span, 1);
        in.held = false;
        e = w::TwoEvent::None;
        Run(&t, in, span, 1, &e);
        std::snprintf(name, sizeof(name), "%s, main %d: the main hand lets go: one hand", what, main);
        Check(name, e == w::TwoEvent::Left && !t.hold());
    }
}

void TestRefusals() {
    w::TwoHand t;
    w::TwoHandInput in = Held(1, kKatanaMain);
    in.palm[0][0] = 30.0f;
    in.palm[0][2] = -10.0f;
    Run(&t, in, kKatana, 2);
    in.grip[0] = true;
    Run(&t, in, kKatana, 1);
    Check("refuse: a palm 30 cm off the hilt", !t.hold());
    in = Held(1, kKatanaMain);
    in.palm[0][2] = -10.0f;
    in.free[0] = false;
    Run(&t, in, kKatana, 2);
    in.grip[0] = true;
    Run(&t, in, kKatana, 1);
    Check("refuse: a hand that holds something else", !t.hold());
    in = Held(1, kKatanaMain);
    in.held = false;
    in.palm[0][2] = -10.0f;
    Run(&t, in, kKatana, 2);
    in.grip[0] = true;
    Run(&t, in, kKatana, 1);
    Check("refuse: nothing in the main hand", !t.hold());
    // Moved away while gripping: lets go.
    w::TwoHand u;
    in = Held(1, kKatanaMain);
    in.palm[0][2] = -10.0f;
    Run(&u, in, kKatana, 2);
    in.grip[0] = true;
    Run(&u, in, kKatana, 1);
    Check("away: joined", u.hold());
    in.palm[0][0] = 50.0f;
    const char* why = "";
    const w::TwoEvent e = u.Update(in, kKatana, &why);
    Check("away: lets go past 40 cm", e == w::TwoEvent::Left && why[0] != '\0');
    // The weapon passed to the other hand: the two-hand grip ends.
    w::TwoHand v;
    in = Held(1, kKatanaMain);
    in.palm[0][2] = -10.0f;
    Run(&v, in, kKatana, 2);
    in.grip[0] = true;
    Run(&v, in, kKatana, 1);
    in.main = 0;
    Check("pass: ends it", v.Update(in, kKatana) == w::TwoEvent::Left);
}

// The pose from both hands: the main hand's place, the support hand's direction.
void TestAim() {
    const float main[3] = {0, 0, 100}, support[3] = {0, -20, 100};
    float axis[3];
    Check("axis: from the support (behind) to the main hand", w::BothHandsAxis(main, support, 1.75f, -18.25f, axis) &&
                                                                 std::fabs(axis[1] - 1.0f) < 1e-5f);
    Check("axis: on each other: none", !w::BothHandsAxis(main, main, 1.75f, 1.6f, axis));
    const float now[3] = {0, 0, 1}, want[3] = {0, 1, 0};
    float turn[3], angle = 0.0f;
    Check("aim: a quarter turn by the full share", w::AimMain(now, want, 1.0f, turn, &angle) &&
                                                       std::fabs(angle - 1.2f) < 1e-5f);  // capped
    Check("aim: half the share, half the turn", w::AimMain(now, want, 0.5f, turn, &angle) &&
                                                    std::fabs(angle - 0.6f) < 1e-5f);
    const float near[3] = {0, std::sin(0.3f), std::cos(0.3f)};
    w::AimMain(now, near, 1.0f, turn, &angle);
    float v[3] = {now[0], now[1], now[2]};
    w::TurnAbout(turn, angle, v);
    Check("aim: the turned axis is the wanted one", std::fabs(v[1] - near[1]) < 1e-4f && std::fabs(v[2] - near[2]) < 1e-4f);
    Check("aim: no share, no turn", !w::AimMain(now, want, 0.0f, turn, &angle));
}

}  // namespace

int main() {
    TestFit();
    TestJoin("katana", kKatana, kKatanaMain, -12.0f);
    TestJoin("tanto", kTanto, kTantoMain, -11.0f);
    TestRefusals();
    TestAim();
    std::printf("two_hand_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
