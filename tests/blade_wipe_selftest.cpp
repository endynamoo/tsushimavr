// Offline checks for wiping the blade with the left hand (BladeWipe.h). Run:
//   build\bin\blade_wipe_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

#include "game/BladeWipe.h"
#include "game/WeaponBlood.h"

using namespace tsv;
using namespace tsv::bladewipe;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

constexpr float kDt = 1.0f / 72.0f;

Config On() { return Parse(true, ""); }
// Bout 234's strokes by `rate` (bout 240 made one full stroke the whole wipe by default).
Config Gradual() { return Parse(true, "gradual"); }

Input At(float x, float y, float z, bool pinch = true, bool allowed = true) {
    Input in;
    in.allowed = allowed;
    in.pinch = pinch;
    in.palm[0] = x;
    in.palm[1] = y;
    in.palm[2] = z;
    in.dt = kDt;
    return in;
}

// One image with the trigger up, so the next one is a press.
void Open(Wiper& w, const Config& c) { w.Update(At(0.0f, 3.0f, 30.0f, false), c); }

void TestParse() {
    const Config off = Parse(false, "");
    Check("parse: no file is off", !off.on);
    const Config d = Parse(true, "");
    Check("parse: an empty file is on", d.on);
    // Bout 234: the game's clean (SET_BLOOD_LEVEL 0) by default, no game move; drift 14 cm.
    Check("parse: the game's clean by default", d.trigger == Trigger::Clean &&
                                                     Cleans(d.trigger) && !Moves(d.trigger));
    Check("parse: clean", Parse(true, "gesture clean").trigger == Trigger::Clean);
    Check("parse: every trigger but none cleans, only gesture and stow move",
          Cleans(Trigger::Gesture) && Cleans(Trigger::Stow) && !Cleans(Trigger::None) &&
              Moves(Trigger::Gesture) && Moves(Trigger::Stow) && !Moves(Trigger::None));
    Check("parse: default drift 14 cm", Near(d.drift, 14.0f, 1e-6f));
    Check("parse: default done at 70%", Near(d.done, 0.7f, 1e-6f));
    Check("parse: default rate", Near(d.rate, 0.6f, 1e-6f));
    Check("parse: rate", Near(Parse(true, "rate 0.3").rate, 0.3f, 1e-6f));
    Check("parse: rate is limited", Near(Parse(true, "rate 5").rate, 1.0f, 1e-6f) &&
                                        Near(Parse(true, "rate 0").rate, 0.05f, 1e-6f));
    Check("parse: default gesture timing", d.holdMs == 450 && d.stickMs == 150);
    Check("parse: default follow", d.followMs == 1200);
    Check("parse: default shares", Near(d.right, 0.85f, 1e-6f) && Near(d.left, 0.0f, 1e-6f));
    Check("parse: no probe by default", !d.probe);
    const Config c =
        Parse(true, "none\nfollow 900 right 0.5, left 0.3\r\nprobe drift 12 done 0.6 hold 600 stick 200\n");
    Check("parse: none", c.trigger == Trigger::None);
    Check("parse: follow", c.followMs == 900);
    Check("parse: right", Near(c.right, 0.5f, 1e-6f));
    Check("parse: left", Near(c.left, 0.3f, 1e-6f));
    Check("parse: probe", c.probe);
    Check("parse: drift", Near(c.drift, 12.0f, 1e-6f));
    Check("parse: done", Near(c.done, 0.6f, 1e-6f));
    Check("parse: hold and stick", c.holdMs == 600 && c.stickMs == 200);
    const Config wild =
        Parse(true, "drift 99 done 2 hold 1 stick 900 follow 99999 right 7 left -2 stow follow");
    Check("parse: follow is limited", wild.followMs == 5000);
    Check("parse: shares are limited", wild.right == 1.0f && wild.left == 0.0f);
    Check("parse: stow", wild.trigger == Trigger::Stow);
    Check("parse: drift is limited", Near(wild.drift, 25.0f, 1e-6f));
    Check("parse: done is limited", Near(wild.done, 0.9f, 1e-6f));
    Check("parse: the stick is pushed while D-pad right is held",
          wild.holdMs == 150 && wild.stickMs == 100);
    Check("parse: gesture", Parse(true, "stow gesture").trigger == Trigger::Gesture);
    const Config junk = Parse(true, "right abc left nan follow 50 drift x done");
    Check("parse: junk keeps the defaults", Near(junk.right, 0.85f, 1e-6f) && junk.left == 0.0f &&
                                                Near(junk.drift, 14.0f, 1e-6f) &&
                                                Near(junk.done, 0.7f, 1e-6f));
    Check("parse: follow has a floor", junk.followMs == 200);
    Check("parse: low drift has a floor", Near(Parse(true, "drift 1").drift, 4.0f, 1e-6f));
}

void Pose(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    std::memcpy(out, m, sizeof(m));
}

void TestGrip() {
    for (const float side : {1.0f, -1.0f}) {
        for (const float yaw : {0.0f, 0.7f, -2.1f}) {
            float sword[16];
            Pose(yaw, 0.4f, 10.0f, -20.0f, 130.0f, sword);
            nativearms::HandTarget hand{};
            Check("grip: made", Grip(sword, 40.0f, side, &hand));
            float wrist[3], fingers[3], thumb[3];
            Check("grip: the wrist is in the sword's space", nativedraw::ToLocal(hand.wrist, sword, wrist));
            for (int k = 0; k < 3; ++k) {
                fingers[k] = nativearms::Dot(hand.fingers, sword + 4 * k);
                thumb[k] = nativearms::Dot(hand.thumb, sword + 4 * k);
            }
            float palm[3];
            for (int k = 0; k < 3; ++k) {
                palm[k] = wrist[k] + fingers[k] * kPalmAlong;
            }
            Check("grip: the palm on the back, on its side",
                  Near(palm[0], 0.0f, 1e-3f) && Near(palm[1], side * (kBack + kPalmThick), 1e-3f) &&
                      Near(palm[2], 40.0f, 1e-3f));
            Check("grip: the fingers toward the tip", fingers[2] > 0.9f);
            Check("grip: curled over the blade", fingers[1] * side < 0.0f);
            Check("grip: the thumb across the blade", std::fabs(thumb[0]) > 0.99f);
            Check("grip: square", Near(nativearms::Dot(hand.fingers, hand.thumb), 0.0f, 1e-4f));
            Check("grip: unit", Near(nativearms::Dot(hand.fingers, hand.fingers), 1.0f, 1e-4f) &&
                                    Near(nativearms::Dot(hand.thumb, hand.thumb), 1.0f, 1e-4f));
        }
    }
    // The thumb is the left hand's: -Z of a joint whose X is the fingers and Y the palm.
    {
        const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        nativearms::HandTarget hand{};
        Grip(identity, 30.0f, 1.0f, &hand);
        float palm[3] = {0.0f, -1.0f, 0.0f}, z[3];
        const float along = nativearms::Dot(palm, hand.fingers);
        for (int k = 0; k < 3; ++k) {
            palm[k] -= hand.fingers[k] * along;
        }
        nativearms::Normalize(palm);
        nativearms::Cross(hand.fingers, palm, z);
        Check("grip: a left hand", Near(nativearms::Dot(z, hand.thumb), -1.0f, 1e-4f));
    }
    float bad[16] = {2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    nativearms::HandTarget hand{};
    Check("grip: not on a bent sword", !Grip(bad, 30.0f, 1.0f, &hand));
    bad[0] = 1.0f;
    Check("grip: not at NAN", !Grip(bad, std::numeric_limits<float>::quiet_NaN(), 1.0f, &hand));
}

// Slides the palm from z `from` to `to` over `seconds`, `off` cm off the blade's line on
// +Y. Returns the last event that was not None.
Event Slide(Wiper& w, const Config& c, float from, float to, float seconds, float off = 3.0f,
            float* most = nullptr) {
    Event last = Event::None;
    const int steps = static_cast<int>(seconds / kDt);
    for (int i = 1; i <= steps; ++i) {
        const float z = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
        const Event e = w.Update(At(0.0f, off, z), c);
        if (most) {
            *most = std::fmax(*most, w.buzz());
        }
        if (e != Event::None) {
            last = e;
        }
    }
    return last;
}

void TestProject() {
    const float on[3] = {0.0f, 3.0f, 40.0f};
    Check("project: on the line, its height", Near(OffBlade(on), 3.0f, 1e-4f));
    const float side[3] = {6.0f, 8.0f, 40.0f};
    Check("project: off the line", Near(OffBlade(side), 10.0f, 1e-4f));
    const float past[3] = {0.0f, 3.0f, kTip + 4.0f};
    Check("project: past the tip counts", Near(OffBlade(past), 5.0f, 1e-4f));
    const float behind[3] = {0.0f, 0.0f, kGuard - 2.0f};
    Check("project: behind the guard counts", Near(OffBlade(behind), 2.0f, 1e-4f));
    const float nan[3] = {NAN, 0.0f, 30.0f};
    Check("project: NAN is far", OffBlade(nan) > 1.0e8f);
    Check("project: along the blade", Near(Project(on), 40.0f, 1e-4f));
    Check("project: not onto the hilt", Near(Project(behind), kFirst, 1e-4f));
    Check("project: short of the tip", Near(Project(past), kLast, 1e-4f));
    const Config c = On();
    Check("project: done at 70% of the blade", Near(DoneAt(c), kGuard + 0.7f * (kTip - kGuard), 1e-3f));
    Config far = c;
    far.done = 0.9f;
    Check("project: done never past the grip's end", DoneAt(far) <= kLast);
}

void TestTake() {
    const Config c = On();
    Check("names", std::string(StateName(State::Latched)) == "latched" &&
                       std::string(TriggerName(Trigger::None)).rfind("none", 0) == 0 &&
                       std::strstr(TriggerName(Trigger::Clean), "SET_BLOOD_LEVEL") != nullptr);
    {
        Wiper w;
        Open(w, c);
        Check("take: near the blade's flat", w.Update(At(3.0f, 2.0f, 35.0f), c) == Event::Took);
        Check("take: latched", w.holds() && w.state() == State::Latched);
        Check("take: on the side it came from", w.side() == 1.0f);
        Check("take: where it took it", Near(w.slide(), 35.0f, 1e-4f));
        Check("take: a light buzz", w.buzz() >= kBuzzLow && w.buzz() < 0.2f);
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(-1.0f, -3.0f, 35.0f), c);
        Check("take: the other side", w.holds() && w.side() == -1.0f);
    }
    {
        Wiper w;
        Open(w, c);
        Check("take: not at the hilt", w.Update(At(0.0f, 3.0f, 5.0f), c) == Event::None && !w.holds());
    }
    {
        Wiper w;
        Open(w, c);
        Check("take: not far off the blade", w.Update(At(8.0f, 8.0f, 35.0f), c) == Event::None);
    }
    {
        Wiper w;
        Open(w, c);
        Check("take: not too near where it is done",
              w.Update(At(0.0f, 3.0f, DoneAt(c) - kMinTravel + 1.0f), c) == Event::None);
    }
    {
        Wiper w;  // the grip was already held when the hand came
        Check("take: a held grip takes nothing", w.Update(At(0.0f, 3.0f, 35.0f), c) == Event::None);
        Check("take: nor later", w.Update(At(0.0f, 3.0f, 35.0f), c) == Event::None && !w.holds());
    }
    {
        Wiper w;
        Open(w, c);
        Check("take: not when not allowed",
              w.Update(At(0.0f, 3.0f, 35.0f, true, false), c) == Event::None && !w.holds());
    }
    {
        Wiper w;
        const Config off = Parse(false, "");
        Open(w, off);
        Check("take: not when off", w.Update(At(0.0f, 3.0f, 35.0f), off) == Event::None);
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 35.0f), c);
        for (int i = 0; i < 30; ++i) {
            w.Update(At(0.0f, 3.0f, 35.0f), c);
        }
        Check("take: the hand glides on", Near(w.weight(), 1.0f, 1e-4f));
    }
}

void TestLatch() {
    const Config c = On();
    {
        // The hand wanders 8 cm off the line while it slides (bout 162's slips): it stays.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Event e = Event::None;
        for (int i = 1; i <= 36; ++i) {
            const float z = 20.0f + 20.0f * static_cast<float>(i) / 36.0f;
            const float wob = 8.0f * std::sin(static_cast<float>(i) * 0.4f);
            const Event got = w.Update(At(wob * 0.6f, 3.0f + wob * 0.6f, z), c);
            if (got != Event::None) {
                e = got;
            }
        }
        Check("latch: a wandering hand stays on", w.holds() && e == Event::None);
        Check("latch: the shown hand on the line, where the palm projects",
              Near(w.slide(), 40.0f, 1e-3f));
    }
    {
        // Back toward the guard: the hand follows the palm both ways while latched.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        w.Update(At(0.0f, 3.0f, 30.0f), c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Check("latch: back toward the guard follows", Near(w.slide(), 20.0f, 1e-3f) && w.holds());
    }
    {
        // Behind the guard it stops at the first place it may hold.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        w.Update(At(0.0f, 3.0f, kGuard), c);
        Check("latch: not onto the hilt", Near(w.slide(), kFirst, 1e-3f) && w.holds());
    }
    {
        // Sliding fast buzzes more than holding still.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        const float still = w.buzz();
        float most = 0.0f;
        Slide(w, c, 20.0f, 45.0f, 0.4f, 3.0f, &most);
        Check("latch: the buzz grows with the slide", most > still + 0.08f && most <= kBuzzHigh + 1e-4f);
    }
}

void TestRelease() {
    const Config c = On();
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        const Event e = w.Update(At(0.0f, c.drift + 1.0f, 30.0f), c);
        Check("release: drift past the limit lets go", e == Event::Cancelled && !w.holds());
        Check("release: says why", std::string(w.why()) == "the hand drifted off the blade");
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Check("release: drift within the limit holds",
              w.Update(At(0.0f, c.drift - 0.5f, 30.0f), c) == Event::None && w.holds());
    }
    {
        Config loose = Parse(true, "drift 20");
        Wiper w;
        Open(w, loose);
        w.Update(At(0.0f, 3.0f, 25.0f), loose);
        Check("release: the drift is live", w.Update(At(0.0f, 15.0f, 30.0f), loose) == Event::None &&
                                                w.holds());
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        const Event e = w.Update(At(0.0f, 3.0f, 30.0f, false), c);
        Check("release: let go", e == Event::Cancelled && std::string(w.why()) == "let go");
        for (int i = 0; i < 30; ++i) {
            w.Update(At(0.0f, 3.0f, 30.0f, false), c);
        }
        Check("release: the hand glides off", w.weight() == 0.0f && w.buzz() == 0.0f);
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Check("release: lost tracking lets go",
              w.Update(At(NAN, NAN, NAN), c) == Event::Cancelled);
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Check("release: not allowed", w.Update(At(0.0f, 3.0f, 25.0f, true, false), c) ==
                                          Event::Cancelled);
    }
    {
        // Holding still for long: no stall, it stays (no game move runs while sliding).
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Slide(w, c, 25.0f, 25.0f, 3.0f);
        Check("release: a still hand stays on", w.holds() && w.state() == State::Latched);
    }
}

// One stroke: back to `low`, then up to `high` in `seconds`. Returns the last event.
Event Stroke(Wiper& w, const Config& c, float seconds, float low = 20.0f, float high = 66.0f,
             float off = 3.0f) {
    Slide(w, c, w.slide(), low, 0.15f, off);
    return Slide(w, c, low, high, seconds, off);
}

void TestRemoved() {
    Check("removed: fast takes the rate", Near(Removed(kFastSpeed, 0.6f), 0.6f, 1e-5f));
    Check("removed: faster still the rate", Near(Removed(500.0f, 0.6f), 0.6f, 1e-5f));
    Check("removed: half speed half", Near(Removed(kFastSpeed * 0.5f, 0.6f), 0.3f, 1e-5f));
    Check("removed: slow has a floor", Near(Removed(5.0f, 0.6f), 0.6f * kSlowShare, 1e-5f));
    Check("removed: no speed the floor", Near(Removed(0.0f, 0.6f), 0.6f * kSlowShare, 1e-5f) &&
                                             Near(Removed(NAN, 0.6f), 0.6f * kSlowShare, 1e-5f));
    Check("removed: grows with speed",
          Removed(30.0f, 0.6f) < Removed(60.0f, 0.6f) && Removed(60.0f, 0.6f) < Removed(100.0f, 0.6f));
    Check("removed: scales with the rate", Near(Removed(60.0f, 1.0f), 2.0f * Removed(60.0f, 0.5f), 1e-5f));
    // The owner: a fast wipe cleans in one or two strokes, a slow one takes several.
    const auto strokes = [](float speed, float rate) {
        int n = 0;
        for (float blood = 1.0f; blood > 1.0e-4f && n < 100; ++n) {
            blood -= Removed(speed, rate);
        }
        return n;
    };
    Check("removed: fast is two strokes", strokes(150.0f, 0.6f) == 2);
    Check("removed: a fast one with rate 1", strokes(150.0f, 1.0f) == 1);
    Check("removed: slow is several", strokes(30.0f, 0.6f) >= 5 && strokes(30.0f, 0.6f) <= 8);
}

void TestComplete() {
    const Config c = Gradual();
    {
        // Two fast strokes (46 cm in 0.25 s: 184 cm/s).
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Check("complete: not before the stroke's end", Slide(w, c, 20.0f, DoneAt(c) - 1.0f, 0.2f) == Event::None);
        Check("complete: progress shows", w.progress(c) > 0.9f && w.progress(c) < 1.0f);
        Check("complete: the first stroke takes some",
              Slide(w, c, DoneAt(c) - 1.0f, DoneAt(c) + 0.5f, 0.02f) == Event::Stroke);
        Check("complete: some blood left", w.blood() < 1.0f && w.blood() > 0.0f &&
                                               w.state() == State::Latched && w.strokes() == 1);
        Check("complete: a light stroke tick", w.tick() >= kStrokeTickLow && w.tick() <= kStrokeTickHigh);
        Check("complete: no share yet", w.share() == 0.0f);
        Check("complete: staying up there takes nothing more",
              Slide(w, c, DoneAt(c) + 0.5f, kLast, 0.3f) == Event::None && w.strokes() == 1);
        Check("complete: the second fast stroke is the last", Stroke(w, c, 0.25f) == Event::Finished);
        Check("complete: done", w.state() == State::Done && w.blood() == 0.0f && w.progress(c) == 1.0f);
        Check("complete: a crisp tick", w.tick() == kTickStrength);
        Check("complete: no slide buzz once done", w.buzz() == 0.0f);
        Slide(w, c, 66.0f, 66.0f, 0.1f);
        Check("complete: the tick is short", w.tick() == 0.0f);
        Check("complete: the game's share comes in", w.share() > 0.3f);
        Check("complete: the hand stays on", w.holds() && w.weight() > 0.99f);
        Slide(w, c, 66.0f, 66.0f, 2.0f);
        Check("complete: the arms come back after follow", w.share() < 0.05f);
        Check("complete: still on until let go", w.holds());
        Check("complete: let go, no cancel",
              w.Update(At(0.0f, 3.0f, 50.0f, false), c) == Event::None && !w.holds());
        Check("complete: the next blood is whole", w.blood() == 1.0f && w.strokes() == 0);
        Check("complete: nothing again with the trigger up",
              w.Update(At(0.0f, 3.0f, 25.0f, false), c) == Event::None && !w.holds());
        Check("complete: a new pinch takes again", w.Update(At(0.0f, 3.0f, 25.0f), c) == Event::Took);
    }
    {
        // Slow strokes (46 cm in 1.5 s: 31 cm/s) take several, each a smaller tick.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        int n = 0;
        float tick = 0.0f;
        while (w.state() == State::Latched && n < 20) {
            const Event e = Stroke(w, c, 1.5f, 20.0f, DoneAt(c) + 0.3f);
            if (e == Event::Stroke && n == 0) {
                tick = w.tick();
            }
            ++n;
        }
        Check("complete: slow takes several strokes", n >= 5 && n <= 8 && w.state() == State::Done);
        Check("complete: a slow stroke's tick is lighter", tick > 0.0f && tick < kStrokeTickLow + 0.1f);
    }
    {
        // Wobbling 8 cm off the line all the way: the strokes still count (bout 162).
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Stroke(w, c, 0.25f, 20.0f, 66.0f, 8.0f);
        Check("complete: with drift", Stroke(w, c, 0.25f, 20.0f, 66.0f, 8.0f) == Event::Finished);
    }
    {
        // A stroke needs the hand back near the guard first: wiggling at the top counts once.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Slide(w, c, 20.0f, 66.0f, 0.25f);
        Slide(w, c, 66.0f, 58.0f, 0.1f);
        Slide(w, c, 58.0f, 66.0f, 0.1f);
        Check("complete: no stroke without going back", w.strokes() == 1);
    }
    {
        Config near = Parse(true, "done 0.5 rate 1");
        Wiper w;
        Open(w, near);
        w.Update(At(0.0f, 3.0f, 20.0f), near);
        Check("complete: the fraction and rate are live",
              Slide(w, near, 20.0f, kGuard + 0.5f * (kTip - kGuard) + 0.5f, 0.15f) == Event::Finished);
    }
    {
        // Once done, the game's move may swing the blade: a larger drift is kept.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Stroke(w, c, 0.2f);
        Stroke(w, c, 0.2f);
        Check("complete: done for the swing", w.state() == State::Done);
        Check("complete: the swing does not drop it",
              w.Update(At(0.0f, 30.0f, 65.0f), c) == Event::None && w.holds());
        Check("complete: far off it lets go, quietly",
              w.Update(At(0.0f, 60.0f, 65.0f), c) == Event::None && !w.holds());
    }
    {
        // Let go half way: the blood taken stays taken.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Stroke(w, c, 0.25f);
        const float left = w.blood();
        w.Update(At(0.0f, 3.0f, 40.0f, false), c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Check("complete: the blood left is kept between pinches", w.holds() && w.blood() == left);
    }
}

void TestShares() {
    Config c = On();
    c.trigger = Trigger::Gesture;  // a game move follows (the default clean has none)
    c.right = 0.5f;
    c.left = 0.2f;
    Wiper w;
    Open(w, c);
    w.Update(At(0.0f, 3.0f, 20.0f), c);
    Stroke(w, c, 0.2f);
    Stroke(w, c, 0.2f);
    Slide(w, c, 66.0f, 66.0f, 0.4f);
    Check("shares: right", Near(w.rightShare(c), 0.5f * w.share(), 1e-5f) && w.share() > 0.9f);
    Check("shares: left", Near(w.leftShare(c), 0.2f * w.share(), 1e-5f));
    Config none = c;
    none.trigger = Trigger::None;
    Check("shares: none keeps the arms", w.rightShare(none) == 0.0f && w.leftShare(none) == 0.0f);
    Config clean = c;
    clean.trigger = Trigger::Clean;
    Check("shares: the clean keeps the arms", w.rightShare(clean) == 0.0f &&
                                                  w.leftShare(clean) == 0.0f);
    Check("shares: arm control", Near(ArmControl(1.0f, 0.25f), 0.75f, 1e-6f) &&
                                     ArmControl(0.5f, 2.0f) == 0.0f &&
                                     Near(ArmControl(2.0f, NAN), 1.0f, 1e-6f));
    // A long gap (a menu) does not glide.
    Wiper g;
    Open(g, c);
    g.Update(At(0.0f, 3.0f, 20.0f), c);
    Input gap = At(0.0f, 3.0f, 20.0f);
    gap.dt = 2.0f;
    g.Update(gap, c);
    Check("shares: a gap snaps the hand on", g.weight() == 1.0f);
}

// Bout 234: a strip of the katana's real blood every kStripStep cm the hand slides.
void TestStrips() {
    const Config c = On();
    Check("strips: strength by speed", Near(StripStrength(kFastSpeed * 2.0f), 1.0f, 1e-6f) &&
                                           Near(StripStrength(kFastSpeed * 0.5f), 0.5f, 1e-6f) &&
                                           Near(StripStrength(1.0f), kStripSlow, 1e-6f) &&
                                           Near(StripStrength(NAN), kStripSlow, 1e-6f));
    Wiper w;
    Open(w, c);
    Check("strips: none at the take", w.Update(At(0.0f, 3.0f, 20.0f), c) == Event::Took &&
                                          std::isnan(w.stripZ()) && w.strips() == 0);
    // Slide 20 -> 50 cm in 0.5 s (60 cm/s): a strip every 3 cm, each where the hand is.
    int count = 0;
    float first = NAN, lastZ = NAN, strength = 0.0f;
    bool apart = true;
    const int steps = static_cast<int>(0.5f / kDt);
    for (int i = 1; i <= steps; ++i) {
        const float z = 20.0f + 30.0f * static_cast<float>(i) / static_cast<float>(steps);
        w.Update(At(0.0f, 3.0f, z), c);
        if (std::isfinite(w.stripZ())) {
            if (std::isfinite(lastZ)) apart = apart && w.stripZ() - lastZ >= kStripStep - 1e-4f;
            if (!std::isfinite(first)) first = w.stripZ();
            lastZ = w.stripZ();
            strength = w.stripStrength();
            apart = apart && Near(w.stripZ(), z, 1e-4f);
            ++count;
        }
    }
    Check("strips: about one every 3 cm along the slide", count >= 8 && count <= 10 &&
                                                              w.strips() == count);
    Check("strips: at the hand, 3 cm or more apart", apart && first >= 20.0f + kStripStep - 1e-3f &&
                                                         lastZ <= 50.0f + 1e-3f);
    Check("strips: a 60 cm/s slide, about half strength", strength > 0.3f && strength < 0.6f);
    // Back toward the guard: strips too (the hand wipes both ways).
    const int before = w.strips();
    Slide(w, c, 50.0f, 35.0f, 0.2f);
    Check("strips: back down the blade too", w.strips() >= before + 4);
    // Holding still: none.
    const int still = w.strips();
    Slide(w, c, 35.0f, 35.0f, 0.5f);
    Check("strips: none while still", w.strips() == still && std::isnan(w.stripZ()));
    // Let go: none, and the count starts again at the next take.
    w.Update(At(0.0f, 3.0f, 35.0f, false), c);
    Check("strips: none once let go", w.strips() == 0 && std::isnan(w.stripZ()) && !w.holds());
    // Not allowed (a game move): none.
    Wiper n;
    Open(n, c);
    n.Update(At(0.0f, 3.0f, 20.0f), c);
    n.Update(At(0.0f, 3.0f, 40.0f, true, false), c);
    Check("strips: none when not allowed", std::isnan(n.stripZ()) && n.strips() == 0);
    // A finished wipe: DONE asks for the clean, the strips stop.
    Wiper d;
    Open(d, c);
    d.Update(At(0.0f, 3.0f, 20.0f), c);
    Event e = Event::None;
    for (int k = 0; k < 20 && e != Event::Finished; ++k) e = Stroke(d, c, 0.2f);
    Check("strips: the wipe finishes (then the clean)", e == Event::Finished &&
                                                           d.state() == State::Done);
    const int done = d.strips();
    Slide(d, c, 60.0f, 30.0f, 0.3f);
    Check("strips: none once done", d.strips() == done);
}

// Bout 240 (the owner: "cleans the hilt, but it doesn't clean the actual blade"): the log's
// strokes all left the blade by drift at 46% to 71% (41 to 57 cm), the strips ran Z 18 to 47 at
// the palm only, and the blood sits at Z 34 to 80.
void TestBout240() {
    const Config c = On();
    Check("bout 240: full by default, `gradual` turns it off, `full` back on",
          c.full && !Gradual().full && Parse(true, "gradual full").full);
    // The bout's take: pinched at 16 cm, slid to 43.5 cm, the palm drifting off to 14.6 cm.
    {
        Wiper w;
        Open(w, c);
        Check("bout 240: the take at 16 cm", w.Update(At(0.0f, 3.0f, 16.1f), c) == Event::Took);
        Slide(w, c, 16.1f, 43.5f, 0.5f, 8.0f);
        Check("bout 240: half way and more", w.progress(c) >= kSweepShare);
        const Event e = w.Update(At(0.0f, 14.6f, 44.0f), c);
        Check("bout 240: swept off toward the tip: a full stroke, DONE (the clean)",
              e == Event::Finished && w.fullStroke() && !w.holds());
        Check("bout 240: says it was swept off",
              std::string(w.why()) == "swept off the blade toward the tip");
        Check("bout 240: wipes on from the hand to the tip", Near(w.sweepFrom(), 43.5f, 1e-3f));
        float z[16];
        const int n = SweepStrips(w.sweepFrom(), z, 16);
        Check("bout 240: the sweep reaches the tip, a strip every 6 cm",
              n >= 7 && Near(z[0], 43.5f, 1e-3f) && Near(z[n - 1], kTip, 1e-3f) &&
                  z[1] - z[0] <= kSweepStep + 1e-3f);
        Check("bout 240: the next take has the whole blood again", w.blood() == 1.0f);
    }
    // Leaving early (under kSweepShare) or going back toward the guard: a cancel, no sweep.
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 22.1f), c);
        Slide(w, c, 22.1f, 35.0f, 0.3f);
        const Event e = w.Update(At(0.0f, 15.0f, 36.0f), c);
        Check("bout 240: off at 32% of the stroke: a cancel", e == Event::Cancelled &&
                                                                  std::isnan(w.sweepFrom()));
    }
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Slide(w, c, 20.0f, 50.0f, 0.3f);
        Slide(w, c, 50.0f, 45.0f, 0.1f);  // back toward the guard
        const Event e = w.Update(At(0.0f, 15.0f, 45.0f), c);
        Check("bout 240: off while going back: a cancel", e == Event::Cancelled);
    }
    {
        // Tracking lost is not a sweep.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Slide(w, c, 20.0f, 50.0f, 0.3f);
        Check("bout 240: tracking lost: a cancel", w.Update(At(NAN, NAN, NAN), c) == Event::Cancelled);
    }
    {
        // Let go while sliding tipward past half the stroke: swept off too.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Slide(w, c, 20.0f, 50.0f, 0.3f);
        const Event e = w.Update(At(0.0f, 3.0f, 51.0f, false), c);
        Check("bout 240: let go sweeping off the tip: DONE", e == Event::Finished &&
                                                                 std::isfinite(w.sweepFrom()));
    }
    // One full stroke to DoneAt, at any speed: DONE, the whole blade cleaned.
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        Slide(w, c, 20.0f, DoneAt(c) - 0.3f, 2.0f);  // slow: 21 cm/s
        const Event e = w.Update(At(0.0f, 3.0f, DoneAt(c) + 0.1f), c);
        Check("bout 240: one slow full stroke is DONE", e == Event::Finished &&
                                                            w.state() == State::Done &&
                                                            w.blood() == 0.0f &&
                                                            std::string(w.why()) == "a full stroke");
    }
    {
        // Even with blood.txt's blade amount (2.5), which made it five strokes or more.
        Config heavy = c;
        heavy.amount = 2.5f;
        Wiper w;
        Open(w, heavy);
        w.Update(At(0.0f, 3.0f, 20.0f), heavy);
        Check("bout 240: blood.txt's 2.5: still one full stroke",
              Slide(w, heavy, 20.0f, DoneAt(heavy) + 0.5f, 0.3f) == Event::Finished);
    }
    {
        // A stroke from high up (the top half) is not a full one: it takes by `rate`.
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, kFullFrom + 4.0f), c);
        const Event e = Slide(w, c, kFullFrom + 4.0f, DoneAt(c) + 0.5f, 0.1f);
        Check("bout 240: a short stroke from the top half takes some", e == Event::Stroke &&
                                                                           !w.fullStroke() &&
                                                                           w.blood() < 1.0f &&
                                                                           w.blood() > 0.0f);
        Check("bout 240: and wipes on to the tip", Near(w.sweepFrom(), DoneAt(c) + 0.5f, 0.6f));
    }
    {
        // Gradual: a stroke to DoneAt takes by `rate` and still wipes on to the tip.
        const Config g = Gradual();
        Wiper w;
        Open(w, g);
        w.Update(At(0.0f, 3.0f, 20.0f), g);
        const Event e = Slide(w, g, 20.0f, DoneAt(g) + 0.5f, 0.2f);
        Check("bout 240: gradual: a stroke, not DONE", e == Event::Stroke && w.blood() > 0.0f);
        Check("bout 240: gradual: it wipes on to the tip too", std::isfinite(w.sweepFrom()));
    }
    // The strips cover the hand: the palm and the fingers (tipward), every kStripStep.
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 20.0f), c);
        bool both = false, ahead = true;
        float most = 0.0f;
        const int steps = static_cast<int>(0.5f / kDt);
        for (int i = 1; i <= steps; ++i) {
            const float z = 20.0f + 27.0f * static_cast<float>(i) / static_cast<float>(steps);
            w.Update(At(0.0f, 3.0f, z), c);
            if (w.stripCount() == 2) {
                both = true;
                ahead = ahead && Near(w.stripAt(1) - w.stripAt(0), kFingerReach, 1e-3f) &&
                        Near(w.stripAt(0), w.stripZ(), 1e-6f);
                most = std::fmax(most, w.stripAt(1));
            }
        }
        Check("bout 240: a strip at the palm and one at the fingers", both && ahead);
        // The bout's slide (to 47 cm) now reaches 55 cm, where the blood gathers from 34.
        Check("bout 240: the fingers reach past the palm", most >= 47.0f + kFingerReach - kStripStep);
        Check("bout 240: a strip at the tip clamps", SweepStrips(kTip, nullptr, 0) == 0);
        float z[4];
        Check("bout 240: a sweep from the tip is one strip at it",
              SweepStrips(kTip, z, 4) == 1 && Near(z[0], kTip, 1e-6f));
        Check("bout 240: no sweep from NAN", SweepStrips(NAN, z, 4) == 0);
        Check("bout 240: a slow strip takes half", Near(StripStrength(10.0f), kStripSlow, 1e-6f) &&
                                                       kStripSlow >= 0.5f);
    }
}


// Any blade, either hand (the owner, 2026-12-08): the blood profiles' blades (WeaponBlood.h),
// the wiping hand the other one.
Input AtBlade(const Blade& b, float y, float z, bool pinch = true) {
    Input in = At(0.0f, y, z, pinch);
    in.blade = b;
    return in;
}

Blade FromProfile(const weapon::BloodProfile& p) {
    Blade b;
    b.guard = p.guardZ;
    b.tip = p.tipZ;
    return b;
}

void TestAnyBlade() {
    const Blade katana = FromProfile(weapon::KatanaBlood());
    const Blade tanto = FromProfile(weapon::TantoBlood());
    const Config c = On();
    {
        // Which blade, which hand.
        const bool both[2] = {true, true};
        Choice k = Choose(1, -1, both);
        Check("choose: the katana in the right, the left wipes", k.blade == 0 && k.holder == 1 && k.wiper == 0);
        k = Choose(0, -1, both);
        Check("choose: the katana in the left, the right wipes", k.blade == 0 && k.holder == 0 && k.wiper == 1);
        k = Choose(-1, 1, both);
        Check("choose: the tanto in the right, the left wipes", k.blade == 1 && k.holder == 1 && k.wiper == 0);
        k = Choose(-1, 0, both);
        Check("choose: the tanto in the left, the right wipes", k.blade == 1 && k.holder == 0 && k.wiper == 1);
        Check("choose: a blade in each hand, no hand free", Choose(1, 0, both).blade < 0);
        const bool leftBusy[2] = {false, true};
        Check("choose: the other hand not free", Choose(1, -1, leftBusy).blade < 0);
        Check("choose: no blade", Choose(-1, -1, both).blade < 0 && Choose(-1, -1, both).wiper < 0);
        Check("choose: a bad side", Choose(2, -1, both).blade < 0);
    }
    {
        // The lengths go by the blade.
        Check("blade: the katana's default is the katana", Near(Scale(Blade()), 1.0f, 1e-6f) &&
                                                               Near(FirstOf(Blade()), kFirst, 1e-5f) &&
                                                               Near(LastOf(Blade()), kLast, 1e-5f));
        Check("blade: the katana's profile is nearly it", Near(Scale(katana), 1.0f, 0.01f));
        Check("blade: the tanto a third", Near(Scale(tanto), 26.0f / 76.0f, 1e-4f));
        Check("blade: the tanto's ends", FirstOf(tanto) > tanto.guard && FirstOf(tanto) < 2.0f &&
                                             LastOf(tanto) < tanto.tip && LastOf(tanto) > 23.0f);
        Check("blade: the tanto's DoneAt on it", Near(DoneAt(c, tanto), 0.7f * 26.0f, 1e-3f));
        Check("blade: the default DoneAt is the katana's", Near(DoneAt(c), DoneAt(c, Blade()), 1e-6f));
        Check("blade: a short blade is not one", !Valid(Blade{0.0f, 5.0f}) &&
                                                     Near(Scale(Blade{0.0f, NAN}), 1.0f, 1e-6f));
        const float past[3] = {0.0f, 0.0f, 30.0f};
        Check("blade: past the tanto's tip is off it", Near(OffBlade(past, tanto), 4.0f, 1e-4f));
        const float on[3] = {0.0f, 2.0f, 12.0f};
        Check("blade: on the tanto", Near(OffBlade(on, tanto), 2.0f, 1e-4f) &&
                                         Near(Project(on, tanto), 12.0f, 1e-4f));
    }
    {
        // A whole wipe of the tanto: one stroke from near its guard to its DoneAt.
        Wiper w;
        w.Update(AtBlade(tanto, 2.0f, 3.0f, false), c);
        Check("tanto: the pinch takes it near its guard",
              w.Update(AtBlade(tanto, 2.0f, 3.0f), c) == Event::Took && w.holds());
        Check("tanto: the wiper keeps the blade", Near(w.blade().tip, 26.0f, 1e-6f));
        Event last = Event::None;
        float stripMost = 0.0f;
        const float to = DoneAt(c, tanto) + 0.5f;
        for (int i = 1; i <= 20 && last != Event::Finished; ++i) {
            const Event e = w.Update(AtBlade(tanto, 2.0f, 3.0f + (to - 3.0f) * i / 20.0f), c);
            for (int s = 0; s < w.stripCount(); ++s) stripMost = std::fmax(stripMost, w.stripAt(s));
            if (e != Event::None) last = e;
        }
        Check("tanto: a full stroke is DONE", last == Event::Finished && w.blood() == 0.0f);
        Check("tanto: the fingers' strips stay on it", stripMost > 0.0f && stripMost <= 26.0f);
        float z[16];
        const int n = SweepStrips(w.sweepFrom(), z, 16, w.blade());
        Check("tanto: the sweep goes to its tip", n >= 1 && Near(z[n - 1], 26.0f, 1e-4f) &&
                                                       z[0] >= DoneAt(c, tanto));
    }
    {
        // Not taken past its stroke's start, nor off the end where the katana would be.
        Wiper w;
        w.Update(AtBlade(tanto, 2.0f, 20.0f, false), c);
        Check("tanto: no take too near its tip", w.Update(AtBlade(tanto, 2.0f, 20.0f), c) == Event::None);
        Wiper v;
        v.Update(AtBlade(tanto, 2.0f, 40.0f, false), c);
        Check("tanto: no take where only a katana would be",
              v.Update(AtBlade(tanto, 2.0f, 40.0f), c) == Event::None);
        Wiper k;
        k.Update(AtBlade(katana, 2.0f, 40.0f, false), c);
        Check("katana profile: taken there", k.Update(AtBlade(katana, 2.0f, 40.0f), c) == Event::Took);
    }
    {
        // The right hand: the same place, its thumb the mirror of the left's.
        float sword[16];
        Pose(0.7f, 0.4f, 10.0f, -20.0f, 130.0f, sword);
        nativearms::HandTarget left{}, right{};
        Check("right hand: made", Grip(sword, 12.0f, 1.0f, &left) &&
                                      Grip(sword, 12.0f, 1.0f, &right, true));
        bool same = true;
        for (int k = 0; k < 3; ++k) {
            same = same && Near(left.wrist[k], right.wrist[k], 1e-4f) &&
                   Near(left.fingers[k], right.fingers[k], 1e-5f);
        }
        Check("right hand: the same wrist and fingers", same);
        Check("right hand: the thumb the other way",
              Near(nativearms::Dot(left.thumb, right.thumb), -1.0f, 1e-4f));
    }
}

}  // namespace

int main() {
    TestParse();
    TestGrip();
    TestProject();
    TestTake();
    TestLatch();
    TestRelease();
    TestRemoved();
    TestComplete();
    TestShares();
    TestStrips();
    TestBout240();
    TestAnyBlade();
    std::printf("blade_wipe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
