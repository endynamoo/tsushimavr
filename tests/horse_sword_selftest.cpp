// Offline checks for the sword around the horse (src/game/HorseSword.h), with the draw's
// repeated presses (src/game/NativeDraw.h) and the button that draws (src/xr/SwordButtons.h).
//
//   build\bin\horse_sword_selftest.exe

#include <cmath>
#include <cstdio>
#include <string_view>

#include "game/HorseSword.h"

using namespace tsv::horsesword;
using tsv::nativedraw::Holster;
using tsv::nativedraw::State;
using tsv::nativedraw::SwordDraw;
using tsv::xr::DrawButton;
using tsv::xr::SwordButtons;
using tsv::xr::SwordState;
using Pad = tsv::input::GamepadState;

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

void TestParse() {
    Plan plan;
    Check("parse: LB X", Parse("LB X", &plan) && plan.count == 2 &&
                             plan.button[0] == Button::LB && plan.button[1] == Button::X);
    Check("parse: any case, commas and lines",
          Parse(" x,\r\n lb ,Y\trb\n", &plan) && plan.count == 4 && plan.button[0] == Button::X &&
              plan.button[1] == Button::LB && plan.button[2] == Button::Y &&
              plan.button[3] == Button::RB);
    const Plan before = plan;
    Check("parse: unknown refused", !Parse("LB Z", &plan) && plan.count == before.count);
    Check("parse: longer names refused", !Parse("LBX", &plan) && !Parse("XX", &plan));
    Check("parse: empty refused", !Parse("", &plan) && !Parse(" ,\n", &plan));
    Check("parse: too many refused", !Parse("X X X X X X X X X", &plan));
    Check("parse: as many as allowed", Parse("X X X X X X X X", &plan) && plan.count == kMostTries);
    Check("parse: one", Parse("Y", &plan) && plan.count == 1 && plan.button[0] == Button::Y);
    const Plan horse = DefaultHorse();
    Check("default: LB then X", horse.count == 2 && horse.button[0] == Button::LB &&
                                    horse.button[1] == Button::X);
    Check("names", std::string_view(Name(Button::LB)) == "LB" &&
                       std::string_view(Name(Button::RB)) == "RB");
}

void TestDrawPlan() {
    const Plan horse = DefaultHorse();
    {
        DrawPlan plans;  // both off: one LB everywhere, as before
        Check("off: on foot", plans.Update(0, false, 1000, false, false, horse).count == 1);
        Check("off: in the saddle", plans.Update(1, false, 2000, false, false, horse).count == 1);
        Check("off: after the saddle", plans.Update(0, false, 2100, false, false, horse).count == 1 &&
                                           !plans.settling());
    }
    {
        DrawPlan plans;  // dismount_draw.txt
        Check("dismount: never rode, once",
              plans.Update(0, false, 1000, true, false, horse).count == 1 && !plans.settling());
        Check("dismount: in the saddle without horse_sword, once",
              plans.Update(1, false, 2000, true, false, horse).count == 1);
        const Plan off = plans.Update(0, true, 2100, true, false, horse);  // jumped off
        Check("dismount: in the air, LB again and again",
              off.count == kSettleTries && off.button[0] == Button::LB &&
                  off.button[kSettleTries - 1] == Button::LB && plans.settling());
        plans.Update(0, true, 2900, true, false, horse);  // still in the air
        Check("dismount: landed, still settling",
              plans.Update(0, false, 3000, true, false, horse).count == kSettleTries);
        Check("dismount: until 3 s after the air",
              plans.Update(0, false, 2900 + kSettleMs - 1, true, false, horse).count ==
                  kSettleTries);
        Check("dismount: then once again",
              plans.Update(0, false, 2900 + kSettleMs, true, false, horse).count == 1 &&
                  !plans.settling());
        Check("dismount: unknown is not settling",
              plans.Update(-1, false, 9000, true, false, horse).count == 1 && !plans.settling());
    }
    {
        DrawPlan plans;  // horse_sword.txt
        const Plan saddle = plans.Update(1, false, 1000, false, true, horse);
        Check("horse: its buttons in the saddle",
              saddle.count == 2 && saddle.button[1] == Button::X);
        Check("horse: once on foot without dismount_draw",
              plans.Update(0, false, 1100, false, true, horse).count == 1);
    }
}

// The scabbard's place: the saddle's own, nothing learned in the air.
void TestHolsters() {
    float hips[16], foot[16], saddle[16], out[16], local[16];
    const auto joint = [](float x, float y, float z, float yaw, float m[16]) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const float v[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, x, y, z, 1};
        for (int i = 0; i < 16; ++i) {
            m[i] = v[i];
        }
    };
    joint(0, 0, 95, 0, hips);
    joint(20, -15, 75, 0.1f, local);
    tsv::nativedraw::Compose(local, hips, foot);
    joint(10, -25, 85, 0.6f, local);  // in the saddle: 15 cm and 29 deg away
    tsv::nativedraw::Compose(local, hips, saddle);
    const float dt = 1.0f / 72.0f;
    for (const bool split : {false, true}) {
        Holsters holsters;
        for (int i = 0; i < 720; ++i) {  // 10 s on foot
            holsters.Update(split, 0, true, false, dt, hips, foot, out);
        }
        Check("holsters: learned on foot", tsv::nativesword::Distance(out, foot) < 0.1f);
        for (int i = 0; i < 2160; ++i) {  // 30 s in the saddle
            holsters.Update(split, 1, true, false, dt, hips, saddle, out);
        }
        Check("holsters: in the saddle, its place", tsv::nativesword::Distance(out, saddle) < 0.5f);
        Check("holsters: which", holsters.which() == (split ? Holsters::Which::Saddle
                                                            : Holsters::Which::Foot));
        // The jump off: in the air the game swings it about.
        for (int i = 0; i < 72; ++i) {
            holsters.Update(split, 0, true, true, dt, hips, saddle, out);
        }
        // Landed, 1 s later.
        for (int i = 0; i < 72; ++i) {
            holsters.Update(split, 0, true, false, dt, hips, foot, out);
        }
        const float away = tsv::nativesword::Distance(out, foot);
        if (split) {
            Check("holsters: split, on foot at once after the horse", away < 0.1f);
        } else {
            Check("holsters: one place, still the saddle's after the horse (the old way)",
                  away > 5.0f);
        }
    }
    {
        Holsters holsters;  // first time in the saddle: the game's until learned
        Check("holsters: saddle unknown without learning",
              !holsters.Update(true, 1, false, false, dt, hips, saddle, out));
        Check("holsters: then learned", holsters.Update(true, 1, true, false, dt, hips, saddle, out));
        Check("holsters: foot not known yet",
              !holsters.Update(true, 0, true, true, dt, hips, foot, out));
        Check("holsters: unknown riding learns nothing",
              !holsters.Update(true, -1, true, false, dt, hips, foot, out));
    }
}

// A pretend game that draws only on the press given by `drawsOn` (-1 never).
struct Player {
    SwordDraw draw;
    SwordDraw::Input in;
    SwordDraw::Output out;
    int drawsOn = 0;
    int presses = 0;
    int lastTry = -1;

    Player() {
        in.now = 100000;
        in.dt = 1.0f / 72.0f;
        in.drawn = 0;
        in.valid[0] = in.valid[1] = true;
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < 3; ++i) {
                in.at[side][i] = tsv::nativedraw::kGrab[side][i];
            }
        }
        in.leftHand[0] = in.leftHand[5] = in.leftHand[10] = in.leftHand[15] = 1.0f;
        Run(50);
    }

    void Once() {
        in.now += 14;
        const SwordDraw::Output before = out;
        out = draw.Update(in);
        if (out.pressDraw && (!before.pressDraw || out.drawTry != before.drawTry)) {
            ++presses;
            lastTry = out.drawTry;
            if (out.drawTry == drawsOn) {
                in.drawn = 1;
            }
        }
    }

    void Run(int ms) {
        for (int t = 0; t < ms; t += 14) {
            Once();
        }
    }

    void Pull() {
        in.grip[1] = true;
        Run(50);
        for (int i = 0; i < 10; ++i) {
            in.at[1][2] -= 2.0f;
            Once();
        }
    }
};

void TestTries() {
    {
        Player p;  // as before: once, and given up after 0.8 s
        p.drawsOn = -1;
        p.Pull();
        Check("tries: one press starts it", p.out.state == State::Drawing && p.presses == 1);
        p.Run(780);
        Check("tries: one only", p.presses == 1);
        p.Run(100);
        Check("tries: refused after 0.8 s", p.out.state == State::Stored && !p.out.hold[1]);
    }
    {
        Player p;  // after the horse: the game takes the fourth press
        p.in.tries = kSettleTries;
        p.drawsOn = 3;
        p.Pull();
        p.Run(1000);
        Check("tries: drawn on the fourth press", p.presses == 4 && p.lastTry == 3 &&
                                                       p.out.state != State::Drawing &&
                                                       p.out.state != State::Stored);
        Check("tries: still held", p.out.hold[1] || p.out.state == State::Held);
    }
    {
        Player p;  // all refused
        p.in.tries = kSettleTries;
        p.drawsOn = -1;
        p.Pull();
        p.Run(1900);
        Check("tries: still waiting before the last one's 0.8 s",
              p.out.state == State::Drawing && p.presses == kSettleTries);
        p.Run(300);
        Check("tries: refused after all of them", p.out.state == State::Stored &&
                                                      p.presses == kSettleTries &&
                                                      !p.out.pressDraw);
    }
    {
        Player p;  // in the saddle, LB then X: X draws it
        p.in.tries = 2;
        p.drawsOn = 1;
        p.Pull();
        p.Run(600);
        Check("tries: the second button drew it", p.presses == 2 && p.lastTry == 1 &&
                                                       p.out.state != State::Stored);
    }
}

void TestButtons() {
    SwordButtons buttons;
    SwordState sword;
    sword.known = sword.stored = sword.moving = true;
    sword.draw = true;
    for (const DrawButton with : {DrawButton::LB, DrawButton::X, DrawButton::Y, DrawButton::RB}) {
        sword.drawWith = with;
        Pad pad;
        buttons.Update(sword, &pad);
        Check("buttons: the draw presses its button",
              pad.leftShoulder == (with == DrawButton::LB) && pad.x == (with == DrawButton::X) &&
                  pad.y == (with == DrawButton::Y) &&
                  pad.rightShoulder == (with == DrawButton::RB));
    }
    sword.draw = false;
    sword.drawWith = DrawButton::X;
    Pad pad;
    pad.x = true;
    buttons.Update(sword, &pad);
    Check("buttons: the player's X still cannot draw it", !pad.x);
}

}  // namespace

int main() {
    TestParse();
    TestDrawPlan();
    TestHolsters();
    TestTries();
    TestButtons();
    std::printf("horse_sword_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
