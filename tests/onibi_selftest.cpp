// Offline checks for Onibi (src/game/Onibi.h) and the thrown arts' helpers (src/game/ArtHelp.h):
// onibi.txt, the throw from the hand's motion (the grip's let-go, the flick, what is no throw), the
// time it burns, the palm, the carrier, the ball's look, the world's clock, the flight's nearness.
//
//   build\bin\onibi_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "core/ShippedDefaults.h"
#include "game/KunaiArc.h"
#include "game/Onibi.h"

namespace ob = tsv::onibi;
namespace ah = tsv::arthelp;
namespace fl = tsv::flame;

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
bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

void TestFile() {
    const ob::Config d = ob::Parse("");
    Check("file: the defaults", d.on && d.holdS == 10.0f && d.speed == 2200.0f && d.assist == 1.0f && !d.own && d.badLines == 0);
    const ob::Config c = ob::Parse("hold 5 speed 30\nflick 0  # none\npalm 12\ndamage 0.5\ncarrier own\nrank 2\n");
    Check("file: words", c.holdS == 5.0f && c.speed == 3000.0f && c.flickSpeed == 0.0f && c.palmCm == 12.0f &&
                             c.strikes == 0.5f && c.own && c.rank == 2 && c.badLines == 0);
    const ob::Config bad = ob::Parse("off\nhold 1\nflick 0.5\ncarrier any\n");
    Check("file: bad words kept out", !bad.on && bad.holdS == 10.0f && bad.flickSpeed == 3.2f && !bad.own && bad.badLines == 3);
    bool shipped = false;
    for (const auto& def : tsv::shipped::All()) {
        if (std::wstring(def.file) == L"onibi.txt") shipped = ob::Parse(def.text).on;
    }
    Check("shipped: onibi.txt, the defaults", shipped);
}

// A hand moved at `speed` (m/s) along `way` from `from` s to `to` s, still else; the grip closed
// from `gripOn` to `gripOff` (none: 0, 0). 90 updates a second. What came of it within 3 s.
struct Ran {
    ob::HoldOut out;
    float at = -1.0f;
    int slow = 0;
    bool held = true;
};
Ran Run(const float way[3], float speed, float from, float to, float gripOn, float gripOff, const ob::Config& c = {},
        float jumpAt = -1.0f, float menuFrom = -1.0f, float menuTo = -1.0f) {
    ob::Hold h;
    h.Start(1, 100.0);
    float p[3] = {0.2f, 1.2f, -0.3f};
    Ran r;
    const float dt = 1.0f / 90.0f;
    for (int i = 1; i < 270; ++i) {
        const float t = i * dt;
        ob::HoldIn in;
        in.t = 100.0 + t;
        in.burn = dt;
        in.valid = !(t >= menuFrom && t < menuTo);
        if (t > from && t <= to) {
            for (int k = 0; k < 3; ++k) p[k] += way[k] * speed * dt;
        }
        if (jumpAt > 0.0f && t > jumpAt && t <= jumpAt + dt) p[2] -= 1.0f;  // a metre in one update
        for (int k = 0; k < 3; ++k) in.hand[k] = p[k];
        in.grip = t >= gripOn && t < gripOff;
        const ob::HoldOut o = h.Update(in, c);
        r.slow += o.gripSlow ? 1 : 0;
        if (o.thrown != ob::Throw::None || o.expired) {
            r.out = o;
            r.at = t;
            r.held = h.held();
            return r;
        }
    }
    return r;
}

void TestThrow() {
    const float forward[3] = {0.0f, 0.0f, -1.0f}, back[3] = {0.0f, 0.0f, 1.0f};
    const float upForward[3] = {0.0f, 0.6f, -0.8f};
    const Ran grip = Run(forward, 3.0f, 1.0f, 1.3f, 0.8f, 1.25f);
    Check("throw: the grip let go in a fast hand", grip.out.thrown == ob::Throw::Grip && !grip.held && Near(grip.at, 1.25f, 0.03f));
    Check("throw: at the hand's speed, along its way", Near(grip.out.speed, 3.0f, 0.1f) && grip.out.dir[2] < -0.99f);
    const Ran lob = Run(upForward, 3.0f, 1.0f, 1.3f, 0.8f, 1.25f);
    Check("throw: the way is the hand's, not the head's", Near(lob.out.dir[1], 0.6f, 0.02f) && Near(lob.out.dir[2], -0.8f, 0.02f));
    const Ran slow = Run(forward, 1.0f, 1.0f, 1.3f, 0.8f, 1.25f);
    Check("throw: a slow let-go keeps it in the hand", slow.out.thrown == ob::Throw::None && slow.slow == 1);
    const Ran flick = Run(forward, 4.0f, 1.0f, 1.2f, 0.0f, 0.0f);
    Check("throw: an open hand's flick, as it slows", flick.out.thrown == ob::Throw::Flick && flick.at > 1.2f && flick.at < 1.3f);
    Check("throw: no flick back", Run(back, 4.0f, 1.0f, 1.2f, 0.0f, 0.0f).out.thrown == ob::Throw::None);
    Check("throw: no grip throw back", Run(back, 4.0f, 1.0f, 1.3f, 0.8f, 1.25f).out.thrown == ob::Throw::None);
    ob::Config none;
    none.flickSpeed = 0.0f;
    Check("throw: flick 0 is none", Run(forward, 4.0f, 1.0f, 1.2f, 0.0f, 0.0f, none).out.thrown == ob::Throw::None);
    Check("throw: not while the hands leave the seal", Run(forward, 4.0f, 0.02f, 0.15f, 0.0f, 0.0f).out.thrown == ob::Throw::None);
    Check("throw: a fist kept from the seal is no throw as it opens",
          Run(forward, 3.0f, 1.0f, 1.3f, 0.0f, 1.25f, none).out.thrown == ob::Throw::None);
    Check("throw: a tracking jump is none", Run(forward, 0.0f, 0.0f, 0.0f, 0.8f, 1.02f, {}, 1.0f).out.thrown == ob::Throw::None &&
                                                Run(forward, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, {}, 1.0f).out.thrown == ob::Throw::None);
    Check("throw: nothing in a menu", Run(forward, 4.0f, 1.0f, 1.2f, 0.0f, 0.0f, {}, -1.0f, 0.9f, 1.4f).out.thrown == ob::Throw::None);
    ob::Config brief;
    brief.holdS = 2.0f;
    const Ran out = Run(forward, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, brief);
    Check("hold: it goes out after its time", out.out.expired && Near(out.at, 2.0f, 0.03f) && !out.held);
    // The world's time burns it, not the player's: in a slow motion it lasts.
    ob::Hold h;
    h.Start(0, 10.0);
    ob::HoldIn in;
    in.valid = true;
    bool gone = false;
    for (int i = 1; i <= 450; ++i) {
        in.t = 10.0 + i / 90.0;
        in.burn = 0.1f / 90.0f;
        gone = gone || h.Update(in, brief).expired;
    }
    Check("hold: five seconds at a tenth of the speed burn half a second", !gone && h.held() && Near(h.age(), 0.5f, 0.01f));
}

void TestPalm() {
    const float flat[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float l[3], r[3];
    ob::PalmOut(0, flat, l);
    ob::PalmOut(1, flat, r);
    Check("palm: the palms face each other in the neutral grip", Near(l[0], 1.0f) && Near(r[0], -1.0f));
    // The right hand rolled a quarter turn counter-clockwise about its pointing way... its palm up.
    const float s = std::sqrt(0.5f);
    const float up[4] = {0.0f, 0.0f, -s, s};  // -90 deg about +Z: -X goes to +Y
    ob::PalmOut(1, up, r);
    Check("palm: turned up, up", Near(r[1], 1.0f) && Near(r[0], 0.0f));
    float f[3];
    ob::ForwardOf(flat, f);
    Check("head: forward is -Z", Near(f[2], -1.0f) && Near(f[0], 0.0f));
}

void TestCarrier() {
    const auto all = [](int) { return 1; };
    const auto arrow = [](int a) { return a == ob::kAmmoFireArrow ? 1 : 0; };
    const auto none = [](int) { return 0; };
    const auto unknown = [](int a) { return a == ob::kAmmoDaggerFire ? 0 : -1; };
    Check("carrier: the fire kunai first", ob::Carrier(all) == ob::kAmmoDaggerFire);
    Check("carrier: else what is loaded", ob::Carrier(arrow) == ob::kAmmoFireArrow);
    Check("carrier: else the first not known", ob::Carrier(unknown) == ob::kAmmoFireArrow);
    Check("carrier: none loaded, the mod's own", ob::Carrier(none) == -1);
}

void TestNumbers() {
    ob::Config c;
    const ob::Numbers one = ob::NumbersFor(c, false), two = ob::NumbersFor(c, true);
    Check("numbers: one hand", one.size == 1.0f && !one.burst && !one.wispsAsked);
    Check("numbers: two hands, bigger, and it bursts", two.size == 1.5f && two.burst);
    c.rank = 3;
    Check("numbers: II bursts, III asks three", ob::NumbersFor(c, false).burst && ob::NumbersFor(c, false).wispsAsked);
}

void TestLook() {
    const float at[3] = {100.0f, 200.0f, 150.0f};
    fl::Tongue g[ob::kBallTongues + ob::kTrailTongues];
    Check("look: the ball's tongues fit a scene with its trail", ob::kBallTongues + ob::kTrailTongues <= fl::kTongues);
    Check("look: the ball round its middle", ob::BallTongues(at, 1.0f, 1.0f, 0.3f, g) == ob::kBallTongues &&
                                                 std::fabs(g[0].at[0] - 100.0f) <= ob::kBallRadius + 0.01f && g[0].bright > 0.5f);
    Check("look: nothing at no strength", ob::BallTongues(at, 1.0f, 0.0f, 0.3f, g) == 0);
    Check("look: it catches, burns, dies down", ob::HeldStrength(0.1f, 10.0f) < 0.5f && ob::HeldStrength(5.0f, 10.0f) == 1.0f &&
                                                    Near(ob::HeldStrength(9.5f, 10.0f), 0.5f) && ob::HeldStrength(10.0f, 10.0f) == 0.0f);
    fl::Tongue b[ob::kBurstTongues];
    Check("look: the burst spreads and ends", ob::BurstTongues(at, 0.1f, 1.0f, b) == ob::kBurstTongues &&
                                                  ob::BurstTongues(at, 0.9f, 1.0f, b) == 0);
}

void TestHelp() {
    Check("world: real time at full speed", Near(ah::WorldStep(0.011f, 1.0f), 0.011f, 1e-6f));
    Check("world: the slow motion's share", Near(ah::WorldStep(0.011f, 0.1f), 0.0011f, 1e-6f));
    Check("world: still in a pause", ah::WorldStep(0.011f, 0.0f) == 0.0f && ah::WorldStep(0.011f, 0.01f) == 0.0f);
    Check("world: a hitch is one step at most; the clock not known is full speed",
          Near(ah::WorldStep(3.0f, 1.0f), ah::kMostStepS) && Near(ah::WorldStep(0.01f, NAN), 0.01f));
    const float a[3] = {0, 0, 0}, b[3] = {100, 0, 0}, side[3] = {50, 30, 0}, past[3] = {130, 40, 0};
    Check("near: beside the way, and past its end", Near(ah::SegmentNear(a, b, side), 30.0f) && Near(ah::SegmentNear(a, b, past), 50.0f));
    Check("hand: the cast's; both hands the right, unless it is busy", ah::HandFor(0, true, true) == 0 && ah::HandFor(2, true, true) == 1 &&
                                                                           ah::HandFor(2, false, true) == 0);
    const float eye[3] = {0, 0, 0}, right[3] = {0, -1, 0}, far[3] = {0, -2800, 0};
    float pan = 0, gain = 0;
    ah::PanGain(eye, right, far, &pan, &gain);
    Check("sound: to the right and far", Near(pan, ah::kMostPan) && Near(gain, ah::kLeastGain));
    // The mod's own flight: along the arc, with no ammo of the game's, it reaches a chest 12 m away.
    namespace ku = tsv::kunai;
    const float from[3] = {0, 0, 140}, line[3] = {0.9f, 0.3f, 0.3f}, chest[3] = {1200, 0, 130};
    ku::Arc arc;
    bool hit = false;
    if (ku::MakeArc(from, line, chest, 2200.0f, 1.0f, &arc)) {
        float at[3] = {0, 0, 140};
        for (float t = 0.0f; t < 2.5f && !hit; t += 1.0f / 72.0f) {
            float v[3], next[3];
            ku::Steer(arc, chest, t, 1.0f / 72.0f, at, v);
            for (int k = 0; k < 3; ++k) next[k] = at[k] + v[k] / 72.0f;
            hit = ah::SegmentNear(at, next, chest) <= 45.0f;
            for (int k = 0; k < 3; ++k) at[k] = next[k];
        }
    }
    Check("flight: the mod's own reaches its enemy", hit);
}

}  // namespace

int main() {
    TestFile();
    TestThrow();
    TestPalm();
    TestCarrier();
    TestNumbers();
    TestLook();
    TestHelp();
    std::printf("onibi_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
