// Offline checks for wiping the blade with the left hand (BladeWipe.h). Run:
//   build\bin\blade_wipe_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

#include "game/BladeWipe.h"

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

Input At(float x, float y, float z, bool grip = true, bool allowed = true) {
    Input in;
    in.allowed = allowed;
    in.grip = grip;
    in.palm[0] = x;
    in.palm[1] = y;
    in.palm[2] = z;
    in.dt = kDt;
    return in;
}

// One image with the grip up, so the next one is a press.
void Open(Wiper& w, const Config& c) { w.Update(At(0.0f, 3.0f, 30.0f, false), c); }

void TestParse() {
    const Config off = Parse(false, "");
    Check("parse: no file is off", !off.on);
    const Config d = Parse(true, "");
    Check("parse: an empty file is on", d.on);
    Check("parse: the game's put-away by default", d.trigger == Trigger::Stow);
    Check("parse: default follow", d.followMs == 1200);
    Check("parse: default shares", Near(d.right, 0.85f, 1e-6f) && Near(d.left, 0.0f, 1e-6f));
    Check("parse: no probe by default", !d.probe);
    const Config c = Parse(true, "none\nfollow 900 right 0.5, left 0.3\r\nprobe\n");
    Check("parse: none", c.trigger == Trigger::None);
    Check("parse: follow", c.followMs == 900);
    Check("parse: right", Near(c.right, 0.5f, 1e-6f));
    Check("parse: left", Near(c.left, 0.3f, 1e-6f));
    Check("parse: probe", c.probe);
    const Config wild = Parse(true, "follow 99999 right 7 left -2 stow follow");
    Check("parse: follow is limited", wild.followMs == 5000);
    Check("parse: shares are limited", wild.right == 1.0f && wild.left == 0.0f);
    Check("parse: stow", wild.trigger == Trigger::Stow);
    const Config junk = Parse(true, "right abc left nan follow 50");
    Check("parse: junk keeps the defaults", Near(junk.right, 0.85f, 1e-6f) && junk.left == 0.0f);
    Check("parse: follow has a floor", junk.followMs == 200);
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

void TestTake() {
    const Config c = On();
    {
        Wiper w;
        Open(w, c);
        Check("take: near the blade's flat", w.Update(At(3.0f, 2.0f, 35.0f), c) == Event::Took);
        Check("take: holds", w.holds() && w.state() == State::Pinched);
        Check("take: on the side it came from", w.side() == 1.0f);
        Check("take: where it took it", Near(w.slide(), 35.0f, 1e-4f));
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
        Check("take: not at the tip", w.Update(At(0.0f, 3.0f, 75.0f), c) == Event::None);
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
        Open(w, Parse(false, ""));
        Check("take: not when off", w.Update(At(0.0f, 3.0f, 35.0f), Parse(false, "")) == Event::None);
    }
    {
        Wiper w;
        Open(w, c);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        Check("take: not with a lost hand", w.Update(At(nan, 0.0f, 35.0f), c) == Event::None);
    }
    {
        Wiper w;  // the hand glides onto the blade, and off it
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 30.0f), c);
        for (int i = 0; i < 20; ++i) {
            w.Update(At(0.0f, 3.0f, 30.0f), c);
        }
        Check("take: on the blade", w.weight() == 1.0f);
        Check("take: no game share before the stroke", w.share() == 0.0f);
        Check("take: let go is no event yet a cancel",
              w.Update(At(0.0f, 3.0f, 30.0f, false), c) == Event::Cancelled);
        Check("take: and why", std::string(w.why()) == "let go");
        for (int i = 0; i < 30; ++i) {
            w.Update(At(0.0f, 3.0f, 30.0f, false), c);
        }
        Check("take: off the blade", w.weight() == 0.0f && !w.holds());
    }
}

// Slides the palm toward the tip at `speed` cm/s from z, until `seconds`; counts events.
struct Run {
    int took = 0, started = 0, finished = 0, cancelled = 0;
    float most = 0.0f;
};

Run Slide(Wiper& w, const Config& c, float from, float speed, float seconds, float pause = 0.0f) {
    Run r;
    float z = from;
    for (float t = 0.0f; t < seconds; t += kDt) {
        const bool moving = !(pause > 0.0f && t > 0.3f && t < 0.3f + pause);
        if (moving) {
            z += speed * kDt;
        }
        switch (w.Update(At(0.5f, 3.5f, z), c)) {
            case Event::Took: ++r.took; break;
            case Event::Started: ++r.started; break;
            case Event::Finished: ++r.finished; break;
            case Event::Cancelled: ++r.cancelled; break;
            default: break;
        }
        r.most = std::fmax(r.most, w.share());
    }
    return r;
}

void TestStroke() {
    const Config c = On();
    {
        Wiper w;
        Open(w, c);
        w.Update(At(0.5f, 3.5f, 25.0f), c);
        const Run r = Slide(w, c, 25.0f, 40.0f, 1.0f);
        Check("stroke: starts the game's move once", r.started == 1);
        Check("stroke: and finishes", r.finished == 1 && r.cancelled == 0);
        Check("stroke: the game had the arms", r.most > 0.9f);
        Check("stroke: done, the hand stays on", w.state() == State::Done && w.weight() == 1.0f);
        Check("stroke: why", std::string(w.why()).empty() || w.state() == State::Done);
        for (int i = 0; i < 72; ++i) {
            w.Update(At(0.5f, 3.5f, w.slide()), c);
        }
        Check("stroke: the arms come back", w.share() == 0.0f);
        Check("stroke: the right arm's share", Near(w.rightShare(c), 0.0f, 1e-6f));
        Check("stroke: no second take while held",
              w.Update(At(0.5f, 3.5f, w.slide() - 5.0f), c) == Event::None &&
                  w.state() == State::Done);
        Check("stroke: let go after it is no cancel",
              w.Update(At(0.5f, 3.5f, 30.0f, false), c) == Event::None && !w.holds());
        Check("stroke: then a new one", w.Update(At(0.5f, 3.5f, 30.0f), c) == Event::Took);
    }
    {
        Wiper w;  // the start: kStart of a 30 cm stroke is 3.6 cm
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 30.0f), c);
        Check("stroke: 3 cm starts nothing", w.Update(At(0.0f, 3.0f, 33.0f), c) == Event::None);
        Check("stroke: 4 cm starts it", w.Update(At(0.0f, 3.0f, 34.0f), c) == Event::Started);
        Check("stroke: wiping", w.state() == State::Wiping);
        Check("stroke: the share comes in, not at once", w.share() < 0.1f);
        Check("stroke: progress", Near(w.progress(), 4.0f / 30.0f, 1e-3f));
    }
    {
        Wiper w;  // pulled back toward the guard first: the stroke starts there
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 40.0f), c);
        w.Update(At(0.0f, 3.0f, 30.0f), c);
        Check("stroke: back first starts nothing", w.state() == State::Pinched);
        Check("stroke: from the furthest back", w.Update(At(0.0f, 3.0f, 34.0f), c) == Event::Started);
    }
    {
        Wiper w;  // near the end of the blade, the stroke is what is left
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 62.0f), c);
        const Run r = Slide(w, c, 62.0f, 30.0f, 1.0f);
        Check("stroke: a short one finishes", r.started == 1 && r.finished == 1);
        Check("stroke: never past the end", w.slide() <= kLast);
    }
    {
        Wiper w;  // a hand that goes back while wiping waits, and the progress keeps
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 30.0f), c);
        w.Update(At(0.0f, 3.0f, 40.0f), c);
        const float was = w.progress();
        w.Update(At(0.0f, 3.0f, 36.0f), c);
        Check("stroke: no way back", Near(w.progress(), was, 1e-5f) && Near(w.slide(), 40.0f, 1e-4f));
    }
}

void TestEnds() {
    const Config c = On();
    {
        Wiper w;  // a hand that stops ends it
        Open(w, c);
        w.Update(At(0.5f, 3.5f, 25.0f), c);
        const Run r = Slide(w, c, 25.0f, 30.0f, 2.0f, 5.0f);
        Check("stall: started", r.started == 1);
        Check("stall: cancelled", r.cancelled == 1 && r.finished == 0);
        Check("stall: back to the player", w.share() == 0.0f && !w.holds());
    }
    {
        Wiper w;  // a short stop is fine
        Open(w, c);
        w.Update(At(0.5f, 3.5f, 25.0f), c);
        const Run r = Slide(w, Parse(true, "follow 3000"), 25.0f, 30.0f, 2.0f, 0.5f);
        Check("stall: a short stop goes on", r.cancelled == 0 && r.finished == 1);
    }
    {
        Wiper w;  // letting go in the middle
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Slide(w, c, 25.0f, 30.0f, 0.4f);
        Check("let go: wiping", w.state() == State::Wiping);
        const float before = w.share();
        Check("let go: cancels", w.Update(At(0.0f, 3.0f, 37.0f, false), c) == Event::Cancelled);
        Check("let go: gracefully", w.share() > 0.0f && w.share() <= before);
        int images = 0;
        while (w.share() > 0.0f && images < 200) {
            w.Update(At(0.0f, 3.0f, 37.0f, false), c);
            ++images;
        }
        Check("let go: in about kHandBack", images > 0.3f * 72.0f && images < 0.7f * 72.0f);
    }
    {
        Wiper w;  // the hand pulled off the blade
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Check("off: still near", w.Update(At(0.0f, 15.0f, 25.0f), c) == Event::None);
        Check("off: too far", w.Update(At(0.0f, 25.0f, 25.0f), c) == Event::Cancelled);
        Check("off: why", std::string(w.why()) == "the hand left the blade");
    }
    {
        Wiper w;  // a game move or a standoff takes it away
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        Slide(w, c, 25.0f, 30.0f, 0.3f);
        Check("allowed: cancelled", w.Update(At(0.0f, 3.0f, 34.0f, true, false), c) == Event::Cancelled);
        Check("allowed: idle", !w.holds());
    }
    {
        Wiper w;  // the game's move is followed for followMs at most
        const Config quick = Parse(true, "follow 300");
        Open(w, quick);
        w.Update(At(0.0f, 3.0f, 25.0f), quick);
        const Run r = Slide(w, quick, 25.0f, 15.0f, 1.0f);
        Check("follow: ends by time", r.finished == 1 && w.state() == State::Done);
        Check("follow: before the stroke's end", w.progress() < 1.0f);
    }
    {
        Wiper w;  // NAN and gaps
        Open(w, c);
        w.Update(At(0.0f, 3.0f, 25.0f), c);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        Check("lost: a lost hand lets go", w.Update(At(nan, nan, nan), c) == Event::Cancelled);
        Input gap = At(0.0f, 3.0f, 25.0f, false);
        gap.dt = 2.0f;
        w.Update(gap, c);
        Check("lost: a gap leaves nothing", w.weight() == 0.0f && w.share() == 0.0f);
    }
}

void TestShares() {
    const Config c = Parse(true, "right 0.8 left 0.25");
    Wiper w;
    Open(w, c);
    w.Update(At(0.0f, 3.0f, 25.0f), c);
    Slide(w, c, 25.0f, 30.0f, 0.6f);
    Check("shares: right", Near(w.rightShare(c), w.share() * 0.8f, 1e-6f));
    Check("shares: left", Near(w.leftShare(c), w.share() * 0.25f, 1e-6f));
    const Config none = Parse(true, "none right 0.8 left 0.25");
    Check("shares: none with no game move", w.share() > 0.5f && w.rightShare(none) == 0.0f &&
                                                w.leftShare(none) == 0.0f);
    Check("arm control: the player's", ArmControl(1.0f, 0.0f) == 1.0f);
    Check("arm control: less the share", Near(ArmControl(1.0f, 0.85f), 0.15f, 1e-6f));
    Check("arm control: with a climb's", Near(ArmControl(0.5f, 0.5f), 0.25f, 1e-6f));
    Check("arm control: NAN is none of it", ArmControl(1.0f, std::numeric_limits<float>::quiet_NaN()) == 1.0f);
    Check("names", std::string(StateName(State::Wiping)) == "wiping" &&
                       std::string(TriggerName(Trigger::None)) == "none");
}

}  // namespace

int main() {
    TestParse();
    TestGrip();
    TestTake();
    TestStroke();
    TestEnds();
    TestShares();
    std::printf("blade_wipe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
